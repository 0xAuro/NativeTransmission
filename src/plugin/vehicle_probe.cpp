#include "plugin/vehicle_probe.hpp"

#include <bit>
#include <cstdint>
#include <string_view>

#include "core/game_facts.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

using namespace mt::game;

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{};
bool g_natives_live = false;
InVehicle g_last = InVehicle::Unknown;
bool g_last_hidden = false;
bool g_brake_hold_active = false;
std::uint64_t g_brake_veh_lo = 0;
std::uint64_t g_brake_veh_hi = 0;

bool call(std::uint64_t hash, vise_native_ctx_v1& c) { return call_native(g_host, hash, c); }

// A ped is two 64-bit cells (lo, hi). False when the call failed.
bool ask_about_ped(std::uint64_t hash, std::uint64_t lo, std::uint64_t hi, bool& out) {
    vise_native_ctx_v1 c{};
    c.arg_count = 2;
    c.args[0] = lo;
    c.args[1] = hi;
    if (!call(hash, c) || c.return_count < 1) return false;
    out = static_cast<std::uint32_t>(c.returns[0]) != 0;
    return true;
}

// The ped's speed in m/s (it follows the car it sits in, S4); 0 when the call fails.
float ped_speed(std::uint64_t lo, std::uint64_t hi) {
    vise_native_ctx_v1 c{};
    c.arg_count = 2;
    c.args[0] = lo;
    c.args[1] = hi;
    if (!call(native::kGetEntitySpeed, c) || c.return_count < 1) return 0.0f;
    const float v = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0]));
    return v >= 0.0f && v < 1000.0f ? v : 0.0f;
}

// A native with no arguments that returns a bool; false when the call fails.
bool ask_flag(std::uint64_t hash, bool& out) {
    vise_native_ctx_v1 c{};
    if (!call(hash, c) || c.return_count < 1) return false;
    out = static_cast<std::uint32_t>(c.returns[0]) != 0;
    return true;
}

// Whether the game shows a loading screen or has faded the screen out. A call
// that fails counts as not hidden.
bool screen_hidden() {
    bool loading = false, faded = false;
    const bool l = ask_flag(native::kGetIsLoadingScreenActive, loading);
    const bool f = ask_flag(native::kIsScreenFadedOut, faded);
    static bool said = false;
    if ((!l || !f) && !said) {
        said = true;
        MT_WARN("vehicle probe: %s failed; the gauge may show over it",
                !l ? "GET_IS_LOADING_SCREEN_ACTIVE" : "IS_SCREEN_FADED_OUT");
    }
    return (l && loading) || (f && faded);
}

bool get_ped_vehicle(std::uint64_t ped_lo, std::uint64_t ped_hi, std::uint64_t& veh_lo, std::uint64_t& veh_hi) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = ped_lo;
    c.args[1] = ped_hi;
    c.args[2] = 0;  // current vehicle only
    if (!call(native::kGetVehiclePedIsIn, c) || c.return_count < 2) return false;
    veh_lo = c.returns[0];
    veh_hi = c.returns[1];
    return veh_lo != 0 || veh_hi != 0;
}

void set_vehicle_flag(std::uint64_t hash, std::uint64_t veh_lo, std::uint64_t veh_hi, bool on) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = on ? 1u : 0u;
    call(hash, c);
}

void release_brake_hold() {
    if (!g_brake_hold_active) return;
    if (g_brake_veh_lo != 0 || g_brake_veh_hi != 0) {
        set_vehicle_flag(native::kSetVehicleBrake, g_brake_veh_lo, g_brake_veh_hi, false);
        set_vehicle_flag(native::kSetVehicleBrakeLights, g_brake_veh_lo, g_brake_veh_hi, false);
    }
    g_brake_hold_active = false;
    g_brake_veh_lo = 0;
    g_brake_veh_hi = 0;
}

