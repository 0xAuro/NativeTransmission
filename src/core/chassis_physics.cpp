#include "core/chassis_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace mt {
namespace {

// DriveLab Tyre Heat constants (MIT License).
constexpr float kThFree = 1.0f;
constexpr float kThFreeShare = 0.04f;
constexpr float kThMostRub = 12.0f;
constexpr float kThGain = 0.05f;
constexpr float kThCoolSec = 20.0f;
constexpr float kThFrom = 0.35f;
constexpr float kThLoss = 0.15f;

// DriveLab Rear-Wheel Steering constants (MIT License).
constexpr float kDegToRad = 0.01745329f;
constexpr float kFullLockDeg = 30.0f;
constexpr float kHighShare = 0.25f;
constexpr float kCrossWidthMph = 10.0f;
constexpr float kRateDegPerSec = 20.0f;
constexpr float kSlideFromDeg = 6.0f;
constexpr float kSlideGoneDeg = 14.0f;
constexpr float kSlideSlowMph = 15.0f;
constexpr float kSlideFastMph = 25.0f;

constexpr std::uint32_t joaat_lower(const char* s) noexcept {
    std::uint32_t h = 0u;
    for (; *s != '\0'; ++s) {
        h += static_cast<std::uint8_t>(*s);
        h += (h << 10u);
        h ^= (h >> 6u);
    }
    h += (h << 3u);
    h ^= (h >> 11u);
    h += (h << 15u);
    return h;
}

constexpr std::array<RearSteerCar, 10> kRearSteerCars = {{
    {joaat_lower("animus"), 5.0f, 1.5f, 40.0f},
    {joaat_lower("baller8"), 7.0f, 1.5f, 35.0f},
    {joaat_lower("comet7"), 2.8f, 1.5f, 40.0f},
    {joaat_lower("feroci"), 2.0f, 1.5f, 40.0f},
    {joaat_lower("jubilee"), 3.0f, 1.5f, 40.0f},
    {joaat_lower("neon"), 2.8f, 1.5f, 40.0f},
    {joaat_lower("paragon"), 4.0f, 1.5f, 40.0f},
    {joaat_lower("tempesta"), 3.0f, 1.5f, 45.0f},
    {joaat_lower("toros"), 3.0f, 1.5f, 45.0f},
    {joaat_lower("vitello"), 3.0f, 1.5f, 45.0f},
}};

float smoothstep(float from, float to, float x) noexcept {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

float TyreHeatModel::step(const TyreHeatInput& in, float dt_sec) noexcept {
    const float dt = (std::isfinite(dt_sec) && dt_sec > 0.0f) ? std::min(dt_sec, 0.25f) : 0.0f;
    float hot = 0.0f;
    if (in.grounded && std::isfinite(in.rub_mps) && std::isfinite(in.speed_mps)) {
        hot = std::max(0.0f,
                       std::min(kThMostRub, std::fabs(in.rub_mps)) - kThFree - kThFreeShare * std::fabs(in.speed_mps));
    }
    const float end = kThGain * hot * kThCoolSec;
    heat_ = std::clamp(end + (heat_ - end) * std::exp(-dt / kThCoolSec), 0.0f, 1.0f);
    return grip();
}

float TyreHeatModel::grip() const noexcept {
    const float t = std::clamp((heat_ - kThFrom) / (1.0f - kThFrom), 0.0f, 1.0f);
    return 1.0f - kThLoss * t * t * (3.0f - 2.0f * t);
}

const RearSteerCar* find_rear_steer_car(std::uint32_t model_joaat) noexcept {
    if (model_joaat == 0u) return nullptr;
    for (const auto& car : kRearSteerCars) {
        if (car.model_joaat == model_joaat) return &car;
    }
    return nullptr;
}

float rear_steer_ratio(const RearSteerCar& car, float speed_mph) noexcept {
    const float low = -car.low_deg / kFullLockDeg;
    if (speed_mph < 0.0f) {
        return low * (1.0f - smoothstep(8.0f, 20.0f, -speed_mph));
    }
    return low +
           (kHighShare - low) * smoothstep(car.cross_mph - kCrossWidthMph, car.cross_mph + kCrossWidthMph, speed_mph);
}

float rear_steer_target(const RearSteerCar& car, const RearSteerInput& in) noexcept {
    if (!in.enabled || !in.grounded || !std::isfinite(in.front_rad) || !std::isfinite(in.speed_mph) ||
        !std::isfinite(in.slide_deg)) {
        return 0.0f;
    }
    float angle = rear_steer_ratio(car, in.speed_mph) * in.front_rad;
    if (in.speed_mph > 0.0f) {
        angle *= 1.0f - smoothstep(kSlideFromDeg, kSlideGoneDeg, in.slide_deg) *
                            smoothstep(kSlideSlowMph, kSlideFastMph, in.speed_mph);
    }
    const float blend = (in.speed_mph < 0.0f)
                            ? 0.0f
                            : smoothstep(car.cross_mph - kCrossWidthMph, car.cross_mph + kCrossWidthMph, in.speed_mph);
    const float limit = kDegToRad * (car.low_deg + (car.high_deg - car.low_deg) * blend);
    return std::clamp(angle, -limit, limit);
}

float RearSteerModel::step(const RearSteerCar& car, const RearSteerInput& in, float dt_sec) noexcept {
    float dt = (std::isfinite(dt_sec) && dt_sec > 0.0f) ? dt_sec : 0.0f;
    if (dt > 0.25f) {
        angle_ = 0.0f;
        dt = 0.0f;
    }
    const float max_step = kRateDegPerSec * kDegToRad * dt;
    const float target = rear_steer_target(car, in);
    angle_ += std::clamp(target - angle_, -max_step, max_step);
    return angle_;
}

namespace {

struct BrakePresetParams {
    float heat_gain;
    float fade_floor;
};

BrakePresetParams brake_preset_params(BrakeFadeMode mode) noexcept {
    switch (mode) {
        case BrakeFadeMode::Subtle:
            return {2.10f, 0.70f};
        case BrakeFadeMode::Realistic:
            return {3.10f, 0.50f};
        case BrakeFadeMode::Strong:
            return {4.40f, 0.35f};
        case BrakeFadeMode::Off:
        default:
            return {0.0f, 1.0f};
    }
}

constexpr float kBrakeMaxTempC = 800.0f;
constexpr float kBrakeFadeStartC = 400.0f;
constexpr float kBrakeHotBadgeC = 420.0f;
constexpr float kBrakeFadeBadgeC = 600.0f;
constexpr float kBrakeJudderStartC = 450.0f;
constexpr float kBrakeJudderFullC = 780.0f;
constexpr float kBrakeStillCoolRate = 8.0f;   // C/s at 800 C when stationary
constexpr float kBrakeAirCoolPerMps = 1.05f;  // extra C/s per m/s airflow at 800 C
constexpr float kBrakeRadiantCool = 12.0f;    // extra high-temp radiative cooling at 800 C

float finite_clamped(float value, float lo, float hi, float fallback) noexcept {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

float step_wheel_brake_temp(float prev_c, bool grounded, bool is_rear, float brk, bool rear_hb, float speed,
                            float mass_factor, float heat_gain, float dt) noexcept {
    float heat_rate = 0.0f;
    if (grounded && speed > 1.5f) {
        const float axle_bias = is_rear ? 0.78f : 1.20f;
        if (brk > 0.05f) heat_rate += heat_gain * brk * speed * mass_factor * axle_bias;
        if (rear_hb && is_rear) heat_rate += heat_gain * 0.45f * speed * mass_factor;
    }
    const float norm = std::clamp(prev_c / kBrakeMaxTempC, 0.0f, 1.0f);
    const float cool_rate =
        (kBrakeStillCoolRate + kBrakeAirCoolPerMps * speed) * norm + kBrakeRadiantCool * norm * norm;
    return std::clamp(prev_c + (heat_rate - cool_rate) * dt, 0.0f, kBrakeMaxTempC);
}

}  // namespace

void BrakeHeatModel::seed_from_native(const std::array<float, 8>& native_temps_c, std::uint8_t count) noexcept {
    const std::size_t n = std::min<std::size_t>(count, temp_c_.size());
    for (std::size_t i = 0; i < n; ++i) {
        temp_c_[i] = finite_clamped(native_temps_c[i], 0.0f, kBrakeMaxTempC, 0.0f);
    }
    for (std::size_t i = n; i < temp_c_.size(); ++i) {
        temp_c_[i] = 0.0f;
    }
    seeded_ = true;
}

float BrakeHeatModel::peak_temp_c() const noexcept {
    float peak = 0.0f;
    for (float t : temp_c_) {
        peak = std::max(peak, t);
    }
    return peak;
}

BrakeHeatOutput BrakeHeatModel::step(const BrakeHeatInput& in, float dt_sec) noexcept {
    BrakeHeatOutput out{};
    if (in.mode == BrakeFadeMode::Off) {
        reset();
        return out;
    }
    const float dt = finite_clamped(dt_sec, 0.0f, 0.25f, 0.0f);
    const BrakePresetParams p = brake_preset_params(in.mode);
    const float speed = finite_clamped(in.speed_mps, 0.0f, 150.0f, 0.0f);
    const float brk = in.exempt ? 0.0f : finite_clamped(in.brake_input, 0.0f, 1.0f, 0.0f);
    const bool rear_hb = in.handbrake && !in.exempt;
    const float mass =
        (std::isfinite(in.vehicle_mass_kg) && in.vehicle_mass_kg > 100.0f) ? in.vehicle_mass_kg : 1550.0f;
    const float mass_factor = std::clamp(mass / 1550.0f, 0.45f, 2.20f);
    const std::size_t count = std::clamp<std::size_t>(in.wheel_count, 2u, 8u);

    float front_peak = 0.0f;
    float all_peak = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const bool is_rear = (count == 2u) ? (i == 1u) : (i >= 2u);
        temp_c_[i] = step_wheel_brake_temp(temp_c_[i], in.grounded[i], is_rear, brk, rear_hb, speed, mass_factor,
                                           p.heat_gain, dt);
        out.wheel_temp_c[i] = temp_c_[i];
        all_peak = std::max(all_peak, temp_c_[i]);
        if (!is_rear) front_peak = std::max(front_peak, temp_c_[i]);
    }
    for (std::size_t i = count; i < temp_c_.size(); ++i) {
        temp_c_[i] = 0.0f;
        out.wheel_temp_c[i] = 0.0f;
    }

    const float eff_temp = (front_peak > 0.0f) ? (0.70f * front_peak + 0.30f * all_peak) : all_peak;
    const float fade_t = smoothstep(kBrakeFadeStartC, kBrakeMaxTempC, eff_temp);
    // Low-speed safety restore (< 5.6 mph) so full stops, hill-hold, and reverse stay crisp.
    const float speed_blend = smoothstep(1.5f, 3.0f, speed);
    const float faded_mult = 1.0f - (1.0f - p.fade_floor) * fade_t;
    out.brake_mult = 1.0f - (1.0f - faded_mult) * speed_blend;
    out.peak_temp_c = all_peak;
    out.hot = (all_peak >= kBrakeHotBadgeC);
    out.fading = (all_peak >= kBrakeFadeBadgeC);
    out.judder = smoothstep(kBrakeJudderStartC, kBrakeJudderFullC, all_peak) * speed_blend;
    seeded_ = true;
    return out;
}

}  // namespace mt
