// Pure chassis physics models (ported from DriveLab, MIT License):
//   - TyreHeatModel: per-wheel scrub heat simulation reducing grip up to 15% when overheated
//   - RearSteerModel: speed-sensitive rear-wheel steering (4WS) for supported performance vehicles
#pragma once

#include <array>
#include <cstdint>

#include "core/config.hpp"

namespace mt {

// ---- Brake Rotor Heat & Fade Simulation -------------------------------------
// Models per-wheel disc rotor temperature in Celsius [0..800 C] matching the
// native CWheel + 0x13DC rotor glow scale, using live vehicle mass, road speed,
// service/handbrake input, front/rear braking bias, and airflow + radiant cooling.
struct BrakeHeatInput {
    BrakeFadeMode mode = BrakeFadeMode::Off;
    float brake_input = 0.0f;         // 0..1 service brake pedal
    bool handbrake = false;           // rear-axle handbrake held
    float speed_mps = 0.0f;           // m/s vehicle road speed
    float vehicle_mass_kg = 1550.0f;  // live vehicle mass from ENTITY::_GET_ENTITY_MASS
    std::uint8_t wheel_count = 4;     // 2..8 wheels
    std::array<bool, 8> grounded{};   // per-wheel ground contact
    bool exempt = false;              // true during Launch Control staging or standing Burnout
};

struct BrakeHeatOutput {
    std::array<float, 8> wheel_temp_c{};  // 0..800 C per wheel (written directly to CWheel + 0x13DC)
    float peak_temp_c = 0.0f;             // hottest wheel temperature (C)
    float brake_mult = 1.0f;              // 0.35..1.00 effective service brake strength multiplier
    float judder = 0.0f;                  // 0..1 hot-rotor brake judder intensity for left trigger
    bool hot = false;                     // true when rotors are glowing hot (>= 420 C)
    bool fading = false;                  // true when brakes are in heavy fade (>= 600 C)
};

class BrakeHeatModel {
public:
    BrakeHeatOutput step(const BrakeHeatInput& in, float dt_sec) noexcept;
    void seed_from_native(const std::array<float, 8>& native_temps_c, std::uint8_t count) noexcept;
    float peak_temp_c() const noexcept;
    bool seeded() const noexcept { return seeded_; }
    void reset() noexcept {
        temp_c_.fill(0.0f);
        seeded_ = false;
    }

private:
    std::array<float, 8> temp_c_{};  // 0..800 C per wheel
    bool seeded_ = false;
};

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
