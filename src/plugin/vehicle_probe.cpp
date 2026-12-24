#include "plugin/vehicle_probe.hpp"

#include <algorithm>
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
int g_exit_ticks = 0;
bool g_last_hidden = false;
bool g_last_phone_open = false;
bool g_brake_hold_active = false;
bool g_handbrake_active = false;
bool g_auto_brake_lights_active = false;
std::uint64_t g_brake_veh_lo = 0;
std::uint64_t g_brake_veh_hi = 0;
std::uint64_t g_cached_veh_lo = 0;
std::uint64_t g_cached_veh_hi = 0;
bool g_cached_veh_is_land = true;
std::uint64_t g_last_veh_lo = 0;
std::uint64_t g_last_veh_hi = 0;
float g_redline_sec = 0.0f;
float g_accum_damage_hp = 0.0f;
float g_stall_sec = 0.0f;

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

bool ask_model_flag(std::uint64_t hash, std::uint32_t model_hash) {
    vise_native_ctx_v1 c{};
    c.arg_count = 1;
    c.args[0] = model_hash;
    if (!call(hash, c) || c.return_count < 1) return false;
    return static_cast<std::uint32_t>(c.returns[0]) != 0;
}

bool is_land_vehicle(std::uint64_t ped_lo, std::uint64_t ped_hi, std::uint64_t veh_lo, std::uint64_t veh_hi) {
    if (veh_lo == g_cached_veh_lo && veh_hi == g_cached_veh_hi) {
        return g_cached_veh_is_land;
    }
    bool in_boat = false;
    ask_about_ped(native::kIsPedInAnyBoat, ped_lo, ped_hi, in_boat);

    bool land = !in_boat;
    bool is_boat = false, is_jetski = false, is_heli = false, is_plane = false, is_train = false;
    std::uint32_t model = 0;
    std::int32_t vclass = -1;
    if (land) {
        vise_native_ctx_v1 c{};
        c.arg_count = 2;
        c.args[0] = veh_lo;
        c.args[1] = veh_hi;
        if (call(native::kGetEntityModel, c) && c.return_count >= 1) {
            model = static_cast<std::uint32_t>(c.returns[0]);
            if (model != 0) {
                is_boat = ask_model_flag(native::kIsThisModelABoat, model);
                is_jetski = ask_model_flag(native::kIsThisModelAJetski, model);
                is_heli = ask_model_flag(native::kIsThisModelAHeli, model);
                is_plane = ask_model_flag(native::kIsThisModelAPlane, model);
                is_train = ask_model_flag(native::kIsThisModelATrain, model);
                if (is_boat || is_jetski || is_heli || is_plane || is_train) land = false;
            }
        }
        vise_native_ctx_v1 cc{};
        cc.arg_count = 2;
        cc.args[0] = veh_lo;
        cc.args[1] = veh_hi;
        if (call(native::kGetVehicleClass, cc) && cc.return_count >= 1) {
            vclass = static_cast<std::int32_t>(static_cast<std::uint32_t>(cc.returns[0]));
            // Title vehicle classes: 14 Boats, 15 Helicopters, 16 Planes, 21 Trains.
            if (vclass == 14 || vclass == 15 || vclass == 16 || vclass == 21) land = false;
        }
    }
    if (shared().live_log.load(std::memory_order_relaxed)) {
        MT_INFO("vehicle probe: model=0x%08X class=%d land=%d (in_boat=%d boat=%d jetski=%d heli=%d plane=%d train=%d)",
                model, vclass, land ? 1 : 0, in_boat ? 1 : 0, is_boat ? 1 : 0, is_jetski ? 1 : 0, is_heli ? 1 : 0,
                is_plane ? 1 : 0, is_train ? 1 : 0);
    }
    g_cached_veh_lo = veh_lo;
    g_cached_veh_hi = veh_hi;
    g_cached_veh_is_land = land;
    return land;
}

