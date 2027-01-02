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

// Real-world 2-node (friction surface skin + bulk rotor core) thermodynamic parameters
// scaled for a reference 1600 kg performance vehicle (front rotor; rear scaled 0.72x capacity):
//   - Carbon Ceramic (C/SiC): ~6.8 kg * ~900 J/(kg*K), high emissivity (0.88), fade-free to ~780 C
//   - Cast Iron (G3000):      ~11.5 kg * ~480 J/(kg*K), emissivity 0.65, street/perf fade 500..780 C
//   - Heavy Heat Soak (thin): ~6.8 kg * ~460 J/(kg*K), lower vane cooling, early fade 380..640 C
struct BrakeCompoundParams {
    float c_surf;      // surface skin thermal capacity (J/K)
    float c_core;      // bulk core thermal capacity (J/K)
    float g_sc;        // surface-to-core thermal conductance (W/K)
    float emissivity;  // Stefan-Boltzmann radiative emissivity
    float h_still;     // natural convection coefficient at 0 m/s (W/(m^2*K))
    float h_air;       // forced vane convection slope per m/s (W/(m^2*K)/(m/s))
    float area_m2;     // effective radiating/convecting rotor surface area (m^2)
    float hot_c;       // BRK HOT HUD badge onset (C)
    float fade_start;  // brake fade onset temperature (C)
    float fade_full;   // full fade ceiling temperature (C)
    float fade_floor;  // minimum effective service brake multiplier at fade_full
};

BrakeCompoundParams brake_compound_params(BrakeFadeMode mode) noexcept {
    switch (mode) {
        case BrakeFadeMode::Subtle:  // Carbon Ceramic (C/SiC)
            return {2100.0f, 4200.0f, 260.0f, 0.88f, 22.0f, 4.2f, 0.17f, 700.0f, 780.0f, 1050.0f, 0.75f};
        case BrakeFadeMode::Realistic:  // Performance Cast Iron (G3000)
            return {1450.0f, 3950.0f, 340.0f, 0.65f, 16.0f, 3.0f, 0.16f, 480.0f, 500.0f, 780.0f, 0.50f};
        case BrakeFadeMode::Strong:  // Heavy Heat Soak (thin/economy iron)
            return {1050.0f, 2300.0f, 240.0f, 0.55f, 11.0f, 1.8f, 0.14f, 380.0f, 380.0f, 640.0f, 0.30f};
        case BrakeFadeMode::Off:
        default:
            return {1450.0f, 3950.0f, 340.0f, 0.65f, 16.0f, 3.0f, 0.16f, 480.0f, 500.0f, 780.0f, 1.0f};
    }
}

constexpr float kBrakeAmbientC = 25.0f;
constexpr float kBrakeMaxSimC = 1150.0f;
constexpr float kBrakeNativeGlowMaxC = 800.0f;
constexpr float kStefanBoltzmann = 5.6703744e-8f;  // W/(m^2*K^4)
constexpr float kMaxBrakeDecelMps2 = 10.5f;        // ~1.07g peak tire braking deceleration
constexpr float kRotorHeatShare = 0.88f;           // ~88% of braking energy enters rotor (12% pad/caliper)
// Real blackbody incandescence (Draper point ~525 C faint dull red -> ~850 C bright orange-red).
constexpr float kDraperOnsetC = 480.0f;
constexpr float kDraperVisibleC = 560.0f;
constexpr float kDraperBrightC = 850.0f;

float brake_temp_to_glow_c(float surface_c) noexcept {
    if (surface_c <= kDraperOnsetC) return 0.0f;
    if (surface_c < kDraperVisibleC) {
        const float t = (surface_c - kDraperOnsetC) / (kDraperVisibleC - kDraperOnsetC);
        return 520.0f * t * t * (3.0f - 2.0f * t);
    }
    const float t = std::clamp((surface_c - kDraperVisibleC) / (kDraperBrightC - kDraperVisibleC), 0.0f, 1.0f);
    return 520.0f + (kBrakeNativeGlowMaxC - 520.0f) * t;
}

