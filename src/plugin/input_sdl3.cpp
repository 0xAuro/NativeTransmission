#include "plugin/input_sdl3.hpp"

#include <MinHook.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "core/pad.hpp"
#include "core/shift_input.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"

namespace mt::plugin {
namespace {

// SDL3's own types: SDL_Gamepad* is opaque, buttons and axes are C enums (int),
// SDL_GetGamepadButton returns bool, SDL_GetGamepadAxis Sint16. Both cdecl.
using GetButtonFn = bool (*)(void* gamepad, int button);
using GetAxisFn = std::int16_t (*)(void* gamepad, int axis);

GetButtonFn g_button_original = nullptr;
GetAxisFn g_axis_original = nullptr;
void* g_button_target = nullptr;
void* g_axis_target = nullptr;
bool g_hooked = false;
std::atomic<bool> g_stopping{false};
std::atomic<std::uint32_t> g_inflight{0};

struct InflightGuard {
    InflightGuard() noexcept { g_inflight.fetch_add(1u, std::memory_order_acquire); }
    ~InflightGuard() noexcept { g_inflight.fetch_sub(1u, std::memory_order_release); }
    InflightGuard(const InflightGuard&) = delete;
    InflightGuard& operator=(const InflightGuard&) = delete;
};

// Updated live whenever config_gen changes (Pause Menu / INI reload).
std::atomic<std::uint32_t> g_watched{0};    // shift up | shift down | clutch | hands-off | gauge toggle
std::atomic<std::uint32_t> g_hands_off{0};  // cached hands_off bit (no hot-path config() lock)
std::atomic<std::uint32_t> g_seen_gen{0};
ShiftInput g_shift{ShiftKeys{}};
bool g_pad_shifts = false;  // input = gamepad/auto: the pad shifts and has the clutch

// One pad is the player's: the first one read, switching automatically if another
// pad sends live input while the current owner has been idle (or unplugged).
constexpr std::uint64_t kPadQuietMs = 1000;
constexpr std::int16_t kPadClaimTrigger = 4000;  // ~12% trigger pull to claim ownership (ignores drift)
std::atomic<void*> g_pad{nullptr};
std::atomic<std::uint64_t> g_pad_seen{0};
std::atomic<std::uint64_t> g_pad_active_seen{0};
std::atomic<bool> g_pad_switched{false};

std::atomic<std::uint32_t> g_raw{0};  // watched buttons as SDL reports them
std::atomic<std::uint32_t> g_out{0};  // watched buttons as the game last got them
// Whoever holds this runs ShiftInput; a second reader (VISE's Luau pad reader)
// arriving at the same moment never waits: it gets the last answer.
std::atomic_flag g_busy = ATOMIC_FLAG_INIT;

void apply_pad_bindings(const Config& c) {
    g_pad_shifts = c.input == InputMode::Gamepad || c.input == InputMode::Auto;
    const std::uint32_t up = g_pad_shifts ? c.shift_up : 0;
    const std::uint32_t down = g_pad_shifts ? c.shift_down : 0;
    const std::uint32_t clutch = g_pad_shifts ? c.clutch : 0;
    const std::uint32_t gauge = c.gauge_toggle;
    const bool gauge_elsewhere = c.input != InputMode::Gamepad && c.keys.gauge != 0;
    g_shift = ShiftInput(ShiftKeys{up, down, clutch, c.hands_off, gauge, gauge_elsewhere});
    g_watched.store(up | down | clutch | c.hands_off | gauge, std::memory_order_relaxed);
    g_hands_off.store(c.hands_off, std::memory_order_relaxed);
    g_raw.store(0, std::memory_order_relaxed);
    g_out.store(0, std::memory_order_relaxed);
}

bool is_player_pad(void* pad, std::uint64_t now, bool active) {
    void* owner = g_pad.load(std::memory_order_relaxed);
    if (owner != pad) {
        const std::uint64_t seen = g_pad_seen.load(std::memory_order_relaxed);
        const std::uint64_t active_seen = g_pad_active_seen.load(std::memory_order_relaxed);
        const bool owner_gone = owner == nullptr || (now >= seen && now - seen >= kPadQuietMs);
        const bool owner_idle =
            active && (active_seen == 0 || (now >= active_seen && now - active_seen >= kPadQuietMs));
        if (!owner_gone && !owner_idle) return false;
        g_pad.compare_exchange_strong(owner, pad, std::memory_order_relaxed);
        if (g_pad.load(std::memory_order_relaxed) != pad) return false;
        g_raw.store(0, std::memory_order_relaxed);
        g_out.store(0, std::memory_order_relaxed);
        shared().set_pad_clutch(false);
        g_pad_switched.store(true, std::memory_order_release);
    }
    g_pad_seen.store(now, std::memory_order_relaxed);
    if (active) g_pad_active_seen.store(now, std::memory_order_relaxed);
    return true;
}

// The runner's SDL thread, ~10,000 calls a second: no locks, no logging.
bool button_detour(void* gamepad, int sdl_button) {
    InflightGuard guard;
    const bool down = g_button_original(gamepad, sdl_button);
    if (g_stopping.load(std::memory_order_acquire)) return down;
    SharedState& s = shared();
    // Never intercept or feed ShiftInput while NT's Pause Menu overlay is open
    // (the Pause Menu polls SDL_GetGamepadButton directly on the render thread).
    if (s.pause_menu_open.load(std::memory_order_relaxed)) return down;

    const std::uint32_t gen = s.config_gen.load(std::memory_order_acquire);
    if (gen != g_seen_gen.load(std::memory_order_relaxed)) {
        if (!g_busy.test_and_set(std::memory_order_acquire)) {
            g_stopping.store(false, std::memory_order_release);
            apply_pad_bindings(config());
            g_seen_gen.store(gen, std::memory_order_relaxed);
            g_busy.clear(std::memory_order_release);
        }
    }
    const std::uint32_t watched = g_watched.load(std::memory_order_relaxed);
    const std::uint32_t hands_off_mask = g_hands_off.load(std::memory_order_relaxed);
    const std::uint32_t bit = sdl_button_bit(sdl_button);
    // While parked in manual mode (unpaused, seated, camera menu closed), hold the game's
    // native handbrake button (A / Cross) directly so revving never creeps forward.
    if (bit == button::kA) {
        const std::uint64_t now = now_ms();
        if (is_player_pad(gamepad, now, down)) {
            s.user_handbrake.store(down, std::memory_order_relaxed);
            if ((watched & button::kA) == 0) {
                const bool paused = s.is_paused(now);
                const bool hands_off_held =
                    hands_off_mask != 0 && (g_raw.load(std::memory_order_relaxed) & hands_off_mask) != 0;
                const bool hold_hb_pad =
                    s.launch_staged.load(std::memory_order_relaxed) ||
                    ((s.parked.load(std::memory_order_relaxed) ||
                      (s.neutral_gear.load(std::memory_order_relaxed) && s.road_speed.load() <= 0.35f)) &&
                     s.rt.load() >= 0.05f);
                if (s.input_ready.load(std::memory_order_relaxed) && !paused &&
                    (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto ||
                     s.launch_staged.load(std::memory_order_relaxed)) &&
                    hold_hb_pad && s.vehicle() == InVehicle::Yes && s.is_driver.load(std::memory_order_relaxed) &&
                    s.probe_fresh(now) && !s.screen_hidden.load(std::memory_order_relaxed) &&
                    !s.phone_open.load(std::memory_order_relaxed) &&
                    !s.in_service_menu.load(std::memory_order_relaxed) && !hands_off_held) {
                    return true;
                }
            }
        }
        if ((watched & button::kA) == 0) return down;
    }
    if ((bit & watched) == 0) return down;
    const std::uint64_t now = now_ms();
    if (!is_player_pad(gamepad, now, down)) return down;

    const std::uint32_t raw = down ? (g_raw.fetch_or(bit, std::memory_order_relaxed) | bit)
                                   : (g_raw.fetch_and(~bit, std::memory_order_relaxed) & ~bit);
    std::uint32_t out;
    if (!g_busy.test_and_set(std::memory_order_acquire)) {
        if (g_pad_switched.exchange(false, std::memory_order_acquire)) {
            g_shift.reset();
        }
        const bool paused = s.is_paused(now);
        const bool driving = !paused && s.driving(now);
        const bool live_in_car = !paused && s.vehicle() == InVehicle::Yes && s.probe_fresh(now);
        const bool clutch_bypass = s.live_auto_clutch_when_armed.load(std::memory_order_relaxed) &&
                                   s.ped_armed.load(std::memory_order_relaxed);
        const bool suppressed =
            s.phone_open.load(std::memory_order_relaxed) || s.in_struggle.load(std::memory_order_relaxed) ||
            s.in_service_menu.load(std::memory_order_relaxed) || !s.is_driver.load(std::memory_order_relaxed);
        const bool in_plane = s.in_plane.load(std::memory_order_relaxed) &&
                              s.live_plane_throttle_hold.load(std::memory_order_relaxed) && !paused && !suppressed;
        const bool shift_active =
            in_plane ? s.plane_hold_active.load(std::memory_order_relaxed)
                     : (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto ||
                        s.live_auto_temp_manual.load(std::memory_order_relaxed));
        // Allow manual/auto toggle (X+B) and shift/Park inputs while seated in a car
        // even when the engine is off, and release X/B/LB immediately whenever paused.
        const ShiftContext ctx{in_plane || driving || live_in_car,
                               !in_plane && is_in_car(s.vehicle(), driving) && (driving || live_in_car),
                               shift_active,
                               !in_plane && s.gauge_ready.load(std::memory_order_relaxed),
                               !in_plane && clutch_bypass,
                               suppressed};
        const ShiftOutput o = g_shift.update(raw, now, ctx);
        if (in_plane) {
            if (o.toggled) s.plane_toggle_req.store(true, std::memory_order_relaxed);
            if (o.shift != 0) s.plane_step_req.fetch_add(o.shift, std::memory_order_relaxed);
            s.gauge_prompt.store(false, std::memory_order_relaxed);
            if (g_pad_shifts) s.set_pad_clutch(false);
        } else {
            if (o.toggled) s.toggle();
            if (o.gauge_toggled) {
                HWND fg = GetForegroundWindow();
                DWORD fg_pid = 0;
                if (fg != nullptr) GetWindowThreadProcessId(fg, &fg_pid);
                if (fg_pid == GetCurrentProcessId()) s.cycle_gauge_mode();
            }
            const bool hands_off_now = hands_off_mask != 0 && (raw & hands_off_mask) != 0;
            const bool was_hands_off = s.hands_off_held.exchange(hands_off_now, std::memory_order_relaxed);
            if (hands_off_now && !was_hands_off) {
                s.hands_off_since_ms.store(now, std::memory_order_relaxed);
            }
            s.gauge_prompt.store(o.gauge_prompt, std::memory_order_relaxed);
            if (o.park) s.park_req.store(true, std::memory_order_relaxed);
            if (o.shift != 0) s.pending.fetch_add(o.shift, std::memory_order_relaxed);
            if (g_pad_shifts) s.set_pad_clutch(o.clutch);
        }
        out = o.buttons;
        g_out.store(out, std::memory_order_relaxed);
        g_busy.clear(std::memory_order_release);
    } else {
        out = g_out.load(std::memory_order_relaxed);
    }
    // Return (out & bit) directly rather than `down && (out & bit)` so automatic-mode
    // tap replays (ShiftInput::pulse_until, active briefly after release) reach the game.
    return (out & bit) != 0;
}

std::int16_t axis_detour(void* gamepad, int axis) {
    InflightGuard guard;
    const std::int16_t v = g_axis_original(gamepad, axis);
    if (g_stopping.load(std::memory_order_acquire)) return v;
    if (axis != kSdlAxisLeftTrigger && axis != kSdlAxisRightTrigger) return v;
    SharedState& s = shared();
    if (s.pause_menu_open.load(std::memory_order_relaxed)) return v;

    const std::uint64_t now = now_ms();
    // Claims the pad too: with input = keyboard and no pad button watched, this is
    // the only way the player's pad is found (and the trigger finds their car).
    if (!is_player_pad(gamepad, now, v > kPadClaimTrigger)) return v;

    const std::int16_t clamped_v = clamp_sdl_trigger(v);
    const float norm = static_cast<float>(clamped_v) / 32767.0f;
    if (axis == kSdlAxisLeftTrigger) {
        s.lt.store(norm);
    } else {
        s.rt.store(norm);
    }

    const bool paused = s.is_paused(now);
    const bool in_menu_or_shop =
        s.in_service_menu.load(std::memory_order_relaxed) || !s.is_driver.load(std::memory_order_relaxed);
    const bool remap = s.input_ready.load(std::memory_order_relaxed) &&
                       (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto) &&
                       !paused && !in_menu_or_shop &&
                       (s.driving(now) || (s.vehicle() == InVehicle::Yes && s.probe_fresh(now))) &&
                       s.vehicle() != InVehicle::No;
    if (!remap) {
        if (axis == kSdlAxisRightTrigger && !paused && !in_menu_or_shop &&
            s.input_ready.load(std::memory_order_relaxed) && s.in_plane.load(std::memory_order_relaxed) &&
            s.plane_hold_active.load(std::memory_order_relaxed)) {
            const float hold = std::clamp(s.plane_hold_level.load(), 0.0f, 1.0f);
            const auto floor_rt = static_cast<std::int16_t>(hold * 32767.0f + 0.5f);
            return std::max(clamped_v, floor_rt);
        }
        if (s.vehicle() == InVehicle::Yes && !paused && !in_menu_or_shop &&
            s.input_ready.load(std::memory_order_relaxed)) {
            if (axis == kSdlAxisLeftTrigger && s.burnout_line_lock.load(std::memory_order_relaxed)) {
                return 0;
            }
            if (axis == kSdlAxisRightTrigger) {
                std::int16_t out_rt = clamped_v;
                if (s.kb_soft_active.load(std::memory_order_relaxed) && out_rt > 0) {
                    const auto cap_rt =
                        static_cast<std::int16_t>(std::clamp(s.kb_throttle_cap.load(), 0.0f, 1.0f) * 32767.0f + 0.5f);
                    out_rt = std::min(out_rt, cap_rt);
                }
                const float lim_cut = s.limiter_throttle_cut.load();
                if (lim_cut > 0.001f && out_rt > 0) {
                    out_rt =
                        static_cast<std::int16_t>(static_cast<float>(out_rt) * std::clamp(1.0f - lim_cut, 0.0f, 1.0f));
                }
                return out_rt;
            }
        }
        return v;
    }

    const bool in_rev = s.in_reverse.load(std::memory_order_relaxed);
    const bool parked = s.parked.load(std::memory_order_relaxed);
    const bool stalled = s.stalled.load(std::memory_order_relaxed);
    const std::int16_t raw_lt =
        clamp_sdl_trigger(axis == kSdlAxisLeftTrigger ? v : g_axis_original(gamepad, kSdlAxisLeftTrigger));
    std::int16_t raw_rt =
        clamp_sdl_trigger(axis == kSdlAxisRightTrigger ? v : g_axis_original(gamepad, kSdlAxisRightTrigger));
    if (s.kb_soft_active.load(std::memory_order_relaxed) && raw_rt > 0) {
        const auto cap_rt =
            static_cast<std::int16_t>(std::clamp(s.kb_throttle_cap.load(), 0.0f, 1.0f) * 32767.0f + 0.5f);
        raw_rt = std::min(raw_rt, cap_rt);
    }
    const float speed = s.road_speed.load();
    const bool clutch_or_neutral =
        s.clutch.load(std::memory_order_relaxed) || s.neutral_gear.load(std::memory_order_relaxed);
    const std::int16_t creep = compute_creep_trigger(s.live_idle_creep.load(std::memory_order_relaxed) && !stalled,
                                                     clutch_or_neutral, raw_lt, speed, s.creep_target_ms.load(),
                                                     s.creep_torque_scale.load(), parked, s.live_creep_strength.load());
    const TriggerOut out =
        route_manual_triggers(raw_lt, raw_rt, in_rev, speed, creep, parked, clutch_or_neutral, s.signed_forward_speed(),
                              s.burnout_two_pedal.load(std::memory_order_relaxed), s.uses_reverse_gear(),
                              s.burnout_line_lock.load(std::memory_order_relaxed));
    if (axis == kSdlAxisLeftTrigger) return out.lt;
    const float lim_cut = s.limiter_throttle_cut.load();
    if (lim_cut > 0.001f && out.rt > 0) {
        return static_cast<std::int16_t>(static_cast<float>(out.rt) * std::clamp(1.0f - lim_cut, 0.0f, 1.0f));
    }
    return out.rt;
}

}  // namespace

constexpr int kMaxSdlNotReadyTicks = 300;  // ~5 s at 60 Hz before giving up on SDL3.dll

InstallResult Sdl3InputSource::install() {
    if (g_hooked) return InstallResult::Installed;
    HMODULE sdl = GetModuleHandleW(L"SDL3.dll");
    if (sdl == nullptr) {
        if (++not_ready_ticks_ >= kMaxSdlNotReadyTicks) {
            MT_WARN("input: SDL3.dll not loaded after %d ticks; giving up on SDL3 input", not_ready_ticks_);
            return InstallResult::Failed;
        }
        return InstallResult::NotYet;  // the runner has not loaded it yet
    }
    g_button_target = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_GetGamepadButton"));
    g_axis_target = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_GetGamepadAxis"));
    if (g_button_target == nullptr || g_axis_target == nullptr) {
        MT_WARN("input: SDL3.dll has no SDL_GetGamepadButton/Axis");
        return InstallResult::Failed;
    }

    // input = keyboard: the keys shift and show/hide the gauge (input_keyboard);
    // every pad button is the game's. Hands-off is only watched so the game's
    // hold-DOWN view still shows the gauge prompt (its glyph is the pad's
    // gauge_toggle button, not the key: known, see docs/open-questions.md).
    g_stopping.store(false, std::memory_order_release);
    apply_pad_bindings(config());
    g_seen_gen.store(shared().config_gen.load(std::memory_order_acquire), std::memory_order_relaxed);

    MH_STATUS st = MH_Initialize();
    if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) {
        MT_WARN("input: MinHook init failed (%s)", MH_StatusToString(st));
        return InstallResult::Failed;
    }
    if ((st = MH_CreateHook(g_button_target, reinterpret_cast<void*>(&button_detour),
                            reinterpret_cast<void**>(&g_button_original))) != MH_OK ||
        (st = MH_CreateHook(g_axis_target, reinterpret_cast<void*>(&axis_detour),
                            reinterpret_cast<void**>(&g_axis_original))) != MH_OK) {
        MT_WARN("input: SDL3 hook not created (%s)", MH_StatusToString(st));
        MH_RemoveHook(g_button_target);
        MH_RemoveHook(g_axis_target);
        return InstallResult::Failed;
    }
    if ((st = MH_EnableHook(g_button_target)) != MH_OK || (st = MH_EnableHook(g_axis_target)) != MH_OK) {
        MT_WARN("input: SDL3 hook not enabled (%s)", MH_StatusToString(st));
        MH_DisableHook(g_button_target);
        MH_DisableHook(g_axis_target);
        MH_RemoveHook(g_button_target);
        MH_RemoveHook(g_axis_target);
        return InstallResult::Failed;
    }
    g_hooked = true;
    return InstallResult::Installed;
}

void Sdl3InputSource::uninstall() {
    if (!g_hooked) return;
    g_stopping.store(true, std::memory_order_release);
    // Restore only SDL3's bytes (never MH_ALL_HOOKS, which would disable unrelated hooks).
    if (g_button_target != nullptr) {
        MH_DisableHook(g_button_target);
        MH_RemoveHook(g_button_target);
        g_button_target = nullptr;
    }
    if (g_axis_target != nullptr) {
        MH_DisableHook(g_axis_target);
        MH_RemoveHook(g_axis_target);
        g_axis_target = nullptr;
    }
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
    g_hooked = false;
    g_pad.store(nullptr, std::memory_order_relaxed);
    shared().set_pad_clutch(false);
}

}  // namespace mt::plugin
