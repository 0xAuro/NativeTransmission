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
    bool has_prev = false;
    float g_lat = 0.0f;
    float g_lon = 0.0f;
    float drift_angle_deg = 0.0f;
    float drift_timer_sec = 0.0f;
    float drift_grace_sec = 0.0f;

    // local_vx: lateral m/s (+right), local_vy: forward m/s (+forward).
    void update(float local_vx, float local_vy, float dt_sec);

    void reset() { *this = {}; }
};

// ---- Vehicle Mod Slot & Boost Gauge Helpers ---------------------------------
// Returns true when VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE reports
// a non-stock upgrade item hash (stock returns 0 or 0xFFFFFFFF).
[[nodiscard]] inline bool is_mod_slot_upgraded(std::uint32_t item_hash) noexcept {
    return item_hash != 0u && item_hash != 0xFFFFFFFFu;
}

// Returns true when exhaust pops, overrun burbles, and exhaust flames are allowed.
// By default (allow_on_stock == false), only drivetrain-modded vehicles trigger exhaust FX.
[[nodiscard]] inline bool exhaust_fx_allowed(bool allow_on_stock, bool drivetrain_modded) noexcept {
    return allow_on_stock || drivetrain_modded;
}

// Latches turbo presence per vehicle so transient audio-voice dropouts or
// negative vacuum dips never hide the boost gauge mid-drive, and detects
// aftermarket turbo installs (induction_modded) immediately at idle.
[[nodiscard]] inline bool resolve_turbo_fitted(bool factory_turbo, bool induction_modded, bool& seen_turbo,
                                               bool probe_fitted, float probe_signal) noexcept {
    if (probe_fitted && std::isfinite(probe_signal) && probe_signal > 0.02f) {
        seen_turbo = true;
    }
    return factory_turbo || induction_modded || seen_turbo;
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
