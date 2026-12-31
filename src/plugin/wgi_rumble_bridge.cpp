#include "plugin/wgi_rumble_bridge.hpp"

#include <MinHook.h>
#include <roapi.h>
#include <windows.gaming.input.h>
#include <windows.h>
#include <winstring.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

using IGamepad = ABI::Windows::Gaming::Input::IGamepad;
using IGamepadStatics = ABI::Windows::Gaming::Input::IGamepadStatics;
using GamepadVibration = ABI::Windows::Gaming::Input::GamepadVibration;
using GamepadVectorView = __FIVectorView_1_Windows__CGaming__CInput__CGamepad;

using RoInitFn = HRESULT(WINAPI*)(RO_INIT_TYPE);
using RoGetFactoryFn = HRESULT(WINAPI*)(HSTRING, REFIID, void**);
using WinCreateStrRefFn = HRESULT(WINAPI*)(PCWSTR, UINT32, HSTRING_HEADER*, HSTRING*);
using PutVibrationFn = HRESULT(STDMETHODCALLTYPE*)(IGamepad*, GamepadVibration);

constexpr GUID kIidGamepadStatics = {
    0x8bbce529u, 0xd49cu, 0x39e9u, {0x95u, 0x60u, 0xe4u, 0x7du, 0xdeu, 0x96u, 0xb7u, 0xc8u}};
constexpr std::size_t kVtblPutVibration = 7;  // IUnknown(0..2), IInspectable(3..5), get_Vibration(6), put_Vibration(7)
constexpr std::uint64_t kRescanIntervalMs = 1000u;
constexpr std::uint64_t kUpdateIntervalMs = 20u;
constexpr std::uint64_t kWatchdogTimeoutMs = 120u;

PutVibrationFn g_orig_put_vib = nullptr;
void* g_put_vib_target = nullptr;
IGamepadStatics* g_statics = nullptr;
IGamepad* g_pad = nullptr;

std::atomic<bool> g_initialized{false};
std::atomic<bool> g_available{false};
std::atomic<bool> g_stopping{false};
std::atomic<bool> g_hooked{false};
std::atomic<std::uint32_t> g_inflight{0};

AtomicFloat g_host_lo, g_host_hi, g_host_lt, g_host_rt;
AtomicFloat g_want_lo, g_want_hi, g_want_lt, g_want_rt;
AtomicFloat g_sent_lo, g_sent_hi, g_sent_rt;
std::atomic<bool> g_active{false};
std::atomic<std::uint64_t> g_last_send_ms{0};
std::atomic<std::uint64_t> g_last_update_ms{0};
std::atomic<std::uint64_t> g_last_scan_ms{0};

thread_local bool g_in_our_call = false;

struct InflightGuard {
    InflightGuard() noexcept { g_inflight.fetch_add(1u, std::memory_order_acquire); }
    ~InflightGuard() noexcept { g_inflight.fetch_sub(1u, std::memory_order_release); }
    InflightGuard(const InflightGuard&) = delete;
    InflightGuard& operator=(const InflightGuard&) = delete;
};

HRESULT STDMETHODCALLTYPE put_vibration_detour(IGamepad* self, GamepadVibration value) {
    InflightGuard guard;
    if (g_orig_put_vib == nullptr) return E_FAIL;
    if (g_stopping.load(std::memory_order_acquire) || g_in_our_call) {
        return g_orig_put_vib(self, value);
    }
    g_host_lo.store(static_cast<float>(std::clamp(value.LeftMotor, 0.0, 1.0)));
    g_host_hi.store(static_cast<float>(std::clamp(value.RightMotor, 0.0, 1.0)));
    g_host_lt.store(static_cast<float>(std::clamp(value.LeftTrigger, 0.0, 1.0)));
    g_host_rt.store(static_cast<float>(std::clamp(value.RightTrigger, 0.0, 1.0)));
    if (g_active.load(std::memory_order_relaxed)) {
        value.LeftMotor = std::max(value.LeftMotor, static_cast<double>(g_want_lo.load()));
        value.RightMotor = std::max(value.RightMotor, static_cast<double>(g_want_hi.load()));
        value.LeftTrigger = std::max(value.LeftTrigger, static_cast<double>(g_want_lt.load()));
        value.RightTrigger = std::max(value.RightTrigger, static_cast<double>(g_want_rt.load()));
    }
    return g_orig_put_vib(self, value);
}

