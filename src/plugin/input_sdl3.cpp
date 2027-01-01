#include "plugin/input_sdl3.hpp"

#include <MinHook.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "core/pad.hpp"
#include "core/pad_router.hpp"
#include "core/shift_input.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

// SDL3's own types: SDL_Gamepad* is opaque, buttons and axes are C enums (int),
// SDL_GetGamepadButton returns bool, SDL_GetGamepadAxis Sint16. Both cdecl.
using GetButtonFn = bool (*)(void* gamepad, int button);
using GetAxisFn = std::int16_t (*)(void* gamepad, int axis);
using RumbleTriggersFn = bool (*)(void* gamepad, std::uint16_t left, std::uint16_t right, std::uint32_t duration_ms);
using RumbleGamepadFn = bool (*)(void* gamepad, std::uint16_t low_freq, std::uint16_t high_freq,
                                 std::uint32_t duration_ms);

GetButtonFn g_button_original = nullptr;
GetAxisFn g_axis_original = nullptr;
RumbleTriggersFn g_rumble_triggers = nullptr;
RumbleGamepadFn g_rumble_gamepad = nullptr;
std::atomic<bool> g_sdl_haptic_active{false};
std::atomic<std::uint64_t> g_sdl_last_rumble_ms{0};
std::atomic<bool> g_sdl_grip_active{false};
std::atomic<std::uint64_t> g_sdl_last_grip_ms{0};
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
PadOwnerTracker g_pad_owner;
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
    const std::uint32_t mode_switch =
        (g_pad_shifts && c.hands_off_mode_switch != 0u && c.hands_off != 0u && c.hands_off != c.hands_off_mode_switch)
            ? c.hands_off_mode_switch
            : 0u;
    g_shift = ShiftInput(ShiftKeys{up, down, clutch, c.hands_off, gauge, gauge_elsewhere, mode_switch});
    const std::uint32_t talk_watch = (up | down | clutch) != 0u ? button::kUp : 0u;
    g_watched.store(up | down | clutch | c.hands_off | gauge | mode_switch | talk_watch, std::memory_order_relaxed);
    g_hands_off.store(c.hands_off, std::memory_order_relaxed);
    g_raw.store(0, std::memory_order_relaxed);
    g_out.store(0, std::memory_order_relaxed);
}

