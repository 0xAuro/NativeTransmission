// Pure controller trigger grip feedback state machines (ported from DriveLab, MIT License):
//   - RightSlipFeedbackState: two-stage rear/driven tire slip hum + past-limit spin step-up
//   - tcs_intervention_beat: 7.5 Hz smooth cosine beat on right trigger during TCS cut
//   - LeftBrakeFeedbackState: 7.5 Hz smooth ABS lockup pulse on left trigger under braking
//   - TriggerHapticsController: unified per-tick evaluator scaled by TriggerFeedbackMode
#pragma once

#include <cstdint>

#include "core/config.hpp"
#include "core/drivetrain_assist.hpp"

namespace mt {

struct TriggerHapticsOut {
    float left_trigger = 0.0f;   // 0..0.60 ABS / brake-lockup pulse demand
    float right_trigger = 0.0f;  // 0..0.60 tire-slip hum + 7.5 Hz TCS beat demand
};

struct RightSlipFeedbackState {
    float strength = 0.0f;
    float target = 0.0f;
    float missing_sec = 0.0f;

    float step(const WheelSpeeds& wheels, float throttle, float dt_sec, bool permitted = true) noexcept;
    void reset() noexcept {
        strength = 0.0f;
        target = 0.0f;
        missing_sec = 0.0f;
    }
};

// Smooth 7.5 Hz cosine beat layered onto the right trigger while TCS is actively cutting power.
float tcs_intervention_beat(float base_strength, float tcs_scale, double time_sec) noexcept;

struct LeftBrakeFeedbackState {
    float strength = 0.0f;
    float phase = 0.0f;

    float step(const WheelSpeeds& wheels, float brake, float dt_sec, bool permitted = true) noexcept;
    void reset() noexcept {
        strength = 0.0f;
        phase = 0.0f;
    }
};

struct TriggerHapticsController {
    RightSlipFeedbackState right_slip;
    LeftBrakeFeedbackState left_brake;
    double clock_sec = 0.0;
    float fade_press_sec = 0.0f;

    TriggerHapticsOut step(TriggerFeedbackMode mode, bool permitted, const WheelSpeeds& wheels, float raw_rt,
                           float raw_lt, bool tcs_active, float tcs_scale, float dt_sec, float brake_fade_judder = 0.0f,
                           BrakeFadeFeedbackMode brake_fade_fb = BrakeFadeFeedbackMode::SlowPulse,
                           bool brake_fade_only = false) noexcept;

