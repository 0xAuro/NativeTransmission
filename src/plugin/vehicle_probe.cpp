#include "plugin/vehicle_probe.hpp"

#include <windows.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

#include "core/chassis_physics.hpp"
#include "core/drivetrain_assist.hpp"
#include "core/exhaust_logic.hpp"
#include "core/game_facts.hpp"
#include "core/telemetry_logic.hpp"
#include "core/trigger_haptics.hpp"
#include "core/vehicle_filter.hpp"
#include "plugin/exhaust_fx.hpp"
#include "plugin/game_prompt.hpp"
#include "plugin/host_log.hpp"
#include "plugin/input_gameinput.hpp"
#include "plugin/mid_hooks.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/sdl_rumble_bridge.hpp"
#include "plugin/vehicle_ecs.hpp"
#include "plugin/vise_util.hpp"
#include "plugin/wgi_rumble_bridge.hpp"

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
bool g_last_service_menu = false;
bool g_last_is_driver = true;
bool g_seen_accel_enabled = false;
bool g_seen_brake_enabled = false;
bool g_seen_steer_enabled = false;
bool g_logged_ctrl_cal = false;
bool g_brake_hold_active = false;
bool g_handbrake_active = false;
bool g_auto_brake_lights_active = false;
bool g_rev_light_active = false;
std::uint32_t g_rev_light_ecs_id = 0;
bool g_gas_override_active = false;
bool g_brake_override_active = false;
std::uint64_t g_brake_veh_lo = 0;
std::uint64_t g_brake_veh_hi = 0;
std::uint64_t g_cached_veh_lo = 0;
std::uint64_t g_cached_veh_hi = 0;
bool g_cached_veh_is_land = true;
bool g_cached_veh_is_plane = false;
bool g_cached_veh_is_heavy_truck = false;
float g_cached_veh_mass_kg = 1550.0f;
bool g_cached_veh_is_motorcycle = false;
bool g_cached_veh_factory_turbo = false;
std::uint32_t g_cached_veh_model_joaat = 0;
bool g_cached_veh_engine_modded = false;
bool g_cached_veh_induction_modded = false;
std::uint64_t g_last_mod_probe_ms = 0;
std::uint64_t g_last_veh_lo = 0;
std::uint64_t g_last_veh_hi = 0;
RedlineWearState g_redline_wear{};
float g_accum_damage_hp = 0.0f;
float g_stall_sec = 0.0f;
float g_coast_rpm_cap = 0.0f;

HoldWithGrace g_phone_grace;
HoldWithGrace g_struggle_grace;
KinematicsTracker g_kinematics;
BoostTracker g_boost;
DragTimerState g_drag;
ExhaustController g_exhaust;
TractionControlState g_tcs;
DriftAssistState g_drift_assist;
BrakeHeatModel g_brake_heat;
TriggerHapticsController g_haptics;
RevLimiterHapticsState g_rev_haptics;
bool g_pad_shake_active = false;
std::uint64_t g_last_pad_shake_ms = 0;
std::uint64_t g_last_fuel_ms = 0;
std::uint32_t g_seen_pop_seq = 0;
bool g_last_jake_pulse = false;
float g_prev_eb_rpm = 0.0f;
bool g_startup_unlatch_done = false;

// Throttled probe & ECS caches (reset on vehicle switch/exit or mod-shop close).
std::uint64_t g_last_seat_ms = 0;
bool g_cached_driver_seat = true;
std::uint64_t g_last_armed_ms = 0;
bool g_cached_ped_armed = false;
std::optional<DriveMode> g_weapon_auto_saved_mode;
std::uint64_t g_last_phone_ms = 0;
bool g_cached_phone_open = false;
std::uint64_t g_last_struggle_ms = 0;
bool g_cached_raw_struggle = false;
std::uint64_t g_last_ecs_ms = 0;
std::uint64_t g_cached_ecs_lo = 0;
std::uint64_t g_cached_ecs_hi = 0;
EcsVehicleInfo g_cached_ecs_info{};
std::uint64_t g_last_eng_probe_ms = 0;
std::uint64_t g_last_enclosure_ms = 0;

void reset_vehicle_caches() {
    g_last_seat_ms = 0;
    g_cached_driver_seat = true;
    g_last_armed_ms = 0;
    g_cached_ped_armed = false;
    g_weapon_auto_saved_mode.reset();
    g_last_phone_ms = 0;
    g_cached_phone_open = false;
    g_last_struggle_ms = 0;
    g_cached_raw_struggle = false;
    g_last_ecs_ms = 0;
    g_cached_ecs_lo = 0;
    g_cached_ecs_hi = 0;
    g_cached_ecs_info = {};
    g_last_eng_probe_ms = 0;
    g_last_enclosure_ms = 0;
    mid_hooks_set_enclosure(0.0f);
    g_gas_override_active = false;
    g_brake_override_active = false;
    g_coast_rpm_cap = 0.0f;
    g_tcs.reset();
    g_drift_assist.reset();
    g_brake_heat.reset();
    g_haptics.reset();
    g_rev_haptics.reset();
    exhaust_fx_invalidate_cache();
}

bool call(std::uint64_t hash, vise_native_ctx_v1& c) {
    return call_native(g_host, hash, c);
}

void pad_set_control_shake(std::int32_t duration_ms, std::int32_t frequency) {
    vise_native_ctx_v1 c{};
    c.args[0] = 0;
    c.args[1] = static_cast<std::uint64_t>(std::clamp(duration_ms, 0, 1000));
    c.args[2] = static_cast<std::uint64_t>(std::clamp(frequency, 0, 255));
    c.arg_count = 3;
    (void)call(game::native::kPadSetControlShake, c);
}

void pad_stop_control_shake() {
    vise_native_ctx_v1 c{};
    c.args[0] = 0;
    c.arg_count = 1;
    (void)call(game::native::kPadStopControlShake, c);
}

void update_pad_shake(const SharedState& s, float low, float high, std::uint64_t now_t) {
    if (s.direct_rumble_backend.load(std::memory_order_relaxed)) {
        if (g_pad_shake_active) {
            pad_stop_control_shake();
            g_pad_shake_active = false;
        }
        return;
    }
    const float hlt = s.haptic_left_trigger.load();
    const float hrt = s.haptic_right_trigger.load();
    // Use GameInput when available in the game IAT (so its SetRumbleState merge hook prevents the
    // host from overwriting grip rumble). Some HLE GameInput implementations ignore trigger motors
    // and only forward grip motors, so also forward trigger-only demand to SDL_RumbleGamepadTriggers
    // (without calling SDL_RumbleGamepad) when SDL3.dll is present.
    if (gameinput_rumble_bridge_update(s, s.lt.load(), s.rt.load(), now_t)) {
        if (!wgi_rumble_bridge_update(low, high, hlt, hrt, now_t)) {
            sdl_trigger_rumble_update(hlt, hrt, now_t);
        }
        if (g_pad_shake_active) {
            pad_stop_control_shake();
            g_pad_shake_active = false;
        }
        return;
    }
    if (wgi_rumble_bridge_update(low, high, hlt, hrt, now_t)) {
        if (g_pad_shake_active) {
            pad_stop_control_shake();
            g_pad_shake_active = false;
        }
        return;
    }
    if (sdl_rumble_bridge_update(low, high, hlt, hrt, now_t)) {
        if (g_pad_shake_active) {
            pad_stop_control_shake();
            g_pad_shake_active = false;
        }
        return;
    }
    const float combined = std::clamp(0.45f * low + 0.55f * high, 0.0f, 1.0f);
    const auto freq = static_cast<std::int32_t>(std::lround(combined * 255.0f));
    if (freq > 0) {
        if (!g_pad_shake_active || (now_t >= g_last_pad_shake_ms && (now_t - g_last_pad_shake_ms) >= 25u)) {
            pad_set_control_shake(60, freq);
            g_pad_shake_active = true;
            g_last_pad_shake_ms = now_t;
        }
    } else if (g_pad_shake_active) {
        pad_stop_control_shake();
        g_pad_shake_active = false;
        g_last_pad_shake_ms = now_t;
    }
}

struct WorldPos {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

bool get_entity_world_offset(std::uint64_t veh_lo, std::uint64_t veh_hi, float ox, float oy, float oz, WorldPos& out) {
    vise_native_ctx_v1 c{};
    c.arg_count = 4;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(ox)) |
                (static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(oy)) << 32u);
    c.args[3] = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(oz));
    if (!call(game::native::kGetOffsetFromEntityInWorld, c) || c.return_count < 2) return false;
    out.x = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] & 0xffffffffu));
    out.y = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] >> 32u));
    out.z = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[1] & 0xffffffffu));
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}

bool world_ray_hit(const WorldPos& from, const WorldPos& to, std::uint64_t veh_lo, std::uint64_t veh_hi,
                   float& out_dist) {
    vise_native_ctx_v1 c{};
    c.arg_count = 8;
    c.args[0] = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(from.x)) |
                (static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(from.y)) << 32u);
    c.args[1] = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(from.z));
    c.args[2] = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(to.x)) |
                (static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(to.y)) << 32u);
    c.args[3] = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(to.z));
    c.args[4] = 1u;  // static world/map geometry only
    c.args[5] = veh_lo;
    c.args[6] = veh_hi;
    c.args[7] = 4u;  // ignore glass
    if (!call(game::native::kStartSyncLosProbe, c) || c.return_count < 1) return false;
    const auto handle = static_cast<std::int32_t>(c.returns[0]);
    if (handle == 0) return false;

    std::int32_t hit = 0;
    alignas(16) float end_pos[4]{};
    alignas(16) float surf_nrm[4]{};
    std::uint64_t hit_ent[2]{};
    vise_native_ctx_v1 res{};
    res.arg_count = 6;
    res.args[0] = static_cast<std::uint64_t>(static_cast<std::uint32_t>(handle));
    res.args[1] = reinterpret_cast<std::uintptr_t>(&hit);
    res.args[2] = reinterpret_cast<std::uintptr_t>(end_pos);
    res.args[3] = reinterpret_cast<std::uintptr_t>(surf_nrm);
    res.args[4] = reinterpret_cast<std::uintptr_t>(hit_ent);
    res.args[5] = 0u;
    if (!call(game::native::kGetShapeTestResult, res) || res.return_count < 1) return false;
    if (static_cast<std::int32_t>(res.returns[0]) != 2 || hit == 0) return false;
    const float dx = end_pos[0] - from.x;
    const float dy = end_pos[1] - from.y;
    const float dz = end_pos[2] - from.z;
    out_dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    return std::isfinite(out_dist);
}

void update_vehicle_enclosure(std::uint64_t veh_lo, std::uint64_t veh_hi, std::uint64_t now_ms) {
    if (now_ms < g_last_enclosure_ms + 100u) return;
    g_last_enclosure_ms = now_ms;

    float enclosure = 0.0f;
    vise_native_ctx_v1 ic{};
    ic.arg_count = 2;
    ic.args[0] = veh_lo;
    ic.args[1] = veh_hi;
    if (call(game::native::kGetInteriorFromEntity, ic) && ic.return_count >= 1 &&
        static_cast<std::int32_t>(ic.returns[0]) != 0) {
        enclosure = 0.90f;
    }

    WorldPos origin{}, up{}, left{}, right{};
    if (get_entity_world_offset(veh_lo, veh_hi, 0.0f, 0.0f, 1.2f, origin) &&
        get_entity_world_offset(veh_lo, veh_hi, 0.0f, 0.0f, 19.2f, up) &&
        get_entity_world_offset(veh_lo, veh_hi, -10.0f, 0.0f, 1.2f, left) &&
        get_entity_world_offset(veh_lo, veh_hi, 10.0f, 0.0f, 1.2f, right)) {
        float d_roof = 18.0f, d_left = 10.0f, d_right = 10.0f;
        const bool hit_roof = world_ray_hit(origin, up, veh_lo, veh_hi, d_roof);
        const bool hit_left = world_ray_hit(origin, left, veh_lo, veh_hi, d_left);
        const bool hit_right = world_ray_hit(origin, right, veh_lo, veh_hi, d_right);

        float score = 0.0f;
        if (hit_roof) {
            score += 0.55f + 0.15f * (1.0f - std::clamp(d_roof / 18.0f, 0.0f, 1.0f));
        }
        if (hit_left) {
            score += 0.20f * (1.0f - 0.5f * std::clamp(d_left / 10.0f, 0.0f, 1.0f));
        }
        if (hit_right) {
            score += 0.20f * (1.0f - 0.5f * std::clamp(d_right / 10.0f, 0.0f, 1.0f));
        }
        enclosure = std::max(enclosure, std::clamp(score, 0.0f, 1.0f));
    }
    mid_hooks_set_enclosure(enclosure);
}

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

bool ask_model_flag(std::uint64_t hash, std::uint64_t model_hash, bool* called_ok = nullptr) {
    vise_native_ctx_v1 c{};
    c.arg_count = 1;
    c.args[0] = model_hash;
    if (!call(hash, c) || c.return_count < 1) {
        if (called_ok != nullptr) *called_ok = false;
        return false;
    }
    if (called_ok != nullptr) *called_ok = true;
    return static_cast<std::uint32_t>(c.returns[0]) != 0;
}

