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

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{};
KeyboardInput g_keys;
SoftThrottleState g_soft_throttle;
PlaneThrottleHold g_plane_hold;
bool g_prev_focused = false;
std::uint64_t g_refocus_until_ms = 0;
bool g_prev_plane_toggle = false;
bool g_prev_plane_up = false;
bool g_prev_plane_down = false;

bool is_bound_vk(const KeyBindings& k, std::uint8_t vk) {
    return vk != 0 && (k.up == vk || k.down == vk || k.clutch == vk || k.toggle == vk || k.gauge == vk || k.park == vk);
}

bool vise_menu_open() {
    return host_is_menu_open(g_host);
}

// Whether the game window (or an external click-through overlay over it) owns focus.
bool game_has_focus() {
    return game_input_focus_allowed();
}

bool held(std::uint8_t vk) {
    return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
}

void update_plane_hold(SharedState& s, const KeyBindings& k, bool allow_edges, bool focused, bool modifier_held,
                       bool paused, std::uint64_t now) {
    const bool in_plane = s.in_plane.load(std::memory_order_relaxed);
    const bool enabled = s.live_plane_throttle_hold.load(std::memory_order_relaxed);
    if (!enabled || !in_plane) {
        g_plane_hold.reset();
        g_prev_plane_toggle = false;
        g_prev_plane_up = false;
        g_prev_plane_down = false;
        s.plane_hold_active.store(false, std::memory_order_relaxed);
        s.plane_hold_level.store(0.0f);
        s.plane_toggle_req.store(false, std::memory_order_relaxed);
        s.plane_step_req.store(0, std::memory_order_relaxed);
        return;
    }
    if (paused) return;

    const bool kb_tog = allow_edges && held(k.toggle);
    const bool kb_up = allow_edges && held(k.up);
    const bool kb_dn = allow_edges && held(k.down);
    const bool toggle_edge =
        (kb_tog && !g_prev_plane_toggle) || s.plane_toggle_req.exchange(false, std::memory_order_relaxed);
    std::int32_t step_delta = s.plane_step_req.exchange(0, std::memory_order_relaxed);
    if (kb_up && !g_prev_plane_up) step_delta += 1;
    if (kb_dn && !g_prev_plane_down) step_delta -= 1;
    g_prev_plane_toggle = kb_tog;
    g_prev_plane_up = kb_up;
    g_prev_plane_down = kb_dn;

    const bool kb_gas = focused && !modifier_held && held('W');
    const bool kb_brk = focused && !modifier_held && held('S');
    const bool throttle_pressed = kb_gas || s.rt.load() > 0.35f;
    const bool brake_pressed = kb_brk || s.lt.load() > 0.35f;

    const PlaneThrottleOutput po = g_plane_hold.step(
        true, true, toggle_edge, step_delta, s.live_plane_throttle_preset.load(), throttle_pressed, brake_pressed, now);
    s.plane_hold_active.store(po.active, std::memory_order_relaxed);
    s.plane_hold_level.store(po.throttle_floor);
}

