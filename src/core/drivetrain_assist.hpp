// Pure drivetrain physics & driving assist state machines (no Win32 / VISE):
// Launch Control, Two-Pedal Burnout & Line-Lock, Rev Limiter, Engine Braking,
// Clutch Bite & Rev Retention, Auto-Mode Upgrades, TCS, ESC, Power-Slide
// Protection, Heavy Truck Range & Splitter + Jake Brake, and Struggle Grace.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "core/config.hpp"

namespace mt {

// ---- Temporary Manual -> Native Auto Switch (Weapon / Phone) ----------------
// Returns a target DriveMode when the mode should switch, or std::nullopt when unchanged.
[[nodiscard]] inline std::optional<DriveMode> step_temp_auto_switch(bool in_driver_seat, bool trigger_active,
                                                                    DriveMode current_mode,
                                                                    std::optional<DriveMode>& saved_mode) noexcept {
    if (!in_driver_seat) {
        saved_mode.reset();
        return std::nullopt;
    }
    if (trigger_active) {
        if (current_mode == DriveMode::Manual) {
            if (saved_mode.has_value()) {
                // User manually switched back to Manual while active; don't fight them.
                saved_mode.reset();
                return std::nullopt;
            }
            saved_mode = DriveMode::Manual;
            return DriveMode::Stock;
        }
        if (saved_mode.has_value() && current_mode != DriveMode::Stock) {
            // User manually changed mode while active; don't fight them on release.
            saved_mode.reset();
        }
        return std::nullopt;
    }
    if (saved_mode.has_value()) {
        const DriveMode restore = *saved_mode;
        saved_mode.reset();
        if (current_mode == DriveMode::Stock) {
            return restore;
        }
    }
    return std::nullopt;
}

[[nodiscard]] inline std::optional<DriveMode> step_weapon_auto_switch(bool enabled, bool in_driver_seat, bool ped_armed,
                                                                      DriveMode current_mode,
                                                                      std::optional<DriveMode>& saved_mode) noexcept {
    return step_temp_auto_switch(in_driver_seat, enabled && ped_armed, current_mode, saved_mode);
}

// ---- Full-duration suppression with post-release grace (carjack / grapple / phone) ----
struct HoldWithGrace {
    bool active = false;
    std::uint64_t release_until_ms = 0;

    bool update(std::uint64_t now_ms, bool raw_active, std::uint64_t grace_ms = 300) {
        if (raw_active) {
            active = true;
            release_until_ms = now_ms + grace_ms;
            return true;
        }
        if (active && now_ms < release_until_ms) {
            return true;
        }
        active = false;
        return false;
    }

    void reset() {
        active = false;
        release_until_ms = 0;
    }
};

// ---- Launch Control ---------------------------------------------------------
struct LaunchOutput {
    bool staged = false;
    bool ready = false;
    bool spool_audio = false;
    float throttle_cap =
        1.0f;  // 0..1 cap during controlled post-release launch ramp (kept 1.0 while staging for full boost)
    float stage_torque_cap =
        1.0f;  // 0..1 engine torque cap during staging (holds car planted while throttle keeps turbo spooled)
    float target_rpm = 0.0f;  // > 0 when holding staging RPM
    float target_engine_rpm =
        -1.0f;  // >= 0: write directly to engine angular velocity (2-step bounce / anti-bog floor)
};

struct LaunchController {
    bool staged = false;
    bool release_active = false;
    std::uint64_t launch_started_ms = 0;
    std::uint64_t release_started_ms = 0;
    std::uint64_t ramp_until_ms = 0;
    float stage_seed_rpm = 0.0f;
    float release_target_rpm = 0.0f;

    LaunchOutput step(LaunchMode mode, float rpm_pct, bool turbo_spool, bool in_first_or_auto, bool parked,
                      bool neutral, float road_speed_ms, float raw_rt, float raw_lt, bool clutch_held, float rpm,
                      float top_rpm, std::uint64_t now_ms, LaunchTrigger trigger = LaunchTrigger::BrakeGas,
                      bool handbrake_held = false);