bool is_land_vehicle(std::uint64_t ped_lo, std::uint64_t ped_hi, std::uint64_t veh_lo, std::uint64_t veh_hi) {
    if (veh_lo == g_cached_veh_lo && veh_hi == g_cached_veh_hi) {
        return g_cached_veh_is_land;
    }
    VehicleEligibilityInput in{};
    ask_about_ped(native::kIsPedInAnyBoat, ped_lo, ped_hi, in.in_boat);

    if (!in.in_boat) {
        vise_native_ctx_v1 c{};
        c.arg_count = 2;
        c.args[0] = veh_lo;
        c.args[1] = veh_hi;
        if (call(native::kGetEntityModel, c) && c.return_count >= 1) {
            in.model_hash = c.returns[0];
            if (in.model_hash != 0) {
                bool car_ok = false;
                bool bike_ok = false;
                bool quad_ok = false;
                in.is_car = ask_model_flag(native::kIsThisModelACar, in.model_hash, &car_ok);
                in.is_bike = ask_model_flag(native::kIsThisModelABike, in.model_hash, &bike_ok);
                in.is_quadbike = ask_model_flag(native::kIsThisModelAQuadbike, in.model_hash, &quad_ok);
                in.type_probes_ok = car_ok || bike_ok || quad_ok;
                in.is_bicycle = ask_model_flag(native::kIsThisModelABicycle, in.model_hash);
                in.is_boat = ask_model_flag(native::kIsThisModelABoat, in.model_hash);
                in.is_jetski = ask_model_flag(native::kIsThisModelAJetski, in.model_hash);
                in.is_heli = ask_model_flag(native::kIsThisModelAHeli, in.model_hash);
                in.is_plane = ask_model_flag(native::kIsThisModelAPlane, in.model_hash);
                in.is_train = ask_model_flag(native::kIsThisModelATrain, in.model_hash);
            }
        }
        vise_native_ctx_v1 cc{};
        cc.arg_count = 2;
        cc.args[0] = veh_lo;
        cc.args[1] = veh_hi;
        if (call(native::kGetVehicleClass, cc) && cc.return_count >= 1) {
            in.vehicle_class = static_cast<std::int32_t>(static_cast<std::uint32_t>(cc.returns[0]));
        }
        // Final hardware-truth gate: verify the vehicle actually has an ECS transmission component.
        // Planes, helicopters, boats, jetskis, bicycles, and non-geared craft have no wheeled gearbox.
        if (ecs_layout_ok()) {
            const EcsVehicleInfo ecs = ecs_inspect_vehicle(veh_lo, veh_hi);
            in.has_ecs_id = (ecs.ecs_id != 0);
            in.has_ecs_gearbox = (ecs.gearbox != 0);
        }
    }

    const VehicleEligibilityResult res = evaluate_vehicle_eligibility(in);
    g_cached_veh_is_plane = in.is_plane || in.vehicle_class == 16;
    g_cached_veh_is_heavy_truck = res.heavy_truck;
    g_cached_veh_is_motorcycle = res.is_motorcycle;
    {
        vise_native_ctx_v1 mc{};
        mc.args[0] = veh_lo;
        mc.args[1] = veh_hi;
        mc.arg_count = 2;
        const float raw_mass = (call(native::kGetEntityMass, mc) && mc.return_count >= 1)
                                   ? std::bit_cast<float>(static_cast<std::uint32_t>(mc.returns[0]))
                                   : 0.0f;
        g_cached_veh_mass_kg = (std::isfinite(raw_mass) && raw_mass >= 80.0f && raw_mass <= 60000.0f)
                                   ? raw_mass
                                   : (res.is_motorcycle ? 240.0f : (res.heavy_truck ? 8500.0f : 1550.0f));
    }

    if (shared().live_log.load(std::memory_order_relaxed)) {
        MT_INFO(
            "vehicle probe: model=0x%016llX class=%d car=%d land=%d (excl=%d no_gb=%d bike=%d "
            "bicycle=%d quad=%d in_boat=%d boat=%d jetski=%d heli=%d plane=%d train=%d)",
            static_cast<unsigned long long>(in.model_hash), in.vehicle_class, in.is_car ? 1 : 0, res.eligible ? 1 : 0,
            res.model_excluded ? 1 : 0, res.no_ecs_gearbox ? 1 : 0, in.is_bike ? 1 : 0, in.is_bicycle ? 1 : 0,
            in.is_quadbike ? 1 : 0, in.in_boat ? 1 : 0, in.is_boat ? 1 : 0, in.is_jetski ? 1 : 0, in.is_heli ? 1 : 0,
            in.is_plane ? 1 : 0, in.is_train ? 1 : 0);
    }
    g_cached_veh_lo = veh_lo;
    g_cached_veh_hi = veh_hi;
    g_cached_veh_is_land = res.eligible;
    g_cached_veh_model_joaat = static_cast<std::uint32_t>(in.model_hash & 0xFFFFFFFFull);
    g_cached_veh_factory_turbo = is_factory_turbo_model(in.model_hash);
    g_cached_veh_engine_modded = false;
    g_cached_veh_induction_modded = false;
    g_last_mod_probe_ms = 0;
    return res.eligible;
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

bool is_ped_driver_seat(std::uint64_t ped_lo, std::uint64_t ped_hi, std::uint64_t veh_lo, std::uint64_t veh_hi) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = static_cast<std::uint64_t>(static_cast<std::uint32_t>(-1));         // seat -1 = driver
    if (!call(native::kGetPedInVehicleSeat, c) || c.return_count < 2) return true;  // fallback: assume driver
    return c.returns[0] == ped_lo && c.returns[1] == ped_hi;
}

bool is_ped_in_struggle(std::uint64_t ped_lo, std::uint64_t ped_hi) {
    bool jacked = false;
    if (ask_about_ped(native::kIsPedBeingJacked, ped_lo, ped_hi, jacked) && jacked) return true;
    bool grappled = false;
    if (ask_about_ped(native::kGetPedIsBeingGrappled, ped_lo, ped_hi, grappled) && grappled) return true;
    vise_native_ctx_v1 gs{};
    gs.arg_count = 2;
    gs.args[0] = ped_lo;
    gs.args[1] = ped_hi;
    if (call(native::kGetPedGrappleState, gs) && gs.return_count >= 1 &&
        static_cast<std::int32_t>(static_cast<std::uint32_t>(gs.returns[0])) > 0) {
        return true;
    }
    vise_native_ctx_v1 jk{};
    jk.arg_count = 2;
    jk.args[0] = ped_lo;
    jk.args[1] = ped_hi;
    if (call(native::kGetPedsJacker, jk) && jk.return_count >= 2 && (jk.returns[0] != 0 || jk.returns[1] != 0)) {
        return true;
    }
    return false;
}

bool read_vehicle_speed_vector(std::uint64_t veh_lo, std::uint64_t veh_hi, float& out_vx, float& out_vy) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = 1u;  // relative = true -> local (lateral X, forward Y, up Z)
    if (!call(native::kGetEntitySpeedVector, c) || c.return_count < 2) return false;
    // RAGE 9 packs Vector3 into 2 u64 return slots: returns[0] = (x | y<<32), returns[1] = z.
    out_vx = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] & 0xFFFFFFFFull));
    out_vy = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] >> 32u));
    return std::isfinite(out_vx) && std::isfinite(out_vy);
}

// Reads the vehicle world-space forward unit vector (fwd_x, fwd_y, fwd_z; fwd_z = sin(pitch)).
bool read_vehicle_forward_vec(std::uint64_t veh_lo, std::uint64_t veh_hi, float& out_x, float& out_y, float& out_z) {
    vise_native_ctx_v1 c{};
    c.arg_count = 2;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    if (!call(native::kGetEntityForwardVector, c) || c.return_count < 2) return false;
    const float fx = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] & 0xFFFFFFFFull));
    const float fy = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] >> 32u));
    const float fz = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[1] & 0xFFFFFFFFull));
    if (!std::isfinite(fx) || !std::isfinite(fy) || !std::isfinite(fz)) return false;
    out_x = fx;
    out_y = fy;
    out_z = fz;
    return true;
}

bool read_vehicle_forward_z(std::uint64_t veh_lo, std::uint64_t veh_hi, float& out_fwd_z) {
    float fx = 0.0f, fy = 0.0f;
    return read_vehicle_forward_vec(veh_lo, veh_hi, fx, fy, out_fwd_z);
}

float read_weather_float_native(std::uint64_t hash, bool* out_ok = nullptr) {
    vise_native_ctx_v1 c{};
    if (!call(hash, c) || c.return_count < 1) {
        if (out_ok != nullptr) *out_ok = false;
        return 0.0f;
    }
    if (out_ok != nullptr) *out_ok = true;
    const float v = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] & 0xFFFFFFFFull));
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

