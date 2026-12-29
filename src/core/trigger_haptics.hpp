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

    TriggerHapticsOut step(TriggerFeedbackMode mode, bool permitted, const WheelSpeeds& wheels, float raw_rt,
                           float raw_lt, bool tcs_active, float tcs_scale, float dt_sec) noexcept;

    void reset() noexcept {
        right_slip.reset();
        left_brake.reset();
        clock_sec = 0.0;
    }
};

}  // namespace mt