    void reset() {
        staged = false;
        release_active = false;
        launch_started_ms = 0;
        release_started_ms = 0;
        ramp_until_ms = 0;
        stage_seed_rpm = 0.0f;
        release_target_rpm = 0.0f;
    }
};

// ---- Native Two-Pedal Standing Burnout Detection ----------------------------
struct BurnoutOutput {
    bool active = false;
    bool suppress_reverse = false;  // prevent brake+gas from flipping into reverse
    float rear_gas_floor = 0.0f;
};

BurnoutOutput evaluate_burnout(bool parked, bool neutral, bool in_reverse, float road_speed_ms, float raw_rt,
                               float raw_lt, bool clutch_held);

// ---- Rev Limiter (Stock / Soft / Hard Cut) ----------------------------------
struct RevLimiterOutput {
    bool cutting = false;
    bool cut_phase = false;  // true during Hard limiter fuel-cut trough (false on recovery burst)
    float throttle_mult = 1.0f;
    float target_rpm = -1.0f;  // >= 0: write directly to engine angular velocity (no dead-pedal throttle cut)
    float ceiling_rpm = 0.0f;  // > 0: captured peak RPM while limiter is engaged
    bool pop_trigger = false;
};

struct RevLimiter {
    std::uint64_t next_bounce_ms = 0;
    std::uint64_t peak_seen_ms = 0;
    float peak_rpm = 0.0f;
    float ceiling_rpm = 0.0f;
    bool limiter_engaged = false;
    bool cut_phase = false;

    RevLimiterOutput step(RevLimiterMode mode, float rpm, float top_rpm, float raw_rt, std::uint64_t now_ms,
                          float gear_shortness = 1.0f);

    void reset() {
        next_bounce_ms = 0;
        peak_seen_ms = 0;
        peak_rpm = 0.0f;
        ceiling_rpm = 0.0f;
        limiter_engaged = false;
        cut_phase = false;
    }
};

// ---- Engine Braking & Jake Brake --------------------------------------------
struct EngineBrakeOutput {
    float wheel_drag_slip = 0.0f;  // 0..0.15 driven-wheel negative longitudinal slip (physics drag, no brake pedal)
    bool jake_active = false;
    bool jake_pulse = false;
};

EngineBrakeOutput evaluate_engine_braking(EngineBrakeMode mode, bool jake_enabled, bool is_heavy_truck,
                                          bool controlled_mode, bool clutch, bool parked, bool neutral, bool in_reverse,
                                          float raw_rt, float raw_lt, float road_speed_ms, float rpm, float top_rpm,
                                          std::uint64_t now_ms, float total_drive_ratio = 6.0f,
                                          float rpm_drop_rate_norm = 0.0f, bool is_auto_d_mode = false,
                                          bool allow_in_auto_d = true, float vehicle_mass_kg = 1550.0f,
                                          float wheel_radius_m = 0.34f);

// ---- Clutch Bite & Free-Rev Audio Pitch -------------------------------------
struct ClutchBiteState {
    float engagement = 1.0f;  // 0 = fully open, 1 = fully locked
    float free_rev_norm = 0.0f;
    float retained_rpm = 0.0f;
    std::uint64_t shift_hang_until_ms = 0;

    // Updates smooth clutch engagement ramp, RPM retention, and free-rev audio pitch (0..1).
    void step(bool clutch_held, bool neutral, float bite_point, bool rev_retention, float raw_rt, float engine_rpm,
              float top_rpm, float dt_sec);

    // Latches current engine RPM on a manual gear shift for a brief rev-hang window.
    void on_shift(float engine_rpm, std::uint64_t now_ms);

    // Smooth wheel-torque multiplier [0..1] for RAGE kDriveStateClutch (4) during clutch catch.
    float clutch_slip_scale() const;

    // Gentle rev-hang / rev-match throttle floor [0..0.38] to preserve RPM momentum across
    // shifts and clutch launches when rev_retention is enabled (0 when braking or disabled).
    float rev_retention_throttle_floor(bool rev_retention, bool clutch_held, bool braking, float road_speed_ms,
                                       float engine_rpm, float top_rpm, std::uint64_t now_ms) const;

