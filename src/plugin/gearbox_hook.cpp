#include "plugin/gearbox_hook.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>
#include <vise.hpp>

#include "core/drivetrain_assist.hpp"
#include "core/game_facts.hpp"
#include "core/gear_logic.hpp"
#include "core/hook_match.hpp"
#include "core/hud.hpp"
#include "core/player_detect.hpp"
#include "core/telemetry_logic.hpp"
#include "core/trigger_haptics.hpp"
#include "plugin/host_log.hpp"
#include "plugin/mid_hooks.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vehicle_ecs.hpp"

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

// The clutch: per-gearbox table of drive states and optional progressive clutch slip values,
// restored atomically at that gearbox's next entry so switching vehicles or pausing can never
// orphan a car in kDriveStateNone or a slipping clutch.
DriveStateTable<16> g_saved_states;
std::atomic<std::uint64_t> g_throttle_cut_until_ms{0};

// Drivetrain controllers (single-threaded guarded via atomic_flag on physics thread).
std::atomic_flag g_ctrl_busy = ATOMIC_FLAG_INIT;
LaunchController g_launch;
RevLimiter g_limiter;
ClutchBiteState g_clutch_bite;
ClutchDumpState g_clutch_dump;
AutoTempManual g_temp_manual;
std::int64_t g_last_step_qpc = 0;
std::int64_t g_qpc_freq = 0;
std::atomic<bool> g_last_rl_cutting{false};
AtomicFloat g_last_rl_mult;
AtomicFloat g_last_clutch_slip;
std::atomic<std::uint64_t> g_auto_fast_settle_ms{0};
std::atomic<std::uint64_t> g_shift_req_ms{0};
std::atomic<std::int32_t> g_shift_target_idx{-1};
std::atomic_flag g_final_drive_lock = ATOMIC_FLAG_INIT;
std::atomic<std::uintptr_t> g_stock_final_box{0};
float g_stock_final_val = 0.0f;
std::atomic<std::uintptr_t> g_unwritable_ratio_table{0};