bool is_player_pad(void* pad, std::uint64_t now, bool active) {
    const PadClaimStatus status = g_pad_owner.claim(reinterpret_cast<std::uintptr_t>(pad), now, active, kPadQuietMs);
    if (status == PadClaimStatus::Rejected) return false;
    if (status == PadClaimStatus::Switched) {
        g_raw.store(0, std::memory_order_relaxed);
        g_out.store(0, std::memory_order_relaxed);
        shared().lt.store(0.0f);
        shared().rt.store(0.0f);
        shared().set_pad_clutch(false);
        g_pad_switched.store(true, std::memory_order_release);
    }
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
                const bool hands_off_held =
                    hands_off_mask != 0 && (g_raw.load(std::memory_order_relaxed) & hands_off_mask) != 0;
                if (should_hold_parked_handbrake(s, now, hands_off_held)) {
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
        const PadShiftDispatch dispatch = build_pad_shift_dispatch(s, now);
        const ShiftOutput o = g_shift.update(raw, now, dispatch.ctx);
        apply_pad_shift_output(s, o, dispatch.in_plane, g_pad_shifts, raw, hands_off_mask, now,
                               game_input_focus_allowed());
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
    constexpr int kSdlAxisLeftX = 0;
    SharedState& s = shared();
    if (axis == kSdlAxisLeftX) {
        const std::uint64_t now = now_ms();
        if (!is_player_pad(gamepad, now, std::abs(static_cast<int>(v)) > 4000)) return v;
        const float steer_norm = std::clamp(static_cast<float>(v) / 32767.0f, -1.0f, 1.0f);
        s.steer_x.store(steer_norm);
        if (!s.pause_menu_open.load(std::memory_order_relaxed) && !s.is_paused(now) &&
            !s.in_service_menu.load(std::memory_order_relaxed) && s.is_driver.load(std::memory_order_relaxed) &&
            s.drift_assist_active.load(std::memory_order_relaxed)) {
            const float ss = std::clamp(s.drift_steer_scale.load(), 0.25f, 1.0f);
            if (ss < 0.995f) return static_cast<std::int16_t>(std::lround(static_cast<float>(v) * ss));
        }
        return v;
    }
    if (axis != kSdlAxisLeftTrigger && axis != kSdlAxisRightTrigger) return v;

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
    if (s.pause_menu_open.load(std::memory_order_relaxed)) return v;

    const std::int16_t raw_lt =
        clamp_sdl_trigger(axis == kSdlAxisLeftTrigger ? v : g_axis_original(gamepad, kSdlAxisLeftTrigger));
    const std::int16_t raw_rt =
        clamp_sdl_trigger(axis == kSdlAxisRightTrigger ? v : g_axis_original(gamepad, kSdlAxisRightTrigger));
    const PadTriggerResult tr = route_pad_triggers(s, now, raw_lt, raw_rt);
    if (g_rumble_triggers != nullptr && axis == kSdlAxisRightTrigger) {
        const bool base_ok = !s.pause_menu_open.load(std::memory_order_relaxed) && !s.is_paused(now) &&
                             !s.in_service_menu.load(std::memory_order_relaxed) &&
                             s.is_driver.load(std::memory_order_relaxed) && game_input_focus_allowed();
        const bool trig_ok = base_ok && s.live_trigger_grip_feedback.load(std::memory_order_relaxed) != 0u;
        const bool rev_ok = base_ok && s.live_rev_limiter_vibration.load(std::memory_order_relaxed) != 0u;
        const float hl = (trig_ok && raw_lt > 3276) ? std::clamp(s.haptic_left_trigger.load(), 0.0f, 0.6f) : 0.0f;
        const float hr = ((trig_ok || rev_ok) && raw_rt > 3276)
                             ? std::clamp(s.haptic_right_trigger.load(), 0.0f, rev_ok ? 1.0f : 0.6f)
                             : 0.0f;
        const bool want_now = hl > 0.001f || hr > 0.001f;
        const bool was_active = g_sdl_haptic_active.load(std::memory_order_relaxed);
        const std::uint64_t last = g_sdl_last_rumble_ms.load(std::memory_order_relaxed);
        if (want_now && (!was_active || (now >= last && (now - last) >= 25u))) {
            const auto l16 = static_cast<std::uint16_t>(std::lround(hl * 65535.0f));
            const auto r16 = static_cast<std::uint16_t>(std::lround(hr * 65535.0f));
            g_rumble_triggers(gamepad, l16, r16, 120u);
            g_sdl_haptic_active.store(true, std::memory_order_relaxed);
            g_sdl_last_rumble_ms.store(now, std::memory_order_relaxed);
        } else if (!want_now && was_active) {
            g_rumble_triggers(gamepad, 0u, 0u, 0u);
            g_sdl_haptic_active.store(false, std::memory_order_relaxed);
            g_sdl_last_rumble_ms.store(now, std::memory_order_relaxed);
        }
    }
    if (g_rumble_gamepad != nullptr && axis == kSdlAxisRightTrigger) {
        const bool allow = s.live_rev_limiter_vibration.load(std::memory_order_relaxed) != 0u &&
                           !s.pause_menu_open.load(std::memory_order_relaxed) && !s.is_paused(now) &&
                           !s.in_service_menu.load(std::memory_order_relaxed) &&
                           s.is_driver.load(std::memory_order_relaxed) && game_input_focus_allowed();
        const float rlo = (allow && raw_rt > 3276) ? std::clamp(s.haptic_rumble_low.load(), 0.0f, 1.0f) : 0.0f;
        const float rhi = (allow && raw_rt > 3276) ? std::clamp(s.haptic_rumble_high.load(), 0.0f, 1.0f) : 0.0f;
        const bool want_now = rlo > 0.001f || rhi > 0.001f;
        const bool was_active = g_sdl_grip_active.load(std::memory_order_relaxed);
        const std::uint64_t last = g_sdl_last_grip_ms.load(std::memory_order_relaxed);
        if (want_now && (!was_active || (now >= last && (now - last) >= 25u))) {
            const auto lo16 = static_cast<std::uint16_t>(std::lround(rlo * 65535.0f));
            const auto hi16 = static_cast<std::uint16_t>(std::lround(rhi * 65535.0f));
            g_rumble_gamepad(gamepad, lo16, hi16, 80u);
            g_sdl_grip_active.store(true, std::memory_order_relaxed);
            g_sdl_last_grip_ms.store(now, std::memory_order_relaxed);
        } else if (!want_now && was_active) {
            g_rumble_gamepad(gamepad, 0u, 0u, 0u);
            g_sdl_grip_active.store(false, std::memory_order_relaxed);
            g_sdl_last_grip_ms.store(now, std::memory_order_relaxed);
        }
    }
    if (!tr.remapped) {
        if (axis == kSdlAxisRightTrigger) {
            const float floor_norm = apply_plane_throttle_floor(s, now, norm);
            if (floor_norm > norm) return static_cast<std::int16_t>(floor_norm * 32767.0f + 0.5f);
        }
        return v;
    }
    if (tr.kb_yield) return 0;
    return axis == kSdlAxisLeftTrigger ? tr.lt : tr.rt;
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
    g_rumble_triggers = reinterpret_cast<RumbleTriggersFn>(GetProcAddress(sdl, "SDL_RumbleGamepadTriggers"));
    g_rumble_gamepad = reinterpret_cast<RumbleGamepadFn>(GetProcAddress(sdl, "SDL_RumbleGamepad"));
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

    pin_self_module();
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
    shared().direct_rumble_backend.store(g_rumble_gamepad != nullptr, std::memory_order_relaxed);
    return InstallResult::Installed;
}

void Sdl3InputSource::uninstall() {
    if (!g_hooked) return;
    g_stopping.store(true, std::memory_order_release);
    // Disable first so no new calls enter the detours, then drain before removing.
    if (g_button_target != nullptr) MH_DisableHook(g_button_target);
    if (g_axis_target != nullptr) MH_DisableHook(g_axis_target);
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
    if (g_inflight.load(std::memory_order_acquire) == 0u) {
        if (g_button_target != nullptr) {
            MH_RemoveHook(g_button_target);
            g_button_target = nullptr;
        }
        if (g_axis_target != nullptr) {
            MH_RemoveHook(g_axis_target);
            g_axis_target = nullptr;
        }
    } else {
        minhook_hooks_retained().store(true, std::memory_order_release);
        MT_WARN("input: SDL3 hooks left pinned as pass-through during teardown");
    }
    g_hooked = false;
    g_sdl_grip_active.store(false, std::memory_order_relaxed);
    shared().direct_rumble_backend.store(false, std::memory_order_relaxed);
    g_pad_owner.reset();
    shared().set_pad_clutch(false);
}

}  // namespace mt::plugin
