#include "plugin/gearbox_hook.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>

#include <vise.hpp>

#include "core/game_facts.hpp"
#include "core/gear_logic.hpp"
#include "core/hud.hpp"
#include "core/player_detect.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"

namespace mt::plugin {
namespace {

namespace gb = game::gearbox;
constexpr auto kRelaxed = std::memory_order_relaxed;

// The gearbox update's full signature, read from its only caller (the
// drivetrain update, call at RVA 0x5198b80 through the wrapper at 0x51998f0,
// which tail-jumps here). That caller ignores rax and xmm0, so: void.
// Meanings of a6..a14: docs/facts/gearbox-update.md.
using GearboxUpdateFn = void(void* gearbox, float throttle, float idle, float top, float speed, std::uint8_t a6,
                             float a7, float a8, float a9, float a10, float a11, float a12, float a13, float a14);

GearboxUpdateFn* g_original = nullptr;
vise_handle_t g_hook{};
vise_handle_t g_tick{};

constexpr std::int32_t kMaxGears = 16;  // ratio table entries we read at most

// Finding the player's car. PlayerDetect is single-threaded: whoever holds the
// flag observes; an update on another thread at that moment never waits and
// just compares against the player found so far.
PlayerDetect g_detect;
std::atomic_flag g_detect_busy = ATOMIC_FLAG_INIT;
std::atomic<std::uint32_t> g_seen_reset_seq{0};
std::atomic<bool> g_player_confirmed{false};
std::atomic<std::uint32_t> g_confirm_hits{0};
std::atomic<std::uint32_t> g_confirm_mismatches{0};
std::atomic<bool> g_was_paused{false};

// The clutch: per-gearbox table of drive states replaced with kDriveStateNone,
// put back at that gearbox's next entry so the gearbox's own logic never sees
// ours and switching vehicles or pausing can never orphan a car in None.
DriveStateTable<16> g_saved_states;
std::atomic<std::uint64_t> g_throttle_cut_until_ms{0};

// The player's gearbox as last updated, for the log (relaxed: a line may mix two steps).
struct Reading {
    std::atomic<std::int32_t> engaged{}, wanted{}, count{}, highest{}, lowest{}, drive{};
    AtomicFloat throttle, top, speed;
} g_reading;

// Which threads run the update (a fact for the docs, logged once each).
std::array<std::atomic<std::uint32_t>, 4> g_threads{};

template <typename T>
T field(const void* base, std::uint32_t off) {
    return *reinterpret_cast<const T*>(static_cast<const std::uint8_t*>(base) + off);
}
template <typename T>
void set_field(void* base, std::uint32_t off, T v) {
    *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + off) = v;
}

bool pointer_ok(std::uintptr_t at) { return at >= 0x10000 && (at >> 47) == 0 && (at & 7) == 0; }

void note_thread() {
    const std::uint32_t id = GetCurrentThreadId();
    for (auto& t : g_threads) {
        std::uint32_t seen = t.load(kRelaxed);
        if (seen == id) return;
        if (seen == 0 && t.compare_exchange_strong(seen, id, kRelaxed)) return;
        if (seen == id) return;
    }
}

bool observe(std::uintptr_t key, float throttle, float rt, bool cut, std::uint64_t now) {
    if (g_detect_busy.test_and_set(std::memory_order_acquire)) return shared().player.load(kRelaxed) == key;
    const bool player = g_detect.observe(key, throttle, rt, cut, now);
    g_detect_busy.clear(std::memory_order_release);
    return player;
}

void reset_player_detect() {
    if (g_detect_busy.test_and_set(std::memory_order_acquire)) return;
    g_detect.reset();
    g_player_confirmed.store(false, kRelaxed);
    g_confirm_hits.store(0, kRelaxed);
    g_confirm_mismatches.store(0, kRelaxed);
    g_detect_busy.clear(std::memory_order_release);
}

void keep_player_alive(std::uintptr_t key, std::uint64_t now) {
    if (g_detect_busy.test_and_set(std::memory_order_acquire)) return;
    g_detect.keep_alive(key, now);
    g_detect_busy.clear(std::memory_order_release);
}

// After the update: clutch, Park, or stopped-brake-hold takes torque off the wheels for the
// rest of this step (the drivetrain after the update reads the drive state).
void clutch_after(void* gearbox, std::uintptr_t key, bool disengage) {
    SharedState& s = shared();
    if (!disengage || s.player.load(kRelaxed) != key) return;
    const auto own = field<std::int32_t>(gearbox, gb::kDriveState);
    if (!clutch_may_replace(own)) return;
    if (!g_saved_states.save(key, own)) return;
    set_field<std::int32_t>(gearbox, gb::kDriveState, gb::kDriveStateNone);
}

// Physics thread, every geared car, every step: no locks, no logging.
void detour(void* gearbox, float throttle, float idle, float top, float speed, std::uint8_t a6, float a7, float a8,
            float a9, float a10, float a11, float a12, float a13, float a14) {
    const auto key = reinterpret_cast<std::uintptr_t>(gearbox);
    if (!pointer_ok(key)) {
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }
    note_thread();

    // The game's own drive state back first, if the clutch replaced it last step.
    if (const auto restored = g_saved_states.take(key)) {
        set_field<std::int32_t>(gearbox, gb::kDriveState, *restored);
    }

    const GearboxView b{field<std::int32_t>(gearbox, gb::kEngaged), field<std::int32_t>(gearbox, gb::kWanted),
                        field<std::int32_t>(gearbox, gb::kCount),   field<std::int32_t>(gearbox, gb::kHighest),
                        field<std::int32_t>(gearbox, gb::kLowest),  field<std::int32_t>(gearbox, gb::kReverse),
                        field<std::int32_t>(gearbox, gb::kFirst)};
    const EngineReading e{throttle, idle, top, speed};
    SharedState& s = shared();
    const std::uint64_t now = now_ms();

    // Reset PlayerDetect whenever the player exits or switches vehicles, and never
    // run throttle matching against NPC cars while on foot or while the player's
    // vehicle engine is off (which otherwise locks onto an idle NPC car).
    const std::uint32_t reset_seq = s.player_reset_seq.load(kRelaxed);
    if (reset_seq != g_seen_reset_seq.load(kRelaxed)) {
        if (!g_detect_busy.test_and_set(std::memory_order_acquire)) {
            g_detect.reset();
            g_player_confirmed.store(false, kRelaxed);
            g_confirm_hits.store(0, kRelaxed);
            g_confirm_mismatches.store(0, kRelaxed);
            g_seen_reset_seq.store(reset_seq, kRelaxed);
            g_detect_busy.clear(std::memory_order_release);
        }
        s.player.store(0, kRelaxed);
        s.player_seen_ms.store(0, kRelaxed);
    }
    // While the game is paused (natives live, script tick stale), don't run PlayerDetect
    // expiry. On resume, refresh candidate timestamps so pause duration never drops the car.
    // Skip this gate when probe_seen_ms == 0 (natives not live) to preserve fallback mode.
    const std::uint64_t probe_seen = s.probe_seen_ms.load(kRelaxed);
    if (probe_seen != 0 && !s.probe_fresh(now)) {
        g_was_paused.store(true, kRelaxed);
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }
    if (g_was_paused.load(kRelaxed)) {
        if (!g_detect_busy.test_and_set(std::memory_order_acquire)) {
            g_detect.refresh_all(now);
            g_was_paused.store(false, kRelaxed);
            g_detect_busy.clear(std::memory_order_release);
        }
        if (s.player.load(kRelaxed) != 0) {
            s.player_seen_ms.store(now, kRelaxed);
        }
    }

    const InVehicle in_veh = s.vehicle();
    const bool is_current_player = s.player.load(kRelaxed) == key;
    const bool confirmed = in_veh == InVehicle::Yes && g_player_confirmed.load(kRelaxed);
    if (in_veh == InVehicle::No) {
        if (s.player.load(kRelaxed) != 0) {
            reset_player_detect();
            s.player.store(0, kRelaxed);
            s.player_seen_ms.store(0, kRelaxed);
        }
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }
    // While sitting in a turned-off car before it has been confirmed, skip observe() so
    // PlayerDetect never locks onto a nearby idle NPC car. Once confirmed, keep running
    // for the player's own gearbox even if the engine stalls or is turned off so shifting
    // gears and restarting from a stall continue to work normally.
    if (in_veh == InVehicle::Yes && !s.engine_running.load(kRelaxed) && !(is_current_player && confirmed)) {
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }

    const bool manual_active = s.input_ready.load(kRelaxed) && s.manual.load(kRelaxed) &&
                               in_veh != InVehicle::No;
    const bool raw_brake_only = s.lt.load() > kBrakeCancelNorm && s.rt.load() < 0.05f;
    const bool creep_active = manual_active && s.live_idle_creep.load(kRelaxed) && !s.clutch.load(kRelaxed) &&
                              !s.parked.load(kRelaxed) &&
                              s.lt.load() <= kBrakeCancelNorm && s.rt.load() < 0.05f &&
                              s.creep_target_ms.load() > 0.0f &&
                              s.road_speed.load() < s.creep_target_ms.load();
    // Keep the player's car locked once confirmed for the current vehicle (vehicle_probe
    // resets PlayerDetect on every vehicle exit/switch, so rapid throttle blipping, stalls,
    // or engine-off while seated can never drop the car). Also hold while LT is driving
    // reverse, during idle creep, or while manual reverse remaps RT -> LT.
    const bool hold_player = is_current_player && in_veh != InVehicle::No &&
                             (confirmed ||
                              (s.engine_running.load(kRelaxed) &&
                               (raw_brake_only || creep_active ||
                                (manual_active && s.in_reverse.load(kRelaxed)))));
    bool player = false;
    if (hold_player) {
        keep_player_alive(key, now);
        player = true;
    } else {
        player = observe(key, throttle, s.rt.load(), throttle_may_be_cut(b, e), now);
    }
    if (player) {
        if (s.player.load(kRelaxed) != key) {
            s.new_player(key);
            g_player_confirmed.store(false, kRelaxed);
            g_confirm_hits.store(0, kRelaxed);
            g_confirm_mismatches.store(0, kRelaxed);
        }
        // Confirm once this gearbox's throttle consecutively matches a pressed RT while
        // seated in a verified vehicle (prevents confirming an idle or stray NPC car).
        if (in_veh == InVehicle::Yes && !g_player_confirmed.load(kRelaxed)) {
            const float rt_now = s.rt.load();
            if (rt_now > 0.1f) {
                if (throttle > 0.1f && std::fabs(throttle - rt_now) < 0.15f) {
                    const std::uint32_t add = rt_now < 0.95f ? 3u : 1u;
                    if (g_confirm_hits.fetch_add(add, kRelaxed) + add >= 6u) {
                        g_player_confirmed.store(true, kRelaxed);
                        g_confirm_mismatches.store(0, kRelaxed);
                    }
                } else if (std::fabs(throttle - rt_now) >= 0.25f) {
                    g_confirm_hits.store(0, kRelaxed);
                }
            }
        } else if (in_veh == InVehicle::Yes && g_player_confirmed.load(kRelaxed)) {
            // Self-heal if confirmation ever locked onto an NPC car: drop after sustained
            // unambiguous throttle disagreement while the engine is running normally.
            const bool shift_cut_now = now < g_throttle_cut_until_ms.load(kRelaxed);
            const bool normal_drive = s.engine_running.load(kRelaxed) && !s.parked.load(kRelaxed) &&
                                      !s.in_reverse.load(kRelaxed) && !s.clutch.load(kRelaxed) &&
                                      !raw_brake_only && !creep_active && !shift_cut_now &&
                                      !throttle_may_be_cut(b, e);
            if (normal_drive) {
                const float rt_now = s.rt.load();
                const bool clear_mismatch =
                    (rt_now > 0.25f && throttle < 0.05f) || (rt_now < 0.05f && throttle > 0.35f);
                if (clear_mismatch) {
                    if (g_confirm_mismatches.fetch_add(1u, kRelaxed) + 1u >= 30u) {
                        reset_player_detect();
                        s.player.store(0, kRelaxed);
                        s.player_seen_ms.store(0, kRelaxed);
                        player = false;
                    }
                } else if (std::fabs(throttle - rt_now) < 0.15f) {
                    g_confirm_mismatches.store(0, kRelaxed);
                }
            }
        }
        if (player) {
            s.player_seen_ms.store(now, kRelaxed);
            g_reading.engaged.store(b.engaged, kRelaxed);
            g_reading.wanted.store(b.wanted, kRelaxed);
            g_reading.count.store(b.count, kRelaxed);
            g_reading.highest.store(b.highest, kRelaxed);
            g_reading.lowest.store(b.lowest, kRelaxed);
            g_reading.drive.store(field<std::int32_t>(gearbox, gb::kDriveState), kRelaxed);
            g_reading.throttle.store(throttle);
            g_reading.top.store(top);
            g_reading.speed.store(speed);
            if (!manual_active) {
                s.gear.store(driver_gear(b), kRelaxed);
            }
            s.rpm.store(speed * kRadPerSecToRpm);
            s.top_rpm.store(top * kRadPerSecToRpm);
            s.engine_throttle.store(throttle);
        }
    }

    const bool act = player && s.player.load(kRelaxed) == key && s.input_ready.load(kRelaxed) &&
                     s.manual.load(kRelaxed) && s.vehicle() != InVehicle::No && is_sane(b) && b.count <= kMaxGears;
    const auto* table = act ? field<const float*>(gearbox, gb::kRatios) : nullptr;
    if (table == nullptr || !pointer_ok(reinterpret_cast<std::uintptr_t>(table) & ~std::uintptr_t{7})) {
        if (player) {
            if (!s.manual.load(kRelaxed)) {
                s.in_reverse.store(false, kRelaxed);
                s.parked.store(false, kRelaxed);
                s.park_req.store(false, kRelaxed);
                s.gear.store(driver_gear(b), kRelaxed);
            } else if (s.parked.load(kRelaxed)) {
                s.gear.store(kDriverGearPark, kRelaxed);
            } else if (s.in_reverse.load(kRelaxed)) {
                s.gear.store(-1, kRelaxed);
            } else {
                s.gear.store(driver_gear(b), kRelaxed);
            }
        }
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        if (s.manual.load(kRelaxed)) {
            const bool provisional_park =
                !player && !g_player_confirmed.load(kRelaxed) && in_veh == InVehicle::Yes &&
                s.parked.load(kRelaxed) && s.rt.load() > 0.05f && throttle > 0.05f &&
                std::fabs(throttle - s.rt.load()) < 0.2f;
            if (provisional_park) {
                const auto own = field<std::int32_t>(gearbox, gb::kDriveState);
                if (clutch_may_replace(own) && g_saved_states.save(key, own)) {
                    set_field<std::int32_t>(gearbox, gb::kDriveState, gb::kDriveStateNone);
                }
            } else {
                clutch_after(gearbox, key, s.clutch.load(kRelaxed) || s.parked.load(kRelaxed));
            }
        }
        return;
    }

    std::array<float, kMaxGears> ratios{};
    std::copy_n(table, b.count, ratios.begin());
    const bool req_park = s.park_req.exchange(false, kRelaxed);
    std::int32_t init_held = s.held.load(kRelaxed);
    if (init_held < 0 && !s.parked.load(kRelaxed) && s.in_reverse.load(kRelaxed) &&
        b.reverse >= 0 && b.reverse < b.first) {
        init_held = b.reverse;
    }
    const ParkStep park_step = step_park_state(s.parked.load(kRelaxed), init_held,
                                               s.pending.exchange(0, kRelaxed), req_park, s.road_speed.load(),
                                               b.first, b.reverse);
    const bool is_parked = park_step.parked;
    const std::int32_t held_in = park_step.held;
    const std::int32_t pending = park_step.pending;
    s.parked.store(is_parked, kRelaxed);

    const GearChoice c =
        is_parked
            ? GearChoice{b.first, 0}
            : decide(b, held_in, pending, s.live_over_rev_limit.load(),
                     std::span<const float>(ratios.data(), static_cast<std::size_t>(b.count)), e);
    if (!is_parked && pending > 0 && c.gear > b.engaged && s.live_shift_throttle_cut.load(kRelaxed)) {
        g_throttle_cut_until_ms.store(now + static_cast<std::uint64_t>(s.live_shift_throttle_cut_ms.load(kRelaxed)),
                                      kRelaxed);
    }
    if (c.refused > 0) s.refused.fetch_add(static_cast<std::uint32_t>(c.refused), kRelaxed);
    const bool dmg_on = s.live_engine_damage.load(kRelaxed);
    const float dmg_scale = s.live_engine_damage_scale.load();
    const bool moving_rev_slam =
        is_moving_reverse_slam(is_parked, pending, b.engaged, c.gear, b.first, b.reverse, s.road_speed.load());
    if (!is_parked && dmg_on && dmg_scale > 0.0f && pending < 0) {
        const float scale = dmg_scale;
        float dmg_norm = 0.0f;
        if (c.refused > 0) {
            dmg_norm += kRefusedShift * scale * static_cast<float>(c.refused);
        }
        if (c.gear != b.engaged) {
            if (moving_rev_slam) {
                dmg_norm += compute_reverse_slam_damage_hp(true, scale, s.road_speed.load());
            } else if (const auto proj = revs_share_after(
                           b, std::span<const float>(ratios.data(), static_cast<std::size_t>(b.count)), e, c.gear);
                       proj && *proj > 1.0f) {
                const float sev = std::clamp((*proj - 1.0f) / 0.15f, 0.25f, 1.5f);
                dmg_norm += kMoneyShiftBase * sev * scale;
            }
        }
        if (dmg_norm > 0.0f) {
            // Stored in 1e-6 normalized units (micro-health) for lock-free accumulation.
            const auto u = static_cast<std::uint32_t>(dmg_norm * 1000000.0f + 0.5f);
            s.pending_shift_damage_mhp.fetch_add(u, kRelaxed);
        }
    }
    s.held.store(c.gear, kRelaxed);
    const bool in_rev = !is_parked && b.reverse >= 0 && b.reverse < b.first && c.gear == b.reverse;
    s.in_reverse.store(in_rev, kRelaxed);

    // Realistic idle creep: 1st creeps cleanly, 2nd lugs gently with lower torque,
    // Reverse creeps gently, and 3rd+ gears are too tall to creep off idle.
    float target_ms = 0.0f;
    float torque_scale = 0.0f;
    if (!is_parked) {
        if (in_rev) {
            target_ms = kCreepReverseMs;
            torque_scale = 0.75f;
        } else if (c.gear == b.first) {
            target_ms = kCreepFirstMs;
            torque_scale = 1.0f;
        } else if (c.gear == b.first + 1 && c.gear < b.count) {
            target_ms = kCreepSecondMs;
            torque_scale = 0.72f;
        }
    }
    if (is_parked || s.stalled.load(kRelaxed) || s.lt.load() > kBrakeCancelNorm || s.clutch.load(kRelaxed)) {
        target_ms = 0.0f;
        torque_scale = 0.0f;
    }
    s.creep_target_ms.store(target_ms);
    s.creep_torque_scale.store(torque_scale);

    // Suppress engine revving while only the brake pedal (LT) is held, during brief upshift
    // throttle cut, during the tiny clutch-coast nudge (so engine idles while rolling in neutral),
    // or while stopped/idle in reverse when not creeping.
    const bool shift_cut = now < g_throttle_cut_until_ms.load(kRelaxed);
    const bool clutch_held = s.clutch.load(kRelaxed);
    const bool rev_creep_now = in_rev && s.live_idle_creep.load(kRelaxed) && !s.stalled.load(kRelaxed) &&
                               !clutch_held && s.lt.load() <= kBrakeCancelNorm &&
                               s.road_speed.load() < kCreepReverseMs;
    const float effective_throttle = compute_effective_throttle(
        throttle, s.rt.load(), raw_brake_only, shift_cut, clutch_held, in_rev, rev_creep_now);

    const GearLimits limits = limits_for(b, c.gear);
    set_field<std::int32_t>(gearbox, gb::kHighest, limits.highest);
    set_field<std::int32_t>(gearbox, gb::kLowest, limits.lowest);
    if (in_rev) {
        set_field<std::int32_t>(gearbox, gb::kEngaged, b.reverse);
        set_field<std::int32_t>(gearbox, gb::kWanted, b.reverse);
    }
    g_original(gearbox, effective_throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
    if (is_parked) {
        s.gear.store(kDriverGearPark, kRelaxed);
    } else if (in_rev) {
        set_field<std::int32_t>(gearbox, gb::kEngaged, b.reverse);
        set_field<std::int32_t>(gearbox, gb::kWanted, b.reverse);
        s.gear.store(-1, kRelaxed);
    } else {
        const GearboxView after{field<std::int32_t>(gearbox, gb::kEngaged),
                                field<std::int32_t>(gearbox, gb::kWanted),
                                b.count, b.highest, b.lowest, b.reverse, b.first};
        s.gear.store(driver_gear(after), kRelaxed);
    }
    set_field<std::int32_t>(gearbox, gb::kHighest, b.highest);
    set_field<std::int32_t>(gearbox, gb::kLowest, b.lowest);
    // Decouple drivetrain when clutch is held, when in Park (so RT revs freely), or when
    // stopped and holding the brake in any gear (so higher gears never fight the brakes).
    const bool stopped_brake_decouple = raw_brake_only && s.road_speed.load() <= kStoppedSpeedMs;
    clutch_after(gearbox, key, s.clutch.load(kRelaxed) || is_parked || stopped_brake_decouple);
}

// ---- Script tick: the log -------------------------------------------------------

struct Seen {
    std::uint32_t toggles = 0, refused = 0, players = 0;
    bool clutch = false;
    std::uint64_t player = 0;
    bool driving = false;
    std::array<std::uint32_t, 4> threads{};
} g_seen;
double g_since_line = 0;

void VISE_CALL log_tick(void* /*user*/, double dt) {
    SharedState& s = shared();
    const bool log = s.live_log.load(kRelaxed);

    for (std::size_t i = 0; i < g_threads.size(); ++i) {
        const std::uint32_t id = g_threads[i].load(kRelaxed);
        if (id != 0 && id != g_seen.threads[i]) {
            g_seen.threads[i] = id;
            if (log) MT_INFO("gearbox update runs on thread %lu", static_cast<unsigned long>(id));
        }
    }
    if (const auto t = s.toggles.load(kRelaxed); t != g_seen.toggles) {
        g_seen.toggles = t;
        MT_INFO("switched to %s", s.manual.load(kRelaxed) ? "MANUAL" : "automatic");
    }
    if (const auto p = s.players_found.load(kRelaxed); p != g_seen.players) {
        g_seen.players = p;
        MT_INFO("the player's car found: gearbox %llx, %d gear indices",
                static_cast<unsigned long long>(s.player.load(kRelaxed)), g_reading.count.load(kRelaxed));
    }
    if (const auto r = s.refused.load(kRelaxed); r != g_seen.refused) {
        MT_INFO("downshift refused (over-rev), held gear index %d", s.held.load(kRelaxed));
        g_seen.refused = r;
    }
    const bool driving = s.driving(now_ms());
    if (driving != g_seen.driving) {
        g_seen.driving = driving;
        if (log) MT_INFO("driving: %s", driving ? "yes" : "no");
    }
    if (const bool clutch = s.clutch.load(kRelaxed); clutch != g_seen.clutch) {
        g_seen.clutch = clutch;
        if (log) MT_INFO("clutch %s", clutch ? "in" : "out");
    }

    g_since_line += dt;
    if (!log || !driving || g_since_line < 0.5) return;
    g_since_line = 0;
    const float top = g_reading.top.load();
    const float speed = g_reading.speed.load();
    MT_INFO("gb=%llx %s gear=%d->%d held=%d count=%d hi=%d lo=%d drive=%d thr=%.2f rt=%.2f rpm=%.0f top=%.0f "
            "(%.0f%%) speed=%.0f %.*s clutch=%d in_vehicle=%d",
            static_cast<unsigned long long>(s.player.load(kRelaxed)), s.manual.load(kRelaxed) ? "manual" : "auto",
            g_reading.engaged.load(kRelaxed), g_reading.wanted.load(kRelaxed), s.held.load(kRelaxed),
            g_reading.count.load(kRelaxed), g_reading.highest.load(kRelaxed), g_reading.lowest.load(kRelaxed),
            g_reading.drive.load(kRelaxed), static_cast<double>(g_reading.throttle.load()),
            static_cast<double>(s.rt.load()), static_cast<double>(speed * kRadPerSecToRpm),
            static_cast<double>(top * kRadPerSecToRpm),
            top > 0.0f ? 100.0 * speed / top : 0.0,
            static_cast<double>(speed_in(config().speed_unit, s.road_speed.load())),
            static_cast<int>(speed_unit_name(config().speed_unit).size()), speed_unit_name(config().speed_unit).data(),
            s.clutch.load(kRelaxed),
            static_cast<int>(s.vehicle()));
}

}  // namespace

bool gearbox_install(const vise_host_api_v1* host) {
    const vise::Host api(host);
    const vise_status_t st = api.register_hook<GearboxUpdateFn>(
        game::kGearboxUpdateRva, &detour, &g_original, &g_hook,
        std::span<const std::uint8_t>(game::kGearboxUpdatePrologue));
    if (st != VISE_OK) {
        MT_WARN("gearbox hook not registered (%s); staying idle", vise_status_name(st));
        return false;
    }
    host->register_tick(host->ctx, &log_tick, nullptr, &g_tick);
    MT_INFO("gearbox hook registered");
    return true;
}

void gearbox_shutdown(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick) && host != nullptr && host->unregister_tick != nullptr) {
        host->unregister_tick(host->ctx, g_tick);
    }
    g_tick = {};
    if (vise_handle_valid(g_hook) && host != nullptr && host->unregister_hook != nullptr) {
        host->unregister_hook(host->ctx, g_hook);
    }
    g_hook = {};
    g_original = nullptr;

    // Put back any drive state replaced with kDriveStateNone that hasn't run its next
    // physics step yet, provided the player's car was updated recently.
    SharedState& s = shared();
    const bool recent = now_ms() - s.player_seen_ms.load(kRelaxed) < 1000;
    g_saved_states.drain([&](std::uintptr_t key, std::int32_t state) {
        if (recent && pointer_ok(key)) {
            set_field<std::int32_t>(reinterpret_cast<void*>(key), gb::kDriveState, state);
        }
    });
    reset_player_detect();
    g_was_paused.store(false, kRelaxed);
    g_throttle_cut_until_ms.store(0, kRelaxed);
}

}  // namespace mt::plugin
