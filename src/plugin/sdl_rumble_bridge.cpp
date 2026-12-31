#include "plugin/sdl_rumble_bridge.hpp"

#include <MinHook.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "plugin/host_log.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

using RumbleFn = bool (*)(void* gamepad, std::uint16_t a, std::uint16_t b, std::uint32_t duration_ms);
using GetGamepadsFn = std::uint32_t* (*)(int* count);
using GetGamepadFromIdFn = void* (*)(std::uint32_t instance_id);
using SdlFreeFn = void (*)(void* mem);

struct XInputVibration {
    std::uint16_t left_motor_speed;
    std::uint16_t right_motor_speed;
};
using XInputSetStateFn = DWORD(WINAPI*)(DWORD user_index, XInputVibration* vibration);

RumbleFn g_orig_grip = nullptr;
RumbleFn g_orig_trig = nullptr;
XInputSetStateFn g_orig_xinput = nullptr;
void* g_grip_target = nullptr;
void* g_trig_target = nullptr;
void* g_xinput_target = nullptr;
std::atomic<DWORD> g_xinput_user{0};
std::atomic<std::uint16_t> g_xinput_game_lo{0};
std::atomic<std::uint16_t> g_xinput_game_hi{0};
std::atomic<bool> g_xinput_active{false};
std::atomic<std::uint64_t> g_last_xinput_ms{0};
GetGamepadsFn g_get_gamepads = nullptr;
GetGamepadFromIdFn g_get_gamepad_from_id = nullptr;
SdlFreeFn g_sdl_free = nullptr;

std::atomic<bool> g_initialized{false};
std::atomic<bool> g_available{false};
std::atomic<bool> g_stopping{false};
std::atomic<std::uint32_t> g_inflight{0};
std::atomic<void*> g_last_pad{nullptr};

std::atomic<std::uint16_t> g_game_lo{0};
std::atomic<std::uint16_t> g_game_hi{0};
std::atomic<std::uint16_t> g_want_lo{0};
std::atomic<std::uint16_t> g_want_hi{0};
std::atomic<bool> g_grip_active{false};
std::atomic<std::uint64_t> g_last_grip_ms{0};

std::atomic<std::uint16_t> g_game_lt{0};
std::atomic<std::uint16_t> g_game_rt{0};
std::atomic<std::uint16_t> g_want_lt{0};
std::atomic<std::uint16_t> g_want_rt{0};
std::atomic<bool> g_trig_active{false};
std::atomic<std::uint64_t> g_last_trig_ms{0};

thread_local bool g_in_our_call = false;

struct InflightGuard {
    InflightGuard() noexcept { g_inflight.fetch_add(1u, std::memory_order_acquire); }
    ~InflightGuard() noexcept { g_inflight.fetch_sub(1u, std::memory_order_release); }
    InflightGuard(const InflightGuard&) = delete;
    InflightGuard& operator=(const InflightGuard&) = delete;
};

bool grip_detour(void* gamepad, std::uint16_t lo, std::uint16_t hi, std::uint32_t duration_ms) {
    InflightGuard guard;
    if (g_orig_grip == nullptr) return false;
    if (g_stopping.load(std::memory_order_acquire) || g_in_our_call) {
        return g_orig_grip(gamepad, lo, hi, duration_ms);
    }
    if (gamepad != nullptr) g_last_pad.store(gamepad, std::memory_order_relaxed);
    g_game_lo.store(lo, std::memory_order_relaxed);
    g_game_hi.store(hi, std::memory_order_relaxed);
    if (g_grip_active.load(std::memory_order_relaxed)) {
        const std::uint16_t m_lo = std::max(lo, g_want_lo.load(std::memory_order_relaxed));
        const std::uint16_t m_hi = std::max(hi, g_want_hi.load(std::memory_order_relaxed));
        const std::uint32_t m_dur = (m_lo > 0u || m_hi > 0u) ? std::max(duration_ms, 80u) : duration_ms;
        return g_orig_grip(gamepad, m_lo, m_hi, m_dur);
    }
    return g_orig_grip(gamepad, lo, hi, duration_ms);
}

