// Pure chassis physics models (ported from DriveLab, MIT License):
//   - TyreHeatModel: per-wheel scrub heat simulation reducing grip up to 15% when overheated
//   - RearSteerModel: speed-sensitive rear-wheel steering (4WS) for supported performance vehicles
#pragma once

#include <cstdint>

namespace mt {

// ---- Tyre Heat Simulation (MIT DriveLab tyre_heat.h) ------------------------
struct TyreHeatInput {
    float rub_mps = 0.0f;    // m/s combined longitudinal + lateral tyre scrub against the road
    float speed_mps = 0.0f;  // m/s vehicle road speed
    bool grounded = false;
};

class TyreHeatModel {
public:
    float step(const TyreHeatInput& in, float dt_sec) noexcept;
    float grip() const noexcept;
    float heat() const noexcept { return heat_; }
    void reset() noexcept { heat_ = 0.0f; }

private:
    float heat_ = 0.0f;  // 0..1 normalized tyre heat
};

// ---- Speed-Sensitive Rear-Wheel Steering (MIT DriveLab rear_steer.h) --------
struct RearSteerCar {
    std::uint32_t model_joaat = 0u;
    float low_deg = 0.0f;    // max opposite-phase angle (deg) at low speed
    float high_deg = 0.0f;   // max same-phase angle (deg) at high speed
    float cross_mph = 0.0f;  // crossover speed (mph) between opposite-phase and same-phase
};

const RearSteerCar* find_rear_steer_car(std::uint32_t model_joaat) noexcept;

struct RearSteerInput {
    float front_rad = 0.0f;  // average front steered angle (radians)
    float speed_mph = 0.0f;  // signed forward speed along vehicle nose (negative in reverse)
    float slide_deg = 0.0f;  // absolute body slip angle (degrees, >= 0)
    bool grounded = false;   // at least one rear wheel touches the road
    bool enabled = false;
};

float rear_steer_ratio(const RearSteerCar& car, float speed_mph) noexcept;
float rear_steer_target(const RearSteerCar& car, const RearSteerInput& in) noexcept;

class RearSteerModel {
public:
    float step(const RearSteerCar& car, const RearSteerInput& in, float dt_sec) noexcept;
    void reset() noexcept { angle_ = 0.0f; }
    float angle() const noexcept { return angle_; }

private:
    float angle_ = 0.0f;  // current rear steer angle (radians)
};

}  // namespace mt
