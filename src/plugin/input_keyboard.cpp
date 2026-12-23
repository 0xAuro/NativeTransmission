#include "plugin/input_keyboard.hpp"

#include <windows.h>

#include <cstdint>

#include "core/keyboard.hpp"
#include "core/shared_state.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

vise_handle_t g_tick{};
KeyboardInput g_keys;
bool g_prev_focused = false;

// Whether the foreground window is one of this process's (the game's): keys
// pressed in another window are not ours.
bool game_has_focus() {
    HWND fg = GetForegroundWindow();
    if (fg == nullptr) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

bool held(std::uint8_t vk) { return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0; }

void VISE_CALL tick(void* /*user*/, double /*dt*/) {
    SharedState& s = shared();
    if (!s.input_ready.load(std::memory_order_acquire)) return;
    const KeyBindings k = config().keys;
    const bool focused = game_has_focus();
    const bool modifier_held =
        (GetAsyncKeyState(VK_MENU) & 0x8000) != 0 || (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    KeysDown down{};
    if (focused && !modifier_held) {
        down = {held(k.up), held(k.down), held(k.clutch), held(k.toggle), held(k.gauge)};
    }

    const std::uint64_t now = now_ms();
    const bool paused = s.is_paused(now);
    const bool driving = !paused && s.driving(now);
    const bool live_in_car = s.vehicle() == InVehicle::Yes && s.probe_fresh(now);
    const ShiftContext ctx{driving || live_in_car,
                           is_in_car(s.vehicle(), driving) && (driving || live_in_car),
                           s.manual.load(std::memory_order_relaxed), s.gauge_ready.load(std::memory_order_relaxed),
                           false, s.phone_open.load(std::memory_order_relaxed)};
    const ShiftOutput o = g_keys.update(down, ctx, now);
    // Ignore edge triggers on the exact focus-regain tick (e.g. returning from Alt+Tab)
    // and never fire keyboard bindings while Alt or Ctrl is held.
    const bool allow_edges = focused && g_prev_focused && !modifier_held;
    g_prev_focused = focused;
    if (allow_edges) {
        if (o.toggled) s.toggle();
        if (o.gauge_toggled) s.cycle_gauge_mode();
        if (o.park) s.park_req.store(true, std::memory_order_relaxed);
        if (o.shift != 0) s.pending.fetch_add(o.shift, std::memory_order_relaxed);
    }
    s.set_kb_clutch(o.clutch);
}

}  // namespace

void keyboard_install(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick)) return;
    g_keys = KeyboardInput{};
    g_prev_focused = false;
    if (const vise_status_t st = host->register_tick(host->ctx, &tick, nullptr, &g_tick); st != VISE_OK) {
        MT_WARN("keyboard: register_tick failed (%s); the shift keys do nothing", vise_status_name(st));
        g_tick = {};
    }
}

void keyboard_shutdown(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    g_tick = {};
    g_prev_focused = false;
    shared().set_kb_clutch(false);
}

}  // namespace mt::plugin
