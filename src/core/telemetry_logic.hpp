// Pure telemetry & performance timer math (no Win32 / VISE):
// G-Force Globe, Drift Angle & Timer, Next-Gear RPM Preview, Shift Latency,
// Boost Gauge smoothing, and Drag / Sprint / Braking Timers.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mt {

// ---- G-Force & Drift Telemetry ----------------------------------------------
struct KinematicsTracker {
    float prev_vx = 0.0f;
    float prev_vy = 0.0f;
    float prev_fwd_x = 0.0f;
    float prev_fwd_y = 0.0f;
    bool has_prev = false;
    bool has_prev_fwd = false;
    float g_lat = 0.0f;
    float g_lon = 0.0f;
    float drift_angle_deg = 0.0f;
    float drift_timer_sec = 0.0f;
    float drift_grace_sec = 0.0f;

    // local_vx: lateral m/s (+right), local_vy: forward m/s (+forward).
    // Optional world XY forward vector (fwd_x, fwd_y) adds true centripetal cornering G (omega * v_y).
    void update(float local_vx, float local_vy, float dt_sec, bool has_fwd = false, float fwd_x = 0.0f,
                float fwd_y = 0.0f);

    void reset() { *this = {}; }
};

struct GForceDotOffset {
    float dx = 0.0f;  // +right on screen (turning left -> dot right; turning right -> dot left)
    float dy = 0.0f;  // +down on screen  (accelerating -> dot down/back; braking -> dot up/forward)
};

// Maps car-frame acceleration (g_lat: +right, g_lon: +forward) to inertial G-meter dot pixel offset.
[[nodiscard]] inline GForceDotOffset compute_gforce_dot_offset(float g_lat, float g_lon, float max_radius_px) noexcept {
    if (!(max_radius_px > 0.0f) || !std::isfinite(g_lat) || !std::isfinite(g_lon)) return {};
    const float gx = std::clamp(g_lat, -2.0f, 2.0f);
    const float gy = std::clamp(g_lon, -2.0f, 2.0f);
    // Inertial force opposes vehicle acceleration:
    //   accelerating forward (+g_lon) -> pushes ball backward (+dy, down on screen)
    //   braking              (-g_lon) -> throws ball forward  (-dy, up on screen)
    //   turning right        (+g_lat) -> pushes ball outward  (-dx, left on screen)
    //   turning left         (-g_lat) -> pushes ball outward  (+dx, right on screen)
    float dx = -gx * max_radius_px;
    float dy = gy * max_radius_px;
    const float mag = std::hypot(dx, dy);
    if (mag > max_radius_px && mag > 0.0001f) {
        dx *= max_radius_px / mag;
        dy *= max_radius_px / mag;
    }
    return {dx, dy};
}

// ---- Vehicle Mod Slot & Boost Gauge Helpers ---------------------------------
// Returns true when VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE reports
// a non-stock upgrade item hash (stock returns 0 or 0xFFFFFFFF).
[[nodiscard]] inline bool is_mod_slot_upgraded(std::uint32_t item_hash) noexcept {
    return item_hash != 0u && item_hash != 0xFFFFFFFFu;
}

// Returns true when exhaust pops, overrun burbles, and exhaust flames are allowed.
// By default (allow_on_stock == false), requires at least a Stage 1 Engine upgrade.
[[nodiscard]] inline bool exhaust_fx_allowed(bool allow_on_stock, bool engine_modded) noexcept {
    return allow_on_stock || engine_modded;
}

// Authoritative turbocharger presence for Boost Gauge visibility: true only on
// factory-turbocharged models or vehicles with an installed Induction/Turbo mod
// (avoids false positives from NA induction audio voices on street cars).
[[nodiscard]] inline bool resolve_turbo_fitted(bool factory_turbo, bool induction_modded) noexcept {
    return factory_turbo || induction_modded;
}

struct BoostTracker {
    float psi = 0.0f;
    float peak_psi = 0.0f;

    // raw_signal: 0..1 turbo voice signal (or estimated from engine load), load_pct: 0..100.
    void update(bool fitted, float raw_signal, float load_pct, float dt_sec);

    void reset() { *this = {}; }
};

// ---- Drag / Sprint / Quarter-Mile / Braking Timers --------------------------
struct DragTimerState {
    bool armed = false;
    bool running = false;
    float elapsed_sec = 0.0f;
    float distance_m = 0.0f;
    float t_0_60 = 0.0f;    // 0 -> 60 mph (26.8224 m/s)
    float t_0_100 = 0.0f;   // 0 -> 100 mph (44.704 m/s)
    float t_60_130 = 0.0f;  // 60 -> 130 mph (58.1152 m/s)
    float t_60_mark = 0.0f;
    float t_qmile = 0.0f;  // 402.336 m
    float qmile_trap_ms = 0.0f;

    // 60-0 braking distance tracker
    bool braking_run = false;
    float brake_dist_m = 0.0f;
    float last_brake_m = 0.0f;

    void update(float speed_ms, float raw_rt, float raw_lt, float dt_sec);

    void reset() { *this = {}; }
};

// ---- Next-Gear Projected RPM Preview ----------------------------------------
inline float compute_next_gear_rpm(float current_rpm, float current_ratio, float next_ratio) {
    if (!(current_rpm > 0.0f) || !(current_ratio > 0.001f) || !(next_ratio > 0.001f)) return 0.0f;
    return current_rpm * (next_ratio / current_ratio);
}

}  // namespace mt