InVehicle probe() {
    vise_native_ctx_v1 c{};
    if (!call(native::kPlayerPedId, c) || c.return_count < 2) {
        release_brake_hold();
        return InVehicle::Unknown;
    }
    const std::uint64_t lo = c.returns[0], hi = c.returns[1];
    if (lo == 0 && hi == 0) {
        release_brake_hold();
        return InVehicle::Unknown;
    }
    const float speed = ped_speed(lo, hi);
    shared().road_speed.store(speed);
    bool sitting = false, on_foot = false;
    if (!ask_about_ped(native::kIsPedSittingInAnyVehicle, lo, hi, sitting) ||
        !ask_about_ped(native::kIsPedOnFoot, lo, hi, on_foot)) {
        release_brake_hold();
        return InVehicle::Unknown;
    }
    const InVehicle in_veh = in_vehicle_from(sitting, on_foot);

    // While stopped in manual mode and holding LT (brake), SDL3 suppresses LT so the game
    // does not enter reverse mode. Hold the brakes and brake lights on natively instead.
    SharedState& s = shared();
    const bool want_brake_hold =
        in_veh == InVehicle::Yes && s.input_ready.load(std::memory_order_relaxed) &&
        s.manual.load(std::memory_order_relaxed) && s.driving(now_ms()) &&
        s.lt.load() > 0.05f && s.rt.load() < 0.05f && speed <= kStoppedSpeedMs;
    if (want_brake_hold) {
        std::uint64_t veh_lo = 0, veh_hi = 0;
        if (get_ped_vehicle(lo, hi, veh_lo, veh_hi)) {
            g_brake_veh_lo = veh_lo;
            g_brake_veh_hi = veh_hi;
            g_brake_hold_active = true;
            set_vehicle_flag(native::kSetVehicleBrake, veh_lo, veh_hi, true);
            set_vehicle_flag(native::kSetVehicleBrakeLights, veh_lo, veh_hi, true);
        }
    } else {
        release_brake_hold();
    }
    return in_veh;
}

void VISE_CALL tick(void* /*user*/, double /*dt*/) {
    if (!g_natives_live) {
        // The script thread hook may come up after init: wait for it.
        int32_t live = 0;
        if (g_host->query_capability(g_host->ctx, sv("natives"), &live) != VISE_OK || !live)
            return;
        g_natives_live = true;
        MT_INFO("vehicle probe: natives live");
    }
    const bool hidden = screen_hidden();
    shared().screen_hidden.store(hidden, std::memory_order_relaxed);
    if (hidden != g_last_hidden) {
        if (config().log) MT_INFO("screen hidden (loading or faded out): %s", hidden ? "yes" : "no");
        g_last_hidden = hidden;
    }
    const InVehicle now = probe();
    shared().in_vehicle.store(static_cast<std::int8_t>(now), std::memory_order_relaxed);
    if (now != g_last) {
        if (config().log)
            MT_INFO("in a vehicle: %s", now == InVehicle::Yes ? "yes" : now == InVehicle::No ? "no" : "unknown");
        g_last = now;
    }
}

}  // namespace

void vehicle_probe_install(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick)) return;
    if (host->invoke_native == nullptr) {
        MT_WARN("vehicle probe: host can't call natives; finding the car from the throttle alone");
        return;
    }
    g_host = host;
    g_natives_live = false;
    g_last = InVehicle::Unknown;
    if (const vise_status_t st = host->register_tick(host->ctx, &tick, nullptr, &g_tick); st != VISE_OK) {
        MT_WARN("vehicle probe: register_tick failed (%s); finding the car from the throttle alone",
                vise_status_name(st));
        g_host = nullptr;
        return;
    }
    // Hidden until the probe can ask the game (the game loads before its scripts run).
    shared().screen_hidden.store(true, std::memory_order_relaxed);
    g_last_hidden = true;
}

void vehicle_probe_shutdown(const vise_host_api_v1* host) {
    release_brake_hold();
    if (vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    g_tick = {};
    g_host = nullptr;
    shared().in_vehicle.store(static_cast<std::int8_t>(InVehicle::Unknown), std::memory_order_relaxed);
    shared().screen_hidden.store(false, std::memory_order_relaxed);
}

}  // namespace mt::plugin