void set_vehicle_flag(std::uint64_t hash, std::uint64_t veh_lo, std::uint64_t veh_hi, bool on) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = on ? 1u : 0u;
    call(hash, c);
}

void set_vehicle_brake_amount(std::uint64_t veh_lo, std::uint64_t veh_hi, float amount) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = std::bit_cast<std::uint32_t>(amount);
    call(native::kSetVehicleBrake, c);
}

bool get_vehicle_engine_health(std::uint64_t veh_lo, std::uint64_t veh_hi, float& out) {
    vise_native_ctx_v1 c{};
    c.arg_count = 2;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    if (!call(native::kGetVehicleEngineHealth, c) || c.return_count < 1) return false;
    out = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0]));
    return out >= 0.0f && out <= 1.5f;
}

void set_vehicle_engine_health(std::uint64_t veh_lo, std::uint64_t veh_hi, float target_hp) {
    // Title build 1.0.2.1 SET_VEHICLE_ENGINE_HEALTH internally scales (1.0 - arg) by 5x
    // when writing the ECS engine damage component, while GET_VEHICLE_ENGINE_HEALTH reads
    // back the resulting [0.0..1.0] health. Compensate so target_hp applies linearly.
    const float clamped = std::clamp(target_hp, 0.0f, 1.0f);
    const float compensated = 1.0f - (1.0f - clamped) / 5.0f;
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = std::bit_cast<std::uint32_t>(compensated);
    call(native::kSetVehicleEngineHealth, c);
}

bool get_vehicle_engine_running(std::uint64_t veh_lo, std::uint64_t veh_hi) {
    vise_native_ctx_v1 c{};
    c.arg_count = 2;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    // Default to true if the native call fails so we never block driving on a missing native.
    if (!call(native::kGetIsVehicleEngineRunning, c) || c.return_count < 1) return true;
    return static_cast<std::uint32_t>(c.returns[0]) != 0;
}

void set_vehicle_engine_on(std::uint64_t veh_lo, std::uint64_t veh_hi, bool on, bool instantly, bool no_auto_start) {
    vise_native_ctx_v1 c{};
    c.arg_count = 5;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = on ? 1u : 0u;
    c.args[3] = instantly ? 1u : 0u;
    c.args[4] = no_auto_start ? 1u : 0u;
    call(native::kSetVehicleEngineOn, c);
}

bool is_ped_armed(std::uint64_t ped_lo, std::uint64_t ped_hi) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = ped_lo;
    c.args[1] = ped_hi;
    c.args[2] = 6u;  // firearms + projectiles (drive-by weapons, ignores fists/melee)
    if (!call(native::kIsPedArmed, c) || c.return_count < 1) return false;
    return static_cast<std::uint32_t>(c.returns[0]) != 0;
}

bool is_ped_using_phone(std::uint64_t ped_lo, std::uint64_t ped_hi) {
    bool active = false;
    if (ask_about_ped(native::kIsPedMobilePhoneActive, ped_lo, ped_hi, active) && active) {
        return true;
    }
    bool cell_cam = false;
    if (ask_about_ped(native::kIsCellCamActiveForPed, ped_lo, ped_hi, cell_cam) && cell_cam) {
        return true;
    }
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = ped_lo;
    c.args[1] = ped_hi;
    c.args[2] = 0u;
    if (call(native::kIsPedRunningMobilePhoneTask, c) && c.return_count >= 1 &&
        static_cast<std::uint32_t>(c.returns[0]) != 0) {
        return true;
    }
    return false;
}

void release_brake_hold() {
    if (!g_brake_hold_active && !g_handbrake_active && !g_auto_brake_lights_active) return;
    if (g_brake_veh_lo != 0 || g_brake_veh_hi != 0) {
        if (g_brake_hold_active) {
            set_vehicle_brake_amount(g_brake_veh_lo, g_brake_veh_hi, 0.0f);
        }
        set_vehicle_flag(native::kSetVehicleBrakeLights, g_brake_veh_lo, g_brake_veh_hi, false);
        if (g_handbrake_active) {
            set_vehicle_flag(native::kSetVehicleHandbrake, g_brake_veh_lo, g_brake_veh_hi, false);
        }
    }
    g_brake_hold_active = false;
    g_handbrake_active = false;
    g_auto_brake_lights_active = false;
    g_brake_veh_lo = 0;
    g_brake_veh_hi = 0;
}

