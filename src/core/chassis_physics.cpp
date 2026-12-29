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

}  // namespace mt
