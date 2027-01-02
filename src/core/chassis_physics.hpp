// Pure chassis physics models (ported from DriveLab, MIT License):
//   - TyreHeatModel: per-wheel scrub heat simulation reducing grip up to 15% when overheated
//   - RearSteerModel: speed-sensitive rear-wheel steering (4WS) for supported performance vehicles
#pragma once

#include <array>
#include <cstdint>

#include "core/config.hpp"

namespace mt {

// ---- Brake Rotor Heat & Fade Simulation -------------------------------------
// 2-node (friction surface skin + bulk rotor core) thermodynamic model based on
// SAE / Brembo ventilated disc rotor measurements:
//   - Braking power P = m * a * v split by front/rear axle bias (72% / 28%)
//   - Surface-to-core conduction, speed-dependent vane convection, and Stefan-Boltzmann radiation
//   - Blackbody Draper-point visual glow (~500 C onset -> 850 C bright red) written to CWheel + 0x13DC
//   - Compound-specific thermal capacity, emissivity, and fade ceilings (Carbon Ceramic / Cast Iron / Heavy Heat Soak)
struct BrakeHeatInput {
    BrakeFadeMode mode = BrakeFadeMode::Off;
    float brake_input = 0.0f;         // 0..1 service brake pedal
    bool handbrake = false;           // rear-axle handbrake held
    float speed_mps = 0.0f;           // m/s vehicle road speed
    float vehicle_mass_kg = 1550.0f;  // live vehicle mass from ENTITY::_GET_ENTITY_MASS
    std::uint8_t wheel_count = 4;     // 2..8 wheels
    std::array<bool, 8> grounded{};   // per-wheel ground contact
    std::array<bool, 8> driven{};     // per-wheel driven flags (live FWD/RWD/AWD brake-bias detection)
    float ambient_temp_c = 25.0f;     // live outside air temperature (C; NaN falls back to 25 C)
    float rain_level = 0.0f;          // 0..1 live rainfall intensity (MISC::GET_RAIN_LEVEL)
    float puddle_level = 0.0f;        // 0..1 live road wetness / puddles (MISC::_GET_RAIN_PUDDLE_LEVEL)
    float water_submerged = 0.0f;     // 0..1 vehicle water immersion (ENTITY::GET_ENTITY_SUBMERGED_LEVEL)
    bool exempt = false;              // true during Launch Control staging or standing Burnout
};

// Convective cooling speed multiplier from live ambient temperature (air density scaling relative
// to 25 C), per-material rain / wet-road spray cooling, and shallow water / flooded crossing quench:
//   - Carbon Ceramic (Subtle):    +15% at full wet spray exposure
//   - Cast Iron (Realistic):      +12% at full wet spray exposure
//   - Heavy Heat Soak (Strong):   +8%  at full wet spray exposure
//   - Shallow creek / water crossing (water_submerged > 0.03): liquid quenching up to 2.50x at rotor depth
[[nodiscard]] float brake_convective_cooling_mult(BrakeFadeMode mode, float ambient_temp_c, float rain_level,
                                                  float puddle_level, float speed_mps,
                                                  float water_submerged = 0.0f) noexcept;

struct BrakeHeatOutput {
    std::array<float, 8> wheel_temp_c{};  // 25..1100 C physical rotor surface temperature per wheel
    std::array<float, 8> wheel_glow_c{};  // 0..800 C blackbody glow value written to CWheel + 0x13DC
    float peak_temp_c = 25.0f;            // hottest wheel surface temperature (C)
    float brake_mult = 1.0f;              // 0.30..1.00 effective service brake strength multiplier
    float judder = 0.0f;                  // 0..1 hot-rotor brake judder intensity for left trigger
    bool hot = false;                     // true when rotors exceed compound hot warning threshold
    bool fading = false;                  // true when brakes are actively in heavy thermal fade
};

class BrakeHeatModel {
public:
    BrakeHeatOutput step(const BrakeHeatInput& in, float dt_sec) noexcept;
    void seed_from_native(const std::array<float, 8>& native_temps_c, std::uint8_t count) noexcept;
    float peak_temp_c() const noexcept;
    bool seeded() const noexcept { return seeded_; }
    void reset() noexcept {
        temp_c_.fill(25.0f);
        core_c_.fill(25.0f);
        seeded_ = false;
    }

private:
    std::array<float, 8> temp_c_{25.0f, 25.0f, 25.0f, 25.0f, 25.0f, 25.0f, 25.0f, 25.0f};  // surface node (C)
    std::array<float, 8> core_c_{25.0f, 25.0f, 25.0f, 25.0f, 25.0f, 25.0f, 25.0f, 25.0f};  // bulk core node (C)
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