void VISE_CALL tick(void* /*user*/, double /*dt*/) {
    SharedState& s = shared();
    if (!s.input_ready.load(std::memory_order_acquire)) return;
    const auto mode = static_cast<InputMode>(s.live_input_mode.load(std::memory_order_relaxed));
    const bool kb_enabled = mode == InputMode::Keyboard || mode == InputMode::Auto;
    if (!kb_enabled) {
        g_prev_focused = false;
        g_refocus_until_ms = 0;
        g_soft_throttle.reset();
        s.kb_gas.store(0.0f);
        s.kb_brake.store(0.0f);
        s.kb_soft_active.store(false, std::memory_order_relaxed);
        s.kb_throttle_cap.store(1.0f);
        s.set_kb_clutch(false);
        // Still step plane hold for gamepad toggle/step requests when in Gamepad-only mode.
        const std::uint64_t now = now_ms();
        const bool paused = s.is_paused(now) || s.pause_menu_open.load(std::memory_order_relaxed) || vise_menu_open();
        update_plane_hold(s, KeyBindings{}, false, false, false, paused, now);
        return;
    }
    static std::uint32_t seen_gen = 0;
    static KeyBindings cached_keys{};
    const std::uint32_t gen = s.config_gen.load(std::memory_order_acquire);
    if (gen != seen_gen) {
        cached_keys = config().keys;
        seen_gen = gen;
    }
    const KeyBindings& k = cached_keys;
    const bool overlay_open = vise_menu_open();
    const bool focused = game_has_focus() && !overlay_open;
    const bool modifier_held =
        (GetAsyncKeyState(VK_MENU) & 0x8000) != 0 || (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool phone_active = s.phone_open.load(std::memory_order_relaxed);
    KeysDown down{};
    if (focused && !modifier_held) {
        auto key_ok = [phone_active](std::uint8_t vk) {
            return (!phone_active || !is_phone_conflicting_vk(vk)) && held(vk);
        };
        down = {key_ok(k.up), key_ok(k.down), key_ok(k.clutch), key_ok(k.toggle), key_ok(k.gauge), key_ok(k.park)};
    }

    const std::uint64_t now = now_ms();
    const bool paused = s.is_paused(now) || s.pause_menu_open.load(std::memory_order_relaxed) || overlay_open;
    const bool driving = !paused && s.driving(now);
    const bool live_in_car = !paused && s.vehicle() == InVehicle::Yes && s.probe_fresh(now);
    // Allow non-conflicting keyboard shift bindings (e.g. PgUp/PgDn, Mouse4/Mouse5, brackets)
    // to keep shifting during phone calls; phone-conflicting keys are filtered above via key_ok().
    const bool suppressed = s.in_struggle.load(std::memory_order_relaxed) ||
                            s.in_service_menu.load(std::memory_order_relaxed) ||
                            !s.is_driver.load(std::memory_order_relaxed);
    const bool controlled_mode =
        s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto;
    const bool shift_active = controlled_mode;
    const bool temp_manual =
        s.current_drive_mode() == DriveMode::Stock && s.live_auto_temp_manual.load(std::memory_order_relaxed);
    const ShiftContext ctx{driving || live_in_car,
                           is_in_car(s.vehicle(), driving) && (driving || live_in_car),
                           shift_active,
                           s.gauge_ready.load(std::memory_order_relaxed),
                           false,
                           suppressed,
                           temp_manual};
    const ShiftOutput o = g_keys.update(down, ctx, now);
    // Ignore edge triggers during a 250 ms focus-regain grace window (e.g. clicking back into
    // the game window or returning from Alt+Tab) and clear any stale pending shifts while unfocused
    // or paused so refocusing never fires a phantom shift-down into Neutral.
    if (focused && !g_prev_focused) {
        g_refocus_until_ms = now + 250u;
    }
    if (!focused || paused) {
        s.pending.store(0, std::memory_order_relaxed);
    }
    const bool allow_edges = focused && g_prev_focused && (now >= g_refocus_until_ms) && !modifier_held && !suppressed;
    g_prev_focused = focused;

    // Publish live keyboard gas (W) and brake (S) so gearbox_hook, vehicle_probe, assists,
    // exhaust, stall restart, and HUD pedal bars respond identically to keyboard and gamepad.
    const bool kb_drive_active = focused && !modifier_held && !paused && !suppressed &&
                                 (driving || live_in_car || s.in_plane.load(std::memory_order_relaxed));
    const bool kb_w_held = kb_drive_active && !is_bound_vk(k, 'W') && held('W');
    const bool kb_s_held = kb_drive_active && !is_bound_vk(k, 'S') && held('S');
    s.kb_gas.store(kb_w_held ? 1.0f : 0.0f);
    s.kb_brake.store(kb_s_held ? 1.0f : 0.0f);

    // Opt-in keyboard soft throttle (Manual & Real Auto only; Native Auto stays stock):
    // single W hold caps gas; double-tap or quick lift-and-repress W gives 100%.
    const bool soft_en = controlled_mode && s.live_kb_soft_throttle.load(std::memory_order_relaxed) &&
                         (driving || live_in_car) && !suppressed;
    const bool w_down = soft_en && kb_w_held;
    const float soft_cap = g_soft_throttle.step(soft_en, w_down, s.live_kb_soft_throttle_cap.load(), now);
    const bool soft_active = soft_en && soft_cap < 0.99f;
    s.kb_soft_active.store(soft_active, std::memory_order_relaxed);
    s.kb_throttle_cap.store(soft_active ? soft_cap : 1.0f);

    // Opt-in plane throttle hold (runs only while piloting a plane; car gauge stays off).
    update_plane_hold(s, k, allow_edges, focused, modifier_held, paused, now);

    static bool prev_n = false, prev_l = false, prev_k = false;
    const bool raw_n = !is_bound_vk(k, 'N') && held('N');
    const bool raw_l = !is_bound_vk(k, 'L') && held('L');
    const bool raw_k = !is_bound_vk(k, 'K') && held('K');
    const bool n_down = allow_edges && raw_n;
    const bool l_down = allow_edges && raw_l;
    const bool k_down = allow_edges && raw_k;
    if (allow_edges) {
        if (o.toggled) s.toggle();
        if (o.gauge_toggled) s.cycle_gauge_mode();
        if (o.park) s.park_req.store(true, std::memory_order_relaxed);
        if (o.park_toggle &&
            (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto)) {
            if (s.parked.load(std::memory_order_relaxed)) {
                s.unpark_req.store(true, std::memory_order_relaxed);
            } else {
                s.park_req.store(true, std::memory_order_relaxed);
            }
        }
        if (o.shift != 0) s.pending.fetch_add(o.shift, std::memory_order_relaxed);
        if ((driving || live_in_car) && s.manual.load(std::memory_order_relaxed) && n_down && !prev_n) {
            const bool next_n = !s.neutral_gear.load(std::memory_order_relaxed);
            s.neutral_gear.store(next_n, std::memory_order_relaxed);
            if (next_n) s.parked.store(false, std::memory_order_relaxed);
        }
        const auto truck_mode = static_cast<TruckMode>(s.live_truck_range_splitter.load(std::memory_order_relaxed));
        const bool truck_on = (truck_mode == TruckMode::Always) ||
                              (truck_mode == TruckMode::Auto && s.is_heavy_truck.load(std::memory_order_relaxed));
        if ((driving || live_in_car) && truck_on) {
            if (l_down && !prev_l) {
                s.truck_low_range.store(!s.truck_low_range.load(std::memory_order_relaxed), std::memory_order_relaxed);
            }
            if (k_down && !prev_k) {
                s.truck_split_hi.store(!s.truck_split_hi.load(std::memory_order_relaxed), std::memory_order_relaxed);
            }
        }
    }
    prev_n = allow_edges ? n_down : raw_n;
    prev_l = allow_edges ? l_down : raw_l;
    prev_k = allow_edges ? k_down : raw_k;
    s.set_kb_clutch(o.clutch);
}

}  // namespace

