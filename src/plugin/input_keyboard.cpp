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
    const KeyBindings& k = config().keys;
    KeysDown down{};
    if (game_has_focus()) down = {held(k.up), held(k.down), held(k.clutch), held(k.toggle), held(k.gauge)};

    const std::uint64_t now = now_ms();
    const bool driving = s.driving(now);
    const ShiftContext ctx{driving, is_in_car(s.vehicle(), driving), s.manual.load(std::memory_order_relaxed),
                           s.gauge_ready.load(std::memory_order_relaxed)};
    const ShiftOutput o = g_keys.update(down, ctx);
    if (o.toggled) s.toggle();
    if (o.gauge_toggled) s.cycle_gauge_mode();
    if (o.shift != 0) s.pending.fetch_add(o.shift, std::memory_order_relaxed);
    static bool prev_clutch = false;
    if (o.clutch != prev_clutch || config().input == InputMode::Keyboard) {
        s.clutch.store(o.clutch, std::memory_order_relaxed);
        prev_clutch = o.clutch;
    }
}

}  // namespace

void keyboard_install(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick)) return;
    g_keys = KeyboardInput{};
    if (const vise_status_t st = host->register_tick(host->ctx, &tick, nullptr, &g_tick); st != VISE_OK) {
        MT_WARN("keyboard: register_tick failed (%s); the shift keys do nothing", vise_status_name(st));
        g_tick = {};
    }
}

void keyboard_shutdown(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    g_tick = {};
    shared().clutch.store(false, std::memory_order_relaxed);
}

}  // namespace mt::plugin