float finite_clamped(float value, float lo, float hi, float fallback) noexcept {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

struct AxleBrakeBias {
    float front_share;     // share of total braking energy absorbed by front axle (rear = 1 - front_share)
    float rear_cap_scale;  // rear rotor thermal mass relative to front rotor
};

AxleBrakeBias detect_axle_brake_bias(std::size_t wheel_count, const std::array<bool, 8>& driven) noexcept {
    if (wheel_count == 2u) return {0.78f, 0.50f};  // Motorbike: dual front / single rear disc
    if (wheel_count > 4u) return {0.45f, 0.85f};   // Heavy 6-8 wheel truck: tandem rear axles
    const bool front_driven = driven[0] || driven[1];
    const bool rear_driven = driven[2] || driven[3];
    if (front_driven && rear_driven) return {0.63f, 0.65f};   // AWD / modern EBD performance
    if (front_driven && !rear_driven) return {0.70f, 0.62f};  // FWD front-heavy layout
    return {0.66f, 0.65f};                                    // RWD / balanced default
}

struct BrakeEnvParams {
    float ambient_c = kBrakeAmbientC;
    float cool_mult = 1.0f;
};

float brake_wet_cooling_bonus(BrakeFadeMode mode) noexcept {
    switch (mode) {
        case BrakeFadeMode::Subtle:  // Carbon Ceramic (C/SiC): high-flow vented/drilled vanes pull mist through fast
            return 0.15f;
        case BrakeFadeMode::Realistic:  // Performance Cast Iron (G3000): standard vented street rotor
            return 0.12f;
        case BrakeFadeMode::Strong:  // Heavy Heat Soak: poorly vented economy iron traps heat longest
            return 0.08f;
        case BrakeFadeMode::Off:
        default:
            return 0.0f;
    }
}

void step_wheel_2node(float& t_surf, float& t_core, bool grounded, bool is_rear, std::size_t wheel_count,
                      const AxleBrakeBias& bias, float brk, bool rear_hb, float speed, float veh_mass_kg,
                      float rotor_scale, const BrakeCompoundParams& p, const BrakeEnvParams& env, float dt) noexcept {
    const float axle_share = is_rear ? (1.0f - bias.front_share) : bias.front_share;
    const float wheels_on_axle = (wheel_count == 2u) ? 1.0f : (is_rear ? static_cast<float>(wheel_count - 2u) : 2.0f);
    float power_in = 0.0f;
    if (grounded && speed > 1.5f) {
        if (brk > 0.05f) {
            power_in +=
                (axle_share / wheels_on_axle) * kRotorHeatShare * veh_mass_kg * (brk * kMaxBrakeDecelMps2) * speed;
        }
        if (rear_hb && is_rear) {
            power_in += (0.35f / wheels_on_axle) * kRotorHeatShare * veh_mass_kg * kMaxBrakeDecelMps2 * speed;
        }
    }
    const float axle_cap_scale = is_rear ? bias.rear_cap_scale : 1.0f;
    const float c_surf = p.c_surf * rotor_scale * axle_cap_scale;
    const float c_core = p.c_core * rotor_scale * axle_cap_scale;
    const float area = p.area_m2 * (0.75f + 0.25f * rotor_scale);
    const float ts_k = t_surf + 273.15f;
    const float ta_k = env.ambient_c + 273.15f;
    const float ts_k2 = ts_k * ts_k;
    const float ta_k2 = ta_k * ta_k;
    const float p_conv_s = env.cool_mult * (p.h_still + p.h_air * speed) * area * (t_surf - env.ambient_c);
    const float p_rad_s = p.emissivity * kStefanBoltzmann * area * (ts_k2 * ts_k2 - ta_k2 * ta_k2);
    const float p_sc = p.g_sc * rotor_scale * (t_surf - t_core);
    const float p_conv_c =
        env.cool_mult * (p.h_still * 0.50f + p.h_air * 0.55f * speed) * area * (t_core - env.ambient_c);

    t_surf = std::clamp(t_surf + ((power_in - p_conv_s - p_rad_s - p_sc) / c_surf) * dt, env.ambient_c, kBrakeMaxSimC);
    t_core = std::clamp(t_core + ((p_sc - p_conv_c) / c_core) * dt, env.ambient_c, kBrakeMaxSimC);
}

}  // namespace

float brake_convective_cooling_mult(BrakeFadeMode mode, float ambient_temp_c, float rain_level, float puddle_level,
                                    float speed_mps, float water_submerged) noexcept {
    const float amb = finite_clamped(ambient_temp_c, -20.0f, 50.0f, kBrakeAmbientC);
    const float rain = finite_clamped(rain_level, 0.0f, 1.0f, 0.0f);
    const float puddle = finite_clamped(puddle_level, 0.0f, 1.0f, 0.0f);
    const float sub = finite_clamped(water_submerged, 0.0f, 1.0f, 0.0f);
    const float speed = finite_clamped(speed_mps, 0.0f, 150.0f, 0.0f);
    // Ideal-gas air density scaling relative to 25 C (298.15 K): colder denser air carries more heat.
    const float density_scale = (kBrakeAmbientC + 273.15f) / (amb + 273.15f);
    // Falling rain cools even at low speed (0.35x); rolling through rain or wet puddles throws mist
    // across the rotors up to 1.0x full exposure by ~18 m/s (~40 mph).
    const float roll_u = std::clamp(speed / 18.0f, 0.0f, 1.0f);
    const float rain_spray = rain * (0.35f + 0.65f * roll_u);
    const float puddle_spray = puddle * 0.70f * roll_u;
    const float wet_exposure = std::clamp(std::max(rain_spray, puddle_spray), 0.0f, 1.0f);
    const float spray_bonus = brake_wet_cooling_bonus(mode) * wet_exposure;
    // Direct shallow creek / flooded road crossing immerses rotors in liquid water (even in clear weather).
    const float sub_u = std::clamp((sub - 0.03f) / 0.22f, 0.0f, 1.0f);
    const float water_bonus = (mode != BrakeFadeMode::Off) ? (1.50f * sub_u * (0.75f + 0.25f * roll_u)) : 0.0f;
    return density_scale * (1.0f + std::max(spray_bonus, water_bonus));
}