bool trig_detour(void* gamepad, std::uint16_t lt, std::uint16_t rt, std::uint32_t duration_ms) {
    InflightGuard guard;
    if (g_orig_trig == nullptr) return false;
    if (g_stopping.load(std::memory_order_acquire) || g_in_our_call) {
        return g_orig_trig(gamepad, lt, rt, duration_ms);
    }
    if (gamepad != nullptr) g_last_pad.store(gamepad, std::memory_order_relaxed);
    g_game_lt.store(lt, std::memory_order_relaxed);
    g_game_rt.store(rt, std::memory_order_relaxed);
    if (g_trig_active.load(std::memory_order_relaxed)) {
        const std::uint16_t m_lt = std::max(lt, g_want_lt.load(std::memory_order_relaxed));
        const std::uint16_t m_rt = std::max(rt, g_want_rt.load(std::memory_order_relaxed));
        const std::uint32_t m_dur = (m_lt > 0u || m_rt > 0u) ? std::max(duration_ms, 120u) : duration_ms;
        return g_orig_trig(gamepad, m_lt, m_rt, m_dur);
    }
    return g_orig_trig(gamepad, lt, rt, duration_ms);
}

DWORD WINAPI xinput_detour(DWORD user_index, XInputVibration* vib) {
    InflightGuard guard;
    if (g_orig_xinput == nullptr) return ERROR_DEVICE_NOT_CONNECTED;
    if (g_stopping.load(std::memory_order_acquire) || g_in_our_call || vib == nullptr) {
        return g_orig_xinput(user_index, vib);
    }
    g_xinput_user.store(user_index, std::memory_order_relaxed);
    g_xinput_game_lo.store(vib->left_motor_speed, std::memory_order_relaxed);
    g_xinput_game_hi.store(vib->right_motor_speed, std::memory_order_relaxed);
    if (g_grip_active.load(std::memory_order_relaxed)) {
        XInputVibration merged{};
        merged.left_motor_speed = std::max(vib->left_motor_speed, g_want_lo.load(std::memory_order_relaxed));
        merged.right_motor_speed = std::max(vib->right_motor_speed, g_want_hi.load(std::memory_order_relaxed));
        return g_orig_xinput(user_index, &merged);
    }
    return g_orig_xinput(user_index, vib);
}

void try_init_sdl_rumble() noexcept {
    if (g_initialized.load(std::memory_order_acquire)) return;
    HMODULE sdl = GetModuleHandleW(L"SDL3.dll");
    HMODULE xinp = GetModuleHandleW(L"xinput1_4.dll");
    if (xinp == nullptr) xinp = GetModuleHandleW(L"xinput1_3.dll");
    if (sdl == nullptr && xinp == nullptr) return;

    void* grip_fn = (sdl != nullptr) ? reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_RumbleGamepad")) : nullptr;
    void* trig_fn =
        (sdl != nullptr) ? reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_RumbleGamepadTriggers")) : nullptr;
    void* xinp_fn = (xinp != nullptr) ? reinterpret_cast<void*>(GetProcAddress(xinp, "XInputSetState")) : nullptr;
    if (sdl != nullptr) {
        g_get_gamepads = reinterpret_cast<GetGamepadsFn>(GetProcAddress(sdl, "SDL_GetGamepads"));
        g_get_gamepad_from_id = reinterpret_cast<GetGamepadFromIdFn>(GetProcAddress(sdl, "SDL_GetGamepadFromID"));
        g_sdl_free = reinterpret_cast<SdlFreeFn>(GetProcAddress(sdl, "SDL_free"));
    }

    if (grip_fn == nullptr && trig_fn == nullptr && xinp_fn == nullptr) {
        g_initialized.store(true, std::memory_order_release);
        return;
    }

    pin_self_module();
    g_stopping.store(false, std::memory_order_release);
    const MH_STATUS mh_init = MH_Initialize();
    if (mh_init != MH_OK && mh_init != MH_ERROR_ALREADY_INITIALIZED) {
        g_initialized.store(true, std::memory_order_release);
        return;
    }

    bool any_ok = false;
    if (grip_fn != nullptr) {
        if (MH_CreateHook(grip_fn, reinterpret_cast<void*>(&grip_detour), reinterpret_cast<void**>(&g_orig_grip)) ==
                MH_OK &&
            MH_EnableHook(grip_fn) == MH_OK) {
            g_grip_target = grip_fn;
            any_ok = true;
        } else {
            g_orig_grip = reinterpret_cast<RumbleFn>(grip_fn);
            any_ok = true;
        }
    }
    if (trig_fn != nullptr) {
        if (MH_CreateHook(trig_fn, reinterpret_cast<void*>(&trig_detour), reinterpret_cast<void**>(&g_orig_trig)) ==
                MH_OK &&
            MH_EnableHook(trig_fn) == MH_OK) {
            g_trig_target = trig_fn;
            any_ok = true;
        } else {
            g_orig_trig = reinterpret_cast<RumbleFn>(trig_fn);
            any_ok = true;
        }
    }
    if (xinp_fn != nullptr) {
        if (MH_CreateHook(xinp_fn, reinterpret_cast<void*>(&xinput_detour), reinterpret_cast<void**>(&g_orig_xinput)) ==
                MH_OK &&
            MH_EnableHook(xinp_fn) == MH_OK) {
            g_xinput_target = xinp_fn;
            any_ok = true;
        } else {
            g_orig_xinput = reinterpret_cast<XInputSetStateFn>(xinp_fn);
            any_ok = true;
        }
    }

    g_available.store(any_ok, std::memory_order_release);
    g_initialized.store(true, std::memory_order_release);
    if (any_ok) {
        MT_INFO("haptics: rumble bridge active (sdl_grip=%d sdl_trig=%d xinput=%d)", g_grip_target != nullptr ? 1 : 0,
                g_trig_target != nullptr ? 1 : 0, g_xinput_target != nullptr ? 1 : 0);
    }
}