void keyboard_install(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick) || host == nullptr || host->register_tick == nullptr) return;
    g_host = host;
    g_keys = KeyboardInput{};
    g_soft_throttle.reset();
    g_plane_hold.reset();
    g_prev_focused = false;
    g_refocus_until_ms = 0;
    g_prev_plane_toggle = false;
    g_prev_plane_up = false;
    g_prev_plane_down = false;
    if (const vise_status_t st = host->register_tick(host->ctx, &tick, nullptr, &g_tick); st != VISE_OK) {
        MT_WARN("keyboard: register_tick failed (%s); the shift keys do nothing", vise_status_name(st));
        g_tick = {};
        g_host = nullptr;
    }
}

void keyboard_shutdown(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick) && host != nullptr && host->unregister_tick != nullptr) {
        host->unregister_tick(host->ctx, g_tick);
    }
    g_tick = {};
    g_host = nullptr;
    g_prev_focused = false;
    g_refocus_until_ms = 0;
    g_soft_throttle.reset();
    g_plane_hold.reset();
    shared().kb_gas.store(0.0f);
    shared().kb_brake.store(0.0f);
    shared().kb_soft_active.store(false, std::memory_order_relaxed);
    shared().kb_throttle_cap.store(1.0f);
    shared().plane_hold_active.store(false, std::memory_order_relaxed);
    shared().plane_hold_level.store(0.0f);
    shared().set_kb_clutch(false);
}

}  // namespace mt::plugin