void ensure_put_vib_hooked(IGamepad* pad) noexcept {
    if (pad == nullptr || g_hooked.load(std::memory_order_acquire)) return;
    __try {
        auto** vtbl = *reinterpret_cast<void***>(pad);
        if (vtbl == nullptr || vtbl[kVtblPutVibration] == nullptr) return;
        void* slot_fn = vtbl[kVtblPutVibration];
        pin_self_module();
        const MH_STATUS mh_st = MH_Initialize();
        if (mh_st != MH_OK && mh_st != MH_ERROR_ALREADY_INITIALIZED) return;
        if (MH_CreateHook(slot_fn, reinterpret_cast<void*>(&put_vibration_detour),
                          reinterpret_cast<void**>(&g_orig_put_vib)) == MH_OK &&
            MH_EnableHook(slot_fn) == MH_OK) {
            g_put_vib_target = slot_fn;
            g_hooked.store(true, std::memory_order_release);
            MT_INFO("haptics: Windows.Gaming.Input rumble bridge active (hooked=1)");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
}

void try_init_wgi() noexcept {
    if (g_initialized.load(std::memory_order_acquire)) return;
    g_initialized.store(true, std::memory_order_release);
    HMODULE combase = GetModuleHandleW(L"combase.dll");
    if (combase == nullptr) combase = LoadLibraryW(L"combase.dll");
    if (combase == nullptr) return;

    auto* ro_init = reinterpret_cast<RoInitFn>(GetProcAddress(combase, "RoInitialize"));
    auto* ro_factory = reinterpret_cast<RoGetFactoryFn>(GetProcAddress(combase, "RoGetActivationFactory"));
    auto* create_str = reinterpret_cast<WinCreateStrRefFn>(GetProcAddress(combase, "WindowsCreateStringReference"));
    if (ro_factory == nullptr || create_str == nullptr) return;

    __try {
        if (ro_init != nullptr) (void)ro_init(RO_INIT_MULTITHREADED);
        constexpr wchar_t kClassName[] = L"Windows.Gaming.Input.Gamepad";
        HSTRING_HEADER hdr{};
        HSTRING hstr = nullptr;
        if (FAILED(create_str(kClassName, static_cast<UINT32>(std::size(kClassName) - 1u), &hdr, &hstr))) return;
        IGamepadStatics* statics = nullptr;
        if (FAILED(ro_factory(hstr, kIidGamepadStatics, reinterpret_cast<void**>(&statics))) || statics == nullptr) {
            return;
        }
        g_statics = statics;
        g_available.store(true, std::memory_order_release);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_statics = nullptr;
    }
}

IGamepad* resolve_pad(std::uint64_t now_ms) noexcept {
    if (g_pad != nullptr) return g_pad;
    if (g_statics == nullptr) return nullptr;
    const std::uint64_t last = g_last_scan_ms.load(std::memory_order_relaxed);
    if (last != 0u && now_ms >= last && (now_ms - last) < kRescanIntervalMs) return nullptr;
    g_last_scan_ms.store(now_ms, std::memory_order_relaxed);
    __try {
        GamepadVectorView* view = nullptr;
        if (FAILED(g_statics->get_Gamepads(&view)) || view == nullptr) return nullptr;
        unsigned int count = 0;
        IGamepad* found = nullptr;
        if (SUCCEEDED(view->get_Size(&count)) && count > 0u) {
            if (FAILED(view->GetAt(0u, &found))) found = nullptr;
        }
        view->Release();
        if (found != nullptr) {
            g_pad = found;
            ensure_put_vib_hooked(found);
        }
        return g_pad;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

HRESULT send_vibration(IGamepad* pad, const GamepadVibration& vib) noexcept {
    __try {
        g_in_our_call = true;
        const HRESULT hr = g_orig_put_vib != nullptr ? g_orig_put_vib(pad, vib) : pad->put_Vibration(vib);
        g_in_our_call = false;
        return hr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_in_our_call = false;
        return E_FAIL;
    }
}

}  // namespace

bool wgi_rumble_bridge_update(float grip_low, float grip_high, float trig_left, float trig_right,
                              std::uint64_t now_ms) noexcept {
    if (g_stopping.load(std::memory_order_acquire)) return false;
    if (!g_initialized.load(std::memory_order_acquire)) try_init_wgi();
    if (!g_available.load(std::memory_order_acquire)) return false;

    IGamepad* pad = resolve_pad(now_ms);
    if (pad == nullptr) return false;

    const float lo = std::clamp(grip_low, 0.0f, 1.0f);
    const float hi = std::clamp(grip_high, 0.0f, 1.0f);
    const float lt = std::clamp(trig_left, 0.0f, 1.0f);
    const float rt = std::clamp(trig_right, 0.0f, 1.0f);
    const bool want = lo > 0.001f || hi > 0.001f || lt > 0.001f || rt > 0.001f;
    const bool was = g_active.load(std::memory_order_relaxed);

    g_want_lo.store(lo);
    g_want_hi.store(hi);
    g_want_lt.store(lt);
    g_want_rt.store(rt);
    g_active.store(want, std::memory_order_relaxed);
    if (want) g_last_update_ms.store(now_ms, std::memory_order_relaxed);

    if (!want && !was) return true;

    const std::uint64_t last = g_last_send_ms.load(std::memory_order_relaxed);
    const bool sharp_edge = std::fabs(rt - g_sent_rt.load()) >= 0.18f || std::fabs(hi - g_sent_hi.load()) >= 0.18f ||
                            std::fabs(lo - g_sent_lo.load()) >= 0.18f;
    if (want && was && !sharp_edge && now_ms >= last && (now_ms - last) < kUpdateIntervalMs) return true;

    GamepadVibration vib{};
    vib.LeftMotor = want ? std::max(g_host_lo.load(), lo) : g_host_lo.load();
    vib.RightMotor = want ? std::max(g_host_hi.load(), hi) : g_host_hi.load();
    vib.LeftTrigger = want ? std::max(g_host_lt.load(), lt) : g_host_lt.load();
    vib.RightTrigger = want ? std::max(g_host_rt.load(), rt) : g_host_rt.load();

    const HRESULT hr = send_vibration(pad, vib);
    g_last_send_ms.store(now_ms, std::memory_order_relaxed);
    g_sent_lo.store(want ? lo : 0.0f);
    g_sent_hi.store(want ? hi : 0.0f);
    g_sent_rt.store(want ? rt : 0.0f);
    if (FAILED(hr)) {
        __try {
            pad->Release();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            // Ignore COM faults on disconnected gamepad release.
        }
        g_pad = nullptr;
        return false;
    }

    static std::atomic<bool> logged_first{false};
    if (want && (lt > 0.001f || rt > 0.001f) && !logged_first.exchange(true, std::memory_order_relaxed)) {
        MT_INFO("haptics: WGI trigger rumble sent (lo=%.2f hi=%.2f lt=%.2f rt=%.2f)", vib.LeftMotor, vib.RightMotor,
                vib.LeftTrigger, vib.RightTrigger);
    }
    return true;
}

bool wgi_rumble_bridge_watchdog(std::uint64_t now_ms, bool force_silence) noexcept {
    if (g_stopping.load(std::memory_order_acquire) || !g_active.load(std::memory_order_relaxed)) return false;
    const std::uint64_t last_upd = g_last_update_ms.load(std::memory_order_relaxed);
    const bool stale = last_upd != 0u && now_ms >= last_upd && (now_ms - last_upd) >= kWatchdogTimeoutMs;
    if (!force_silence && !stale) return false;

    g_active.store(false, std::memory_order_relaxed);
    g_want_lo.store(0.0f);
    g_want_hi.store(0.0f);
    g_want_lt.store(0.0f);
    g_want_rt.store(0.0f);
    g_host_lo.store(0.0f);
    g_host_hi.store(0.0f);
    g_host_lt.store(0.0f);
    g_host_rt.store(0.0f);
    g_sent_lo.store(0.0f);
    g_sent_hi.store(0.0f);
    g_sent_rt.store(0.0f);
    if (g_pad != nullptr) {
        const GamepadVibration zero{};
        (void)send_vibration(g_pad, zero);
        g_last_send_ms.store(now_ms, std::memory_order_relaxed);
    }
    return true;
}

void wgi_rumble_bridge_shutdown() noexcept {
    g_stopping.store(true, std::memory_order_release);
    g_active.store(false, std::memory_order_relaxed);
    if (g_put_vib_target != nullptr) MH_DisableHook(g_put_vib_target);
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
    if (g_inflight.load(std::memory_order_acquire) == 0u) {
        if (g_put_vib_target != nullptr) {
            MH_RemoveHook(g_put_vib_target);
            g_put_vib_target = nullptr;
        }
    } else {
        minhook_hooks_retained().store(true, std::memory_order_release);
    }
    g_hooked.store(false, std::memory_order_release);
    if (g_pad != nullptr) {
        __try {
            g_pad->Release();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            // Ignore COM faults during teardown.
        }
        g_pad = nullptr;
    }
    if (g_statics != nullptr) {
        __try {
            g_statics->Release();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            // Ignore COM faults during teardown.
        }
        g_statics = nullptr;
    }
    g_available.store(false, std::memory_order_release);
    g_initialized.store(false, std::memory_order_release);
}

}  // namespace mt::plugin