void* resolve_active_gamepad() noexcept {
    if (void* p = g_last_pad.load(std::memory_order_relaxed); p != nullptr) return p;
    if (g_get_gamepads == nullptr || g_get_gamepad_from_id == nullptr || g_sdl_free == nullptr) return nullptr;
    int count = 0;
    std::uint32_t* ids = g_get_gamepads(&count);
    if (ids == nullptr) return nullptr;
    void* found = nullptr;
    for (int i = 0; i < count; ++i) {
        if (void* gp = g_get_gamepad_from_id(ids[i]); gp != nullptr) {
            found = gp;
            break;
        }
    }
    g_sdl_free(ids);
    if (found != nullptr) g_last_pad.store(found, std::memory_order_relaxed);
    return found;
}

std::uint16_t to_u16(float v) noexcept {
    const float c = std::clamp(v, 0.0f, 1.0f);
    return static_cast<std::uint16_t>(std::lround(c * 65535.0f));
}

}  // namespace

bool sdl_rumble_bridge_update(float grip_low, float grip_high, float trig_left, float trig_right,
                              std::uint64_t now_ms) noexcept {
    if (!g_initialized.load(std::memory_order_acquire)) try_init_sdl_rumble();
    if (!g_available.load(std::memory_order_acquire) || g_stopping.load(std::memory_order_acquire)) return false;

    const std::uint16_t lo16 = to_u16(grip_low);
    const std::uint16_t hi16 = to_u16(grip_high);
    const bool want_grip = lo16 > 0u || hi16 > 0u;
    const bool was_grip = g_grip_active.load(std::memory_order_relaxed);
    g_want_lo.store(lo16, std::memory_order_relaxed);
    g_want_hi.store(hi16, std::memory_order_relaxed);
    g_grip_active.store(want_grip, std::memory_order_relaxed);

    const std::uint16_t lt16 = to_u16(trig_left);
    const std::uint16_t rt16 = to_u16(trig_right);
    const bool want_trig = lt16 > 0u || rt16 > 0u;
    const bool was_trig = g_trig_active.load(std::memory_order_relaxed);
    g_want_lt.store(lt16, std::memory_order_relaxed);
    g_want_rt.store(rt16, std::memory_order_relaxed);
    g_trig_active.store(want_trig, std::memory_order_relaxed);

    if (!want_grip && !was_grip && !want_trig && !was_trig) {
        return g_last_pad.load(std::memory_order_relaxed) != nullptr || g_xinput_active.load(std::memory_order_relaxed);
    }

    bool ok = false;
    if (g_orig_xinput != nullptr && (want_grip || was_grip)) {
        const std::uint64_t last_x = g_last_xinput_ms.load(std::memory_order_relaxed);
        if (!want_grip || !was_grip || (now_ms >= last_x && (now_ms - last_x) >= 20u)) {
            XInputVibration vib{};
            vib.left_motor_speed = want_grip ? std::max(g_xinput_game_lo.load(std::memory_order_relaxed), lo16)
                                             : g_xinput_game_lo.load(std::memory_order_relaxed);
            vib.right_motor_speed = want_grip ? std::max(g_xinput_game_hi.load(std::memory_order_relaxed), hi16)
                                              : g_xinput_game_hi.load(std::memory_order_relaxed);
            g_in_our_call = true;
            const DWORD rc = g_orig_xinput(g_xinput_user.load(std::memory_order_relaxed), &vib);
            g_in_our_call = false;
            g_last_xinput_ms.store(now_ms, std::memory_order_relaxed);
            if (rc == ERROR_SUCCESS) {
                ok = true;
                g_xinput_active.store(want_grip, std::memory_order_relaxed);
                static std::atomic<bool> logged_first_xinput{false};
                if (want_grip && !logged_first_xinput.exchange(true, std::memory_order_relaxed)) {
                    MT_INFO("haptics: XInput grip rumble sent (user=%lu lo=%u hi=%u)",
                            static_cast<unsigned long>(g_xinput_user.load(std::memory_order_relaxed)),
                            static_cast<unsigned>(vib.left_motor_speed), static_cast<unsigned>(vib.right_motor_speed));
                }
            }
        } else {
            ok = true;
        }
    }

    void* pad = resolve_active_gamepad();
    if (pad == nullptr) return ok;

    static std::atomic<bool> logged_first_grip{false};
    if (g_orig_grip != nullptr && (want_grip || was_grip)) {
        const std::uint64_t last = g_last_grip_ms.load(std::memory_order_relaxed);
        if (!want_grip || !was_grip || (now_ms >= last && (now_ms - last) >= 20u)) {
            const std::uint16_t out_lo = want_grip ? std::max(g_game_lo.load(std::memory_order_relaxed), lo16)
                                                   : g_game_lo.load(std::memory_order_relaxed);
            const std::uint16_t out_hi = want_grip ? std::max(g_game_hi.load(std::memory_order_relaxed), hi16)
                                                   : g_game_hi.load(std::memory_order_relaxed);
            g_in_our_call = true;
            ok = g_orig_grip(pad, out_lo, out_hi, want_grip ? 80u : 0u);
            g_in_our_call = false;
            g_last_grip_ms.store(now_ms, std::memory_order_relaxed);
            if (want_grip && !logged_first_grip.exchange(true, std::memory_order_relaxed)) {
                MT_INFO("haptics: SDL3 grip rumble sent (ok=%d lo=%u hi=%u)", ok ? 1 : 0, static_cast<unsigned>(out_lo),
                        static_cast<unsigned>(out_hi));
            }
        } else {
            ok = true;
        }
    }

    if (g_orig_trig != nullptr && (want_trig || was_trig)) {
        const std::uint64_t last = g_last_trig_ms.load(std::memory_order_relaxed);
        if (!want_trig || !was_trig || (now_ms >= last && (now_ms - last) >= 25u)) {
            const std::uint16_t out_lt = want_trig ? std::max(g_game_lt.load(std::memory_order_relaxed), lt16)
                                                   : g_game_lt.load(std::memory_order_relaxed);
            const std::uint16_t out_rt = want_trig ? std::max(g_game_rt.load(std::memory_order_relaxed), rt16)
                                                   : g_game_rt.load(std::memory_order_relaxed);
            g_in_our_call = true;
            const bool tok = g_orig_trig(pad, out_lt, out_rt, want_trig ? 120u : 0u);
            g_in_our_call = false;
            g_last_trig_ms.store(now_ms, std::memory_order_relaxed);
            ok = ok || tok;
        } else {
            ok = true;
        }
    }

    return ok;
}

