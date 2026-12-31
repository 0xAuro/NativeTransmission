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

float rev_mode_gain(TriggerFeedbackMode mode) noexcept {
    if (mode == TriggerFeedbackMode::Subtle) return 0.65f;
    if (mode == TriggerFeedbackMode::Strong) return 1.40f;
    return 1.0f;
}

bool rev_haptics_valid(const RevLimiterHapticsInput& in) noexcept {
    return in.mode != TriggerFeedbackMode::Off && in.permitted && std::isfinite(in.dt_sec) && in.dt_sec > 0.0f &&
           in.dt_sec <= 0.2f && std::isfinite(in.rpm) && std::isfinite(in.top_rpm) && in.top_rpm > 100.0f &&
           std::isfinite(in.raw_rt) && in.raw_rt >= 0.12f;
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

float compute_optimal_shift_cue_rpm(float ref_rpm, float next_gear_ratio_step, bool in_top_gear,
                                    float rpm_rate_per_sec) noexcept {
    if (!std::isfinite(ref_rpm) || ref_rpm <= 100.0f || in_top_gear) return ref_rpm;

    float shift_share = 0.96f;
    if (std::isfinite(next_gear_ratio_step) && next_gear_ratio_step > 0.30f && next_gear_ratio_step < 0.99f) {
        // Wide gear drop (<= 0.60, e.g. 1->2) revs to 98.5% redline; close drop (>= 0.88) shifts at 92.5%.
        const float t = std::clamp((next_gear_ratio_step - 0.60f) / (0.88f - 0.60f), 0.0f, 1.0f);
        shift_share = 0.985f - 0.060f * t;
    }
    const float shift_rpm = ref_rpm * shift_share;
    const float rate =
        (std::isfinite(rpm_rate_per_sec) && rpm_rate_per_sec > 0.0f) ? std::min(rpm_rate_per_sec, 8000.0f) : 0.0f;
    const float lead_rpm = std::min(rate * 0.090f, ref_rpm * 0.08f);
    return std::clamp(shift_rpm - lead_rpm, ref_rpm * 0.84f, ref_rpm * 0.99f);
}

namespace {

void update_rpm_climb_rate(float rpm, float dt_sec, float& prev_rpm, float& rpm_rate_smooth) noexcept {
    const float decay = std::exp(-dt_sec / 0.08f);
    if (prev_rpm > 100.0f && rpm > prev_rpm) {
        const float inst_rate = std::min((rpm - prev_rpm) / dt_sec, 8000.0f);
        rpm_rate_smooth += (inst_rate - rpm_rate_smooth) * (1.0f - decay);
    } else {
        rpm_rate_smooth *= decay;
    }
    prev_rpm = rpm;
}

struct ShiftTargets {
    float low = 0.0f;
    float high = 0.0f;
    float rt = 0.0f;
    bool pulsing = false;
};

ShiftTargets eval_shift_zone_targets(const RevLimiterHapticsInput& in, float ref_rpm, float cue_rpm,
                                     bool stock_at_limiter, float& pulse_phase) noexcept {
    constexpr float kStockPulseHz = 9.0f;
    constexpr float kSoftPulseHz = 10.0f;
    constexpr float kShiftCueHz = 14.0f;

    if (in.limiter_cutting && in.limiter_mode == RevLimiterMode::Hard) {
        return {in.limiter_cut_phase ? 0.0f : 0.55f, in.limiter_cut_phase ? 0.0f : 0.72f,
                in.limiter_cut_phase ? 0.0f : 0.90f, true};
    }
    if (in.limiter_cutting && in.limiter_mode == RevLimiterMode::Soft) {
        pulse_phase = std::fmod(pulse_phase + in.dt_sec * kSoftPulseHz, 1.0f);
        const float wave = 0.5f - 0.5f * std::cos(kTwoPi * pulse_phase);
        return {0.12f + 0.34f * wave, 0.20f + 0.50f * wave, 0.25f + 0.60f * wave, true};
    }
    if (stock_at_limiter) {
        pulse_phase = std::fmod(pulse_phase + in.dt_sec * kStockPulseHz, 1.0f);
        const float wave = 0.5f - 0.5f * std::cos(kTwoPi * pulse_phase);
        return {0.10f + 0.45f * wave, 0.15f + 0.58f * wave, 0.20f + 0.65f * wave, true};
    }
    if (!in.in_top_gear && in.rpm >= cue_rpm) {
        pulse_phase = std::fmod(pulse_phase + in.dt_sec * kShiftCueHz, 1.0f);
        const float wave = 0.5f - 0.5f * std::cos(kTwoPi * pulse_phase);
        return {0.18f + 0.14f * wave, 0.28f + 0.22f * wave, 0.38f + 0.48f * wave, true};
    }

    const float approach_start = std::max(0.75f * ref_rpm, cue_rpm - 0.14f * ref_rpm);
    pulse_phase = 0.0f;
    if (in.rpm >= approach_start && cue_rpm > approach_start + 1.0f) {
        const float u = std::clamp((in.rpm - approach_start) / (cue_rpm - approach_start), 0.0f, 1.0f);
        const float curve = 0.35f * u + 0.65f * u * u;
        return {0.08f + 0.17f * curve, 0.14f + 0.28f * curve, 0.15f + 0.40f * curve, false};
    }
    return {};
}

}  // namespace

GripRumbleOut RevLimiterHapticsState::step(const RevLimiterHapticsInput& in) noexcept {
    if (!rev_haptics_valid(in)) {
        reset();
        return {};
    }

    update_rpm_climb_rate(in.rpm, in.dt_sec, prev_rpm, rpm_rate_smooth);
    const float ref_rpm = (std::isfinite(in.ceiling_rpm) && in.ceiling_rpm > in.top_rpm) ? in.ceiling_rpm : in.top_rpm;
    const float cue_rpm =
        compute_optimal_shift_cue_rpm(ref_rpm, in.next_gear_ratio_step, in.in_top_gear, rpm_rate_smooth);

    const bool stock_zone = in.limiter_mode == RevLimiterMode::Stock && in.rpm >= in.top_rpm * 0.99f;
    stock_redline_sec = stock_zone ? std::min(stock_redline_sec + in.dt_sec, 1.0f) : 0.0f;
    const bool stock_at_limiter = stock_zone && (stock_redline_sec >= 0.03f || in.rpm >= in.top_rpm * 1.015f);

    const ShiftTargets tgt = eval_shift_zone_targets(in, ref_rpm, cue_rpm, stock_at_limiter, pulse_phase);

    const float ramp_resp = (tgt.high > high) ? 0.030f : 0.045f;
    const float resp = tgt.pulsing ? 0.008f : ramp_resp;
    const float alpha = 1.0f - std::exp(-in.dt_sec / resp);
    low += (tgt.low - low) * alpha;
    high += (tgt.high - high) * alpha;
    right_trigger += (tgt.rt - right_trigger) * alpha;

    if (low < 0.005f && high < 0.005f && right_trigger < 0.005f) {
        low = 0.0f;
        high = 0.0f;
        right_trigger = 0.0f;
        return {};
    }

    const float gain = rev_mode_gain(in.mode);
    return {std::clamp(low * gain, 0.0f, 1.0f), std::clamp(high * gain, 0.0f, 1.0f),
            std::clamp(right_trigger * gain, 0.0f, 1.0f)};
}

}  // namespace mt