    void reset() noexcept {
        right_slip.reset();
        left_brake.reset();
        clock_sec = 0.0;
        fade_press_sec = 0.0f;
    }
};

struct GripRumbleOut {
    float low = 0.0f;            // 0..1.0 low-frequency grip motor demand
    float high = 0.0f;           // 0..1.0 high-frequency grip motor demand
    float right_trigger = 0.0f;  // 0..1.0 right impulse trigger demand (under throttle finger)
    bool exclusive_rt = false;   // true during shift-now / limiter bounce: preempts slip hum for crisp troughs
};

struct RevLimiterHapticsInput {
    TriggerFeedbackMode mode = TriggerFeedbackMode::Off;
    RevLimiterMode limiter_mode = RevLimiterMode::Stock;
    bool permitted = false;
    float rpm = 0.0f;
    float top_rpm = 0.0f;
    float ceiling_rpm = 0.0f;
    float raw_rt = 0.0f;
    bool limiter_cutting = false;
    bool limiter_cut_phase = false;
    float dt_sec = 0.0f;
    float next_gear_ratio_step = 0.0f;  // live next_ratio / cur_ratio in (0, 1); 0 when unknown or top gear
    float gear_shortness = 0.0f;        // log-normalized gear leverage in [0, 1] (1=1st gear, 0=top gear)
    bool in_top_gear = false;           // true in highest forward gear (no upshift available)
    float ceiling_seed_scale = 1.0f;    // Frame-1 ceiling seed multiplier (1.0 stock NA, 1.10 modded/turbo, 1.18 both)
    int gear = 0;                       // current engaged gear (0 if unknown); resets shift latch on gear change
};

struct ShiftPointWindow {
    float pre_start_rpm = 0.0f;    // subtle trigger-only pre-warning onset
    float shift_start_rpm = 0.0f;  // focused optimal shift-now trigger zone onset
    float optimal_rpm = 0.0f;      // target optimal upshift RPM for this car & gear
};

// Transmission-agnostic log-normalized gear leverage in [0.0, 1.0]:
//   1.0 in 1st gear (shortest ratio, highest acceleration leverage), 0.0 in top gear.
// Invariant to final-drive scaling and works identically for 4-speed through 10-speed boxes.
float compute_gear_shortness(float cur_ratio, float first_ratio, float top_ratio) noexcept;

// Computes the acceleration-adaptive shift-point window for the current car and gear.
// Uses live redline (top_rpm), live next-gear ratio step (next_ratio / cur_ratio),
// live smoothed RPM climb rate (rpm_rate_per_sec), and transmission-agnostic gear_shortness:
//   - Wide gear drops (e.g. 1->2, step <= 0.60) target 99.5% redline; close ratios (step >= 0.88)
//     target 97.0% so the next gear lands in peak power.
//   - Lead time scales smoothly with gear_shortness from 150 ms in tall overdrive gears up to
//     300 ms in short 1st-gear WOT pulls (still proportional to live climb rate, so light-throttle
//     cruising never triggers early).
//   - In top gear (no next gear), returns a tight redline-only ramp with no early shift cue.
ShiftPointWindow compute_shift_point_window(float top_rpm, float next_gear_ratio_step, bool in_top_gear,
                                            float rpm_rate_per_sec, float gear_shortness = 0.0f) noexcept;

// Acceleration-adaptive shift-point and rev-limiter controller haptics:
//   1. Subtle trigger-only feather ramp approaching the shift point (grips silent)
//   2. Focused, isolated right-trigger shift-now kick at the kinematic shift window
//   3. Full grip + trigger bounce synced to Hard / Soft / Stock rev limiter
struct RevLimiterHapticsState {
    float low = 0.0f;
    float high = 0.0f;
    float right_trigger = 0.0f;
    float pulse_phase = 0.0f;
    float stock_redline_sec = 0.0f;
    float rpm_smooth = 0.0f;
    float prev_rpm_smooth = 0.0f;
    float rpm_rate_signed = 0.0f;
    float rpm_rate_smooth = 0.0f;  // positive climb rate (RPM/sec) derived from signed smoothed derivative
    float rpm_h0 = 0.0f;           // 3-sample history for lag-free median spike/dip rejection
    float rpm_h1 = 0.0f;
    float rpm_h2 = 0.0f;
    std::uint8_t rpm_hist_count = 0;
    float shift_hold_sec = 0.0f;   // 220 ms hold timer preventing shift-cue dropouts across dips/rate tapers
    float gear_settle_sec = 0.0f;  // 120 ms post-shift clutch settle (suppresses gear-change rate spikes)
    int last_gear = 0;
    float learned_ceiling_rpm = 0.0f;  // self-calibrated true rev ceiling for the current vehicle
    float learned_top_rpm = 0.0f;      // nominal top_rpm for which learned_ceiling_rpm was captured

    GripRumbleOut step(const RevLimiterHapticsInput& in) noexcept;

    // Resets active output & smoothing (e.g. off-throttle or menu pause) while preserving
    // the current vehicle's self-calibrated rev ceiling.
    void reset() noexcept {
        low = 0.0f;
        high = 0.0f;
        right_trigger = 0.0f;
        pulse_phase = 0.0f;
        stock_redline_sec = 0.0f;
        rpm_smooth = 0.0f;
        prev_rpm_smooth = 0.0f;
        rpm_rate_signed = 0.0f;
        rpm_rate_smooth = 0.0f;
        rpm_h0 = 0.0f;
        rpm_h1 = 0.0f;
        rpm_h2 = 0.0f;
        rpm_hist_count = 0;
        shift_hold_sec = 0.0f;
        gear_settle_sec = 0.0f;
        last_gear = 0;
    }

    // Full reset when exiting or switching vehicles (clears learned rev ceiling).
    void reset_vehicle() noexcept {
        reset();
        learned_ceiling_rpm = 0.0f;
        learned_top_rpm = 0.0f;
    }
};

}  // namespace mt