void sdl_rumble_bridge_shutdown() noexcept {
    if (!g_initialized.load(std::memory_order_acquire)) return;
    g_stopping.store(true, std::memory_order_release);
    g_grip_active.store(false, std::memory_order_relaxed);
    g_trig_active.store(false, std::memory_order_relaxed);
    if (g_grip_target != nullptr) MH_DisableHook(g_grip_target);
    if (g_trig_target != nullptr) MH_DisableHook(g_trig_target);
    if (g_xinput_target != nullptr) MH_DisableHook(g_xinput_target);
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
    if (g_inflight.load(std::memory_order_acquire) == 0u) {
        if (g_grip_target != nullptr) {
            MH_RemoveHook(g_grip_target);
            g_grip_target = nullptr;
        }
        if (g_trig_target != nullptr) {
            MH_RemoveHook(g_trig_target);
            g_trig_target = nullptr;
        }
        if (g_xinput_target != nullptr) {
            MH_RemoveHook(g_xinput_target);
            g_xinput_target = nullptr;
        }
    } else {
        minhook_hooks_retained().store(true, std::memory_order_release);
    }
    g_xinput_active.store(false, std::memory_order_relaxed);
    g_available.store(false, std::memory_order_release);
    g_initialized.store(false, std::memory_order_release);
    g_last_pad.store(nullptr, std::memory_order_relaxed);
}

}  // namespace mt::plugin