    void reset() {
        engagement = 1.0f;
        free_rev_norm = 0.0f;
        retained_rpm = 0.0f;
        shift_hang_until_ms = 0;
    }
};

// ---- Clutch Dumping (Flywheel Kinetic-Energy Launch / Drift Clutch-Kick) -----
struct ClutchDumpOutput {
    bool active = false;
    bool instant_lockup = false;     // snaps clutch engagement to 1.0 (bypasses soft progressive slip)
    float torque_mult = 1.0f;        // 1.0..1.85 temporary flywheel-shock torque multiplier
    float target_engine_rpm = 0.0f;  // >0 anti-bog RPM floor during low-speed standing clutch dump
};

struct ClutchDumpState {
    bool was_decoupled = false;
    float peak_decoupled_rpm = 0.0f;
    bool active = false;
    float dump_intensity = 0.0f;
    float dump_peak_rpm = 0.0f;
    std::uint64_t started_ms = 0;
    std::uint64_t duration_ms = 0;

    ClutchDumpOutput step(bool permitted, bool decoupled, bool parked, float raw_rt, float raw_lt, float road_speed_ms,
                          float engine_rpm, float top_rpm, float dt_sec, std::uint64_t now_ms) noexcept;

    void reset() noexcept {
        was_decoupled = false;
        peak_decoupled_rpm = 0.0f;
        active = false;
        dump_intensity = 0.0f;
        dump_peak_rpm = 0.0f;
        started_ms = 0;
        duration_ms = 0;
    }
};

// ---- Traction Control (TCS / ASR) & ESC / Look-Ahead Drift Assist -----------
struct WheelSample {
    float rolling_mps = 0.0f;       // omega * radius (m/s)
    float longitudinal_mps = 0.0f;  // wheel + 0xb94 ground speed along wheel (m/s)
    float lateral_mps = 0.0f;       // wheel + 0xb90 lateral scrub speed (m/s)
    bool grounded = false;          // wheel + 0xa0 contact count > 0
    bool driven = false;            // (wheel + 0x1198) & 0x10 != 0
    bool valid = false;
    float radius_m = 0.34f;     // info + 0x1290 wheel radius (m)
    float brake_temp_c = 0.0f;  // info + 0x13dc native brake rotor temperature (0..800 C)
};

struct WheelSpeeds {
    float fl = 0.0f;
    float fr = 0.0f;
    float rl = 0.0f;
    float rr = 0.0f;
    bool valid = false;
    std::array<WheelSample, 8> samples{};
    std::uint8_t sample_count = 0;
};

struct TcsOutput {
    float throttle_scale = 1.0f;  // 0..1 cap on driver's throttle
    float worst_slip = 0.0f;      // 0..1 worst grounded driven-wheel forward slip ratio
    bool active = false;
};

// Physics-accurate per-wheel Traction Control (ported from DriveLab, MIT License):
// evaluates grounded driven wheels only (supports FWD/RWD/AWD), exempts standing launches
// below 20 MPH so launches never bog, and uses fast 30 ms attack / smooth 280 ms release.
struct TractionControlState {
    float scale = 1.0f;

    TcsOutput step(AssistLevel level, bool burnout_active, float raw_rt, const WheelSpeeds& wheels, float dt_sec);

    void reset() noexcept { scale = 1.0f; }
};

// ---- Anti-Lock Brakes (ABS) for Cars & Motorbikes ---------------------------
struct AbsOutput {
    bool armed = false;            // true when braking above low-speed cutoff with ABS enabled (physics clamp active)
    bool active = false;           // true when any grounded wheel's braking slip exceeds target (HUD ABS badge)
    bool cbc_active = false;       // true when active AND Cornering Brake Control is lifting roll floor for steering
    float min_roll_factor = 0.0f;  // minimum rolling-speed ratio vs chassis speed
    float worst_slip = 0.0f;       // worst grounded wheel braking slip in [0, 1]
};

// Evaluates per-wheel braking slip for both 2-wheel motorbikes and 4+ wheel cars, with Cornering
// Brake Control (CBC) that raises the wheel-roll floor while steering to preserve lateral grip.
// Disengages cleanly below 3.0 m/s (~6.7 mph) for crisp full stops and yields when handbrake is held.
AbsOutput evaluate_abs(AssistLevel level, bool burnout_active, bool handbrake_held, float raw_lt,
                       float forward_speed_ms, const WheelSpeeds& wheels, float steering_x = 0.0f) noexcept;

// Signed body slip angle in degrees from local vehicle velocity (local_vx = right, local_vy = forward).
// Positive when travelling to the right of the nose (matching right-stick/steer sign); 0 when reversing.
float compute_body_slip_angle_deg(float local_vx, float local_vy) noexcept;

struct DriftAssistOutput {
    float steer_scale = 1.0f;   // 0.45..1.00 (always 1.00 when counter-steering out of a slide)
    float throttle_cap = 1.0f;  // 0.30..1.00 (cut halved while actively counter-steering)
    bool active = false;
};

// Look-Ahead Drift Assist (ported from DriveLab, MIT License):
// tracks body slip angle + 0.25 s slip-rate look-ahead above 25-45 MPH, eases throttle and
// further-into-slide steering to prevent spinouts, and passes counter-steering 100% untouched.
struct DriftAssistState {
    float steer_scale = 1.0f;
    float throttle = 1.0f;
    float last_body = -1.0f;
    float rate = 0.0f;
    bool active = false;