float read_entity_submerged_level(std::uint64_t veh_lo, std::uint64_t veh_hi, bool* out_ok = nullptr) {
    vise_native_ctx_v1 c{};
    c.arg_count = 2;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    if (!call(native::kGetEntitySubmergedLevel, c) || c.return_count < 1) {
        if (out_ok != nullptr) *out_ok = false;
        return 0.0f;
    }
    if (out_ok != nullptr) *out_ok = true;
    const float v = std::bit_cast<float>(static_cast<std::uint32_t>(c.returns[0] & 0xFFFFFFFFull));
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

bool read_vehicle_fuel(std::uint64_t veh_lo, std::uint64_t veh_hi, float& out_cap, float& out_level) {
    alignas(16) float cap[4]{};
    alignas(16) float lvl[4]{};
    vise_native_ctx_v1 c{};
    c.arg_count = 4;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = reinterpret_cast<std::uint64_t>(cap);
    c.args[3] = reinterpret_cast<std::uint64_t>(lvl);
    if (!call(native::kGetVehiclePetrolCapAndLevel, c)) return false;
    if (!std::isfinite(cap[0]) || !std::isfinite(lvl[0]) || cap[0] <= 0.0f || lvl[0] < 0.0f) return false;
    out_cap = cap[0];
    out_level = std::min(lvl[0], cap[0]);
    return true;
}

bool read_vehicle_mod_slot(std::uint64_t veh_lo, std::uint64_t veh_hi, std::uint32_t slot_hash,
                           std::uint32_t& out_item) {
    vise_native_ctx_v1 c{};
    c.arg_count = 3;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = slot_hash;
    if (!call(native::kGetCurrentModItemInSlotOnVehicle, c)) return false;
    out_item = static_cast<std::uint32_t>(c.returns[0] & 0xFFFFFFFFull);
    return true;
}

bool read_vehicle_drivetrain_mods(std::uint64_t veh_lo, std::uint64_t veh_hi, bool& out_engine_modded,
                                  bool& out_induction_modded) {
    std::uint32_t eng = 0, ind = 0;
    const bool ok_e = read_vehicle_mod_slot(veh_lo, veh_hi, game::mod_slot::kEngine, eng);
    const bool ok_i = read_vehicle_mod_slot(veh_lo, veh_hi, game::mod_slot::kInduction, ind);
    if (!ok_e && !ok_i) return false;
    out_engine_modded = ok_e && is_mod_slot_upgraded(eng);
    out_induction_modded = ok_i && is_mod_slot_upgraded(ind);
    return true;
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

void release_reverse_light_override() {
    if (!g_rev_light_active) return;
    if (g_rev_light_ecs_id != 0u) {
        ecs_set_reverse_light_override(g_rev_light_ecs_id, false);
    }
    g_rev_light_active = false;
    g_rev_light_ecs_id = 0u;
}

// Applies a pedal control input. Prefers the verified 45 ms ECS write when available
// so pedal overrides stay smooth between script ticks, and falls back to the verified
// VEHICLE::_SET_VEHICLE_CONTROL_INPUT_FLOAT native when ECS offsets are unavailable.
void write_vehicle_pedal(std::uint64_t veh_lo, std::uint64_t veh_hi, std::uintptr_t ecs_control,
                         std::uint32_t action_key, float value, int duration_ms) {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    if (ecs_layout_ok() && ecs_control != 0u) {
        ecs_write_pedal(ecs_control, static_cast<std::uint64_t>(action_key) << 32, clamped, duration_ms);
        return;
    }
    vise_native_ctx_v1 c{};
    c.arg_count = 5;
    c.args[0] = veh_lo;
    c.args[1] = veh_hi;
    c.args[2] = static_cast<std::uint64_t>(action_key) << 32;
    c.args[3] = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(clamped));
    c.args[4] = 0u;
    (void)call(native::kSetVehicleControlInputFloat, c);
}

InVehicle probe(double dt) {
    auto clear_vehicle_probe_state = [] {
        release_brake_hold();
        release_reverse_light_override();
        g_cached_veh_lo = 0;
        g_cached_veh_hi = 0;
        g_cached_veh_is_land = true;
        g_cached_veh_is_plane = false;
        g_cached_veh_model_joaat = 0;
        g_cached_veh_factory_turbo = false;
        g_cached_veh_engine_modded = false;
        g_cached_veh_induction_modded = false;
        g_last_mod_probe_ms = 0;
        shared().in_plane.store(false, std::memory_order_relaxed);
        g_redline_wear.reset();
        g_accum_damage_hp = 0.0f;
        reset_vehicle_caches();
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
    bool piloting_plane = false;
    if (in_veh == InVehicle::Yes && get_ped_vehicle(lo, hi, veh_lo, veh_hi)) {
        has_veh = true;
        if (!is_land_vehicle(lo, hi, veh_lo, veh_hi)) {
            if (g_cached_veh_is_plane && shared().live_plane_throttle_hold.load(std::memory_order_relaxed) &&
                is_ped_driver_seat(lo, hi, veh_lo, veh_hi)) {
                piloting_plane = true;
            }
            in_veh = InVehicle::No;
            has_veh = false;
        }
    }
    shared().in_plane.store(piloting_plane, std::memory_order_relaxed);
    if (piloting_plane && shared().plane_hold_active.load(std::memory_order_relaxed)) {
        const float hold = std::clamp(shared().plane_hold_level.load(), 0.0f, 1.0f);
        if (hold > 0.05f && shared().driver_gas() < hold) {
            write_vehicle_pedal(veh_lo, veh_hi, 0u, game::ecs::kPedalGasKey, hold, 45);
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
        if (!piloting_plane) {
            g_cached_veh_lo = 0;
            g_cached_veh_hi = 0;
            g_cached_veh_is_land = true;
            g_cached_veh_is_plane = false;
            g_cached_veh_factory_turbo = false;
            g_cached_veh_engine_modded = false;
            g_cached_veh_induction_modded = false;
            g_last_mod_probe_ms = 0;
        }
        reset_vehicle_caches();
    }

    // While in Park (P) or stopped in manual mode holding LT (brake), SDL3 suppresses LT so the
    // game does not enter reverse mode. Hold the brakes natively; light brake lights only when LT
    // is actually pressed. Use speed hysteresis on stopped brake-hold so it never flickers at 0.5 m/s.
    SharedState& s = shared();
    const std::uint64_t now_t = now_ms();
    const bool veh_switched =
        in_veh == InVehicle::Yes && has_veh && (veh_lo != g_last_veh_lo || veh_hi != g_last_veh_hi);
    if (veh_switched) {
        reset_vehicle_caches();
    }
    bool driver_seat = true;
    if (in_veh == InVehicle::Yes && has_veh) {
        if (g_last_seat_ms == 0 || now_t >= g_last_seat_ms + 100u) {
            g_last_seat_ms = now_t;
            g_cached_driver_seat = is_ped_driver_seat(lo, hi, veh_lo, veh_hi);
        }
        driver_seat = g_cached_driver_seat;
    }
    s.is_driver.store(driver_seat, std::memory_order_relaxed);
    if (in_veh == InVehicle::Yes && has_veh && driver_seat != g_last_is_driver) {
        MT_INFO("vehicle probe: seat changed -> %s", driver_seat ? "driver" : "passenger (yielding controls)");
        g_last_is_driver = driver_seat;
    } else if (in_veh == InVehicle::No) {
        g_last_is_driver = true;
    }

    bool engine_on = true;
    if (in_veh == InVehicle::Yes && has_veh) {
        if (driver_seat && !g_startup_unlatch_done) {
            g_startup_unlatch_done = true;
            // One-shot clean unlatch on first live driven tick so hot-reloading while stopped
            // (when shutdown invoke_native returned VISE_ERR_UNAVAILABLE) never leaves a latched handbrake.
            if (!s.parked.load(std::memory_order_relaxed)) {
                set_vehicle_brake_amount(veh_lo, veh_hi, 0.0f);
                set_vehicle_flag(native::kSetVehicleHandbrake, veh_lo, veh_hi, false);
                set_vehicle_flag(native::kSetVehicleBrakeLights, veh_lo, veh_hi, false);
            }
        }
        if ((g_last_veh_lo != 0 || g_last_veh_hi != 0) && veh_switched) {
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
        } else if (driver_seat && !s.veh_engine_was_on.load(std::memory_order_relaxed) &&
                   (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto) &&
                   !s.stalled.load(std::memory_order_relaxed)) {
            // Apply configured Start Gear (1st / Neutral / Park) when entering a turned-off car
            // as the driver. Stalls or turning the engine off while seated keep the current gear.
            s.apply_start_gear(s.current_drive_mode(), s.live_start_gear.load(std::memory_order_relaxed), true);
            s.rpm.store(0.0f);
        }
    } else if (in_veh == InVehicle::No) {
        g_last_veh_lo = 0;
        g_last_veh_hi = 0;
        engine_on = false;
        s.engine_running.store(false, std::memory_order_relaxed);
        s.veh_engine_was_on.store(false, std::memory_order_relaxed);
    }

    const bool driving_now = s.driving(now_t);
    const bool shift_mode_in_car =
        in_veh == InVehicle::Yes && driver_seat && s.input_ready.load(std::memory_order_relaxed) &&
        (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto);
    const bool manual_in_car = in_veh == InVehicle::Yes && driver_seat &&
                               s.input_ready.load(std::memory_order_relaxed) &&
                               s.manual.load(std::memory_order_relaxed);
    const bool manual_driving = manual_in_car && driving_now;
    if (shift_mode_in_car && !driving_now && (engine_on || s.stalled.load(std::memory_order_relaxed))) {
        s.step_pre_drive_shift(speed);
    }
    const bool need_armed_probe = s.live_auto_clutch_when_armed.load(std::memory_order_relaxed) ||
                                  s.live_auto_switch_weapon_manual.load(std::memory_order_relaxed);
    if (in_veh == InVehicle::Yes && need_armed_probe) {
        if (g_last_armed_ms == 0 || now_t >= g_last_armed_ms + 100u) {
            g_last_armed_ms = now_t;
            g_cached_ped_armed = is_ped_armed(lo, hi);
        }
        s.ped_armed.store(g_cached_ped_armed, std::memory_order_relaxed);
    } else {
        g_cached_ped_armed = false;
        g_last_armed_ms = 0;
        s.ped_armed.store(false, std::memory_order_relaxed);
    }

    bool raw_phone_open = false;
    if (in_veh == InVehicle::Yes) {
        if (g_last_phone_ms == 0 || now_t >= g_last_phone_ms + 80u) {
            g_last_phone_ms = now_t;
            g_cached_phone_open = is_ped_using_phone(lo, hi);
        }
        raw_phone_open = g_cached_phone_open;
    }
    const bool phone_open = g_phone_grace.update(now_t, raw_phone_open, 350u);
    s.phone_open.store(phone_open, std::memory_order_relaxed);
    if (phone_open != g_last_phone_open) {
        if (s.live_log.load(std::memory_order_relaxed)) {
            MT_INFO("vehicle probe: phone open: %s", phone_open ? "yes" : "no");
        }
        g_last_phone_open = phone_open;
    }

    const bool temp_auto_trigger =
        (s.live_auto_switch_weapon_manual.load(std::memory_order_relaxed) && g_cached_ped_armed) ||
        (s.live_auto_switch_phone_manual.load(std::memory_order_relaxed) && phone_open);
    if (const auto target_mode = step_temp_auto_switch(in_veh == InVehicle::Yes && driver_seat, temp_auto_trigger,
                                                       s.current_drive_mode(), g_weapon_auto_saved_mode)) {
        const bool to_manual = (*target_mode == DriveMode::Manual);
        s.drive_mode.store(static_cast<std::uint8_t>(*target_mode), std::memory_order_relaxed);
        s.manual.store(to_manual, std::memory_order_relaxed);
        s.held.store(-1, std::memory_order_relaxed);
        s.pending.store(0, std::memory_order_relaxed);
        s.parked.store(false, std::memory_order_relaxed);
        s.neutral_gear.store(false, std::memory_order_relaxed);
        s.in_reverse.store(false, std::memory_order_relaxed);
    }

    bool raw_struggle = false;
    if (in_veh == InVehicle::Yes) {
        if (g_last_struggle_ms == 0 || now_t >= g_last_struggle_ms + 50u) {
            g_last_struggle_ms = now_t;
            g_cached_raw_struggle = is_ped_in_struggle(lo, hi);
        }
        raw_struggle = g_cached_raw_struggle;
    }
    s.in_struggle.store(g_struggle_grace.update(now_t, raw_struggle, 300u), std::memory_order_relaxed);

    // Detect in-vehicle service/shop/scripted menus (e.g. Xero Gas REFUEL / REPAIR / BACK, mod shop):
    // 1. !IS_GAMEPLAY_CAM_RENDERING() (scripted shop camera)
    // 2. INPUT_VEH_ACCELERATE disabled by the game script
    // 3. VISE prompt_stack_snapshot() observing 2+ non-camera prompts (e.g. REFUEL + REPAIR + BACK)
    // Detect shop/service/cutscene menus cleanly:
    // - !IS_GAMEPLAY_CAM_RENDERING() for full-screen shops & cutscenes
    // - PAD::DISABLE_CONTROL_ACTION(0, INPUT_VEH_ACCELERATE/BRAKE) observer (fires every frame while
    //   Xero Gas Services or any vehicle service menu blocks driving)
    // - HUD::_OPEN_LIST_MENU_AT_COORDS / _CLOSE_LIST_MENU observer
    // Never forcibly lock Park here so transient scripts can never freeze the car at a pump.
    bool gameplay_cam = true;
    ControlState accel_st = ControlState::Unknown;
    ControlState brake_st = ControlState::Unknown;
    ControlState steer_st = ControlState::Unknown;
    if (in_veh == InVehicle::Yes && has_veh) {
        (void)ask_flag(native::kIsGameplayCamRendering, gameplay_cam);
        accel_st = ecs_query_control_state(game::ecs::kInputVehAccelerateHash);
        brake_st = ecs_query_control_state(game::ecs::kInputVehBrakeHash);
        steer_st = ecs_query_control_state(game::ecs::kInputVehMoveLrHash);
        if (accel_st == ControlState::Enabled) g_seen_accel_enabled = true;
        if (brake_st == ControlState::Enabled) g_seen_brake_enabled = true;
        if (steer_st == ControlState::Enabled) g_seen_steer_enabled = true;
        if (!g_logged_ctrl_cal && (g_seen_accel_enabled || g_seen_brake_enabled || g_seen_steer_enabled)) {
            g_logged_ctrl_cal = true;
            MT_INFO("vehicle probe: CControl calibrated (acc=%d brk=%d str=%d)", g_seen_accel_enabled ? 1 : 0,
                    g_seen_brake_enabled ? 1 : 0, g_seen_steer_enabled ? 1 : 0);
        }
    }
    const bool ctrl_accel_dis = g_seen_accel_enabled && (accel_st == ControlState::Disabled);
    const bool ctrl_brake_dis = g_seen_brake_enabled && (brake_st == ControlState::Disabled);
    const bool ctrl_steer_dis = g_seen_steer_enabled && (steer_st == ControlState::Disabled);
    const bool ctrl_blocked = ctrl_accel_dis || ctrl_brake_dis || ctrl_steer_dis;
    const bool accel_disabled = mid_hooks_veh_accel_disabled();
    const bool list_menu_open = mid_hooks_list_menu_open();
    // Full-screen mod shops, Pay 'n' Spray, scripted garages, and cutscenes switch off the
    // gameplay camera (!gameplay_cam). In-world gas station service menus keep gameplay_cam
    // active while disabling vehicle driving controls (CControl / PAD / list menu).
    // Keeping shop_or_cutscene strictly on !gameplay_cam ensures Auto-Park at Gas Station
    // fires cleanly and the HUD stays visible while mod shops hide the HUD and yield gearbox.
    const bool shop_or_cutscene = (in_veh == InVehicle::Yes && has_veh && speed <= 2.5f && !gameplay_cam);
    const bool service_menu =
        shop_or_cutscene || (in_veh == InVehicle::Yes && has_veh &&
                             (ctrl_blocked || (speed <= 2.5f && (accel_disabled || list_menu_open))));
    s.in_shop_or_cutscene.store(shop_or_cutscene, std::memory_order_relaxed);
    s.in_service_menu.store(service_menu, std::memory_order_relaxed);
    if (service_menu != g_last_service_menu) {
        MT_INFO("vehicle probe: service menu %s (shop=%d cam=%d c_acc=%d c_brk=%d c_str=%d hook_dis=%d list=%d)",
                service_menu ? "open" : "closed", shop_or_cutscene ? 1 : 0, gameplay_cam ? 1 : 0,
                ctrl_accel_dis ? 1 : 0, ctrl_brake_dis ? 1 : 0, ctrl_steer_dis ? 1 : 0, accel_disabled ? 1 : 0,
                list_menu_open ? 1 : 0);
    }
    if (service_menu && !g_last_service_menu) {
        if (driver_seat && !shop_or_cutscene && speed <= 0.5f &&
            s.live_auto_park_service_menu.load(std::memory_order_relaxed)) {
            if (s.current_drive_mode() == DriveMode::RealAuto) {
                s.prnd_sel.store(static_cast<std::int8_t>(PrndPos::Park), std::memory_order_relaxed);
                s.parked.store(true, std::memory_order_relaxed);
                s.neutral_gear.store(false, std::memory_order_relaxed);
                s.in_reverse.store(false, std::memory_order_relaxed);
                s.gear.store(-2, std::memory_order_relaxed);
                s.pending.store(0, std::memory_order_relaxed);
            } else if (s.manual.load(std::memory_order_relaxed)) {
                s.parked.store(true, std::memory_order_relaxed);
                s.held.store(-1, std::memory_order_relaxed);
                s.neutral_gear.store(false, std::memory_order_relaxed);
                s.in_reverse.store(false, std::memory_order_relaxed);
                s.gear.store(-2, std::memory_order_relaxed);
                s.pending.store(0, std::memory_order_relaxed);
            }
        }
        // Knock out of Temp Manual in D immediately when entering a service/shop menu.
        s.temp_manual_gear.store(0, std::memory_order_relaxed);
        s.pending.store(0, std::memory_order_relaxed);
    } else if (!service_menu && g_last_service_menu) {
        // Mod shops can swap exhaust tips or turbo kits on the same vehicle handle.
        exhaust_fx_invalidate_cache();
        g_last_ecs_ms = 0;
    }
    g_last_service_menu = service_menu;

    s.is_heavy_truck.store(in_veh == InVehicle::Yes && has_veh && g_cached_veh_is_heavy_truck,
                           std::memory_order_relaxed);
    s.is_motorcycle.store(in_veh == InVehicle::Yes && has_veh && g_cached_veh_is_motorcycle, std::memory_order_relaxed);

    // ---- Telemetry, ECS sensors, Driving Assists, Line-Lock & Exhaust FX ----
    const float pad_rt = s.rt.load();
    const float pad_lt = s.lt.load();
    const float driver_gas = s.driver_gas();
    const float driver_brake = s.driver_brake();
    const bool cur_rev_state = s.in_reverse.load(std::memory_order_relaxed);
    const float eff_gas = driver_gas;
    const float eff_brake = driver_brake;

    if (in_veh == InVehicle::Yes && has_veh) {
        const float dt_f = dt > 0.0 && dt < 0.5 ? static_cast<float>(dt) : 0.016f;

        // 1. Local velocity + forward heading -> signed forward_speed, inertial G-Force Globe, Drift & Drag Timers
        float local_vx = 0.0f, local_vy = speed;
        const bool speed_vec_ok = read_vehicle_speed_vector(veh_lo, veh_hi, local_vx, local_vy);
        if (speed_vec_ok) {
            float fwd_x = 0.0f, fwd_y = 0.0f, fwd_z_unused = 0.0f;
            const bool fwd_ok = read_vehicle_forward_vec(veh_lo, veh_hi, fwd_x, fwd_y, fwd_z_unused);
            s.forward_speed.store(local_vy);
            s.forward_speed_valid.store(true, std::memory_order_relaxed);
            g_kinematics.update(local_vx, local_vy, dt_f, fwd_ok, fwd_x, fwd_y);
            s.g_lat.store(g_kinematics.g_lat);
            s.g_lon.store(g_kinematics.g_lon);
            s.drift_angle_deg.store(g_kinematics.drift_angle_deg);
            s.drift_timer_sec.store(g_kinematics.drift_timer_sec);
        } else {
            s.forward_speed.store(0.0f);
            s.forward_speed_valid.store(false, std::memory_order_relaxed);
        }
        if (s.live_hud_drag_timers.load(std::memory_order_relaxed)) {
            g_drag.update(speed, eff_gas, eff_brake, dt_f);
            s.drag_armed.store(g_drag.armed, std::memory_order_relaxed);
            s.drag_running.store(g_drag.running, std::memory_order_relaxed);
            s.drag_0_60_sec.store(g_drag.t_0_60);
            s.drag_0_100_sec.store(g_drag.t_0_100);
            s.drag_60_130_sec.store(g_drag.t_60_130);
            s.drag_qmile_sec.store(g_drag.t_qmile);
            s.drag_qmile_trap.store(g_drag.qmile_trap_ms);
            s.drag_brake_m.store(g_drag.last_brake_m);
        }

        // 2. Fuel tank (sampled every 250 ms; preserve last valid sample on transient native misses)
        if (s.live_hud_fuel_gauge.load(std::memory_order_relaxed) &&
            (g_last_fuel_ms == 0 || now_t >= g_last_fuel_ms + 250u)) {
            g_last_fuel_ms = now_t;
            float cap = 0.0f, lvl = 0.0f;
            if (read_vehicle_fuel(veh_lo, veh_hi, cap, lvl)) {
                s.fuel_capacity.store(cap);
                s.fuel_level.store(lvl);
            }
        }

        // 2b. Engine & induction/turbo mod slots (sampled on vehicle entry + every 1 s so live shop/trainer
        // upgrades apply immediately without exiting the car; preserves last valid state on transient misses).
        if (g_last_mod_probe_ms == 0 || now_t >= g_last_mod_probe_ms + 1000u) {
            g_last_mod_probe_ms = now_t;
            bool eng_modded = false;
            bool ind_modded = false;
            if (read_vehicle_drivetrain_mods(veh_lo, veh_hi, eng_modded, ind_modded)) {
                g_cached_veh_engine_modded = eng_modded;
                g_cached_veh_induction_modded = ind_modded;
            }
        }
        s.drivetrain_modded.store(g_cached_veh_engine_modded, std::memory_order_relaxed);

        // 3. ECS inspection (cached per vehicle, refreshed every 1 s), engine/climate/voltage
        // sensors, turbo boost, and mid-hook targeting
        const bool same_ecs_veh = g_cached_ecs_lo == veh_lo && g_cached_ecs_hi == veh_hi;
        if (!g_cached_ecs_info.valid || !same_ecs_veh || g_last_ecs_ms == 0 || now_t >= g_last_ecs_ms + 1000u) {
            const EcsVehicleInfo fresh = ecs_inspect_vehicle(veh_lo, veh_hi);
            if (!same_ecs_veh || fresh.valid || !g_cached_ecs_info.valid) {
                g_cached_ecs_info = fresh;
            }
            g_cached_ecs_lo = veh_lo;
            g_cached_ecs_hi = veh_hi;
            g_last_ecs_ms = now_t;
        }
        const EcsVehicleInfo& ecs = g_cached_ecs_info;
        s.veh_ecs_id.store(ecs.ecs_id, std::memory_order_relaxed);
        s.veh_ecs_gearbox.store(ecs.valid ? ecs.gearbox : 0, std::memory_order_relaxed);
        s.veh_ecs_engine.store(ecs.valid ? ecs.engine : 0, std::memory_order_relaxed);
        s.is_electric.store(ecs.is_electric, std::memory_order_relaxed);

        if (ecs.valid) {
            const bool want_sensors = s.live_hud_engine_sensors.load(std::memory_order_relaxed);
            const bool want_boost = s.live_hud_boost_gauge.load(std::memory_order_relaxed);
            const bool want_dmg = s.live_engine_damage.load(std::memory_order_relaxed);
            static float cached_peak_torque_nm = 0.0f;
            static float cached_raw_load_pct = 0.0f;
            static std::uint64_t cached_peak_torque_veh = 0;
            if (cached_peak_torque_veh != veh_lo) {
                cached_peak_torque_veh = veh_lo;
                cached_peak_torque_nm = 0.0f;
                cached_raw_load_pct = 0.0f;
            }
            if (want_sensors || want_boost || want_dmg) {
                const std::uint64_t eng_interval_ms = want_boost ? 50u : 100u;
                if (g_last_eng_probe_ms == 0 || now_t >= g_last_eng_probe_ms + eng_interval_ms) {
                    g_last_eng_probe_ms = now_t;
                    const DirectEngineProbe eng_probe = ecs_probe_engine(ecs);
                    const DashboardTelemetry dash = mid_hooks_poll_dashboard();
                    if (eng_probe.valid) {
                        s.coolant_temp_c.store(eng_probe.coolant_c);
                        s.outside_temp_c.store(eng_probe.outside_c);
                        cached_raw_load_pct = std::clamp(eng_probe.load_pct, 0.0f, 100.0f);
                        if (!want_sensors) {
                            s.engine_load_pct.store(cached_raw_load_pct);
                        }
                        s.battery_volts.store(dash.valid && std::isfinite(dash.voltage) ? dash.voltage
                                                                                        : eng_probe.voltage);
                        if (std::isfinite(eng_probe.peak_torque_nm) && eng_probe.peak_torque_nm > 1.0f) {
                            cached_peak_torque_nm = eng_probe.peak_torque_nm;
                        }
                    }
                    if (dash.valid) {
                        s.oil_temp_c.store(dash.oil_temp_c);
                    }
                }
            }

            if (want_sensors) {
                // Compute smooth, live load, HP & torque every probe tick using analog throttle blended
                // with ECS drivetrain load (since RAGE eng+0x44 often reads 0% under light throttle).
                const bool eng_on = s.engine_running.load(std::memory_order_relaxed);
                const bool coupled = !s.parked.load(std::memory_order_relaxed) &&
                                     !s.neutral_gear.load(std::memory_order_relaxed) &&
                                     !s.clutch.load(std::memory_order_relaxed);
                const float drv_thr_pct = std::clamp(s.effective_driver_gas(), 0.0f, 1.0f) * 100.0f;
                const float eff_load_pct =
                    (!eng_on || s.limiter_cut_phase.load(std::memory_order_relaxed))
                        ? 0.0f
                        : (coupled ? std::max(cached_raw_load_pct, drv_thr_pct) : (drv_thr_pct * 0.25f));
                s.engine_load_pct.store(eff_load_pct);
                const float hook_tq = mid_hooks_last_engine_torque();
                const float avail_tq = (std::isfinite(hook_tq) && hook_tq > 1.0f) ? hook_tq : cached_peak_torque_nm;
                const EngineOutput eng_out = compute_live_engine_output(avail_tq, eff_load_pct, s.rpm.load());
                s.engine_torque_nm.store(eng_out.torque_nm);
                s.engine_hp.store(eng_out.horsepower);

                static std::uint64_t last_eng_hp_ms = 0;
                static std::uint64_t last_eng_hp_veh = 0;
                if (last_eng_hp_veh != veh_lo || last_eng_hp_ms == 0 || now_t >= last_eng_hp_ms + 250u) {
                    last_eng_hp_veh = veh_lo;
                    last_eng_hp_ms = now_t;
                    float raw_hp = 0.0f;
                    if (get_vehicle_engine_health(veh_lo, veh_hi, raw_hp)) {
                        s.engine_health_pct.store(normalize_engine_health_pct(raw_hp), std::memory_order_relaxed);
                    }
                }
                const WheelSpeeds sensor_wheels = mid_hooks_poll_wheels();
                float peak_slip = 0.0f;
                const std::size_t swn = std::min<std::size_t>(sensor_wheels.sample_count, sensor_wheels.samples.size());
                for (std::size_t wi = 0; wi < swn; ++wi) {
                    const WheelSample& wsamp = sensor_wheels.samples[wi];
                    if (!wsamp.valid) continue;
                    peak_slip = std::max(peak_slip, compute_wheel_slip_pct(wsamp.grounded, wsamp.longitudinal_mps,
                                                                           wsamp.lateral_mps, wsamp.rolling_mps));
                }
                if (swn == 0u && speed > 1.5f) {
                    const float drift_rad =
                        std::clamp(std::fabs(g_kinematics.drift_angle_deg), 0.0f, 90.0f) * (3.14159265f / 180.0f);
                    peak_slip = std::sin(drift_rad) * 100.0f;
                }
                static float smooth_slip_pct = 0.0f;
                const float tau = (peak_slip > smooth_slip_pct) ? 0.04f : 0.16f;
                smooth_slip_pct += (peak_slip - smooth_slip_pct) * (1.0f - std::exp(-dt_f / tau));
                if (smooth_slip_pct < 0.4f) smooth_slip_pct = 0.0f;
                s.tire_slip_pct.store(std::clamp(smooth_slip_pct, 0.0f, 100.0f));
            }

            if (want_boost && !ecs.is_electric) {
                const TurboProbe turbo = ecs_probe_turbo(ecs);
                const bool has_turbo = resolve_turbo_fitted(g_cached_veh_factory_turbo, g_cached_veh_induction_modded);
                s.turbo_fitted.store(has_turbo, std::memory_order_relaxed);
                g_boost.update(has_turbo, turbo.fitted ? turbo.signal : 0.0f, s.engine_load_pct.load(), dt_f);
                s.boost_psi.store(g_boost.psi);
                s.boost_peak_psi.store(g_boost.peak_psi);
            } else {
                s.turbo_fitted.store(false, std::memory_order_relaxed);
            }

            const bool free_rev_on =
                s.live_free_rev_audio.load(std::memory_order_relaxed) && driver_seat && !ecs.is_electric &&
                (s.neutral_gear.load(std::memory_order_relaxed) || s.clutch.load(std::memory_order_relaxed) ||
                 s.parked.load(std::memory_order_relaxed) || s.launch_staged.load(std::memory_order_relaxed));
            const bool launch_spool = s.launch_staged.load(std::memory_order_relaxed) &&
                                      s.launch_ready.load(std::memory_order_relaxed) &&
                                      s.live_launch_turbo_spool.load(std::memory_order_relaxed);
            mid_hooks_set_target(ecs.ecs_id, ecs.gearbox, ecs.engine, ecs.audio_owner, free_rev_on,
                                 s.free_rev_norm.load(), launch_spool, now_t);
            const bool sport_valves =
                s.current_drive_mode() == DriveMode::RealAuto && s.sport_active.load(std::memory_order_relaxed);
            const bool manual_mode = s.manual.load(std::memory_order_relaxed);
            const bool manual_valves = s.live_exhaust_open_valves_manual.load(std::memory_order_relaxed);
            mid_hooks_set_exhaust_volume_db(compute_exhaust_volume_db(driver_seat, ecs.is_electric, service_menu,
                                                                      s.live_exhaust_volume_boost.load(), sport_valves,
                                                                      manual_mode, manual_valves));
            if (s.live_exhaust_dynamics.load(std::memory_order_relaxed) != 0u) {
                update_vehicle_enclosure(veh_lo, veh_hi, now_t);
            } else {
                mid_hooks_set_enclosure(0.0f);
            }
            const bool chassis_ok = driver_seat && !service_menu;
            const float chassis_slide_deg =
                speed_vec_ok ? std::fabs(compute_body_slip_angle_deg(local_vx, local_vy)) : 0.0f;
            const bool dl_present = poll_drivelab_detected(now_t);
            const DriveLabCoexistencePolicy dl_pol = resolve_drivelab_coexistence(
                dl_present, s.live_tyre_heat.load(std::memory_order_relaxed),
                s.live_rear_wheel_steering.load(std::memory_order_relaxed),
                static_cast<DriftAssistLevel>(s.live_drift_assist.load(std::memory_order_relaxed)));
            mid_hooks_set_chassis_physics(
                chassis_ok && dl_pol.tyre_heat_enabled, chassis_ok && dl_pol.rear_wheel_steering_enabled,
                chassis_ok ? g_cached_veh_model_joaat : 0u, speed_vec_ok ? local_vy : 0.0f, chassis_slide_deg);

            // 4. Burnout / Line-Lock, TCS / ESC / Power-Slide Protection & Engine/Jake Braking
            // (Manual & Real Auto drivers only; Native Auto / Stock stays 100% vanilla untouched).
            const bool controlled_mode =
                s.manual.load(std::memory_order_relaxed) || (s.current_drive_mode() == DriveMode::RealAuto);
            if (driver_seat && !service_menu && controlled_mode) {
                // Launch Control takes priority over Burnout so staging never spins the rear wheels.
                const bool staged_lc = s.launch_staged.load(std::memory_order_relaxed);
                const BurnoutOutput bo =
                    staged_lc ? BurnoutOutput{}
                              : evaluate_burnout(s.parked.load(std::memory_order_relaxed),
                                                 s.neutral_gear.load(std::memory_order_relaxed), cur_rev_state, speed,
                                                 eff_gas, eff_brake, s.clutch.load(std::memory_order_relaxed));
                s.burnout_active.store(bo.active, std::memory_order_relaxed);

                const WheelSpeeds wheels = mid_hooks_poll_wheels();
                const auto tcs_level = static_cast<AssistLevel>(s.live_tcs_mode.load(std::memory_order_relaxed));
                const bool has_per_wheel = wheels.sample_count > 0u;
                const TcsOutput tcs_out =
                    has_per_wheel ? g_tcs.step(tcs_level, bo.active, eff_gas, wheels, dt_f) : TcsOutput{};
                if (!has_per_wheel) g_tcs.reset();
                const AssistOutput assist =
                    evaluate_driving_assists(has_per_wheel ? AssistLevel::Off : tcs_level,
                                             static_cast<AssistLevel>(s.live_esc_mode.load(std::memory_order_relaxed)),
                                             s.live_power_slide_protection.load(std::memory_order_relaxed), bo.active,
                                             speed, eff_gas, g_kinematics.drift_angle_deg, local_vx, wheels);
                const float signed_slip_deg = speed_vec_ok ? compute_body_slip_angle_deg(local_vx, local_vy) : 0.0f;
                const DriftAssistOutput da_out =
                    g_drift_assist.step(dl_pol.drift_assist, !bo.active && !staged_lc && !cur_rev_state, eff_gas, speed,
                                        signed_slip_deg, s.steer_x.load(), dt_f);
                s.tcs_active.store(has_per_wheel ? tcs_out.active : assist.tcs_active, std::memory_order_relaxed);
                s.driven_wheel_slip.store(tcs_out.worst_slip);
                s.esc_active.store(assist.esc_active, std::memory_order_relaxed);
                s.drift_assist_active.store(da_out.active, std::memory_order_relaxed);
                s.drift_steer_scale.store(da_out.steer_scale);
                s.yield_gear_lock.store(assist.yield_gear_lock, std::memory_order_relaxed);

                const bool kb_space_hb = !host_is_menu_open(g_host) && game_input_focus_allowed() &&
                                         (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
                const bool decoupled_now =
                    s.neutral_gear.load(std::memory_order_relaxed) || s.clutch.load(std::memory_order_relaxed);
                const bool free_roll_eligible = decoupled_now && !s.parked.load(std::memory_order_relaxed) &&
                                                !staged_lc && eff_brake <= kBrakeCancelNorm &&
                                                !s.user_handbrake.load(std::memory_order_relaxed) && !kb_space_hb;
                bool slope_now = false;
                if (free_roll_eligible) {
                    float fwd_z = 0.0f;
                    if (read_vehicle_forward_z(veh_lo, veh_hi, fwd_z)) {
                        slope_now = std::fabs(fwd_z) >= kSlopeGradeMinSin;
                    }
                }
                s.on_slope.store(slope_now, std::memory_order_relaxed);

                const bool abs_hb = s.user_handbrake.load(std::memory_order_relaxed) || kb_space_hb;
                const float abs_fwd_spd = speed_vec_ok ? local_vy : (cur_rev_state ? -speed : speed);
                const auto abs_mode_live = static_cast<AssistLevel>(s.live_abs_mode.load(std::memory_order_relaxed));
                const AbsOutput abs_out =
                    evaluate_abs(abs_mode_live, bo.active, abs_hb, eff_brake, abs_fwd_spd, wheels, s.steer_x.load());
                s.abs_active.store(abs_out.active, std::memory_order_relaxed);
                s.abs_cbc_active.store(abs_out.cbc_active, std::memory_order_relaxed);
                if (s.live_log.load(std::memory_order_relaxed) && eff_brake > 0.15f && speed > 3.0f) {
                    static std::uint64_t last_abs_log_ms = 0;
                    if (now_t >= last_abs_log_ms && (now_t - last_abs_log_ms) >= 100u) {
                        last_abs_log_ms = now_t;
                        const AbsDiagSnapshot diag = mid_hooks_take_abs_diag();
                        MT_INFO(
                            "abs-diag: mode=%d armed=%d act=%d fwd=%.1f brk=%.2f hits=%u clamp=%u n=%d min_w=%.2f "
                            "slip=%.2f w_cnt=%u",
                            static_cast<int>(abs_mode_live), abs_out.armed ? 1 : 0, abs_out.active ? 1 : 0,
                            static_cast<double>(abs_fwd_spd), static_cast<double>(eff_brake), diag.hook_hits,
                            diag.clamped_wheels, diag.wheel_count, static_cast<double>(diag.min_omega_mps),
                            static_cast<double>(abs_out.worst_slip), static_cast<unsigned>(wheels.sample_count));
                    }
                }

                const float cur_rpm_eb = s.rpm.load();
                const float cur_top_eb = s.top_rpm.load();
                const float rpm_drop_norm =
                    (cur_top_eb > 100.0f && g_prev_eb_rpm > cur_rpm_eb && dt_f > 0.001f)
                        ? std::clamp(((g_prev_eb_rpm - cur_rpm_eb) / dt_f) / (cur_top_eb * 1.5f), 0.0f, 1.0f)
                        : 0.0f;
                g_prev_eb_rpm = cur_rpm_eb;
                const bool is_auto_d_mode = !s.manual.load(std::memory_order_relaxed) &&
                                            s.current_drive_mode() == DriveMode::RealAuto &&
                                            !s.sport_active.load(std::memory_order_relaxed);
                float avg_wheel_radius = 0.0f;
                int driven_r_cnt = 0;
                const std::size_t wn = std::min<std::size_t>(wheels.sample_count, wheels.samples.size());
                for (std::size_t wi = 0; wi < wn; ++wi) {
                    const WheelSample& ws = wheels.samples[wi];
                    if (ws.valid && ws.driven && std::isfinite(ws.radius_m) && ws.radius_m >= 0.15f &&
                        ws.radius_m <= 1.50f) {
                        avg_wheel_radius += ws.radius_m;
                        ++driven_r_cnt;
                    }
                }
                const float wheel_radius_m =
                    (driven_r_cnt > 0) ? (avg_wheel_radius / static_cast<float>(driven_r_cnt)) : 0.34f;
                const EngineBrakeOutput eb = evaluate_engine_braking(
                    static_cast<EngineBrakeMode>(s.live_engine_braking.load(std::memory_order_relaxed)),
                    s.live_jake_brake.load(std::memory_order_relaxed), g_cached_veh_is_heavy_truck, true,
                    s.clutch.load(std::memory_order_relaxed), s.parked.load(std::memory_order_relaxed),
                    s.neutral_gear.load(std::memory_order_relaxed), cur_rev_state, eff_gas, eff_brake, speed,
                    cur_rpm_eb, cur_top_eb, now_t, s.total_drive_ratio.load(), rpm_drop_norm, is_auto_d_mode,
                    s.live_engine_braking_in_auto_d.load(std::memory_order_relaxed), g_cached_veh_mass_kg,
                    wheel_radius_m);
                s.jake_active.store(eb.jake_active, std::memory_order_relaxed);
                if (eb.jake_active && eb.jake_pulse && !g_last_jake_pulse && !ecs.is_electric && engine_on) {
                    const float rpm_share =
                        (cur_top_eb > 100.0f) ? std::clamp(cur_rpm_eb / cur_top_eb, 0.0f, 1.0f) : 0.5f;
                    ecs_trigger_exhaust_pop(ecs.ecs_id, true, std::clamp(0.28f + 0.30f * rpm_share, 0.25f, 0.60f));
                }
                g_last_jake_pulse = eb.jake_active && eb.jake_pulse;

                WheelBrakeCmd wb{};
                wb.gearbox = ecs.gearbox;
                wb.engine = ecs.engine;
                wb.vehicle_speed_ms = speed;
                if (abs_out.armed) {
                    wb.abs_active = true;
                    wb.abs_min_roll_factor = abs_out.min_roll_factor;
                    wb.forward_speed_ms = abs_fwd_spd;
                } else if (assist.brake_wheel_mask != 0) {
                    wb.wheel_mask = assist.brake_wheel_mask;
                    wb.esc_strength = assist.brake_wheel_strength;
                } else if (free_roll_eligible && speed_vec_ok && std::fabs(local_vy) > 0.04f) {
                    // Sync grounded wheel spin strictly to real measured chassis velocity so tires
                    // never rotate in place when stationary, yet spin 1:1 immediately once rolling.
                    wb.free_roll = true;
                    wb.forward_speed_ms = local_vy;
                } else if (eb.wheel_drag_slip > 0.001f && abs_fwd_spd > 2.0f) {
                    // Physics-based engine braking via driven-wheel drag (zero brake-pedal write,
                    // so brake lights stay off and Real Auto D never triggers brake-assisted downshifts).
                    wb.engine_brake_slip = eb.wheel_drag_slip;
                    wb.forward_speed_ms = abs_fwd_spd;
                }
                mid_hooks_set_wheel_brake(wb);

                const bool coast_idle_pin = free_roll_eligible && slope_now && speed <= 0.85f && eff_gas < 0.05f &&
                                            !ecs.is_electric && engine_on;
                const float coast_cap =
                    step_coast_idle_rpm_cap(coast_idle_pin, s.rpm.load(), s.idle_rpm.load(), dt_f, g_coast_rpm_cap);
                const bool rolling_bwd_now = speed_vec_ok && local_vy < -0.05f;
                const bool bwd_free_rev = free_roll_eligible && !cur_rev_state && rolling_bwd_now && eff_gas >= 0.05f &&
                                          !ecs.is_electric && engine_on;
                const float bwd_rev_rpm = step_backward_free_rev_rpm(bwd_free_rev, eff_gas, s.rpm.load(),
                                                                     s.idle_rpm.load(), s.top_rpm.load(), dt_f);
                const float launch_rpm = s.launch_target_rpm.load();
                const float dump_rpm = s.clutch_dump_target_rpm.load();
                const float lim_target_rpm = s.limiter_target_rpm.load();
                const float idle_clamp_rpm = (coast_cap > 0.0f && s.rpm.load() > coast_cap) ? coast_cap : 0.0f;
                const float direct_rpm =
                    (launch_rpm > 0.0f)
                        ? launch_rpm
                        : ((dump_rpm > 0.0f)
                               ? dump_rpm
                               : ((lim_target_rpm > 0.0f) ? lim_target_rpm
                                                          : ((bwd_rev_rpm > 0.0f) ? bwd_rev_rpm : idle_clamp_rpm)));
                if (!ecs.is_electric && direct_rpm > 0.0f) {
                    ecs_set_engine_rpm(ecs.engine, direct_rpm);
                }

                const float lim_cut = s.limiter_throttle_cut.load();
                const float lim_cap = (lim_cut > 0.001f) ? std::clamp(1.0f - lim_cut, 0.0f, 1.0f) : 1.0f;
                const float lc_cut = s.launch_throttle_cut.load();
                const float lc_cap = (lc_cut > 0.001f) ? std::clamp(1.0f - lc_cut, 0.0f, 1.0f) : 1.0f;
                const float kb_cap = (s.kb_soft_active.load(std::memory_order_relaxed) && !bo.active)
                                         ? std::clamp(s.kb_throttle_cap.load(), 0.20f, 1.0f)
                                         : 1.0f;
                const float tcs_cap = has_per_wheel ? tcs_out.throttle_scale : 1.0f;
                const float assist_cap_now = std::min({assist.throttle_cap, tcs_cap, da_out.throttle_cap});
                s.assist_throttle_cut.store(assist_cap_now < 0.999f ? std::clamp(1.0f - assist_cap_now, 0.0f, 1.0f)
                                                                    : 0.0f);
                const auto trig_mode =
                    static_cast<TriggerFeedbackMode>(s.live_trigger_grip_feedback.load(std::memory_order_relaxed));
                const bool haptics_ok = !s.pause_menu_open.load(std::memory_order_relaxed) &&
                                        !host_is_menu_open(g_host) && game_input_focus_allowed() && !bo.active &&
                                        !staged_lc && !cur_rev_state;
                const auto brake_fade_mode =
                    static_cast<BrakeFadeMode>(s.live_brake_heat_fade.load(std::memory_order_relaxed));
                BrakeHeatOutput bh_out{};
                if (brake_fade_mode != BrakeFadeMode::Off && wheels.sample_count >= 2u) {
                    if (!g_brake_heat.seeded()) {
                        std::array<float, 8> seed_temps{};
                        const std::size_t sn = std::min<std::size_t>(wheels.sample_count, seed_temps.size());
                        for (std::size_t wi = 0; wi < sn; ++wi) {
                            seed_temps[wi] = wheels.samples[wi].brake_temp_c;
                        }
                        g_brake_heat.seed_from_native(seed_temps, wheels.sample_count);
                    }
                    static std::uint64_t last_weather_ms = 0;
                    static float cached_rain = 0.0f;
                    static float cached_puddle = 0.0f;
                    static float cached_submerged = 0.0f;
                    static bool cached_rain_ok = false;
                    static bool cached_puddle_ok = false;
                    static bool cached_sub_ok = false;
                    if (last_weather_ms == 0 || now_t >= last_weather_ms + 250u) {
                        last_weather_ms = now_t;
                        cached_rain = read_weather_float_native(native::kGetRainLevel, &cached_rain_ok);
                        cached_puddle = read_weather_float_native(native::kGetRainPuddleLevel, &cached_puddle_ok);
                        cached_submerged = read_entity_submerged_level(veh_lo, veh_hi, &cached_sub_ok);
                    }
                    BrakeHeatInput bhi{};
                    bhi.mode = brake_fade_mode;
                    bhi.brake_input = eff_brake;
                    bhi.handbrake = abs_hb;
                    bhi.speed_mps = speed;
                    bhi.vehicle_mass_kg = g_cached_veh_mass_kg;
                    bhi.wheel_count = wheels.sample_count;
                    bhi.ambient_temp_c = s.outside_temp_c.load();
                    bhi.rain_level = cached_rain;
                    bhi.puddle_level = cached_puddle;
                    bhi.water_submerged = cached_submerged;
                    bhi.exempt = staged_lc || bo.active;
                    const std::size_t bn = std::min<std::size_t>(wheels.sample_count, bhi.grounded.size());
                    for (std::size_t wi = 0; wi < bn; ++wi) {
                        bhi.grounded[wi] = wheels.samples[wi].valid && wheels.samples[wi].grounded;
                        bhi.driven[wi] = wheels.samples[wi].valid && wheels.samples[wi].driven;
                    }
                    bh_out = g_brake_heat.step(bhi, dt_f);
                    if (s.live_log.load(std::memory_order_relaxed)) {
                        static std::uint64_t last_benv_log_ms = 0;
                        if (last_benv_log_ms == 0 || now_t >= last_benv_log_ms + 1000u) {
                            last_benv_log_ms = now_t;
                            const float cmult =
                                brake_convective_cooling_mult(bhi.mode, bhi.ambient_temp_c, bhi.rain_level,
                                                              bhi.puddle_level, speed, bhi.water_submerged);
                            const float rear_c = (wheels.sample_count == 2u)
                                                     ? bh_out.wheel_temp_c[1]
                                                     : std::max(bh_out.wheel_temp_c[2], bh_out.wheel_temp_c[3]);
                            MT_INFO(
                                "brake-env: amb=%.1fC rain=%.2f(ok=%d) puddle=%.2f(ok=%d) sub=%.2f(ok=%d) mph=%.0f "
                                "mult=%.3fx peak=%.0fC front=%.0fC rear=%.0fC brk=%.2f mode=%d",
                                static_cast<double>(bhi.ambient_temp_c), static_cast<double>(bhi.rain_level),
                                cached_rain_ok ? 1 : 0, static_cast<double>(bhi.puddle_level), cached_puddle_ok ? 1 : 0,
                                static_cast<double>(bhi.water_submerged), cached_sub_ok ? 1 : 0,
                                static_cast<double>(speed * 2.2369363f), static_cast<double>(cmult),
                                static_cast<double>(bh_out.peak_temp_c),
                                static_cast<double>(std::max(bh_out.wheel_temp_c[0], bh_out.wheel_temp_c[1])),
                                static_cast<double>(rear_c), static_cast<double>(eff_brake),
                                static_cast<int>(bhi.mode));
                        }
                    }
                    mid_hooks_set_brake_heat_override(true, bh_out.wheel_glow_c.data(), wheels.sample_count);
                    s.brake_hot_active.store(bh_out.hot, std::memory_order_relaxed);
                    s.brake_fade_active.store(bh_out.fading, std::memory_order_relaxed);
                    s.brake_peak_temp_c.store(bh_out.peak_temp_c, std::memory_order_relaxed);
                } else {
                    g_brake_heat.reset();
                    mid_hooks_set_brake_heat_override(false, nullptr, 0u);
                    s.brake_hot_active.store(false, std::memory_order_relaxed);
                    s.brake_fade_active.store(false, std::memory_order_relaxed);
                    s.brake_peak_temp_c.store(0.0f, std::memory_order_relaxed);
                }

                const auto brake_fade_fb =
                    static_cast<BrakeFadeFeedbackMode>(s.live_brake_fade_feedback.load(std::memory_order_relaxed));
                const TriggerHapticsOut hap =
                    g_haptics.step(trig_mode, haptics_ok, wheels, eff_gas, eff_brake,
                                   has_per_wheel ? tcs_out.active : assist.tcs_active, tcs_cap, dt_f, bh_out.judder,
                                   brake_fade_fb, dl_pol.trigger_brake_fade_only);
                s.haptic_left_trigger.store(hap.left_trigger);
                s.haptic_right_trigger.store(hap.right_trigger);
                // Never zero kPedalGasKey during manual shift_cut: shift torque cut runs on the
                // engine torque hook (0x519cf90) so RAGE keeps seeing the driver's gas pedal and
                // never cancels active NOS or falls back to honking the vehicle horn across shifts.
                const float gas_cap = std::min({assist_cap_now, lim_cap, kb_cap, lc_cap});
                if (s.live_log.load(std::memory_order_relaxed) && (eff_gas >= 0.50f || staged_lc)) {
                    static std::uint64_t last_drag_log_ms = 0;
                    if (now_t >= last_drag_log_ms && (now_t - last_drag_log_ms) >= 100u) {
                        last_drag_log_ms = now_t;
                        MT_INFO(
                            "drag-diag: mph=%.1f g=%d rpm=%.0f tq=%.1f gcap=%.2f tcs=%.2f lc=%.2f st=%d lrpm=%.0f "
                            "lim=%d tcsA=%d escA=%d absA=%d slip=%.2f",
                            static_cast<double>(speed * 2.2369363f), s.gear.load(std::memory_order_relaxed),
                            static_cast<double>(s.rpm.load()), static_cast<double>(mid_hooks_last_engine_torque()),
                            static_cast<double>(gas_cap), static_cast<double>(tcs_cap), static_cast<double>(lc_cap),
                            staged_lc ? 1 : 0, static_cast<double>(launch_rpm),
                            s.limiter_cutting.load(std::memory_order_relaxed) ? 1 : 0,
                            s.tcs_active.load(std::memory_order_relaxed) ? 1 : 0,
                            s.esc_active.load(std::memory_order_relaxed) ? 1 : 0,
                            s.abs_active.load(std::memory_order_relaxed) ? 1 : 0,
                            static_cast<double>(tcs_out.worst_slip));
                    }
                }
                const float ret_floor = (s.manual.load(std::memory_order_relaxed) && !cur_rev_state &&
                                         !rolling_bwd_now && eff_brake <= kBrakeCancelNorm && gas_cap > 0.99f)
                                            ? std::clamp(s.rev_retention_floor.load(), 0.0f, 0.38f)
                                            : 0.0f;
                if (!cur_rev_state && should_apply_gas_cap(gas_cap, eff_gas)) {
                    write_vehicle_pedal(veh_lo, veh_hi, ecs.control, game::ecs::kPedalGasKey, gas_cap, 45);
                    g_gas_override_active = true;
                } else if (ret_floor > 0.001f && ret_floor > eff_gas) {
                    write_vehicle_pedal(veh_lo, veh_hi, ecs.control, game::ecs::kPedalGasKey, ret_floor, 45);
                    g_gas_override_active = true;
                } else if (g_gas_override_active) {
                    write_vehicle_pedal(veh_lo, veh_hi, ecs.control, game::ecs::kPedalGasKey,
                                        cur_rev_state ? 0.0f : eff_gas, 1);
                    g_gas_override_active = false;
                }

                const bool controlled_now = s.input_ready.load(std::memory_order_relaxed) && driving_now;
                const bool mismatch_brake_ecs =
                    controlled_now && s.uses_reverse_gear() && speed_vec_ok && eff_brake > kBrakeCancelNorm &&
                    eff_gas < 0.05f &&
                    ((!cur_rev_state && local_vy < -kStoppedSpeedMs) || (cur_rev_state && local_vy > kStoppedSpeedMs));
                const bool brake_fade_apply = bh_out.brake_mult < 0.995f && eff_brake > kBrakeCancelNorm &&
                                              !mismatch_brake_ecs && speed > 2.5f && !staged_lc && !bo.active;
                const float ecs_brake =
                    mismatch_brake_ecs
                        ? std::clamp(eff_brake, 0.0f, 1.0f)
                        : (brake_fade_apply ? std::clamp(eff_brake * bh_out.brake_mult, 0.08f, 1.0f) : 0.0f);
                if (ecs_brake > 0.01f) {
                    write_vehicle_pedal(veh_lo, veh_hi, ecs.control, game::ecs::kPedalBrakeKey, ecs_brake, 45);
                    g_brake_override_active = true;
                } else if (g_brake_override_active) {
                    write_vehicle_pedal(veh_lo, veh_hi, ecs.control, game::ecs::kPedalBrakeKey, eff_brake, 1);
                    g_brake_override_active = false;
                }
            } else {
                s.burnout_active.store(false, std::memory_order_relaxed);
                s.tcs_active.store(false, std::memory_order_relaxed);
                s.esc_active.store(false, std::memory_order_relaxed);
                s.abs_active.store(false, std::memory_order_relaxed);
                s.abs_cbc_active.store(false, std::memory_order_relaxed);
                s.brake_hot_active.store(false, std::memory_order_relaxed);
                s.brake_fade_active.store(false, std::memory_order_relaxed);
                s.brake_peak_temp_c.store(0.0f, std::memory_order_relaxed);
                g_brake_heat.reset();
                mid_hooks_set_brake_heat_override(false, nullptr, 0u);
                s.drift_assist_active.store(false, std::memory_order_relaxed);
                s.drift_steer_scale.store(1.0f);
                s.assist_throttle_cut.store(0.0f);
                s.driven_wheel_slip.store(0.0f);
                s.jake_active.store(false, std::memory_order_relaxed);
                g_last_jake_pulse = false;
                g_prev_eb_rpm = 0.0f;
                g_tcs.reset();
                g_drift_assist.reset();
                const auto trig_mode =
                    static_cast<TriggerFeedbackMode>(s.live_trigger_grip_feedback.load(std::memory_order_relaxed));
                const bool stock_haptics_ok = !dl_pol.trigger_brake_fade_only && driver_seat && !service_menu &&
                                              !s.is_paused(now_t) &&
                                              !s.pause_menu_open.load(std::memory_order_relaxed) &&
                                              !host_is_menu_open(g_host) && game_input_focus_allowed();
                if (stock_haptics_ok && trig_mode != TriggerFeedbackMode::Off) {
                    const WheelSpeeds stock_wheels = mid_hooks_poll_wheels();
                    const TriggerHapticsOut hap =
                        g_haptics.step(trig_mode, true, stock_wheels, eff_gas, eff_brake, false, 1.0f, dt_f);
                    s.haptic_left_trigger.store(hap.left_trigger);
                    s.haptic_right_trigger.store(hap.right_trigger);
                } else {
                    g_haptics.reset();
                    s.haptic_left_trigger.store(0.0f);
                    s.haptic_right_trigger.store(0.0f);
                }
                s.yield_gear_lock.store(false, std::memory_order_relaxed);
                s.on_slope.store(false, std::memory_order_relaxed);
                g_coast_rpm_cap = 0.0f;
                mid_hooks_set_wheel_brake({});
                mid_hooks_set_brake_heat_override(false, nullptr, 0u);
                if (g_gas_override_active) {
                    write_vehicle_pedal(veh_lo, veh_hi, ecs.control, game::ecs::kPedalGasKey, eff_gas, 1);
                    g_gas_override_active = false;
                }
                if (g_brake_override_active) {
                    write_vehicle_pedal(veh_lo, veh_hi, ecs.control, game::ecs::kPedalBrakeKey, eff_brake, 1);
                    g_brake_override_active = false;
                }
            }

            // 4b. Rev Limiter Controller Vibration (works across Manual, Real Auto, and Stock)
            {
                const auto rev_vib_mode =
                    static_cast<TriggerFeedbackMode>(s.live_rev_limiter_vibration.load(std::memory_order_relaxed));
                const bool rev_vib_ok = driver_seat && !service_menu && engine_on && !s.is_paused(now_t) &&
                                        !s.pause_menu_open.load(std::memory_order_relaxed) &&
                                        !host_is_menu_open(g_host) && game_input_focus_allowed();
                RevLimiterHapticsInput rhi{};
                rhi.mode = rev_vib_mode;
                rhi.limiter_mode = static_cast<RevLimiterMode>(s.live_rev_limiter.load(std::memory_order_relaxed));
                rhi.permitted = rev_vib_ok;
                rhi.rpm = s.rpm.load();
                rhi.top_rpm = s.top_rpm.load();
                rhi.ceiling_rpm = s.limiter_ceiling_rpm.load();
                rhi.raw_rt = pad_rt;
                rhi.limiter_cutting = s.limiter_cutting.load(std::memory_order_relaxed);
                rhi.limiter_cut_phase = s.limiter_cut_phase.load(std::memory_order_relaxed);
                rhi.dt_sec = dt_f;
                rhi.next_gear_ratio_step = s.next_gear_ratio_step.load();
                rhi.gear_shortness = s.gear_ratio_shortness.load();
                rhi.in_top_gear = s.in_top_gear.load(std::memory_order_relaxed);
                rhi.gear = s.gear.load(std::memory_order_relaxed);
                const bool has_turbo = resolve_turbo_fitted(g_cached_veh_factory_turbo, g_cached_veh_induction_modded);
                rhi.ceiling_seed_scale = (g_cached_veh_engine_modded && has_turbo)
                                             ? 1.18f
                                             : ((g_cached_veh_engine_modded || has_turbo) ? 1.10f : 1.0f);
                const GripRumbleOut rev_rumble = g_rev_haptics.step(rhi);
                // Publish the exact car/gear-aware optimal shift point window to the HUD Shift Light bar
                // (even when trigger haptics are Off) so red LEDs and shift flash match haptics 1:1.
                if (rhi.top_rpm > 100.0f) {
                    const float eff_ceil = std::max(rhi.top_rpm, g_rev_haptics.learned_ceiling_rpm);
                    const ShiftPointWindow sl_win =
                        compute_shift_point_window(eff_ceil, rhi.next_gear_ratio_step, rhi.in_top_gear,
                                                   g_rev_haptics.rpm_rate_smooth, rhi.gear_shortness);
                    s.shift_light_pre_rpm.store(sl_win.pre_start_rpm);
                    s.shift_light_start_rpm.store(sl_win.shift_start_rpm);
                    s.shift_light_opt_rpm.store(sl_win.optimal_rpm);
                } else {
                    s.shift_light_pre_rpm.store(0.0f);
                    s.shift_light_start_rpm.store(0.0f);
                    s.shift_light_opt_rpm.store(0.0f);
                }
                s.haptic_rumble_low.store(rev_rumble.low);
                s.haptic_rumble_high.store(rev_rumble.high);
                if (rev_rumble.exclusive_rt) {
                    s.haptic_right_trigger.store(rev_rumble.right_trigger);
                } else if (rev_rumble.right_trigger > 0.001f) {
                    s.haptic_right_trigger.store(std::max(s.haptic_right_trigger.load(), rev_rumble.right_trigger));
                }
                if (s.live_log.load(std::memory_order_relaxed) && rhi.top_rpm > 100.0f &&
                    (rhi.rpm >= rhi.top_rpm * 0.78f || rhi.limiter_cutting)) {
                    static std::uint64_t last_shift_log_ms = 0;
                    if (now_t >= last_shift_log_ms && (now_t - last_shift_log_ms) >= 75u) {
                        last_shift_log_ms = now_t;
                        const float eff_ceil = std::max(rhi.top_rpm, g_rev_haptics.learned_ceiling_rpm);
                        const ShiftPointWindow win =
                            compute_shift_point_window(eff_ceil, rhi.next_gear_ratio_step, rhi.in_top_gear,
                                                       g_rev_haptics.rpm_rate_smooth, rhi.gear_shortness);
                        MT_INFO(
                            "haptics-shift: g=%d rpm=%.0f sm=%.0f top=%.0f ceil=%.0f tq=%.1f rate=%.0f step=%.3f "
                            "pre=%.0f shift=%.0f opt=%.0f rt=%.2f excl=%d cut=%d",
                            s.gear.load(std::memory_order_relaxed), static_cast<double>(rhi.rpm),
                            static_cast<double>(g_rev_haptics.rpm_smooth), static_cast<double>(rhi.top_rpm),
                            static_cast<double>(eff_ceil), static_cast<double>(mid_hooks_last_engine_torque()),
                            static_cast<double>(g_rev_haptics.rpm_rate_smooth),
                            static_cast<double>(rhi.next_gear_ratio_step), static_cast<double>(win.pre_start_rpm),
                            static_cast<double>(win.shift_start_rpm), static_cast<double>(win.optimal_rpm),
                            static_cast<double>(rev_rumble.right_trigger), rev_rumble.exclusive_rt ? 1 : 0,
                            rhi.limiter_cutting ? 1 : 0);
                    }
                }
                update_pad_shake(s, rev_rumble.low, rev_rumble.high, now_t);
            }

            // 5. Exhaust Pops, Overrun Burble, Native PTFX Flames & Exhaust Smoke (driver only)
            if (driver_seat) {
                const bool fx_allowed = exhaust_fx_allowed(s.live_exhaust_on_stock.load(std::memory_order_relaxed),
                                                           g_cached_veh_engine_modded);
                const auto flame_mode =
                    fx_allowed ? static_cast<ExhaustFlameMode>(s.live_exhaust_flames.load(std::memory_order_relaxed))
                               : ExhaustFlameMode::Off;
                if (flame_mode != ExhaustFlameMode::Off) {
                    exhaust_fx_preload(g_host);
                }
                const std::uint32_t pop_seq = s.exhaust_pop_seq.load(std::memory_order_relaxed);
                const bool limiter_pop = (pop_seq != g_seen_pop_seq);
                g_seen_pop_seq = pop_seq;
                const float burble_int = s.live_burble_intensity.load();
                const bool rand_gap = s.live_exhaust_pop_interval_random.load(std::memory_order_relaxed);
                const std::uint32_t pop_gap_lo =
                    rand_gap ? s.live_exhaust_pop_interval_min_ms.load(std::memory_order_relaxed)
                             : s.live_exhaust_pop_interval_ms.load(std::memory_order_relaxed);
                const std::uint32_t pop_gap_hi =
                    rand_gap ? s.live_exhaust_pop_interval_max_ms.load(std::memory_order_relaxed) : 0u;
                const ExhaustOutput ex = g_exhaust.step(
                    fx_allowed && s.live_exhaust_pops.load(std::memory_order_relaxed),
                    fx_allowed && s.live_overrun_burble.load(std::memory_order_relaxed), burble_int,
                    s.live_burble_duration_ms.load(std::memory_order_relaxed), s.live_burble_min_rpm_pct.load(),
                    s.live_burble_min_speed_mph.load(), flame_mode,
                    s.live_exhaust_flame_interval_ms.load(std::memory_order_relaxed),
                    static_cast<ExhaustSmokeMode>(s.live_exhaust_smoke.load(std::memory_order_relaxed)),
                    ecs.is_electric, engine_on, limiter_pop, s.gear.load(std::memory_order_relaxed), eff_gas,
                    s.rpm.load(), s.top_rpm.load(), speed,
                    s.clutch.load(std::memory_order_relaxed) || s.neutral_gear.load(std::memory_order_relaxed), now_t,
                    s.live_exhaust_pop_min_rpm_pct.load(), s.live_exhaust_pop_chance.load(),
                    s.live_exhaust_pop_min.load(std::memory_order_relaxed),
                    s.live_exhaust_pop_max.load(std::memory_order_relaxed), pop_gap_lo,
                    s.live_burble_max_pops.load(std::memory_order_relaxed), pop_gap_hi);
                bool played_bang = false;
                if (ex.trigger_pop) {
                    ecs_trigger_exhaust_pop(ecs.ecs_id, false, std::max(0.65f, burble_int));
                    played_bang = true;
                } else if (ex.trigger_lift && !ex.trigger_flame) {
                    ecs_trigger_exhaust_pop(ecs.ecs_id, true, burble_int);
                }
                if (ex.trigger_flame) {
                    if (!played_bang) {
                        const float bang_int = (flame_mode == ExhaustFlameMode::Quickshift) ? 0.55f : 0.95f;
                        ecs_trigger_exhaust_pop(ecs.ecs_id, false, bang_int);
                    }
                    exhaust_fx_trigger_flame(g_host, veh_lo, veh_hi, flame_mode, s.live_exhaust_flame_scale.load());
                }
                if (ex.trigger_smoke) {
                    exhaust_fx_trigger_smoke(g_host, veh_lo, veh_hi, g_cached_veh_is_heavy_truck);
                }
            } else {
                g_exhaust.reset();
            }
        }
    } else {
        g_kinematics.reset();
        g_boost.reset();
        g_drag.reset();
        g_exhaust.reset();
        g_tcs.reset();
        g_drift_assist.reset();
        g_brake_heat.reset();
        g_haptics.reset();
        g_rev_haptics.reset_vehicle();
        g_last_fuel_ms = 0;
        g_last_jake_pulse = false;
        g_prev_eb_rpm = 0.0f;
        s.burnout_active.store(false, std::memory_order_relaxed);
        s.drift_assist_active.store(false, std::memory_order_relaxed);
        s.drift_steer_scale.store(1.0f);
        s.assist_throttle_cut.store(0.0f);
        s.driven_wheel_slip.store(0.0f);
        s.haptic_left_trigger.store(0.0f);
        s.haptic_right_trigger.store(0.0f);
        s.haptic_rumble_low.store(0.0f);
        s.haptic_rumble_high.store(0.0f);
        update_pad_shake(s, 0.0f, 0.0f, now_t);
        s.veh_ecs_id.store(0, std::memory_order_relaxed);
        s.veh_ecs_gearbox.store(0, std::memory_order_relaxed);
        s.veh_ecs_engine.store(0, std::memory_order_relaxed);
        s.forward_speed.store(0.0f);
        s.forward_speed_valid.store(false, std::memory_order_relaxed);
        s.yield_gear_lock.store(false, std::memory_order_relaxed);
        s.on_slope.store(false, std::memory_order_relaxed);
        g_coast_rpm_cap = 0.0f;
        mid_hooks_set_target(0, 0, 0, 0, false, 0.0f, false, now_t);
        mid_hooks_set_exhaust_volume_db(0.0f);
        mid_hooks_set_chassis_physics(false, false, 0u, 0.0f, 0.0f);
        mid_hooks_set_wheel_brake({});
        mid_hooks_set_brake_heat_override(false, nullptr, 0u);
    }
    const bool controlled_in_car =
        in_veh == InVehicle::Yes && driver_seat && s.input_ready.load(std::memory_order_relaxed) &&
        (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto);
    const bool controlled_driving = controlled_in_car && driving_now;
    const bool parked = controlled_in_car && !shop_or_cutscene && s.parked.load(std::memory_order_relaxed);
    const bool lt_held = eff_brake > kBrakeCancelNorm;
    const bool rt_held = eff_gas >= 0.05f;
    const bool brake_only = lt_held && !rt_held;
    const bool has_rev_gear = s.uses_reverse_gear();
    const bool kb_route_active = controlled_in_car && has_veh && !service_menu && !shop_or_cutscene && pad_rt < 0.05f &&
                                 pad_lt <= kBrakeCancelNorm;
    const bool kb_braking = kb_route_active && s.kb_brake.load() > kBrakeCancelNorm;
    const float stop_thresh = g_brake_hold_active ? 1.5f : (kStoppedSpeedMs + 0.1f);
    const float eff_stop_thresh = kb_braking ? std::max(stop_thresh, kKbStopThreshMs) : stop_thresh;
    const bool want_stopped_brake =
        controlled_driving && has_rev_gear && !service_menu && brake_only && speed <= eff_stop_thresh;
    const bool cur_in_rev = cur_rev_state;
    const bool fwd_valid = s.forward_speed_valid.load(std::memory_order_relaxed);
    const float fwd_spd = fwd_valid ? s.forward_speed.load() : 0.0f;
    const bool want_mismatch_brake =
        controlled_driving && has_rev_gear && !service_menu && brake_only && fwd_valid &&
        ((!cur_in_rev && fwd_spd < -kStoppedSpeedMs) || (cur_in_rev && fwd_spd > kStoppedSpeedMs));
    const bool launch_staged_hold =
        controlled_in_car && has_veh && !service_menu && s.launch_staged.load(std::memory_order_relaxed);
    const bool want_rev_kb_brake = kb_braking && has_rev_gear && cur_in_rev;
    const bool on_slope_now = s.on_slope.load(std::memory_order_relaxed);
    const bool neutral_stopped_rev = controlled_in_car && !service_menu && !on_slope_now &&
                                     s.neutral_gear.load(std::memory_order_relaxed) && speed <= 0.35f && rt_held;
    auto game_window_focused = []() -> bool {
        if (host_is_menu_open(g_host)) return false;
        return game_input_focus_allowed();
    };
    const bool user_hb_held = s.user_handbrake.load(std::memory_order_relaxed) ||
                              (game_window_focused() && (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0);

    const bool dmg_enabled = s.live_engine_damage.load(std::memory_order_relaxed);
    const bool stall_enabled = s.live_stall_engine.load(std::memory_order_relaxed);
    has_veh = has_veh && (in_veh == InVehicle::Yes || s.stalled.load(std::memory_order_relaxed));

    const bool want_auto_brake_lights =
        has_veh && driver_seat && !user_hb_held && !s.neutral_gear.load(std::memory_order_relaxed) &&
        !s.parked.load(std::memory_order_relaxed) && !s.in_reverse.load(std::memory_order_relaxed) &&
        !(controlled_in_car && s.live_idle_creep.load(std::memory_order_relaxed)) &&
        should_hold_auto_brake_lights(s.live_auto_brake_lights.load(std::memory_order_relaxed),
                                      in_veh == InVehicle::Yes, s.manual.load(std::memory_order_relaxed), engine_on,
                                      g_auto_brake_lights_active, speed, driver_gas, driver_brake,
                                      driving_now ? s.engine_throttle.load() : 0.0f);

    // In Park, Launch Control staging, or revving at a full stop in Neutral: hold native handbrake
    // so revving never creeps forward or burns out. Keep brake lights illuminated when holding
    // brakes or when auto-brake-lights applies while stopped and revving in Neutral/handbrake.
    if ((parked || want_stopped_brake || want_mismatch_brake || want_rev_kb_brake || launch_staged_hold ||
         neutral_stopped_rev) &&
        has_veh) {
        if ((g_brake_hold_active || g_handbrake_active || g_auto_brake_lights_active) &&
            (g_brake_veh_lo != veh_lo || g_brake_veh_hi != veh_hi)) {
            release_brake_hold();
        }
        g_brake_veh_lo = veh_lo;
        g_brake_veh_hi = veh_hi;
        if (g_auto_brake_lights_active && !want_auto_brake_lights) {
            g_auto_brake_lights_active = false;
            set_vehicle_flag(native::kSetVehicleBrakeLights, veh_lo, veh_hi, false);
        }
        if ((want_stopped_brake || want_mismatch_brake || want_rev_kb_brake) && !parked && !launch_staged_hold &&
            !neutral_stopped_rev) {
            g_brake_hold_active = true;
            const float brake_amt = (want_stopped_brake && !want_mismatch_brake)
                                        ? 1.0f
                                        : std::clamp(want_rev_kb_brake ? 1.0f : eff_brake, 0.0f, 1.0f);
            set_vehicle_brake_amount(veh_lo, veh_hi, brake_amt);
        } else if (g_brake_hold_active) {
            g_brake_hold_active = false;
            set_vehicle_brake_amount(veh_lo, veh_hi, 0.0f);
        }
        const bool keep_lights = lt_held || want_auto_brake_lights;
        set_vehicle_flag(native::kSetVehicleBrakeLights, veh_lo, veh_hi, keep_lights);
        const bool hold_hb =
            parked || launch_staged_hold || neutral_stopped_rev || (want_stopped_brake && speed <= 0.25f);
        if (hold_hb) {
            g_handbrake_active = true;
            set_vehicle_flag(native::kSetVehicleHandbrake, veh_lo, veh_hi, true);
        } else if (g_handbrake_active) {
            g_handbrake_active = false;
            set_vehicle_flag(native::kSetVehicleHandbrake, veh_lo, veh_hi, false);
        }
    } else if (want_auto_brake_lights || (has_veh && controlled_in_car && !service_menu && lt_held)) {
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
        const bool decoupled =
            s.neutral_gear.load(std::memory_order_relaxed) || s.clutch.load(std::memory_order_relaxed);
        if (has_veh && controlled_in_car && !service_menu && !lt_held && !user_hb_held && decoupled &&
            (on_slope_now || speed > 0.35f)) {
            // Clear RAGE's standstill wheel-brake latch on real slopes or while genuinely rolling
            // in Neutral / Clutch-in so wheels rotate freely down hills without turning flat
            // ground into zero-friction ice when stationary.
            set_vehicle_flag(native::kSetVehicleHandbrake, veh_lo, veh_hi, false);
            set_vehicle_brake_amount(veh_lo, veh_hi, 0.0f);
        }
    }
    s.brake_hold_active.store(g_brake_hold_active, std::memory_order_relaxed);

    // Keep reverse backup lamps solidly illuminated in Manual & Real Auto whenever Reverse gear
    // is selected (even while braking, stopped, or between idle-creep pulses). Native Auto stays
    // 100% vanilla by releasing any override immediately.
    const bool want_reverse_lights = should_hold_reverse_lights(
        controlled_in_car, has_veh && in_veh == InVehicle::Yes, driver_seat, engine_on,
        s.in_reverse.load(std::memory_order_relaxed), s.parked.load(std::memory_order_relaxed),
        s.neutral_gear.load(std::memory_order_relaxed));
    const std::uint32_t rev_ecs_id = (g_cached_ecs_info.valid && g_cached_ecs_lo == veh_lo && g_cached_ecs_hi == veh_hi)
                                         ? g_cached_ecs_info.ecs_id
                                         : 0u;
    if (want_reverse_lights && rev_ecs_id != 0u) {
        if (g_rev_light_active && g_rev_light_ecs_id != rev_ecs_id) {
            release_reverse_light_override();
        }
        if (ecs_set_reverse_light_override(rev_ecs_id, true)) {
            g_rev_light_active = true;
            g_rev_light_ecs_id = rev_ecs_id;
        }
    } else if (g_rev_light_active) {
        release_reverse_light_override();
    }

    // Car-aware engine wear from intentional sustained redlining, unloaded rev-bombing,
    // mechanical over-revving, and bad downshifts (manual mode only; normal top-gear driving
    // and off-throttle coasting never trigger wear).
    // Title build 1.0.2.1 GET/SET_VEHICLE_ENGINE_HEALTH uses normalized [0.0..1.0].
    if (manual_driving && dmg_enabled && has_veh) {
        const std::uint32_t shift_u = s.pending_shift_damage_mhp.exchange(0, std::memory_order_relaxed);
        const float dt_f = dt > 0.0 && dt < 0.5 ? static_cast<float>(dt) : 0.0f;
        const auto lim_mode = static_cast<RevLimiterMode>(s.live_rev_limiter.load(std::memory_order_relaxed));
        RedlineWearInput wear_in{};
        wear_in.enabled = true;
        wear_in.is_electric = s.is_electric.load(std::memory_order_relaxed);
        wear_in.soft_limiter = (lim_mode == RevLimiterMode::Soft);
        wear_in.hard_limiter = (lim_mode == RevLimiterMode::Hard);
        wear_in.limiter_cutting = s.limiter_cutting.load(std::memory_order_relaxed);
        wear_in.in_top_gear = s.in_top_gear.load(std::memory_order_relaxed);
        wear_in.unloaded = s.parked.load(std::memory_order_relaxed) || s.neutral_gear.load(std::memory_order_relaxed) ||
                           s.clutch.load(std::memory_order_relaxed) || (user_hb_held && speed <= 0.5f);
        wear_in.gear = s.gear.load(std::memory_order_relaxed);
        wear_in.scale = s.live_engine_damage_scale.load();
        wear_in.rpm = s.rpm.load();
        wear_in.top_rpm = s.top_rpm.load();
        wear_in.throttle = eff_gas;
        wear_in.coolant_temp_c = s.coolant_temp_c.load();
        wear_in.dt_sec = dt_f;
        const RedlineWearResult redline_res = evaluate_redline_wear(wear_in, g_redline_wear);
        g_accum_damage_hp += redline_res.damage_hp;
        g_accum_damage_hp += static_cast<float>(shift_u) * 1e-6f;
        if (g_accum_damage_hp >= 0.001f) {
            float hp = 0.0f;
            if (get_vehicle_engine_health(veh_lo, veh_hi, hp)) {
                const float next_hp = apply_engine_damage_floor(hp, g_accum_damage_hp);
                if (next_hp < hp) {
                    set_vehicle_engine_health(veh_lo, veh_hi, next_hp);
                    s.engine_health_pct.store(normalize_engine_health_pct(next_hp), std::memory_order_relaxed);
                    const char* cause_str =
                        shift_u > 0
                            ? "bad-shift"
                            : (redline_res.cause == RedlineWearCause::MechanicalOverRev
                                   ? "over-rev"
                                   : (redline_res.cause == RedlineWearCause::UnloadedRev ? "unloaded-rev" : "redline"));
                    static bool logged_once = false;
                    if (!logged_once || s.live_log.load(std::memory_order_relaxed)) {
                        logged_once = true;
                        MT_INFO("engine wear (%s): %.1f%% -> %.1f%% (-%.1f%%) rpm=%.0f/%.0f gear=%d", cause_str,
                                static_cast<double>(hp * 100.0f), static_cast<double>(next_hp * 100.0f),
                                static_cast<double>((hp - next_hp) * 100.0f), static_cast<double>(wear_in.rpm),
                                static_cast<double>(wear_in.top_rpm), s.gear.load(std::memory_order_relaxed));
                    }
                }
            }
            g_accum_damage_hp = 0.0f;
        }
    } else {
        if (!manual_in_car || !dmg_enabled) {
            s.pending_shift_damage_mhp.store(0, std::memory_order_relaxed);
        }
        g_redline_wear.reset();
        g_accum_damage_hp = 0.0f;
    }

    // Opt-in engine stall & restart in manual mode. Keep the stall branch active via
    // manual_in_car while stalled so a stopped engine (stale player_seen_ms) never
    // falls into the else branch and auto-restarts the engine behind the player's back.
    const bool stall_active =
        manual_in_car && stall_enabled && has_veh && (manual_driving || s.stalled.load(std::memory_order_relaxed));
    if (stall_active) {
        const float dt_f = dt > 0.0 && dt < 0.5 ? static_cast<float>(dt) : 0.0f;
        const bool was_stalled = s.stalled.load(std::memory_order_relaxed);
        const std::int32_t gear = s.gear.load(std::memory_order_relaxed);
        const StallStep step = step_stall_state(was_stalled, g_stall_sec, engine_on, manual_driving, parked,
                                                s.clutch.load(std::memory_order_relaxed), gear, speed, eff_gas, dt_f);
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
        if (g_host->query_capability(g_host->ctx, sv("natives"), &live) != VISE_OK || !live) return;
        g_natives_live = true;
        MT_INFO("vehicle probe: natives live");
    }
    shared().probe_seen_ms.store(now_ms(), std::memory_order_relaxed);
    const bool hidden = screen_hidden();
    shared().screen_hidden.store(hidden, std::memory_order_relaxed);
    if (hidden != g_last_hidden) {
        if (shared().live_log.load(std::memory_order_relaxed))
            MT_INFO("screen hidden (loading or faded out): %s", hidden ? "yes" : "no");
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
    g_startup_unlatch_done = false;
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
    // Note: during host shutdown (state_ == stopping), invoke_native returns VISE_ERR_UNAVAILABLE,
    // so release_brake_hold() best-efforts when available and clears all local state cleanly.
    sdl_rumble_bridge_shutdown();
    wgi_rumble_bridge_shutdown();
    gameinput_rumble_bridge_shutdown();
    release_brake_hold();
    release_reverse_light_override();
    g_cached_veh_lo = 0;
    g_cached_veh_hi = 0;
    g_cached_veh_is_land = true;
    g_cached_veh_is_plane = false;
    g_cached_veh_factory_turbo = false;
    g_cached_veh_engine_modded = false;
    g_cached_veh_induction_modded = false;
    g_last_mod_probe_ms = 0;
    shared().in_plane.store(false, std::memory_order_relaxed);
    g_last_veh_lo = 0;
    g_last_veh_hi = 0;
    g_exit_ticks = 0;
    g_startup_unlatch_done = false;
    if (vise_handle_valid(g_tick) && host != nullptr && host->unregister_tick != nullptr) {
        host->unregister_tick(host->ctx, g_tick);
    }
    g_tick = {};
    g_host = nullptr;
    shared().in_vehicle.store(static_cast<std::int8_t>(InVehicle::Unknown), std::memory_order_relaxed);
    shared().screen_hidden.store(false, std::memory_order_relaxed);
    shared().phone_open.store(false, std::memory_order_relaxed);
    g_phone_grace.reset();
    g_last_phone_open = false;
}

}  // namespace mt::plugin