InVehicle probe(double dt) {
    auto clear_vehicle_probe_state = [] {
        release_brake_hold();
        g_cached_veh_lo = 0;
        g_cached_veh_hi = 0;
        g_cached_veh_is_land = true;
        g_redline_sec = 0.0f;
        g_accum_damage_hp = 0.0f;
    };
    auto absorb_transient_exit = []() -> bool {
        if (g_last == InVehicle::Yes && ++g_exit_ticks < 3) {
            return true;
        }
        return false;
    };

    vise_native_ctx_v1 c{};
    if (!call(native::kPlayerPedId, c) || c.return_count < 2) {
        if (absorb_transient_exit()) return InVehicle::Yes;
        clear_vehicle_probe_state();
        return InVehicle::Unknown;
    }
    const std::uint64_t lo = c.returns[0], hi = c.returns[1];
    if (lo == 0 && hi == 0) {
        if (absorb_transient_exit()) return InVehicle::Yes;
        clear_vehicle_probe_state();
        return InVehicle::Unknown;
    }
    const float speed = ped_speed(lo, hi);
    shared().road_speed.store(speed);
    bool sitting = false, on_foot = false;
    if (!ask_about_ped(native::kIsPedSittingInAnyVehicle, lo, hi, sitting) ||
        !ask_about_ped(native::kIsPedOnFoot, lo, hi, on_foot)) {
        if (absorb_transient_exit()) return InVehicle::Yes;
        clear_vehicle_probe_state();
        return InVehicle::Unknown;
    }
    InVehicle in_veh = in_vehicle_from(sitting, on_foot);

    // Exclude boats, helicopters, planes, and trains so the tachometer HUD, camera-menu
    // toggle prompt, and manual transmission stay completely out of the way on non-land vehicles.
    std::uint64_t veh_lo = 0, veh_hi = 0;
    bool has_veh = false;
    if (in_veh == InVehicle::Yes && get_ped_vehicle(lo, hi, veh_lo, veh_hi)) {
        has_veh = true;
        if (!is_land_vehicle(lo, hi, veh_lo, veh_hi)) {
            in_veh = InVehicle::No;
            has_veh = false;
        }
    }

    // Debounce Yes -> No (and 1-2 tick missing-vehicle glitches) BEFORE mutating any
    // vehicle/stall/engine/brake-hold state so transient native hiccups never clear stalls,
    // release hill brake-hold, reset veh_engine_was_on, or drop queued shift wear.
    if (in_veh == InVehicle::Yes && has_veh) {
        g_exit_ticks = 0;
    } else if (absorb_transient_exit()) {
        return InVehicle::Yes;
    } else if (in_veh == InVehicle::No) {
        g_cached_veh_lo = 0;
        g_cached_veh_hi = 0;
        g_cached_veh_is_land = true;
    }

    // While in Park (P) or stopped in manual mode holding LT (brake), SDL3 suppresses LT so the
    // game does not enter reverse mode. Hold the brakes natively; light brake lights only when LT
    // is actually pressed. Use speed hysteresis on stopped brake-hold so it never flickers at 0.5 m/s.
    SharedState& s = shared();
    bool engine_on = true;
    if (in_veh == InVehicle::Yes && has_veh) {
        if ((g_last_veh_lo != 0 || g_last_veh_hi != 0) &&
            (veh_lo != g_last_veh_lo || veh_hi != g_last_veh_hi)) {
            s.player.store(0, std::memory_order_relaxed);
            s.player_seen_ms.store(0, std::memory_order_relaxed);
            s.veh_engine_was_on.store(false, std::memory_order_relaxed);
            s.player_reset_seq.fetch_add(1, std::memory_order_relaxed);
        }
        g_last_veh_lo = veh_lo;
        g_last_veh_hi = veh_hi;
        engine_on = get_vehicle_engine_running(veh_lo, veh_hi);
        s.engine_running.store(engine_on, std::memory_order_relaxed);
        if (engine_on) {
            s.veh_engine_was_on.store(true, std::memory_order_relaxed);
        } else if (!s.veh_engine_was_on.load(std::memory_order_relaxed) &&
                   s.manual.load(std::memory_order_relaxed) &&
                   !s.stalled.load(std::memory_order_relaxed)) {
            // Only auto-park when entering a turned-off car (before the engine has run
            // in this vehicle). Stalls or manually turning the engine off while seated
            // keep the current gear until the player exits the vehicle.
            s.parked.store(true, std::memory_order_relaxed);
            s.gear.store(-2, std::memory_order_relaxed);
            s.rpm.store(0.0f);
        }
    } else if (in_veh == InVehicle::No) {
        g_last_veh_lo = 0;
        g_last_veh_hi = 0;
        engine_on = false;
        s.engine_running.store(false, std::memory_order_relaxed);
        s.veh_engine_was_on.store(false, std::memory_order_relaxed);
    }

    const bool driving_now = s.driving(now_ms());
    const bool manual_in_car =
        in_veh == InVehicle::Yes && s.input_ready.load(std::memory_order_relaxed) &&
        s.manual.load(std::memory_order_relaxed);
    const bool manual_driving = manual_in_car && driving_now;
    if (manual_in_car && !manual_driving && (engine_on || s.stalled.load(std::memory_order_relaxed))) {
        s.step_pre_drive_shift(speed);
    }
    s.ped_armed.store(in_veh == InVehicle::Yes && is_ped_armed(lo, hi), std::memory_order_relaxed);
    const bool phone_open = in_veh == InVehicle::Yes && is_ped_using_phone(lo, hi);
    s.phone_open.store(phone_open, std::memory_order_relaxed);
    if (phone_open != g_last_phone_open) {
        if (s.live_log.load(std::memory_order_relaxed)) {
            MT_INFO("vehicle probe: phone open: %s", phone_open ? "yes" : "no");
        }
        g_last_phone_open = phone_open;
    }
    const bool parked = manual_in_car && s.parked.load(std::memory_order_relaxed);
    const bool lt_held = s.lt.load() > kBrakeCancelNorm;
    const bool rt_held = s.rt.load() >= 0.05f;
    const bool brake_only = lt_held && !rt_held;
    const float stop_thresh = g_brake_hold_active ? 1.5f : (kStoppedSpeedMs + 0.1f);
    const bool want_stopped_brake = manual_driving && brake_only && speed <= stop_thresh;

    const bool dmg_enabled = s.live_engine_damage.load(std::memory_order_relaxed);
    const bool stall_enabled = s.live_stall_engine.load(std::memory_order_relaxed);
    has_veh = has_veh && (in_veh == InVehicle::Yes || s.stalled.load(std::memory_order_relaxed));

    const bool want_auto_brake_lights =
        has_veh && should_hold_auto_brake_lights(
                       s.live_auto_brake_lights.load(std::memory_order_relaxed),
                       in_veh == InVehicle::Yes,
                       s.manual.load(std::memory_order_relaxed),
                       engine_on,
                       g_auto_brake_lights_active,
                       speed,
                       s.rt.load(),
                       s.lt.load(),
                       driving_now ? s.engine_throttle.load() : 0.0f);

    // In Park, use SET_VEHICLE_HANDBRAKE only (never foot brake) so revving never triggers
    // the game's burnout controller and residual torque never creeps the car forward.
    // In automatic mode while fully stopped with the engine running, keep brake lights lit
    // to simulate holding the foot brake at a stop.
    if ((parked || want_stopped_brake) && has_veh) {
        if ((g_brake_hold_active || g_handbrake_active || g_auto_brake_lights_active) &&
            (g_brake_veh_lo != veh_lo || g_brake_veh_hi != veh_hi)) {
            release_brake_hold();
        }
        g_brake_veh_lo = veh_lo;
        g_brake_veh_hi = veh_hi;
        if (g_auto_brake_lights_active) {
            g_auto_brake_lights_active = false;
            set_vehicle_flag(native::kSetVehicleBrakeLights, veh_lo, veh_hi, false);
        }
        if (want_stopped_brake && !parked) {
            g_brake_hold_active = true;
            set_vehicle_brake_amount(veh_lo, veh_hi, 1.0f);
        } else if (g_brake_hold_active) {
            g_brake_hold_active = false;
            set_vehicle_brake_amount(veh_lo, veh_hi, 0.0f);
        }
        set_vehicle_flag(native::kSetVehicleBrakeLights, veh_lo, veh_hi, lt_held);
        if (parked) {
            g_handbrake_active = true;
            set_vehicle_flag(native::kSetVehicleHandbrake, veh_lo, veh_hi, true);
        } else if (g_handbrake_active) {
            g_handbrake_active = false;
            set_vehicle_flag(native::kSetVehicleHandbrake, veh_lo, veh_hi, false);
        }
    } else if (want_auto_brake_lights) {
        if ((g_brake_hold_active || g_handbrake_active || g_auto_brake_lights_active) &&
            (g_brake_veh_lo != veh_lo || g_brake_veh_hi != veh_hi)) {
            release_brake_hold();
        }
        g_brake_veh_lo = veh_lo;
        g_brake_veh_hi = veh_hi;
        if (g_brake_hold_active) {
            g_brake_hold_active = false;
            set_vehicle_brake_amount(veh_lo, veh_hi, 0.0f);
        }
        if (g_handbrake_active) {
            g_handbrake_active = false;
            set_vehicle_flag(native::kSetVehicleHandbrake, veh_lo, veh_hi, false);
        }
        g_auto_brake_lights_active = true;
        set_vehicle_flag(native::kSetVehicleBrakeLights, veh_lo, veh_hi, true);
    } else {
        release_brake_hold();
    }

    // Light engine wear from sustained redlining and bad downshifts (manual mode only).
    // Title build 1.0.2.1 GET/SET_VEHICLE_ENGINE_HEALTH uses normalized [0.0..1.0].
    if (manual_driving && dmg_enabled && has_veh) {
        const std::uint32_t shift_u = s.pending_shift_damage_mhp.exchange(0, std::memory_order_relaxed);
        const float dt_f = dt > 0.0 && dt < 0.5 ? static_cast<float>(dt) : 0.0f;
        g_accum_damage_hp += compute_redline_damage_hp(true, s.live_engine_damage_scale.load(), s.rpm.load(),
                                                       s.top_rpm.load(), dt_f, g_redline_sec);
        g_accum_damage_hp += static_cast<float>(shift_u) * 1e-6f;
        if (g_accum_damage_hp >= 0.001f) {
            float hp = 0.0f;
            if (get_vehicle_engine_health(veh_lo, veh_hi, hp)) {
                const float next_hp = apply_engine_damage_floor(hp, g_accum_damage_hp);
                if (next_hp < hp) {
                    set_vehicle_engine_health(veh_lo, veh_hi, next_hp);
                    static bool logged_once = false;
                    if (!logged_once || s.live_log.load(std::memory_order_relaxed)) {
                        logged_once = true;
                        MT_INFO("engine wear: %.1f%% -> %.1f%% (-%.1f%%)", static_cast<double>(hp * 100.0f),
                                static_cast<double>(next_hp * 100.0f), static_cast<double>((hp - next_hp) * 100.0f));
                    }
                }
            }
            g_accum_damage_hp = 0.0f;
        }
    } else {
        if (!manual_in_car || !dmg_enabled) {
            s.pending_shift_damage_mhp.store(0, std::memory_order_relaxed);
        }
        g_redline_sec = 0.0f;
        g_accum_damage_hp = 0.0f;
    }

    // Opt-in engine stall & restart in manual mode. Keep the stall branch active via
    // manual_in_car while stalled so a stopped engine (stale player_seen_ms) never
    // falls into the else branch and auto-restarts the engine behind the player's back.
    const bool stall_active = manual_in_car && stall_enabled && has_veh &&
                              (manual_driving || s.stalled.load(std::memory_order_relaxed));
    if (stall_active) {
        const float dt_f = dt > 0.0 && dt < 0.5 ? static_cast<float>(dt) : 0.0f;
        const bool was_stalled = s.stalled.load(std::memory_order_relaxed);
        const std::int32_t gear = s.gear.load(std::memory_order_relaxed);
        const StallStep step = step_stall_state(was_stalled, g_stall_sec, engine_on, manual_driving,
                                                parked, s.clutch.load(std::memory_order_relaxed), gear,
                                                speed, s.rt.load(), dt_f);
        s.stalled.store(step.stalled, std::memory_order_relaxed);
        g_stall_sec = step.stall_sec;
        if (step.cmd == EngineCmd::Restart) {
            set_vehicle_engine_on(veh_lo, veh_hi, true, false, false);
            if (s.live_log.load(std::memory_order_relaxed)) MT_INFO("engine restarted");
        } else if (step.cmd == EngineCmd::KeepOff) {
            set_vehicle_engine_on(veh_lo, veh_hi, false, true, true);
            if (!was_stalled && step.stalled && s.live_log.load(std::memory_order_relaxed)) {
                MT_INFO("engine stalled in gear %d", gear);
            }
        }
    } else {
        g_stall_sec = 0.0f;
        if (s.stalled.exchange(false, std::memory_order_relaxed) && has_veh) {
            set_vehicle_engine_on(veh_lo, veh_hi, true, false, false);
        }
    }
    return in_veh;
}