void BrakeHeatModel::seed_from_native(const std::array<float, 8>& native_temps_c, std::uint8_t count) noexcept {
    const std::size_t n = std::min<std::size_t>(count, temp_c_.size());
    for (std::size_t i = 0; i < n; ++i) {
        const float t = finite_clamped(native_temps_c[i], 0.0f, kBrakeNativeGlowMaxC, 0.0f);
        temp_c_[i] = std::max(kBrakeAmbientC, t);
        core_c_[i] = kBrakeAmbientC + 0.65f * (temp_c_[i] - kBrakeAmbientC);
    }
    for (std::size_t i = n; i < temp_c_.size(); ++i) {
        temp_c_[i] = kBrakeAmbientC;
        core_c_[i] = kBrakeAmbientC;
    }
    seeded_ = true;
}

float BrakeHeatModel::peak_temp_c() const noexcept {
    float peak = kBrakeAmbientC;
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
    const BrakeCompoundParams p = brake_compound_params(in.mode);
    const float speed = finite_clamped(in.speed_mps, 0.0f, 150.0f, 0.0f);
    const float brk = in.exempt ? 0.0f : finite_clamped(in.brake_input, 0.0f, 1.0f, 0.0f);
    const bool rear_hb = in.handbrake && !in.exempt;
    const float mass =
        (std::isfinite(in.vehicle_mass_kg) && in.vehicle_mass_kg > 100.0f) ? in.vehicle_mass_kg : 1600.0f;
    // Rotor mass scales sub-linearly with vehicle mass (m^0.65) so heavier vehicles still heat faster.
    const float rotor_scale = std::pow(std::clamp(mass / 1600.0f, 0.40f, 2.20f), 0.65f);
    const std::size_t count = std::clamp<std::size_t>(in.wheel_count, 2u, 8u);
    const AxleBrakeBias bias = detect_axle_brake_bias(count, in.driven);
    const float amb_c = finite_clamped(in.ambient_temp_c, -20.0f, 50.0f, kBrakeAmbientC);
    const BrakeEnvParams env{amb_c, brake_convective_cooling_mult(in.mode, amb_c, in.rain_level, in.puddle_level, speed,
                                                                  in.water_submerged)};

    float front_peak = amb_c;
    float all_peak = amb_c;
    for (std::size_t i = 0; i < count; ++i) {
        const bool is_rear = (count == 2u) ? (i == 1u) : (i >= 2u);
        step_wheel_2node(temp_c_[i], core_c_[i], in.grounded[i], is_rear, count, bias, brk, rear_hb, speed, mass,
                         rotor_scale, p, env, dt);
        out.wheel_temp_c[i] = temp_c_[i];
        out.wheel_glow_c[i] = brake_temp_to_glow_c(temp_c_[i]);
        all_peak = std::max(all_peak, temp_c_[i]);
        if (!is_rear) front_peak = std::max(front_peak, temp_c_[i]);
    }
    for (std::size_t i = count; i < temp_c_.size(); ++i) {
        temp_c_[i] = amb_c;
        core_c_[i] = amb_c;
        out.wheel_temp_c[i] = amb_c;
        out.wheel_glow_c[i] = 0.0f;
    }

    const float eff_temp = (front_peak > amb_c) ? (0.72f * front_peak + 0.28f * all_peak) : all_peak;
    const float fade_t = smoothstep(p.fade_start, p.fade_full, eff_temp);
    // Low-speed safety restore (< 5.6 mph) so full stops, hill-hold, and reverse stay crisp.
    const float speed_blend = smoothstep(1.5f, 3.0f, speed);
    const float faded_mult = 1.0f - (1.0f - p.fade_floor) * fade_t;
    out.brake_mult = 1.0f - (1.0f - faded_mult) * speed_blend;
    out.peak_temp_c = all_peak;
    out.hot = (all_peak >= p.hot_c);
    out.fading = (fade_t >= 0.30f);
    out.judder = smoothstep(p.fade_start, p.fade_full, all_peak) * speed_blend;
    seeded_ = true;
    return out;
}

}  // namespace mt