    DriftAssistOutput step(DriftAssistLevel level, bool permitted, float raw_rt, float speed_ms, float slip_angle_deg,
                           float steering_x, float dt_sec);

    void reset() noexcept {
        steer_scale = 1.0f;
        throttle = 1.0f;
        last_body = -1.0f;
        rate = 0.0f;
        active = false;
    }
};

struct AssistOutput {
    bool tcs_active = false;
    bool esc_active = false;
    bool yield_gear_lock = false;       // Power-Slide Protection: let gearbox yield during big slide
    float throttle_cap = 1.0f;          // 0..1 combined TCS/ESC throttle trim
    std::uint8_t brake_wheel_mask = 0;  // bit0=FL, bit1=FR, bit2=RL, bit3=RR
    float brake_wheel_strength = 0.0f;  // 0..1 per-wheel angular speed clamp
};

AssistOutput evaluate_driving_assists(AssistLevel tcs, AssistLevel esc, bool power_slide_protect, bool burnout_active,
                                      float road_speed_ms, float raw_rt, float drift_angle_deg, float lateral_vel,
                                      const WheelSpeeds& wheels);

// ---- Heavy Truck Range & Splitter Multiplier --------------------------------
inline float truck_final_drive_multiplier(TruckMode mode, bool is_heavy_truck, bool low_range, bool split_hi) {
    if (mode == TruckMode::Off) return 1.0f;
    if (mode == TruckMode::Auto && !is_heavy_truck) return 1.0f;
    float mult = low_range ? 1.55f : 1.0f;
    if (split_hi) mult *= 0.88f;
    return mult;
}

// ---- Automatic Mode Temporary Manual Override -------------------------------
struct AutoTempManual {
    std::int32_t gear = 0;  // 0 = pure auto, > 0 = held driver gear
    std::uint64_t last_input_ms = 0;

    std::int32_t step(bool enabled, bool is_manual_mode, std::int32_t shift_delta, std::int32_t current_gear,
                      std::int32_t max_gear, float road_speed_ms, float raw_rt, std::uint64_t now_ms);

    void reset() {
        gear = 0;
        last_input_ms = 0;
    }
};

// ---- DriveLab Runtime Coexistence Policy ------------------------------------
// When DriveLab is detected in the same process, defer overlapping chassis/assist
// features (Tyre Heat, Rear-Wheel Steering, Look-Ahead Drift Assist, and tire-slip
// trigger rumble) to DriveLab while preserving NativeTransmission's unique Brake
// Fade left-trigger feedback and all transmission, shifting, clutch, ABS, TCS/ESC,
// engine braking, exhaust, and HUD features.
struct DriveLabCoexistencePolicy {
    bool tyre_heat_enabled = false;
    bool rear_wheel_steering_enabled = false;
    DriftAssistLevel drift_assist = DriftAssistLevel::Off;
    bool trigger_brake_fade_only = false;

    bool operator==(const DriveLabCoexistencePolicy&) const = default;
};

inline DriveLabCoexistencePolicy resolve_drivelab_coexistence(bool drivelab_detected, bool user_tyre_heat,
                                                              bool user_rear_wheel_steering,
                                                              DriftAssistLevel user_drift_assist) noexcept {
    if (!drivelab_detected) {
        return {user_tyre_heat, user_rear_wheel_steering, user_drift_assist, false};
    }
    return {false, false, DriftAssistLevel::Off, true};
}

}  // namespace mt