void VISE_CALL tick(void* /*user*/, double dt) {
    if (!g_natives_live) {
        // The script thread hook may come up after init: wait for it.
        int32_t live = 0;
        if (g_host->query_capability(g_host->ctx, sv("natives"), &live) != VISE_OK || !live)
            return;
        g_natives_live = true;
        MT_INFO("vehicle probe: natives live");
    }
    shared().probe_seen_ms.store(now_ms(), std::memory_order_relaxed);
    const bool hidden = screen_hidden();
    shared().screen_hidden.store(hidden, std::memory_order_relaxed);
    if (hidden != g_last_hidden) {
        if (shared().live_log.load(std::memory_order_relaxed)) MT_INFO("screen hidden (loading or faded out): %s", hidden ? "yes" : "no");
        g_last_hidden = hidden;
    }
    const InVehicle now = probe(dt);
    shared().in_vehicle.store(static_cast<std::int8_t>(now), std::memory_order_relaxed);
    if (now != g_last) {
        if (g_last == InVehicle::Yes && now == InVehicle::No) {
            shared().on_exit_vehicle();
        }
        if (shared().live_log.load(std::memory_order_relaxed))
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
    g_exit_ticks = 0;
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
    g_cached_veh_lo = 0;
    g_cached_veh_hi = 0;
    g_cached_veh_is_land = true;
    g_last_veh_lo = 0;
    g_last_veh_hi = 0;
    g_exit_ticks = 0;
    if (vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    g_tick = {};
    g_host = nullptr;
    shared().in_vehicle.store(static_cast<std::int8_t>(InVehicle::Unknown), std::memory_order_relaxed);
    shared().screen_hidden.store(false, std::memory_order_relaxed);
    shared().phone_open.store(false, std::memory_order_relaxed);
    g_last_phone_open = false;
}

}  // namespace mt::plugin
