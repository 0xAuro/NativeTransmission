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

struct RevHapticsProfile {
    float pre_lo = 0.0f;
    float pre_hi = 0.0f;
    float shift_rt_peak = 0.0f;
    float shift_rt_trough = 0.0f;
    float shift_grip_hi = 0.0f;
    float lim_low = 0.0f;
    float lim_high = 0.0f;
    float lim_rt = 0.0f;
};

RevHapticsProfile rev_mode_profile(TriggerFeedbackMode mode) noexcept {
    if (mode == TriggerFeedbackMode::Subtle) {
        return {0.04f, 0.10f, 0.58f, 0.05f, 0.08f, 0.38f, 0.50f, 0.62f};
    }
    if (mode == TriggerFeedbackMode::Strong) {
        // Keep pre-warning light (<= 0.19) so crossing into the optimal shift point (1.00)
        // delivers a dramatic 5x contrast jump instead of clipping everything to saturation.
        return {0.06f, 0.19f, 1.00f, 0.08f, 0.16f, 0.78f, 0.92f, 1.00f};
    }
    return {0.05f, 0.15f, 0.86f, 0.06f, 0.12f, 0.58f, 0.74f, 0.90f};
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

namespace {

struct BrakeFadePulseOut {
    float amplitude = 0.0f;
    bool in_peak = false;
    bool pattern_active = false;
};

float slow_heartbeat_env(double clock_sec) noexcept {
    // Distinct ~2.4 Hz thick heartbeat-like thump (~140 ms solid poke, ~275 ms clear trough).
    const auto u = static_cast<float>(std::fmod(clock_sec * 2.4, 1.0));
    if (u >= 0.34f) return 0.0f;
    if (u < 0.05f) return u / 0.05f;
    if (u > 0.29f) return (0.34f - u) / 0.05f;
    return 1.0f;
}

float three_burst_env(float press_sec) noexcept {
    // 3 quick punchy pokes (120 ms on / 100 ms off -> completes at 0.56 s), then silent until release.
    constexpr float kPeriod = 0.22f;
    constexpr float kOnSec = 0.12f;
    if (press_sec < 0.0f || press_sec >= 3.0f * kPeriod) return 0.0f;
    const float u = std::fmod(press_sec, kPeriod);
    if (u >= kOnSec) return 0.0f;
    if (u < 0.02f) return u / 0.02f;
    if (u > kOnSec - 0.02f) return (kOnSec - u) / 0.02f;
    return 1.0f;
}

BrakeFadePulseOut eval_brake_fade_pulse(BrakeFadeFeedbackMode fb_mode, TriggerFeedbackMode trig_mode, float judder,
                                        float raw_lt, float press_sec, double clock_sec) noexcept {
    if (fb_mode == BrakeFadeFeedbackMode::Off) return {};
    float env = 0.0f;
    bool active = false;
    if (fb_mode == BrakeFadeFeedbackMode::ThreeBurst) {
        active = (press_sec < 0.66f);
        if (active) env = three_burst_env(press_sec);
    } else if (fb_mode == BrakeFadeFeedbackMode::TimedPulse) {
        active = (press_sec < 2.50f);
        if (active) env = slow_heartbeat_env(clock_sec);
    } else {
        active = true;
        env = slow_heartbeat_env(clock_sec);
    }
    if (!active) return {};
    const float fade_mode_peak = (trig_mode == TriggerFeedbackMode::Strong)
                                     ? 0.96f
                                     : ((trig_mode == TriggerFeedbackMode::Realistic) ? 0.66f : 0.34f);
    const float pedal = std::clamp((raw_lt - 0.15f) / 0.85f, 0.0f, 1.0f);
    const float intensity = std::clamp(judder, 0.0f, 1.0f);
    const float amp = fade_mode_peak * (0.45f + 0.55f * intensity) * pedal * env;
    return {amp, env > 0.05f, true};
}

}  // namespace

TriggerHapticsOut TriggerHapticsController::step(TriggerFeedbackMode mode, bool permitted, const WheelSpeeds& wheels,
                                                 float raw_rt, float raw_lt, bool tcs_active, float tcs_scale,
                                                 float dt_sec, float brake_fade_judder,
                                                 BrakeFadeFeedbackMode brake_fade_fb, bool brake_fade_only) noexcept {
    if (mode == TriggerFeedbackMode::Off || !permitted || !std::isfinite(dt_sec) || dt_sec <= 0.0f || dt_sec > 0.2f) {
        reset();
        return {};
    }
    clock_sec += static_cast<double>(dt_sec);
    const float gain = mode_gain(mode);
    float right = 0.0f;
    float left_out = 0.0f;
    if (brake_fade_only) {
        right_slip.reset();
        left_brake.reset();
    } else {
        right = right_slip.step(wheels, raw_rt, dt_sec, true);
        if (tcs_active && tcs_scale < 0.97f && raw_rt > 0.1f) {
            right = tcs_intervention_beat(right, tcs_scale, clock_sec);
        }
        left_out = std::clamp(left_brake.step(wheels, raw_lt, dt_sec, true) * gain, 0.0f, 0.60f);
    }
    const bool fade_braking = std::isfinite(brake_fade_judder) && brake_fade_judder > 0.02f && std::isfinite(raw_lt) &&
                              raw_lt > 0.15f && brake_fade_fb != BrakeFadeFeedbackMode::Off;
    if (fade_braking) {
        const BrakeFadePulseOut fp =
            eval_brake_fade_pulse(brake_fade_fb, mode, brake_fade_judder, raw_lt, fade_press_sec, clock_sec);
        fade_press_sec += dt_sec;
        if (fp.pattern_active) {
            left_out = fp.in_peak ? std::max(left_out, fp.amplitude) : (left_out * 0.35f);
        }
    } else {
        fade_press_sec = 0.0f;
    }
    return {std::clamp(left_out, 0.0f, 1.0f), std::clamp(right * gain, 0.0f, 0.60f)};
}

float compute_gear_shortness(float cur_ratio, float first_ratio, float top_ratio) noexcept {
    if (!std::isfinite(cur_ratio) || !std::isfinite(first_ratio) || !std::isfinite(top_ratio)) return 0.0f;
    if (cur_ratio <= 0.01f || first_ratio <= 0.01f || top_ratio <= 0.01f || first_ratio <= top_ratio * 1.05f) {
        return 0.0f;
    }
    const float span = std::log(first_ratio / top_ratio);
    if (span <= 1e-4f) return 0.0f;
    return std::clamp(std::log(cur_ratio / top_ratio) / span, 0.0f, 1.0f);
}

ShiftPointWindow compute_shift_point_window(float top_rpm, float next_gear_ratio_step, bool in_top_gear,
                                            float rpm_rate_per_sec, float gear_shortness) noexcept {
    if (!std::isfinite(top_rpm) || top_rpm <= 100.0f) return {};
    if (in_top_gear) {
        // Top gear has no next gear: never cue an upshift (only rev-limiter bounce fires at redline).
        return {top_rpm, top_rpm, top_rpm};
    }

    float opt_share = 0.990f;
    if (std::isfinite(next_gear_ratio_step) && next_gear_ratio_step > 0.30f && next_gear_ratio_step < 0.99f) {
        // Wide drop (1->2, step <= 0.60) revs to 99.5%; close overdrive drop (step >= 0.88) shifts at 98.5%.
        const float t = std::clamp((next_gear_ratio_step - 0.60f) / (0.88f - 0.60f), 0.0f, 1.0f);
        opt_share = 0.995f - 0.010f * t;
    }
    const float s = std::isfinite(gear_shortness) ? std::clamp(gear_shortness, 0.0f, 1.0f) : 0.0f;
    // Tall pre-top overdrive gears (s < 0.20, e.g. 6th of 7) naturally stretch ~3-4% further past
    // lower-gear redline under high-speed inertia before the governor catches; leaves Gears 1-5 untouched.
    if (s > 0.0f && s < 0.20f) {
        opt_share += 0.070f * ((0.20f - s) / 0.20f);
    }
    const float optimal_rpm = top_rpm * opt_share;
    const float rate =
        (std::isfinite(rpm_rate_per_sec) && rpm_rate_per_sec > 0.0f) ? std::min(rpm_rate_per_sec, 9000.0f) : 0.0f;

    // Transmission-agnostic gear-ratio lead scaling:
    // Short lower gears (s -> 1.0) get up to 380 ms reaction lead (26% max cap) for rapid WOT pulls;
    // tall higher gears (s -> 0.0) tighten to 110 ms lead (10% max cap, 1.2% floor).
    const float shift_lead_sec = 0.11f + 0.27f * s;
    const float pre_lead_sec = 0.26f + 0.26f * s;
    const float shift_max_frac = 0.10f + 0.16f * s;
    const float pre_max_frac = 0.14f + 0.16f * s;
    const float shift_width =
        std::clamp(std::max(top_rpm * 0.012f, rate * shift_lead_sec), top_rpm * 0.012f, top_rpm * shift_max_frac);
    const float pre_width =
        std::clamp(std::max({top_rpm * 0.040f, shift_width + top_rpm * 0.025f, rate * pre_lead_sec}), top_rpm * 0.040f,
                   top_rpm * pre_max_frac);
    const float shift_start = std::max(top_rpm * (0.88f - 0.16f * s), optimal_rpm - shift_width);
    const float pre_start = std::max(top_rpm * (0.82f - 0.16f * s), optimal_rpm - pre_width);
    return {std::min(pre_start, shift_start), shift_start, optimal_rpm};
}

namespace {

float median3(float a, float b, float c) noexcept {
    if (a > b) std::swap(a, b);
    if (b > c) std::swap(b, c);
    if (a > b) std::swap(a, b);
    return b;
}

float push_rpm_median(float rpm, float& h0, float& h1, float& h2, std::uint8_t& count) noexcept {
    h0 = h1;
    h1 = h2;
    h2 = rpm;
    if (count < 3u) ++count;
    return (count >= 3u) ? median3(h0, h1, h2) : rpm;
}

void update_rpm_kinematics(float rpm_med, float dt_sec, bool settling_gear, float gear_shortness, float& rpm_smooth,
                           float& prev_rpm_smooth, float& rpm_rate_signed, float& rpm_rate_smooth) noexcept {
    if (rpm_smooth <= 100.0f) {
        rpm_smooth = rpm_med;
        prev_rpm_smooth = rpm_med;
        rpm_rate_signed = 0.0f;
        rpm_rate_smooth = 0.0f;
        return;
    }
    // Fast 35 ms RPM smoothing (with 3-sample median pre-filter) keeps position lag tiny.
    // Slope filter adapts to gear leverage: 80 ms in short 1st gear (locks onto rapid pulls fast)
    // up to 250 ms in tall overdrive gears (completely rejects road-bump RPM oscillations).
    const float rpm_alpha = 1.0f - std::exp(-dt_sec / 0.035f);
    rpm_smooth += (rpm_med - rpm_smooth) * rpm_alpha;
    const float raw_rate = std::clamp((rpm_smooth - prev_rpm_smooth) / dt_sec, -9000.0f, 9000.0f);
    prev_rpm_smooth = rpm_smooth;
    if (settling_gear) {
        rpm_rate_signed = 0.0f;
        rpm_rate_smooth = 0.0f;
        return;
    }
    const float s = std::isfinite(gear_shortness) ? std::clamp(gear_shortness, 0.0f, 1.0f) : 0.0f;
    const float rate_tau = 0.250f - 0.170f * s;
    const float rate_alpha = 1.0f - std::exp(-dt_sec / rate_tau);
    rpm_rate_signed += (raw_rate - rpm_rate_signed) * rate_alpha;
    rpm_rate_smooth = std::max(0.0f, rpm_rate_signed);
}

float update_effective_ceiling(const RevLimiterHapticsInput& in, float rpm_smooth, float rpm_rate_signed,
                               float& learned_ceiling_rpm, float& learned_top_rpm) noexcept {
    const float seed_scale =
        std::isfinite(in.ceiling_seed_scale) ? std::clamp(in.ceiling_seed_scale, 1.0f, 1.22f) : 1.0f;
    const float seeded = in.top_rpm * seed_scale;
    if (learned_top_rpm <= 100.0f || std::fabs(in.top_rpm - learned_top_rpm) > 50.0f) {
        learned_top_rpm = in.top_rpm;
        learned_ceiling_rpm = seeded;
    } else if (seeded > learned_ceiling_rpm) {
        // Mod-shop / turbo probe resolved after vehicle entry: raise seed immediately.
        learned_ceiling_rpm = seeded;
    }
    const float max_sane = in.top_rpm * 1.22f;
    // Learn upward only from median-filtered smoothed RPM on throttle (never from transient
    // single-frame physics spikes or limiter ceiling hits that can overshoot to 1.25x).
    if (in.raw_rt >= 0.40f && rpm_rate_signed >= -200.0f && rpm_smooth > learned_ceiling_rpm) {
        learned_ceiling_rpm = std::min(rpm_smooth, max_sane);
    }
    return std::max(in.top_rpm, learned_ceiling_rpm);
}

struct ShiftTargets {
    float low = 0.0f;
    float high = 0.0f;
    float rt = 0.0f;
    bool snap = false;
};

ShiftTargets eval_limiter_targets(const RevLimiterHapticsInput& in, const RevHapticsProfile& prof,
                                  bool stock_at_limiter, float& pulse_phase) noexcept {
    constexpr float kSoftPulseHz = 7.5f;
    constexpr float kStockPulseHz = 6.5f;

    if (in.limiter_cutting && in.limiter_mode == RevLimiterMode::Hard) {
        if (in.limiter_cut_phase) return {0.0f, 0.0f, 0.0f, true};
        return {prof.lim_low, prof.lim_high, prof.lim_rt, true};
    }
    const float hz = (in.limiter_cutting && in.limiter_mode == RevLimiterMode::Soft) ? kSoftPulseHz : kStockPulseHz;
    if (!in.limiter_cutting && !stock_at_limiter) return {};
    const bool high_beat = pulse_phase < 0.50f;
    pulse_phase = std::fmod(pulse_phase + in.dt_sec * hz, 1.0f);
    if (high_beat) return {prof.lim_low, prof.lim_high, prof.lim_rt, true};
    return {prof.lim_low * 0.12f, prof.lim_high * 0.12f, prof.lim_rt * 0.10f, true};
}

ShiftTargets eval_shift_zone_targets(const RevLimiterHapticsInput& in, float eval_rpm, const RevHapticsProfile& prof,
                                     const ShiftPointWindow& win, bool shift_latched, bool stock_at_limiter,
                                     float& pulse_phase) noexcept {
    // 1. Rev limiter bounce (full grips + trigger, synced to Hard / Soft / Stock cut).
    if (in.limiter_cutting || stock_at_limiter) {
        return eval_limiter_targets(in, prof, stock_at_limiter, pulse_phase);
    }

    // 2. Top gear has no upshift: stay completely silent until actual rev-limiter bounce.
    if (in.in_top_gear) {
        pulse_phase = 0.0f;
        return {};
    }

    // 3. Focused optimal shift-now zone: isolated right-trigger snap-in + crisp 7.5 Hz ERM pulse.
    if (shift_latched || eval_rpm >= win.shift_start_rpm) {
        constexpr float kShiftPulseHz = 7.5f;
        const bool high_beat = pulse_phase < 0.52f;
        pulse_phase = std::fmod(pulse_phase + in.dt_sec * kShiftPulseHz, 1.0f);
        const float rt = high_beat ? prof.shift_rt_peak : prof.shift_rt_trough;
        const float grip_hi = high_beat ? prof.shift_grip_hi : 0.0f;
        return {0.0f, grip_hi, rt, true};
    }

    // 4. Subtle trigger-only approach feather (grips completely silent for maximum shift-point contrast).
    pulse_phase = 0.0f;
    if (eval_rpm >= win.pre_start_rpm && win.shift_start_rpm > win.pre_start_rpm + 1.0f) {
        const float u =
            std::clamp((eval_rpm - win.pre_start_rpm) / (win.shift_start_rpm - win.pre_start_rpm), 0.0f, 1.0f);
        const float curve = u * u;
        const float rt = prof.pre_lo + (prof.pre_hi - prof.pre_lo) * curve;
        return {0.0f, 0.0f, rt, false};
    }
    return {};
}

}  // namespace

GripRumbleOut RevLimiterHapticsState::step(const RevLimiterHapticsInput& in) noexcept {
    if (!rev_haptics_valid(in)) {
        reset();
        return {};
    }

    // On a flat-shift (gear changes while keeping RT pinned), immediately clear the shift hold,
    // outputs, and RPM filter so the new gear starts crisp with zero carry-over.
    if (in.gear > 0 && last_gear > 0 && in.gear != last_gear) {
        low = 0.0f;
        high = 0.0f;
        right_trigger = 0.0f;
        shift_hold_sec = 0.0f;
        rpm_smooth = 0.0f;
        prev_rpm_smooth = 0.0f;
        rpm_rate_signed = 0.0f;
        rpm_rate_smooth = 0.0f;
        rpm_hist_count = 0;
        pulse_phase = 0.0f;
        const float s = std::isfinite(in.gear_shortness) ? std::clamp(in.gear_shortness, 0.0f, 1.0f) : 0.0f;
        gear_settle_sec = 0.14f - 0.10f * s;
    }
    if (in.gear > 0) last_gear = in.gear;
    const bool settling_gear = gear_settle_sec > 0.0f;
    if (settling_gear) gear_settle_sec = std::max(0.0f, gear_settle_sec - in.dt_sec);

    const float rpm_med = push_rpm_median(in.rpm, rpm_h0, rpm_h1, rpm_h2, rpm_hist_count);
    update_rpm_kinematics(rpm_med, in.dt_sec, settling_gear, in.gear_shortness, rpm_smooth, prev_rpm_smooth,
                          rpm_rate_signed, rpm_rate_smooth);
    // First-order phase-lead compensation cancels the 35 ms low-pass lag on fast 1st-4th pulls.
    const float eval_rpm = std::min(rpm_smooth + rpm_rate_smooth * 0.035f, rpm_med + 150.0f);
    const float effective_ceil =
        update_effective_ceiling(in, rpm_smooth, rpm_rate_signed, learned_ceiling_rpm, learned_top_rpm);
    const ShiftPointWindow win = compute_shift_point_window(effective_ceil, in.next_gear_ratio_step, in.in_top_gear,
                                                            rpm_rate_smooth, in.gear_shortness);

    // Hold the shift-now cue for 220 ms once entered on throttle so brief physics dips or
    // acceleration tapering near redline never cause the cue to blip off mid-pull, while
    // steady cruising below the shift point still settles cleanly back to pre-warning.
    if (in.in_top_gear) {
        shift_hold_sec = 0.0f;
    } else if (eval_rpm >= win.shift_start_rpm && in.raw_rt >= 0.35f) {
        shift_hold_sec = 0.22f;
    } else if (shift_hold_sec > 0.0f) {
        shift_hold_sec = std::max(0.0f, shift_hold_sec - in.dt_sec);
    }
    const bool shift_latched = shift_hold_sec > 0.0f;

    const bool stock_zone =
        in.limiter_mode == RevLimiterMode::Stock && eval_rpm >= effective_ceil * 0.99f && rpm_rate_signed < 200.0f;
    stock_redline_sec = stock_zone ? std::min(stock_redline_sec + in.dt_sec, 1.0f) : 0.0f;
    const bool stock_at_limiter = stock_zone && (stock_redline_sec >= 0.04f || eval_rpm >= effective_ceil * 1.01f);

    const RevHapticsProfile prof = rev_mode_profile(in.mode);
    const ShiftTargets tgt =
        eval_shift_zone_targets(in, eval_rpm, prof, win, shift_latched, stock_at_limiter, pulse_phase);

    if (tgt.snap) {
        // Instant attack/release for crisp shift-point snap-in and ERM-motor pulse edges.
        const float alpha = 1.0f - std::exp(-in.dt_sec / 0.004f);
        low += (tgt.low - low) * alpha;
        high += (tgt.high - high) * alpha;
        right_trigger += (tgt.rt - right_trigger) * alpha;
    } else {
        const float resp = (tgt.rt > right_trigger) ? 0.025f : 0.015f;
        const float alpha = 1.0f - std::exp(-in.dt_sec / resp);
        low += (tgt.low - low) * alpha;
        high += (tgt.high - high) * alpha;
        right_trigger += (tgt.rt - right_trigger) * alpha;
    }

    if (low < 0.005f) low = 0.0f;
    if (high < 0.005f) high = 0.0f;
    if (right_trigger < 0.005f) right_trigger = 0.0f;
    if (low == 0.0f && high == 0.0f && right_trigger == 0.0f) return {0.0f, 0.0f, 0.0f, tgt.snap};

    return {std::clamp(low, 0.0f, 1.0f), std::clamp(high, 0.0f, 1.0f), std::clamp(right_trigger, 0.0f, 1.0f), tgt.snap};
}

}  // namespace mt