bool write_repaired_ratios_safe(float* table, const std::array<float, kMaxGears>& repaired, std::int32_t first,
                                std::int32_t count) noexcept {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(table, &mbi, sizeof(mbi)) == 0 || mbi.State != MEM_COMMIT) return false;
    const DWORD prot = mbi.Protect & 0xFFu;
    const bool writable = (prot == PAGE_READWRITE || prot == PAGE_EXECUTE_READWRITE || prot == PAGE_WRITECOPY ||
                           prot == PAGE_EXECUTE_WRITECOPY) &&
                          (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0;
    if (!writable) return false;
    __try {
        for (std::int32_t i = first; i < count; ++i) {
            table[i] = repaired[static_cast<std::size_t>(i)];
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void maybe_repair_non_monotonic_ratios(const GearboxView& b, float* table) {
    const auto count_sz = static_cast<std::size_t>(b.count);
    if (!has_non_monotonic_forward_ratios(std::span<const float>(table, count_sz), b.first, b.count)) return;
    const auto table_addr = reinterpret_cast<std::uintptr_t>(table);
    if (g_unwritable_ratio_table.load(kRelaxed) == table_addr) return;

    std::array<float, kMaxGears> orig{};
    std::array<float, kMaxGears> fixed{};
    std::copy_n(table, b.count, orig.begin());
    fixed = orig;
    if (!repair_non_monotonic_forward_ratios(std::span<float>(fixed.data(), count_sz), b.first, b.count)) return;

    if (!write_repaired_ratios_safe(table, fixed, b.first, b.count)) {
        g_unwritable_ratio_table.store(table_addr, kRelaxed);
        return;
    }
    char before_buf[128]{};
    char after_buf[128]{};
    int bp = 0, ap = 0;
    for (std::int32_t i = b.first; i < b.count; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        const char* sep = (i == b.first) ? "" : ",";
        if (bp < static_cast<int>(sizeof(before_buf)) - 12) {
            bp += std::snprintf(before_buf + bp, sizeof(before_buf) - static_cast<std::size_t>(bp), "%s%.2f", sep,
                                static_cast<double>(orig[idx]));
        }
        if (ap < static_cast<int>(sizeof(after_buf)) - 12) {
            ap += std::snprintf(after_buf + ap, sizeof(after_buf) - static_cast<std::size_t>(ap), "%s%.2f", sep,
                                static_cast<double>(fixed[idx]));
        }
    }
    MT_INFO("gearbox: repaired non-monotonic forward ratios (%d fwd): [%s] -> [%s]", b.count - b.first, before_buf,
            after_buf);
}

float step_dt_seconds() noexcept {
    LARGE_INTEGER now_qpc{};
    QueryPerformanceCounter(&now_qpc);
    if (g_qpc_freq == 0) {
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        g_qpc_freq = freq.QuadPart > 0 ? freq.QuadPart : 10000000;
    }
    float dt_s = 0.016f;
    if (g_last_step_qpc > 0 && now_qpc.QuadPart > g_last_step_qpc) {
        const double sec = static_cast<double>(now_qpc.QuadPart - g_last_step_qpc) / static_cast<double>(g_qpc_freq);
        dt_s = std::clamp(static_cast<float>(sec), 0.00025f, 0.1f);
    }
    g_last_step_qpc = now_qpc.QuadPart;
    return dt_s;
}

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

bool pointer_ok(std::uintptr_t at) {
    return at >= 0x10000 && (at >> 47) == 0 && (at & 7) == 0;
}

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

void restore_final_drive_safe(std::uintptr_t box, float val) {
    if (!pointer_ok(box) || !(val > 0.001f)) return;
    __try {
        set_field<float>(reinterpret_cast<void*>(box), gb::kFinalDrive, val);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void restore_drive_entry_safe(std::uintptr_t key, const SavedDriveEntry& entry) {
    if (!pointer_ok(key)) return;
    __try {
        void* gearbox = reinterpret_cast<void*>(key);
        set_field<std::int32_t>(gearbox, gb::kDriveState, entry.drive_state);
        if (entry.has_clutch) {
            set_field<float>(gearbox, gb::kClutchNow, entry.clutch_now);
            set_field<float>(gearbox, gb::kClutchTarget, entry.clutch_target);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void clear_stock_final_drive(std::uintptr_t expected_box, bool restore_to_mem) {
    while (g_final_drive_lock.test_and_set(std::memory_order_acquire)) {
        _mm_pause();
    }
    std::uintptr_t prev_box = 0;
    float prev_val = 0.0f;
    const std::uintptr_t cur_box = g_stock_final_box.load(kRelaxed);
    if (cur_box != 0 && (expected_box == 0 || cur_box == expected_box)) {
        prev_box = cur_box;
        prev_val = g_stock_final_val;
        g_stock_final_box.store(0, kRelaxed);
        g_stock_final_val = 0.0f;
    }
    g_final_drive_lock.clear(std::memory_order_release);
    if (restore_to_mem && prev_box != 0) restore_final_drive_safe(prev_box, prev_val);
}

void apply_truck_final_drive(void* gearbox, std::uintptr_t key, float truck_mult) {
    while (g_final_drive_lock.test_and_set(std::memory_order_acquire)) {
        _mm_pause();
    }
    std::uintptr_t old_box = 0;
    float old_val = 0.0f;
    const std::uintptr_t cur_box = g_stock_final_box.load(kRelaxed);
    if (cur_box != key) {
        if (cur_box != 0 && g_stock_final_val > 0.001f) {
            old_box = cur_box;
            old_val = g_stock_final_val;
            g_stock_final_box.store(0, kRelaxed);
            g_stock_final_val = 0.0f;
        }
        const float cur_final = field<float>(gearbox, gb::kFinalDrive);
        if (std::isfinite(cur_final) && cur_final > 0.001f && cur_final < 200.0f) {
            g_stock_final_box.store(key, kRelaxed);
            g_stock_final_val = cur_final;
        }
    }
    const float apply_val = (g_stock_final_box.load(kRelaxed) == key && g_stock_final_val > 0.001f)
                                ? (g_stock_final_val * truck_mult)
                                : 0.0f;
    g_final_drive_lock.clear(std::memory_order_release);
    if (old_box != 0) restore_final_drive_safe(old_box, old_val);
    if (apply_val > 0.001f) set_field<float>(gearbox, gb::kFinalDrive, apply_val);
}

// After the update: clutch, Park, or stopped-brake-hold takes torque off the wheels for the
// rest of this step (the drivetrain after the update reads the drive state). When `slip` is
// in (0, 0.995), applies RAGE's native progressive clutch multiplier (kDriveStateClutch = 4).
void clutch_after(void* gearbox, std::uintptr_t key, bool disengage, float slip = 1.0f) {
    SharedState& s = shared();
    if (s.player.load(kRelaxed) != key) return;
    const bool apply_slip = !disengage && slip < 0.995f;
    if (!disengage && !apply_slip) return;
    const auto own = field<std::int32_t>(gearbox, gb::kDriveState);
    if (!clutch_may_replace(own)) return;
    if (disengage || slip <= 0.005f) {
        if (!g_saved_states.save(key, own)) return;
        set_field<std::int32_t>(gearbox, gb::kDriveState, gb::kDriveStateNone);
    } else {
        const float cur_now = field<float>(gearbox, gb::kClutchNow);
        const float cur_target = field<float>(gearbox, gb::kClutchTarget);
        if (!g_saved_states.save_with_clutch(key, own, cur_now, cur_target)) return;
        set_field<std::int32_t>(gearbox, gb::kDriveState, gb::kDriveStateClutch);
        set_field<float>(gearbox, gb::kClutchNow, slip);
        set_field<float>(gearbox, gb::kClutchTarget, slip);
    }
}

// Physics thread, every geared car, every step: no locks, no logging.
void detour(void* gearbox, float throttle, float idle, float top, float speed, std::uint8_t a6, float a7, float a8,
            float a9, float a10, float a11, float a12, float a13, float a14) {
    const auto key = reinterpret_cast<std::uintptr_t>(gearbox);
    if (!pointer_ok(key)) {
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }

    // The game's own drive state (and clutch slip values) back first, if replaced last step.
    if (const auto restored = g_saved_states.take_entry(key)) {
        set_field<std::int32_t>(gearbox, gb::kDriveState, restored->drive_state);
        if (restored->has_clutch) {
            set_field<float>(gearbox, gb::kClutchNow, restored->clutch_now);
            set_field<float>(gearbox, gb::kClutchTarget, restored->clutch_target);
        }
    }

    SharedState& s = shared();
    // Fast-path NPC gearboxes out before touching thread IDs, QPC, or PlayerDetect state.
    const std::uintptr_t fast_ecs_box = s.veh_ecs_gearbox.load(kRelaxed);
    // Restore modified truck kFinalDrive immediately on vehicle exit, mode switch, or vehicle swap
    // BEFORE the fast-path early returns skip this gearbox forever.
    if (g_stock_final_box.load(kRelaxed) == key &&
        (s.vehicle() == InVehicle::No || !s.manual.load(kRelaxed) || (fast_ecs_box != 0 && key != fast_ecs_box))) {
        clear_stock_final_drive(key, true);
    }
    if (fast_ecs_box != 0 && key != fast_ecs_box) {
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }
    if (s.vehicle() == InVehicle::No && s.player.load(kRelaxed) == 0) {
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }

    note_thread();

    const GearboxView b{field<std::int32_t>(gearbox, gb::kEngaged), field<std::int32_t>(gearbox, gb::kWanted),
                        field<std::int32_t>(gearbox, gb::kCount),   field<std::int32_t>(gearbox, gb::kHighest),
                        field<std::int32_t>(gearbox, gb::kLowest),  field<std::int32_t>(gearbox, gb::kReverse),
                        field<std::int32_t>(gearbox, gb::kFirst),   field<float>(gearbox, gb::kFinalDrive)};
    const EngineReading e{throttle, idle, top, speed};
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
        if (!g_ctrl_busy.test_and_set(std::memory_order_acquire)) {
            g_temp_manual.reset();
            g_ctrl_busy.clear(std::memory_order_release);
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

    const bool manual_active = s.input_ready.load(kRelaxed) && s.manual.load(kRelaxed) && in_veh != InVehicle::No;
    const bool controlled_active = s.input_ready.load(kRelaxed) &&
                                   (s.manual.load(kRelaxed) || s.current_drive_mode() == DriveMode::RealAuto) &&
                                   in_veh != InVehicle::No;
    const float drv_gas = s.driver_gas();
    const float drv_brk = s.driver_brake();
    const bool raw_brake_only = drv_brk > kBrakeCancelNorm && drv_gas < 0.05f;
    const bool creep_active = controlled_active && s.live_idle_creep.load(kRelaxed) && !s.clutch.load(kRelaxed) &&
                              !s.neutral_gear.load(kRelaxed) && !s.parked.load(kRelaxed) &&
                              drv_brk <= kBrakeCancelNorm && drv_gas < 0.05f && s.creep_target_ms.load() > 0.0f &&
                              s.road_speed.load() < s.creep_target_ms.load();
    // Keep the player's car locked once confirmed for the current vehicle (vehicle_probe
    // resets PlayerDetect on every vehicle exit/switch, so rapid throttle blipping, stalls,
    // or engine-off while seated can never drop the car). Also hold while LT is driving
    // reverse, during idle creep, or while manual/RealAuto reverse remaps RT -> LT.
    const bool hold_player =
        is_current_player && in_veh != InVehicle::No &&
        (confirmed || (s.engine_running.load(kRelaxed) &&
                       (raw_brake_only || creep_active || (controlled_active && s.in_reverse.load(kRelaxed)))));
    const std::uintptr_t ecs_box = (in_veh == InVehicle::Yes) ? s.veh_ecs_gearbox.load(kRelaxed) : 0;
    bool player = false;
    if (ecs_box != 0) {
        // Authoritative ECS gearbox pointer match: locks immediately on vehicle entry even
        // at idle, on keyboard-only W throttle, or before RT is pressed, and never mis-locks NPCs.
        player = (key == ecs_box);
        if (player) {
            keep_player_alive(key, now);
            g_player_confirmed.store(true, kRelaxed);
            g_confirm_mismatches.store(0, kRelaxed);
        }
    } else if (hold_player) {
        keep_player_alive(key, now);
        player = true;
    } else {
        player = observe(key, throttle, s.effective_driver_gas(), throttle_may_be_cut(b, e), now);
    }
    if (player) {
        if (s.player.load(kRelaxed) != key) {
            s.new_player(key);
            g_player_confirmed.store(ecs_box != 0, kRelaxed);
            g_confirm_hits.store(0, kRelaxed);
            g_confirm_mismatches.store(0, kRelaxed);
        }
        // Confirm once this gearbox's throttle consecutively matches pressed RT/W while
        // seated in a verified vehicle (prevents confirming an idle or stray NPC car).
        if (ecs_box == 0 && in_veh == InVehicle::Yes && !g_player_confirmed.load(kRelaxed)) {
            const float rt_now = s.effective_driver_gas();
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
        } else if (ecs_box == 0 && in_veh == InVehicle::Yes && g_player_confirmed.load(kRelaxed)) {
            // Self-heal if confirmation ever locked onto an NPC car: drop after sustained
            // unambiguous throttle disagreement while the engine is running normally.
            const bool shift_cut_now = now < g_throttle_cut_until_ms.load(kRelaxed);
            const bool normal_drive = s.engine_running.load(kRelaxed) && !s.parked.load(kRelaxed) &&
                                      !s.in_reverse.load(kRelaxed) && !s.clutch.load(kRelaxed) && !raw_brake_only &&
                                      !creep_active && !shift_cut_now && !throttle_may_be_cut(b, e);
            if (normal_drive) {
                const float rt_now = drv_gas;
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
            s.in_top_gear.store(is_sane(b) && b.engaged >= b.count - 1, kRelaxed);
            if (is_sane(b)) {
                s.has_reverse_gear.store(b.reverse >= 0 && b.reverse < b.first, kRelaxed);
            }
            s.rpm.store(speed * kRadPerSecToRpm);
            s.idle_rpm.store(idle * kRadPerSecToRpm);
            s.top_rpm.store(top * kRadPerSecToRpm);
            s.engine_throttle.store(throttle);
        }
    }

    // In a car mod shop, cutscene, or passenger seat (e.g. rideshare / taxi / NPC driver),
    // yield full native gearbox/drivetrain control to the game so shop animations and NPC
    // drivers (including shifting and reversing) run completely untouched.
    const bool passenger = !s.is_driver.load(kRelaxed);
    if (player && (s.in_shop_or_cutscene.load(kRelaxed) || passenger)) {
        clear_stock_final_drive(key, true);
        if (passenger) {
            s.gear.store(driver_gear(b), kRelaxed);
            s.launch_staged.store(false, kRelaxed);
            s.launch_ready.store(false, kRelaxed);
            s.launch_throttle_cut.store(0.0f);
            s.launch_target_rpm.store(0.0f);
            s.rev_retention_floor.store(0.0f);
            s.limiter_throttle_cut.store(0.0f);
            s.limiter_target_rpm.store(0.0f);
        }
        g_original(gearbox, throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        return;
    }

    const bool act = player && s.player.load(kRelaxed) == key && s.input_ready.load(kRelaxed) &&
                     s.manual.load(kRelaxed) && s.vehicle() != InVehicle::No && is_sane(b) && b.count <= kMaxGears;
    auto* table = (player && is_sane(b) && b.count <= kMaxGears) ? field<float*>(gearbox, gb::kRatios) : nullptr;
    const bool table_ok = table != nullptr && pointer_ok(reinterpret_cast<std::uintptr_t>(table) & ~std::uintptr_t{7});
    if (player && table_ok) {
        maybe_repair_non_monotonic_ratios(b, table);
    }

    // Compute next-gear projected RPM preview, live ratio step, gear leverage, total drive ratio, and shortness.
    if (player && table_ok && b.engaged >= b.first && b.engaged < b.count) {
        const float cur_r = table[b.engaged];
        const float top_r = table[b.count - 1];
        const float ratio_mult = (cur_r > 0.01f && top_r > 0.01f) ? std::clamp(cur_r / top_r, 1.0f, 6.0f) : 0.0f;
        s.gear_ratio_mult.store(ratio_mult);
        const float fd =
            (std::isfinite(b.final_drive) && b.final_drive > 0.2f && b.final_drive < 15.0f) ? b.final_drive : 3.4f;
        s.total_drive_ratio.store((cur_r > 0.01f) ? std::clamp(cur_r * fd, 1.0f, 25.0f) : 0.0f);
        if (b.engaged + 1 < b.count) {
            const float nxt_r = table[b.engaged + 1];
            const float step = (cur_r > 0.01f && nxt_r > 0.01f && nxt_r < cur_r) ? (nxt_r / cur_r) : 0.0f;
            s.next_gear_ratio_step.store(step);
            s.gear_ratio_shortness.store(compute_gear_shortness(cur_r, table[b.first], top_r));
        } else {
            s.next_gear_ratio_step.store(0.0f);
            s.gear_ratio_shortness.store(0.0f);
        }
    } else if (player) {
        s.next_gear_ratio_step.store(0.0f);
        s.gear_ratio_shortness.store(0.0f);
        s.gear_ratio_mult.store(0.0f);
        s.total_drive_ratio.store(0.0f);
    }

    if (!act || !table_ok) {
        if (player) {
            clear_stock_final_drive(key, true);
            mid_hooks_set_manual_mode(false);
            s.shift_throttle_cut_active.store(false, kRelaxed);
        }
        float auto_throttle = throttle;
        bool auto_limits_patched = false;
        std::int32_t saved_lo = b.lowest, saved_hi = b.highest;

        if (player && !s.manual.load(kRelaxed) && s.input_ready.load(kRelaxed) && is_sane(b) && table_ok) {
            const bool is_real_auto = (s.current_drive_mode() == DriveMode::RealAuto);
            std::int32_t shift_delta = s.pending.exchange(0, kRelaxed);
            const bool req_park = s.park_req.exchange(false, kRelaxed);
            const bool req_unpark = s.unpark_req.exchange(false, kRelaxed);
            if (req_unpark && s.parked.load(kRelaxed) && shift_delta == 0) {
                shift_delta = 1;
            }
            const std::int32_t cur_drv = driver_gear(b);

            if (is_real_auto) {
                // Real Automatic (R / N / D [/ S] tap + Hold Shift Down for Park) selector!
                const float spd = s.road_speed.load();
                const float fwd_spd = s.effective_forward_speed();
                const bool use_rev = s.uses_reverse_gear();
                const bool rev_lock = !use_rev || (s.live_reverse_lockout_moving.load(kRelaxed) && fwd_spd > 1.35f);
                const bool sport_enabled = s.live_auto_sport_mode.load(kRelaxed);
                const std::int8_t sel = SharedState::step_real_auto_prnd(s.prnd_sel.load(kRelaxed), shift_delta,
                                                                         req_park, spd, rev_lock, sport_enabled);
                s.prnd_sel.store(sel, kRelaxed);
                const bool ra_park = (sel == static_cast<std::int8_t>(PrndPos::Park));
                const bool ra_rev = use_rev && (sel == static_cast<std::int8_t>(PrndPos::Reverse)) && b.reverse >= 0;
                const bool ra_neu = (sel == static_cast<std::int8_t>(PrndPos::Neutral));
                const bool ra_sport = sport_enabled && (sel == static_cast<std::int8_t>(PrndPos::Sport));
                const bool bike_walk_reverse =
                    !use_rev && !ra_park && !ra_neu && raw_brake_only && (spd <= 2.5f || fwd_spd < -kStoppedSpeedMs);
                s.parked.store(ra_park, kRelaxed);
                s.in_reverse.store(ra_rev, kRelaxed);
                s.neutral_gear.store(ra_neu, kRelaxed);
                s.sport_active.store(ra_sport, kRelaxed);
                s.temp_manual_gear.store(0, kRelaxed);

                bool hold_gear = false;
                if (ra_rev) {
                    const GearLimits lim = limits_for(b, b.reverse);
                    set_field<std::int32_t>(gearbox, gb::kHighest, lim.highest);
                    set_field<std::int32_t>(gearbox, gb::kLowest, lim.lowest);
                    set_field<std::int32_t>(gearbox, gb::kEngaged, b.reverse);
                    set_field<std::int32_t>(gearbox, gb::kWanted, b.reverse);
                    auto_limits_patched = true;
                } else if (ra_park || ra_neu) {
                    // Keep reverse locked out when in Park/Neutral so shifting R -> N never leaves
                    // reverse engaged; clutch_after handles gb::kDriveState decoupling safely after
                    // g_original so DriveStateTable always captures the real drive state.
                    const std::int32_t fwd_lo = std::max(b.lowest, b.first);
                    set_field<std::int32_t>(gearbox, gb::kLowest, fwd_lo);
                    if (b.engaged < b.first) {
                        set_field<std::int32_t>(gearbox, gb::kEngaged, b.first);
                        set_field<std::int32_t>(gearbox, gb::kWanted, b.first);
                    }
                    auto_limits_patched = true;
                } else if (!bike_walk_reverse) {
                    // In Real Auto Drive (D) or Sport (S), always lock out Reverse so switching from
                    // Native Auto reverse or rolling backward on a hill can never keep/re-engage reverse gear.
                    const std::int32_t fwd_lo = std::max(b.lowest, b.first);
                    set_field<std::int32_t>(gearbox, gb::kLowest, fwd_lo);
                    if (b.engaged < b.first) {
                        set_field<std::int32_t>(gearbox, gb::kEngaged, b.first);
                        set_field<std::int32_t>(gearbox, gb::kWanted, b.first);
                    }
                    auto_limits_patched = true;
                    // Hold Gear on Coast & Auto Fast Shifts policy:
                    // When Sport Mode (PRNDS) is On, Drive (D) cruises calmly like stock auto and
                    // Sport (S) exclusively engages fast shifts + powerband hold. When Sport Mode is
                    // Off, Drive (D) uses the toggles directly.
                    const RealAutoShiftPolicy ra_policy =
                        resolve_real_auto_shift_policy(sport_enabled, ra_sport, s.live_auto_fast_shifts.load(kRelaxed),
                                                       s.live_auto_hold_gear.load(kRelaxed));
                    const float cur_rpm = speed * kRadPerSecToRpm;
                    const float cur_top_rpm = top * kRadPerSecToRpm;
                    if (should_hold_auto_gear(ra_policy.hold_gear, drv_gas, throttle, drv_brk, spd, b.engaged, b.first,
                                              b.count, cur_rpm, cur_top_rpm)) {
                        hold_gear = true;
                        set_field<std::int32_t>(gearbox, gb::kHighest, b.engaged);
                        if (b.wanted > b.engaged) {
                            set_field<std::int32_t>(gearbox, gb::kWanted, b.engaged);
                        }
                    }
                    if (should_auto_fast_shift(ra_policy.fast_shifts, hold_gear, spd, b.engaged, b.wanted, b.first,
                                               b.count, cur_rpm, cur_top_rpm, drv_gas) &&
                        now >= g_auto_fast_settle_ms.load(kRelaxed)) {
                        const std::int32_t next_g = (b.wanted > b.engaged) ? (b.engaged + 1) : (b.engaged - 1);
                        set_field<std::int32_t>(gearbox, gb::kEngaged, next_g);
                        set_field<std::int32_t>(gearbox, gb::kWanted, next_g);
                        g_auto_fast_settle_ms.store(now + 200u, kRelaxed);
                    }
                }
                // Idle creep in Real Auto: D1 creeps cleanly, D2 gently, Reverse gently; P/N/braking = 0.
                float ra_creep_ms = 0.0f;
                float ra_creep_scale = 0.0f;
                if (!ra_park && !ra_neu && !s.stalled.load(kRelaxed) && !s.user_handbrake.load(kRelaxed) &&
                    drv_brk <= kBrakeCancelNorm) {
                    if (ra_rev) {
                        ra_creep_ms = kCreepReverseMs;
                        ra_creep_scale = 0.75f;
                    } else if (cur_drv <= 1) {
                        ra_creep_ms = kCreepFirstMs;
                        ra_creep_scale = 1.0f;
                    } else if (cur_drv == 2) {
                        ra_creep_ms = kCreepSecondMs;
                        ra_creep_scale = 0.72f;
                    }
                }
                s.creep_target_ms.store(ra_creep_ms);
                s.creep_torque_scale.store(ra_creep_scale);

                // In Neutral/Park: zero off-gas coast nudge so engine idles, but let physical RT/W rev freely
                // while clutch_after keeps gb::kDriveState decoupled so wheels never creep forward.
                // Compute effective throttle BEFORE applying Launch Control & Rev Limiter so neither is overwritten.
                const bool ra_rev_creep = ra_rev && s.live_idle_creep.load(kRelaxed) && !s.stalled.load(kRelaxed) &&
                                          drv_brk <= kBrakeCancelNorm && spd < kCreepReverseMs;
                auto_throttle = compute_effective_throttle(throttle, drv_gas, raw_brake_only && !bike_walk_reverse,
                                                           false, ra_neu || ra_park, ra_rev, ra_rev_creep);
                if (raw_brake_only && !bike_walk_reverse && spd <= kStoppedSpeedMs) {
                    auto_throttle = 0.0f;
                }
                if (s.kb_soft_active.load(kRelaxed) && !s.burnout_active.load(kRelaxed)) {
                    auto_throttle = std::min(auto_throttle, s.kb_throttle_cap.load());
                }

                // Drive free-rev audio pitch, Launch Control, and Rev Limiter in Real Auto.
                if (!g_ctrl_busy.test_and_set(std::memory_order_acquire)) {
                    g_temp_manual.reset();
                    const float dt_s = step_dt_seconds();
                    const LaunchOutput lc = g_launch.step(
                        static_cast<LaunchMode>(s.live_launch_control.load(kRelaxed)), s.live_launch_rpm_pct.load(),
                        s.live_launch_turbo_spool.load(kRelaxed), !ra_park && !ra_neu && !ra_rev, ra_park, ra_neu, spd,
                        drv_gas, drv_brk, false, speed * kRadPerSecToRpm, top * kRadPerSecToRpm, now,
                        static_cast<LaunchTrigger>(s.live_launch_trigger.load(kRelaxed)),
                        s.user_handbrake.load(kRelaxed));
                    s.launch_staged.store(lc.staged, kRelaxed);
                    s.launch_ready.store(lc.ready, kRelaxed);
                    s.launch_throttle_cut.store(lc.throttle_cap < 1.0f ? std::clamp(1.0f - lc.throttle_cap, 0.0f, 1.0f)
                                                                       : 0.0f);
                    s.launch_target_rpm.store(lc.target_engine_rpm > 0.0f ? lc.target_engine_rpm : 0.0f);
                    if (lc.throttle_cap < 1.0f) auto_throttle = std::min(auto_throttle, lc.throttle_cap);
                    g_clutch_bite.step(false, ra_neu || ra_park || lc.staged, s.live_clutch_bite.load(),
                                       s.live_rev_retention.load(kRelaxed), drv_gas, speed * kRadPerSecToRpm,
                                       top * kRadPerSecToRpm, dt_s);
                    s.free_rev_norm.store(g_clutch_bite.free_rev_norm);
                    s.rev_retention_floor.store(0.0f);
                    // Only run Soft/Hard rev limiter in Park/Neutral, Launch Staging, Burnout, or Top Gear
                    // (never cut engine torque mid-gear while Real Auto Sport is pulling toward an upshift).
                    const bool ra_lim_ok = ra_park || ra_neu || s.launch_staged.load(kRelaxed) ||
                                           s.burnout_active.load(kRelaxed) || (b.engaged >= b.count - 1);
                    if (ra_lim_ok) {
                        const RevLimiterOutput rl = g_limiter.step(
                            static_cast<RevLimiterMode>(s.live_rev_limiter.load(kRelaxed)), speed * kRadPerSecToRpm,
                            top * kRadPerSecToRpm, drv_gas, now, s.gear_ratio_shortness.load());
                        s.limiter_throttle_cut.store(0.0f);
                        s.limiter_target_rpm.store(rl.target_rpm > 0.0f ? rl.target_rpm : 0.0f);
                        s.limiter_cutting.store(rl.cutting, kRelaxed);
                        s.limiter_cut_phase.store(rl.cut_phase, kRelaxed);
                        s.limiter_ceiling_rpm.store(rl.ceiling_rpm);
                        const float lim_mult = rl.cutting ? rl.throttle_mult : 1.0f;
                        mid_hooks_set_rev_limiter_torque_mult(lim_mult * lc.stage_torque_cap);
                        g_last_rl_cutting.store(rl.cutting, kRelaxed);
                        g_last_rl_mult.store(lim_mult);
                        if (rl.pop_trigger) s.exhaust_pop_seq.fetch_add(1, kRelaxed);
                    } else {
                        g_limiter.reset();
                        g_last_rl_cutting.store(false, kRelaxed);
                        g_last_rl_mult.store(1.0f);
                        s.limiter_throttle_cut.store(0.0f);
                        s.limiter_target_rpm.store(0.0f);
                        s.limiter_cutting.store(false, kRelaxed);
                        s.limiter_cut_phase.store(false, kRelaxed);
                        s.limiter_ceiling_rpm.store(0.0f);
                        mid_hooks_set_rev_limiter_torque_mult(1.0f);
                    }
                    g_ctrl_busy.clear(std::memory_order_release);
                } else if (g_last_rl_cutting.load(kRelaxed)) {
                    auto_throttle *= g_last_rl_mult.load();
                }

                const std::int32_t drive_disp = cur_drv < 1 ? 1 : cur_drv;
                s.gear.store(ra_park ? kDriverGearPark : (ra_neu ? 0 : (ra_rev ? -1 : drive_disp)), kRelaxed);
            } else {
                // Native Auto (DriveMode::Stock): hands-off vanilla passthrough, with optional
                // AutoTempManual paddle override (D-MAN) when auto_temp_manual = true.
                s.in_reverse.store(false, kRelaxed);
                s.parked.store(false, kRelaxed);
                s.park_req.store(false, kRelaxed);
                s.unpark_req.store(false, kRelaxed);
                s.neutral_gear.store(false, kRelaxed);
                const bool tm_enabled = s.live_auto_temp_manual.load(kRelaxed);
                const std::int32_t prev_tm_pub = s.temp_manual_gear.load(kRelaxed);
                s.clear_drivetrain_overrides();
                std::int32_t tm_gear = 0;
                if (!g_ctrl_busy.test_and_set(std::memory_order_acquire)) {
                    g_launch.reset();
                    g_limiter.reset();
                    g_last_rl_cutting.store(false, kRelaxed);
                    g_last_rl_mult.store(1.0f);
                    g_last_clutch_slip.store(1.0f);
                    if (tm_enabled) {
                        if (prev_tm_pub == 0 && g_temp_manual.gear > 0) g_temp_manual.reset();
                        const std::int32_t max_fwd = std::max(1, b.count - b.first);
                        tm_gear = g_temp_manual.step(true, false, shift_delta, std::max(1, cur_drv), max_fwd,
                                                     s.road_speed.load(), drv_gas, now);
                    } else {
                        g_temp_manual.reset();
                    }
                    g_ctrl_busy.clear(std::memory_order_release);
                } else if (tm_enabled) {
                    tm_gear = prev_tm_pub;
                }
                s.temp_manual_gear.store(tm_gear, kRelaxed);
                if (tm_gear > 0 && b.count > b.first) {
                    const std::int32_t target_idx = std::clamp(b.first + tm_gear - 1, b.first, b.count - 1);
                    const GearLimits lim = limits_for(b, target_idx);
                    set_field<std::int32_t>(gearbox, gb::kHighest, lim.highest);
                    set_field<std::int32_t>(gearbox, gb::kLowest, lim.lowest);
                    set_field<std::int32_t>(gearbox, gb::kEngaged, target_idx);
                    set_field<std::int32_t>(gearbox, gb::kWanted, target_idx);
                    auto_limits_patched = true;
                    s.gear.store(tm_gear, kRelaxed);
                } else {
                    s.gear.store(cur_drv, kRelaxed);
                }
            }
        } else if (player) {
            if (!s.manual.load(kRelaxed)) {
                s.in_reverse.store(false, kRelaxed);
                s.parked.store(false, kRelaxed);
                s.park_req.store(false, kRelaxed);
                s.gear.store(driver_gear(b), kRelaxed);
            } else if (s.parked.load(kRelaxed)) {
                s.gear.store(kDriverGearPark, kRelaxed);
            } else if (s.neutral_gear.load(kRelaxed)) {
                s.gear.store(0, kRelaxed);
            } else if (s.in_reverse.load(kRelaxed)) {
                s.gear.store(-1, kRelaxed);
            } else {
                const std::int32_t drv = driver_gear(b);
                if (drv > 0) s.gear.store(drv, kRelaxed);
            }
        }
        g_original(gearbox, auto_throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
        if (auto_limits_patched) {
            set_field<std::int32_t>(gearbox, gb::kHighest, saved_hi);
            set_field<std::int32_t>(gearbox, gb::kLowest, saved_lo);
        }
        if (player && s.current_drive_mode() == DriveMode::RealAuto) {
            const bool ra_rev_now = s.in_reverse.load(kRelaxed);
            const bool ra_bwd_brake = !ra_rev_now && s.effective_forward_speed() < -kStoppedSpeedMs;
            const bool ra_brake_decouple = s.uses_reverse_gear() && raw_brake_only &&
                                           (s.road_speed.load() <= kStoppedSpeedMs || ra_bwd_brake) &&
                                           !s.burnout_active.load(kRelaxed);
            clutch_after(gearbox, key, s.parked.load(kRelaxed) || s.neutral_gear.load(kRelaxed) || ra_brake_decouple);
        } else if (s.manual.load(kRelaxed) && s.is_driver.load(kRelaxed)) {
            const bool provisional_park = !player && !g_player_confirmed.load(kRelaxed) && in_veh == InVehicle::Yes &&
                                          fast_ecs_box != 0 && key == fast_ecs_box && s.parked.load(kRelaxed) &&
                                          drv_gas > 0.05f && throttle > 0.05f && std::fabs(throttle - drv_gas) < 0.2f;
            if (provisional_park) {
                const auto own = field<std::int32_t>(gearbox, gb::kDriveState);
                if (clutch_may_replace(own) && g_saved_states.save(key, own)) {
                    set_field<std::int32_t>(gearbox, gb::kDriveState, gb::kDriveStateNone);
                }
            } else {
                clutch_after(gearbox, key,
                             s.clutch.load(kRelaxed) || s.parked.load(kRelaxed) || s.neutral_gear.load(kRelaxed));
            }
        }
        return;
    }

    std::array<float, kMaxGears> ratios{};
    std::copy_n(table, b.count, ratios.begin());
    const bool req_park = s.park_req.exchange(false, kRelaxed);
    const bool req_unpark = s.unpark_req.exchange(false, kRelaxed);
    std::int32_t raw_pending = s.pending.exchange(0, kRelaxed);
    const bool clutch_held_in = s.clutch.load(kRelaxed);
    bool is_neutral = s.neutral_gear.load(kRelaxed);

    // Manual shift without clutch guard: if enabled, require clutch held to shift gears
    // (leaving Park or Neutral is always allowed if clutch is held, or if guard is off).
    if (raw_pending != 0 && s.live_require_clutch.load(kRelaxed) && !clutch_held_in) {
        raw_pending = 0;
    }
    if (req_unpark && s.parked.load(kRelaxed) && raw_pending == 0) {
        raw_pending = 1;
    }

    const bool use_rev = s.uses_reverse_gear();
    GearboxView b_eff = b;
    if (!use_rev) b_eff.reverse = -1;

    std::int32_t init_held = s.held.load(kRelaxed);
    if (init_held < 0 && !s.parked.load(kRelaxed) && s.in_reverse.load(kRelaxed) && b_eff.reverse >= 0 &&
        b_eff.reverse < b_eff.first) {
        init_held = b_eff.reverse;
    }
    const bool was_in_rev = s.in_reverse.load(kRelaxed);
    const ParkStep park_step = step_park_state(s.parked.load(kRelaxed), init_held, raw_pending, req_park,
                                               s.road_speed.load(), b_eff.first, b_eff.reverse);
    const bool is_parked = park_step.parked;
    const float fwd_spd_manual = s.effective_forward_speed();
    const ManualNeutralStep neu_step =
        step_manual_neutral(is_parked, is_neutral, park_step.held, b.engaged, park_step.pending, b_eff.first,
                            b_eff.reverse, s.live_reverse_lockout_moving.load(kRelaxed), fwd_spd_manual);
    is_neutral = neu_step.neutral;
    std::int32_t held_in = neu_step.held;
    std::int32_t pending = neu_step.pending;
    s.parked.store(is_parked, kRelaxed);
    s.neutral_gear.store(is_neutral, kRelaxed);

    mid_hooks_set_manual_mode(true);
    // Auto-downshift back to 1st gear when braking to a sudden stop in 2nd+ gear (opt-in).
    if (!is_parked && !is_neutral && s.live_auto_downshift_first.load(kRelaxed) && drv_brk > kBrakeCancelNorm &&
        s.road_speed.load() <= 1.2f && held_in > b.first) {
        held_in = b.first;
        pending = 0;
        mid_hooks_note_manual_shift(now, true);
    }

    const GearChoice c = (is_parked || is_neutral)
                             ? GearChoice{b_eff.first, 0}
                             : decide(b_eff, held_in, pending, s.live_over_rev_limit.load(),
                                      std::span<const float>(ratios.data(), static_cast<std::size_t>(b.count)), e);
    if (!is_parked && pending != 0 && c.gear != b.engaged) {
        mid_hooks_note_manual_shift(now, c.gear < b.engaged);
        g_shift_req_ms.store(now, kRelaxed);
        g_shift_target_idx.store(c.gear, kRelaxed);
        if (!g_ctrl_busy.test_and_set(std::memory_order_acquire)) {
            g_clutch_bite.on_shift(speed * kRadPerSecToRpm, now);
            g_ctrl_busy.clear(std::memory_order_release);
        }
    }
    const std::int32_t shift_target = g_shift_target_idx.load(kRelaxed);
    const std::uint64_t shift_req = g_shift_req_ms.load(kRelaxed);
    if (shift_target >= 0 && b.engaged == shift_target && shift_req > 0 && now >= shift_req) {
        g_shift_req_ms.store(0, kRelaxed);
        g_shift_target_idx.store(-1, kRelaxed);
    }
    const bool fast_manual = s.live_fast_manual_shifts.load(kRelaxed);
    const bool shift_cut_enabled = s.live_shift_throttle_cut.load(kRelaxed);
    const std::uint32_t shift_cut_ms = s.live_shift_throttle_cut_ms.load(kRelaxed);
    if (!is_parked && pending > 0 && c.gear > b.engaged && !fast_manual && shift_cut_enabled) {
        g_throttle_cut_until_ms.store(now + static_cast<std::uint64_t>(shift_cut_ms), kRelaxed);
    }
    if (c.refused > 0) s.refused.fetch_add(static_cast<std::uint32_t>(c.refused), kRelaxed);
    const bool dmg_on = s.live_engine_damage.load(kRelaxed) && !s.is_electric.load(kRelaxed);
    const float dmg_scale = s.live_engine_damage_scale.load();
    // step_manual_neutral consumes pending into held_in = reverse_gear when shifting Neutral -> Reverse
    // (or double-downshifting past 1st) with reverse_lockout_moving = false. Preserve raw_pending so
    // slamming Reverse while rolling forward still triggers moving-reverse gear-grind damage.
    const bool entered_rev_from_downshift = !is_parked && !is_neutral && !was_in_rev && raw_pending < 0 &&
                                            b_eff.reverse >= 0 && b_eff.reverse < b_eff.first &&
                                            c.gear == b_eff.reverse;
    const std::int32_t shift_dmg_pending = (entered_rev_from_downshift && pending == 0) ? raw_pending : pending;
    const bool moving_rev_slam = is_moving_reverse_slam(is_parked, shift_dmg_pending, b.engaged, c.gear, b_eff.first,
                                                        b_eff.reverse, fwd_spd_manual);
    if (!is_parked && dmg_on && dmg_scale > 0.0f && shift_dmg_pending < 0) {
        const float scale = dmg_scale;
        float dmg_norm = 0.0f;
        if (c.refused > 0) {
            dmg_norm += kRefusedShift * scale * static_cast<float>(c.refused);
        }
        if (c.gear != b.engaged) {
            if (moving_rev_slam) {
                dmg_norm += compute_reverse_slam_damage_hp(true, scale, fwd_spd_manual);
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
    const bool in_rev =
        !is_parked && !is_neutral && b_eff.reverse >= 0 && b_eff.reverse < b_eff.first && c.gear == b_eff.reverse;
    s.in_reverse.store(in_rev, kRelaxed);

    // Realistic idle creep: 1st creeps cleanly, 2nd lugs gently with lower torque,
    // Reverse creeps gently, and 3rd+ gears are too tall to creep off idle.
    float target_ms = 0.0f;
    float torque_scale = 0.0f;
    if (!is_parked && !is_neutral) {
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
    if (is_parked || is_neutral || s.stalled.load(kRelaxed) || s.user_handbrake.load(kRelaxed) ||
        drv_brk > kBrakeCancelNorm || s.clutch.load(kRelaxed)) {
        target_ms = 0.0f;
        torque_scale = 0.0f;
    }
    s.creep_target_ms.store(target_ms);
    s.creep_torque_scale.store(torque_scale);

    // Suppress engine revving while only the brake pedal (LT/S) is held, during brief upshift
    // throttle cut, during the tiny clutch-coast nudge (so engine idles while rolling in neutral),
    // or while stopped/idle in reverse when not creeping.
    const bool shift_cut = !fast_manual && now < g_throttle_cut_until_ms.load(kRelaxed);
    s.shift_throttle_cut_active.store(shift_cut, kRelaxed);
    const bool clutch_held = s.clutch.load(kRelaxed);
    const bool bike_walk_reverse = !use_rev && !is_parked && !is_neutral && !clutch_held && raw_brake_only &&
                                   (s.road_speed.load() <= 2.5f || fwd_spd_manual < -kStoppedSpeedMs);
    const bool rev_creep_now = in_rev && s.live_idle_creep.load(kRelaxed) && !s.stalled.load(kRelaxed) &&
                               !clutch_held && !is_neutral && drv_brk <= kBrakeCancelNorm &&
                               s.road_speed.load() < kCreepReverseMs;
    float effective_throttle = compute_effective_throttle(throttle, drv_gas, raw_brake_only && !bike_walk_reverse,
                                                          shift_cut, clutch_held || is_neutral, in_rev, rev_creep_now);
    if (s.kb_soft_active.load(kRelaxed) && !s.burnout_active.load(kRelaxed)) {
        effective_throttle = std::min(effective_throttle, s.kb_throttle_cap.load());
    }

    // Launch Control, Rev Limiter & Clutch Bite / Rev Retention / Free-Rev Audio Pitch
    float clutch_slip = 1.0f;
    if (!g_ctrl_busy.test_and_set(std::memory_order_acquire)) {
        g_temp_manual.reset();
        const float dt_s = step_dt_seconds();

        const float engine_rpm = speed * kRadPerSecToRpm;
        const float max_rpm = top * kRadPerSecToRpm;
        const ClutchDumpOutput dump =
            g_clutch_dump.step(!s.is_electric.load(kRelaxed) && !s.stalled.load(kRelaxed), clutch_held || is_neutral,
                               is_parked, drv_gas, drv_brk, s.road_speed.load(), engine_rpm, max_rpm, dt_s, now);
        g_clutch_bite.step(clutch_held, is_neutral || is_parked, s.live_clutch_bite.load(),
                           s.live_rev_retention.load(kRelaxed), drv_gas, engine_rpm, max_rpm, dt_s);
        if (dump.instant_lockup) {
            g_clutch_bite.engagement = 1.0f;
        }
        s.free_rev_norm.store(g_clutch_bite.free_rev_norm);
        s.clutch_dump_target_rpm.store(dump.target_engine_rpm > 0.0f ? dump.target_engine_rpm : 0.0f);
        clutch_slip = g_clutch_bite.clutch_slip_scale();
        g_last_clutch_slip.store(clutch_slip);

        const float ret_floor = g_clutch_bite.rev_retention_throttle_floor(
            s.live_rev_retention.load(kRelaxed), clutch_held, raw_brake_only || drv_brk > kBrakeCancelNorm,
            s.road_speed.load(), engine_rpm, max_rpm, now);
        const float active_ret_floor =
            (!shift_cut && !is_parked && !is_neutral && !s.stalled.load(kRelaxed) && ret_floor > 0.0f) ? ret_floor
                                                                                                       : 0.0f;
        s.rev_retention_floor.store(active_ret_floor);
        if (active_ret_floor > 0.0f) {
            effective_throttle = std::max(effective_throttle, active_ret_floor);
        }

        const bool in_first = !is_parked && !is_neutral && !in_rev && (c.gear == b.first);
        const LaunchOutput lc = g_launch.step(
            static_cast<LaunchMode>(s.live_launch_control.load(kRelaxed)), s.live_launch_rpm_pct.load(),
            s.live_launch_turbo_spool.load(kRelaxed), in_first, is_parked, is_neutral, s.road_speed.load(), drv_gas,
            drv_brk, clutch_held, engine_rpm, max_rpm, now,
            static_cast<LaunchTrigger>(s.live_launch_trigger.load(kRelaxed)), s.user_handbrake.load(kRelaxed));
        s.launch_staged.store(lc.staged, kRelaxed);
        s.launch_ready.store(lc.ready, kRelaxed);
        s.launch_throttle_cut.store(lc.throttle_cap < 1.0f ? std::clamp(1.0f - lc.throttle_cap, 0.0f, 1.0f) : 0.0f);
        s.launch_target_rpm.store(lc.target_engine_rpm > 0.0f ? lc.target_engine_rpm : 0.0f);
        if (lc.throttle_cap < 1.0f) {
            effective_throttle = std::min(effective_throttle, lc.throttle_cap);
        }

        const RevLimiterOutput rl = g_limiter.step(static_cast<RevLimiterMode>(s.live_rev_limiter.load(kRelaxed)),
                                                   engine_rpm, max_rpm, drv_gas, now, s.gear_ratio_shortness.load());
        s.limiter_throttle_cut.store(0.0f);
        s.limiter_target_rpm.store(rl.target_rpm > 0.0f ? rl.target_rpm : 0.0f);
        s.limiter_cutting.store(rl.cutting, kRelaxed);
        s.limiter_cut_phase.store(rl.cut_phase, kRelaxed);
        s.limiter_ceiling_rpm.store(rl.ceiling_rpm);
        const float lim_mult = rl.cutting ? rl.throttle_mult : 1.0f;
        const float combined_mult = compute_manual_engine_torque_mult(lim_mult, lc.stage_torque_cap, shift_cut,
                                                                      dump.active ? dump.torque_mult : 1.0f);
        mid_hooks_set_rev_limiter_torque_mult(combined_mult);
        g_last_rl_cutting.store(rl.cutting, kRelaxed);
        g_last_rl_mult.store(lim_mult);
        if (rl.pop_trigger) s.exhaust_pop_seq.fetch_add(1, kRelaxed);

        g_ctrl_busy.clear(std::memory_order_release);
    } else {
        clutch_slip = g_last_clutch_slip.load();
        if (g_last_rl_cutting.load(kRelaxed)) {
            effective_throttle *= g_last_rl_mult.load();
        }
    }

    // Heavy Truck Range & Splitter final-drive multiplier
    const float truck_mult = truck_final_drive_multiplier(
        static_cast<TruckMode>(s.live_truck_range_splitter.load(kRelaxed)), s.is_heavy_truck.load(kRelaxed),
        s.truck_low_range.load(kRelaxed), s.truck_split_hi.load(kRelaxed));
    apply_truck_final_drive(gearbox, key, truck_mult);

    // Only yield manual gear lock for motorcycle foot-walk reverse; never let Power-Slide Protection
    // unlock RAGE's automatic shifter in Manual mode (which caused phantom 5->3->2->1->5 gear jumps
    // during grass/off-road spinouts while banging the accelerator).
    const bool yield_lock = bike_walk_reverse;
    const bool holding_engaged_gear = !is_parked && !is_neutral && !in_rev && !yield_lock && c.gear == b.engaged;
    if (!yield_lock) {
        const GearLimits limits = limits_for(b, c.gear);
        set_field<std::int32_t>(gearbox, gb::kHighest, limits.highest);
        set_field<std::int32_t>(gearbox, gb::kLowest, limits.lowest);
        if (holding_engaged_gear && b.wanted != c.gear) {
            // Reject spurious game-requested downshift targets (e.g. during emergency braking)
            // before the step so the gearbox never fires a phantom downshift sound.
            set_field<std::int32_t>(gearbox, gb::kWanted, c.gear);
            set_field<float>(gearbox, gb::kShiftProgress, 0.0f);
        } else if (!is_parked && !is_neutral && !in_rev &&
                   should_snap_manual_shift(fast_manual, shift_cut_enabled, shift_cut_ms, b.engaged, c.gear,
                                            g_shift_req_ms.load(kRelaxed), now)) {
            // Fast Manual Shifts (instant) or Shift Cut Duration expiry (bypasses stock ~150-250 ms
            // mechanical shift pause once the configured throttle-cut duration has elapsed).
            set_field<std::int32_t>(gearbox, gb::kEngaged, c.gear);
            set_field<std::int32_t>(gearbox, gb::kWanted, c.gear);
        }
    }
    if (in_rev) {
        set_field<std::int32_t>(gearbox, gb::kEngaged, b.reverse);
        set_field<std::int32_t>(gearbox, gb::kWanted, b.reverse);
    }
    g_original(gearbox, effective_throttle, idle, top, speed, a6, a7, a8, a9, a10, a11, a12, a13, a14);
    if (is_parked) {
        s.gear.store(kDriverGearPark, kRelaxed);
    } else if (is_neutral) {
        s.gear.store(0, kRelaxed);
    } else if (in_rev) {
        set_field<std::int32_t>(gearbox, gb::kEngaged, b.reverse);
        set_field<std::int32_t>(gearbox, gb::kWanted, b.reverse);
        s.gear.store(-1, kRelaxed);
    } else {
        const GearboxView after{field<std::int32_t>(gearbox, gb::kEngaged),
                                field<std::int32_t>(gearbox, gb::kWanted),
                                b.count,
                                b.highest,
                                b.lowest,
                                b.reverse,
                                b.first};
        if (holding_engaged_gear && after.engaged == c.gear && after.wanted != c.gear) {
            set_field<std::int32_t>(gearbox, gb::kWanted, c.gear);
            set_field<float>(gearbox, gb::kShiftProgress, 0.0f);
        }
        s.gear.store(driver_gear(after), kRelaxed);
        s.in_top_gear.store(after.engaged >= after.count - 1, kRelaxed);
    }
    if (!yield_lock) {
        // Restore stock min/max gear limits right after g_original (the 0x519AE0A mid-hook
        // already enforces [kLowest, kHighest] inside g_original) so third-party HUD mods
        // like Drive HUD read the same stock range between frames as in v0.9.0.
        set_field<std::int32_t>(gearbox, gb::kHighest, b.highest);
        set_field<std::int32_t>(gearbox, gb::kLowest, b.lowest);
    }
    // Decouple drivetrain when clutch is held, when in Neutral or Park, when stopped and holding
    // the brake, or when braking backward motion in a forward gear. Keep the drivetrain preloaded
    // against the handbrake during Launch Control staging (matching Native Auto's zero-bog launch).
    const bool bwd_brake_decouple = !in_rev && fwd_spd_manual < -kStoppedSpeedMs;
    const bool stopped_brake_decouple = use_rev && raw_brake_only &&
                                        (s.road_speed.load() <= kStoppedSpeedMs || bwd_brake_decouple) &&
                                        !s.burnout_active.load(kRelaxed) && !s.launch_staged.load(kRelaxed);
    clutch_after(gearbox, key, clutch_held || is_parked || is_neutral || stopped_brake_decouple, clutch_slip);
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
        const DriveMode dm = s.current_drive_mode();
        const char* mode_label =
            dm == DriveMode::Manual ? "MANUAL" : (dm == DriveMode::RealAuto ? "Real Auto" : "Native Auto");
        MT_INFO("switched to %s", mode_label);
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
    MT_INFO(
        "gb=%llx %s gear=%d->%d held=%d count=%d hi=%d lo=%d drive=%d thr=%.2f rt=%.2f rpm=%.0f top=%.0f "
        "(%.0f%%) speed=%.0f %.*s clutch=%d in_vehicle=%d",
        static_cast<unsigned long long>(s.player.load(kRelaxed)), s.manual.load(kRelaxed) ? "manual" : "auto",
        g_reading.engaged.load(kRelaxed), g_reading.wanted.load(kRelaxed), s.held.load(kRelaxed),
        g_reading.count.load(kRelaxed), g_reading.highest.load(kRelaxed), g_reading.lowest.load(kRelaxed),
        g_reading.drive.load(kRelaxed), static_cast<double>(g_reading.throttle.load()),
        static_cast<double>(s.driver_gas()), static_cast<double>(speed * kRadPerSecToRpm),
        static_cast<double>(top * kRadPerSecToRpm), top > 0.0f ? 100.0 * speed / top : 0.0,
        static_cast<double>(speed_in(config().speed_unit, s.road_speed.load())),
        static_cast<int>(speed_unit_name(config().speed_unit).size()), speed_unit_name(config().speed_unit).data(),
        s.clutch.load(kRelaxed), static_cast<int>(s.vehicle()));
}

bool read_gearbox_entry_seh(std::uintptr_t addr, std::uint8_t* dst, std::size_t len) noexcept {
    __try {
        std::memcpy(dst, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

bool gearbox_install(const vise_host_api_v1* host, std::uintptr_t image_base, std::size_t image_size) {
    const vise::Host api(host);
    vise_status_t st = api.register_hook<GearboxUpdateFn>(game::kGearboxUpdateRva, &detour, &g_original, &g_hook,
                                                          std::span<const std::uint8_t>(game::kGearboxUpdatePrologue));
    if (st == VISE_ERR_NOT_FOUND && image_base != 0u && game::kGearboxUpdateRva + 14u <= image_size) {
        std::array<std::uint8_t, 14> observed{};
        if (read_gearbox_entry_seh(image_base + static_cast<std::uintptr_t>(game::kGearboxUpdateRva), observed.data(),
                                   observed.size()) &&
            is_canonical_gearbox_detour(observed, game::kGearboxUpdatePrologue)) {
            MT_INFO("gearbox: external detour detected at base+0x%llx; retrying register_hook for VISE chaining",
                    static_cast<unsigned long long>(game::kGearboxUpdateRva));
            st = api.register_hook<GearboxUpdateFn>(game::kGearboxUpdateRva, &detour, &g_original, &g_hook);
        }
    }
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
        if (const vise_status_t st = host->unregister_hook(host->ctx, g_hook); st != VISE_OK) {
            MT_WARN("gearbox: unregister_hook returned %s", vise_status_name(st));
        }
    }
    g_hook = {};
    // Keep g_original non-null so any in-flight trampoline call cannot jump to 0x0.

    // Put back any drive state / clutch slip replaced recently before unloading.
    SharedState& s = shared();
    const std::uint64_t now = now_ms();
    const std::uint64_t seen = s.player_seen_ms.load(kRelaxed);
    const bool recent = seen != 0 && now >= seen && (now - seen) < 1000u;
    g_saved_states.drain_entries([&](std::uintptr_t key, const SavedDriveEntry& entry) {
        if (recent) restore_drive_entry_safe(key, entry);
    });
    clear_stock_final_drive(0, recent);
    g_unwritable_ratio_table.store(0, kRelaxed);
    g_auto_fast_settle_ms.store(0, kRelaxed);
    g_shift_req_ms.store(0, kRelaxed);
    g_shift_target_idx.store(-1, kRelaxed);
    if (!g_ctrl_busy.test_and_set(std::memory_order_acquire)) {
        g_launch.reset();
        g_limiter.reset();
        g_clutch_bite.reset();
        g_clutch_dump.reset();
        g_temp_manual.reset();
        g_last_step_qpc = 0;
        g_ctrl_busy.clear(std::memory_order_release);
    }
    g_last_rl_cutting.store(false, kRelaxed);
    g_last_rl_mult.store(1.0f);
    g_last_clutch_slip.store(1.0f);
    reset_player_detect();
    g_was_paused.store(false, kRelaxed);
    g_throttle_cut_until_ms.store(0, kRelaxed);
}

}  // namespace mt::plugin
