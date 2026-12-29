#include "core/trigger_haptics.hpp"

#include <algorithm>
#include <cmath>

namespace mt {
namespace {

constexpr float kTwoPi = 6.2831853f;

// DriveLab RightSlipFeedback constants (MIT License).
constexpr float kRightCap = 0.245f;
constexpr float kRightOnset = 0.095f;
constexpr float kRightLimit = 0.15f;
constexpr float kRightFull = 0.60f;
constexpr float kFastMargin = 0.03f;
constexpr float kHumLo = 0.039f;
constexpr float kHumHi = 0.066f;
constexpr float kSpinBase = 0.0963f;
constexpr float kLateralOnset = 0.25f;
constexpr float kLateralFull = 0.75f;
constexpr float kLateralShare = 0.35f;
constexpr float kWorstShare = 0.65f;
constexpr float kLowSpeedFull = 5.0f;
constexpr float kHighSpeedEnd = 25.0f;
constexpr float kHighSpeedFloor = 0.75f;
constexpr float kRightAttack = 0.045f;
constexpr float kRightRelease = 0.12f;
constexpr float kRightHoldSec = 0.10f;

// DriveLab LeftBrakeFeedback constants (MIT License).
constexpr float kLeftCap = 0.0175f;
constexpr float kLeftOnset = 0.08f;
constexpr float kLeftFull = 0.40f;
constexpr float kLeftBase = 0.55f;
constexpr float kLeftPulseHz = 7.5f;
constexpr float kLeftGap = 0.50f;

float speed_weight(float speed) noexcept {
    if (!std::isfinite(speed) || speed <= kLowSpeedFull) return 1.0f;
    if (speed >= kHighSpeedEnd) return kHighSpeedFloor;
    const float u = (speed - kLowSpeedFull) / (kHighSpeedEnd - kLowSpeedFull);
    const float taper = u * u * (3.0f - 2.0f * u);
    return 1.0f - (1.0f - kHighSpeedFloor) * taper;
}

float shape_right_slip(float slip, float speed) noexcept {
    const float adj = slip - kFastMargin * std::clamp((speed - 15.0f) / 15.0f, 0.0f, 1.0f);
    if (adj < kRightOnset) return 0.0f;
    if (adj < kRightLimit) {
        const float u = (adj - kRightOnset) / (kRightLimit - kRightOnset);
        return kHumLo + (kHumHi - kHumLo) * u;
    }
    const float u = std::clamp((adj - kRightLimit) / (kRightFull - kRightLimit), 0.0f, 1.0f);
    return kSpinBase + (kRightCap - kSpinBase) * u;
}

float compute_driven_wheel_slip(const WheelSample& w) noexcept {
    const float road = std::max(0.0f, w.longitudinal_mps);
    const float rolling = std::max(0.0f, w.rolling_mps);
    const float moving = std::clamp((rolling - 1.0f) / 1.5f, 0.0f, 1.0f);
    const float drive = moving * std::max(0.0f, rolling - road) / std::max(0.5f, rolling);
    float lateral = 0.0f;
    if (road >= 3.0f && std::isfinite(w.lateral_mps)) {
        const float lat_ratio = std::fabs(w.lateral_mps) / std::max(1.0f, road);
        lateral = kLateralShare * std::clamp((lat_ratio - kLateralOnset) / (kLateralFull - kLateralOnset), 0.0f, 1.0f);
    }
    return std::min(1.0f, std::hypot(drive, lateral));
}

float mode_gain(TriggerFeedbackMode mode) noexcept {
    if (mode == TriggerFeedbackMode::Subtle) return 0.65f;
    if (mode == TriggerFeedbackMode::Strong) return 1.45f;
    return 1.0f;
}

}  // namespace

float RightSlipFeedbackState::step(const WheelSpeeds& wheels, float throttle, float dt_sec, bool permitted) noexcept {
    if (!permitted || !std::isfinite(throttle) || throttle <= 0.1f || !std::isfinite(dt_sec) || dt_sec <= 0.0f ||
        dt_sec > 0.2f || wheels.sample_count == 0u) {
        reset();
        return 0.0f;
    }

    float max_slip = 0.0f;
    float sum_slip = 0.0f;
    float sum_speed = 0.0f;
    int eligible = 0;
    const std::size_t n = std::min<std::size_t>(wheels.sample_count, wheels.samples.size());
    for (std::size_t i = 0; i < n; ++i) {
        const WheelSample& w = wheels.samples[i];
        if (!w.valid || !w.driven || !w.grounded || !std::isfinite(w.longitudinal_mps) ||
            !std::isfinite(w.rolling_mps) || w.longitudinal_mps < -0.3f || w.rolling_mps < 0.0f) {
            continue;
        }
        const float slip = compute_driven_wheel_slip(w);
        if (!std::isfinite(slip)) continue;
        max_slip = std::max(max_slip, slip);
        sum_slip += slip;
        sum_speed += std::max(0.0f, w.longitudinal_mps);
        ++eligible;
    }

    if (eligible > 0) {
        missing_sec = 0.0f;
        const float mean_slip = sum_slip / static_cast<float>(eligible);
        const float mean_speed = sum_speed / static_cast<float>(eligible);
        const float slip = kWorstShare * max_slip + (1.0f - kWorstShare) * mean_slip;
        target = shape_right_slip(slip, mean_speed) * speed_weight(mean_speed);
    } else {
        missing_sec += dt_sec;
        if (missing_sec > kRightHoldSec) target = 0.0f;
    }

    const float resp = (target > strength) ? kRightAttack : kRightRelease;
    strength += (target - strength) * (1.0f - std::exp(-dt_sec / resp));
    if (strength < 0.004f) strength = 0.0f;
    return strength;
}

float tcs_intervention_beat(float base_strength, float tcs_scale, double time_sec) noexcept {
    const float depth = std::clamp((1.0f - tcs_scale) * 1.6f, 0.0f, 1.0f);
    const float peak = std::max(base_strength, 0.0525f + 0.1226f * depth);
    const float dip = base_strength * 0.35f;
    const float wave = 0.5f + 0.5f * std::cos(kTwoPi * static_cast<float>(std::fmod(time_sec * 7.5, 1.0)));
    return dip + (peak - dip) * wave;
}

float LeftBrakeFeedbackState::step(const WheelSpeeds& wheels, float brake, float dt_sec, bool permitted) noexcept {
    if (!permitted || !std::isfinite(brake) || brake <= 0.1f || !std::isfinite(dt_sec) || dt_sec <= 0.0f ||
        dt_sec > 0.2f || wheels.sample_count == 0u) {
        reset();
        return 0.0f;
    }

    float severity = 0.0f;
    int eligible = 0;
    const std::size_t n = std::min<std::size_t>(wheels.sample_count, wheels.samples.size());
    for (std::size_t i = 0; i < n; ++i) {
        const WheelSample& w = wheels.samples[i];
        if (!w.valid || !w.grounded || !std::isfinite(w.longitudinal_mps) || !std::isfinite(w.rolling_mps) ||
            w.longitudinal_mps < 1.0f || w.rolling_mps < 0.0f) {
            continue;
        }
        ++eligible;
        const float road = w.longitudinal_mps;
        const float rolling = w.rolling_mps;
        const float slip = std::clamp(std::max(0.0f, road - rolling) / std::max(0.5f, road), 0.0f, 1.0f);
        severity = std::max(severity, slip);
    }

    if (eligible == 0) {
        reset();
        return 0.0f;
    }

    const float u = std::clamp((severity - kLeftOnset) / (kLeftFull - kLeftOnset), 0.0f, 1.0f);
    const float curve = u * u * (3.0f - 2.0f * u);
    const float target = (severity > kLeftOnset) ? (kLeftCap * (kLeftBase + (1.0f - kLeftBase) * curve)) : 0.0f;
    const float resp = (target > strength) ? 0.06f : 0.12f;
    strength += (target - strength) * (1.0f - std::exp(-dt_sec / resp));
    if (strength < 0.002f) {
        strength = 0.0f;
        phase = 0.0f;
        return 0.0f;
    }
    phase = std::fmod(phase + dt_sec * kLeftPulseHz, 1.0f);
    const float swell = 0.5f - 0.5f * std::cos(kTwoPi * phase);
    return strength * (kLeftGap + (1.0f - kLeftGap) * swell);
}

TriggerHapticsOut TriggerHapticsController::step(TriggerFeedbackMode mode, bool permitted, const WheelSpeeds& wheels,
                                                 float raw_rt, float raw_lt, bool tcs_active, float tcs_scale,
                                                 float dt_sec) noexcept {
    if (mode == TriggerFeedbackMode::Off || !permitted || !std::isfinite(dt_sec) || dt_sec <= 0.0f || dt_sec > 0.2f) {
        reset();
        return {};
    }
    clock_sec += static_cast<double>(dt_sec);
    const float gain = mode_gain(mode);
    float right = right_slip.step(wheels, raw_rt, dt_sec, true);
    if (tcs_active && tcs_scale < 0.97f && raw_rt > 0.1f) {
        right = tcs_intervention_beat(right, tcs_scale, clock_sec);
    }
    const float left = left_brake.step(wheels, raw_lt, dt_sec, true);
    return {std::clamp(left * gain, 0.0f, 0.60f), std::clamp(right * gain, 0.0f, 0.60f)};
}

}  // namespace mt
