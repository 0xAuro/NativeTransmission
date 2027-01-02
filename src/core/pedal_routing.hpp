// Pure pedal, trigger, idle-creep, throttle, burnout, engine-wear, and keyboard
// reading-routing math (no Windows / VISE / game memory).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mt {

// Below this road speed (m/s, ~1.8 km/h), the car counts as stopped for trigger routing.
inline constexpr float kStoppedSpeedMs = 0.5f;
// Tight speed hysteresis (m/s) for automatic-mode stopped brake lights:
// engages once fully stopped (<= 0.15 m/s, ~0.3 mph) and releases once rolling (> 0.35 m/s, ~0.8 mph).
inline constexpr float kAutoBrakeLightEnterSpeedMs = 0.15f;
inline constexpr float kAutoBrakeLightExitSpeedMs = 0.35f;

// Small LT nudge (~6.25%) sent while idle in manual reverse so the game keeps
// the reverse lights lit; gearbox_hook zeroes engine throttle when physical RT is released
// (unless idle creep is actively creeping backwards). While stopped and holding the brakes
// in reverse, use a gentler floor (kReverseLightBrakeLt) so brakes hold decisively.
inline constexpr std::int16_t kReverseLightLt = 2048;
inline constexpr std::int16_t kReverseLightBrakeLt = 1024;
// Small RT nudge (~8%, just past the game's trigger deadzone) sent while holding clutch or
// sitting in Neutral off the brakes/gas so the game releases its standstill auto-brake on slopes
// while the gearbox is decoupled (kDriveStateNone) with zero forward creep on flat ground.
inline constexpr std::int16_t kClutchCoastRt = 2600;
inline constexpr std::int16_t kBrakeCancelRawLt = 200;
inline constexpr float kBrakeCancelNorm = static_cast<float>(kBrakeCancelRawLt) / 32767.0f;

// Idle creep tuning: base target speeds (m/s) and max gentle trigger output (~16% of 32767).
// 1st creeps cleanly, 2nd lugs gently, Reverse creeps gently, 3rd+ does not creep.
inline constexpr float kCreepFirstMs = 2.2f;    // ~5.0 mph in 1st gear
inline constexpr float kCreepSecondMs = 1.8f;   // ~4.0 mph in 2nd gear (smooth, above trigger deadzone)
inline constexpr float kCreepReverseMs = 1.8f;  // ~4.0 mph in Reverse
inline constexpr std::int16_t kCreepMaxTrigger = 5200;
inline constexpr std::int16_t kCreepAbsMaxTrigger = 8000;
inline constexpr std::uint64_t kShiftThrottleCutMs = 120;
inline constexpr float kStallHoldSec = 0.6f;

// Engine wear tuning (scaled by config.engine_damage_scale).
// Title build 1.0.2.1 GET/SET_VEHICLE_ENGINE_HEALTH uses normalized [0.0..1.0] (1.0 = pristine).
inline constexpr float kEngineDamageFloor = 0.10f;       // 10% floor: smoking/struggling, never explodes at 0.0
inline constexpr float kRedlineGraceSec = 3.5f;          // sustained lower-gear limiter/wall hold before wear begins
inline constexpr float kUnloadedRedlineGraceSec = 2.5f;  // neutral/park/clutch/handbrake rev-bomb grace
inline constexpr float kOverRevGraceSec = 0.50f;         // mechanical over-rev (> 122% top_rpm) grace
inline constexpr float kRedlinePlateauShare = 0.90f;     // redzone floor for dynamic gear-peak wall detection
inline constexpr float kRedlinePlateauHoldSec = 1.00f;   // RPM must stop climbing this long to count as pinned at wall
inline constexpr float kMechanicalOverRevShare =
    1.22f;  // > 122% of nominal top_rpm = true mechanical overspin (Stock pulls reach ~120%)
inline constexpr float kRedlineWearMinThrottle = 0.65f;    // must be firmly pinning gas in-gear (casual cruise is safe)
inline constexpr float kUnloadedWearMinThrottle = 0.45f;   // neutral/clutch rev-bomb throttle floor
inline constexpr float kRedlineBasePerSec = 0.008f;        // 0.8%/sec at scale 1.0 after grace
inline constexpr float kMoneyShiftBase = 0.010f;           // 1.0% one-shot hit for an over-revving downshift
inline constexpr float kRefusedShift = 0.002f;             // 0.2% light grind hit for slamming a refused downshift
inline constexpr float kReverseShiftDamageSpeedMs = 2.2f;  // > ~5 mph forward when shifting into Reverse deals damage
inline constexpr float kReverseSlamBase = 0.006f;          // 0.6% base reverse-slam hit (scales 0.5x..3.0x with speed)

enum class RedlineWearCause : std::uint8_t {
    None = 0,
    UnloadedRev = 1,
    SustainedRedline = 2,
    MechanicalOverRev = 3,
};

struct RedlineWearInput {
    bool enabled = false;
    bool is_electric = false;
    bool soft_limiter = false;
    bool hard_limiter = false;
    bool limiter_cutting = false;
    bool in_top_gear = false;
    bool unloaded = false;  // Park, Neutral, clutch held, or stopped with handbrake
    std::int32_t gear = 0;  // current driver gear (resets peak-plateau tracking on gear change)
    float scale = 1.0f;
    float rpm = 0.0f;
    float top_rpm = 0.0f;
    float throttle = 0.0f;         // raw driver throttle 0..1
    float coolant_temp_c = 90.0f;  // ECS coolant temp C (NaN = unknown -> 1.0x)
    float dt_sec = 0.0f;
};

struct RedlineWearState {
    float timer_sec = 0.0f;
    float plateau_peak_rpm = 0.0f;
    float plateau_hold_sec = 0.0f;
    std::int32_t last_gear = -99;

    void reset() noexcept {
        timer_sec = 0.0f;
        plateau_peak_rpm = 0.0f;
        plateau_hold_sec = 0.0f;
        last_gear = -99;
    }
};

struct RedlineWearResult {
    float damage_hp = 0.0f;
    RedlineWearCause cause = RedlineWearCause::None;
};

// Car-by-car redline wear threshold derived from each vehicle's actual top_rpm:
// low-revving diesels/trucks (<= 5500 RPM) sit at 97.0%, high-revving sports/supercars
// (>= 8500 RPM) scale smoothly up to 98.5%. Hard rev-limiter mode bounces at 99.5%.
inline float redline_wear_threshold_for(float top_rpm, bool hard_limiter) {
    if (hard_limiter) return 0.995f;
    const float t = std::clamp((top_rpm - 5500.0f) / 3000.0f, 0.0f, 1.0f);
    return 0.970f + 0.015f * t;
}

// Thermal wear multiplier from live ECS coolant temperature (1.0x up to 105 C, up to 1.5x at >= 130 C).
inline float redline_thermal_multiplier(float coolant_temp_c) {
    if (!std::isfinite(coolant_temp_c) || coolant_temp_c <= 105.0f) return 1.0f;
    const float t = std::clamp((coolant_temp_c - 105.0f) / 25.0f, 0.0f, 1.0f);
    return 1.0f + 0.5f * t;
}

inline RedlineWearResult evaluate_redline_wear(const RedlineWearInput& in, RedlineWearState& state) {
    if (!in.enabled || in.is_electric || !(in.scale > 0.0f) || !(in.top_rpm > 100.0f) || !(in.dt_sec > 0.0f)) {
        state.reset();
        return {};
    }
    const float share = in.rpm / in.top_rpm;
    const float thermal = redline_thermal_multiplier(in.coolant_temp_c);

    if (share > kMechanicalOverRevShare) {
        state.timer_sec += in.dt_sec;
        if (state.timer_sec <= kOverRevGraceSec) return {};
        const float over_mult = std::clamp(1.5f + (share - kMechanicalOverRevShare) * 5.0f, 1.5f, 3.0f);
        return {kRedlineBasePerSec * in.scale * over_mult * thermal * in.dt_sec, RedlineWearCause::MechanicalOverRev};
    }

    auto clear_plateau = [&]() {
        state.plateau_peak_rpm = 0.0f;
        state.plateau_hold_sec = 0.0f;
    };

    auto cool_down = [&]() -> RedlineWearResult {
        clear_plateau();
        state.timer_sec -= in.dt_sec * 2.5f;
        if (state.timer_sec < 0.0f) state.timer_sec = 0.0f;
        return {};
    };

    if (in.gear != state.last_gear) {
        clear_plateau();
        state.timer_sec = 0.0f;
        state.last_gear = in.gear;
    }

    const float min_thr = in.unloaded ? kUnloadedWearMinThrottle : kRedlineWearMinThrottle;
    if ((in.in_top_gear && !in.unloaded) || in.throttle < min_thr) {
        return cool_down();
    }

    // Dynamic peak-of-gear wall detector: catches cars whose stock governor or custom tune
    // caps below nominal top_rpm (e.g. 8,500 RPM on a 9,500 RPM dial) ONLY once RPM stops
    // climbing (+25 RPM over a full 1.0s), so normal and tall-gear acceleration through the
    // optimal shift point stays 100% wear-free.
    bool at_peak_plateau = false;
    if (share >= kRedlinePlateauShare) {
        if (state.plateau_peak_rpm <= 0.0f || in.rpm > state.plateau_peak_rpm + 25.0f) {
            state.plateau_peak_rpm = in.rpm;
            state.plateau_hold_sec = 0.0f;
        } else if (in.rpm >= state.plateau_peak_rpm * 0.94f) {
            state.plateau_hold_sec += in.dt_sec;
            at_peak_plateau = (state.plateau_hold_sec >= kRedlinePlateauHoldSec);
        } else {
            state.plateau_peak_rpm = in.rpm;
            state.plateau_hold_sec = 0.0f;
        }
    } else {
        clear_plateau();
    }

    const float threshold = redline_wear_threshold_for(in.top_rpm, in.hard_limiter);
    // In-gear driving ONLY counts as abuse when actively pinned on the rev limiter or flat-lined
    // against the gear's governor wall -- climbing through redline to shift never causes wear.
    // Unloaded rev-bombing (Neutral/Park/Clutch) also triggers at the redline threshold.
    const bool at_redline =
        (in.limiter_cutting && share >= 0.85f) || at_peak_plateau || (in.unloaded && share >= threshold);
    if (!at_redline) {
        state.timer_sec -= in.dt_sec * 2.5f;
        if (state.timer_sec < 0.0f) state.timer_sec = 0.0f;
        return {};
    }

    const float grace = in.unloaded ? kUnloadedRedlineGraceSec : kRedlineGraceSec;
    state.timer_sec += in.dt_sec;
    if (state.timer_sec <= grace) return {};

    // Sustained abuse past grace ramps smoothly up to 1.6x after 10s of continuous redline hold.
    const float over_grace_sec = state.timer_sec - grace;
    const float fatigue_mult = 1.0f + 0.6f * std::clamp(over_grace_sec / 10.0f, 0.0f, 1.0f);
    const float limiter_mult = in.soft_limiter ? 0.55f : (in.hard_limiter ? 1.15f : 1.0f);
    const float mode_mult = in.unloaded ? 1.15f : 1.0f;
    const RedlineWearCause cause = in.unloaded ? RedlineWearCause::UnloadedRev : RedlineWearCause::SustainedRedline;
    return {kRedlineBasePerSec * in.scale * mode_mult * limiter_mult * fatigue_mult * thermal * in.dt_sec, cause};
}

inline float compute_reverse_slam_damage_hp(bool enabled, float scale, float road_speed_ms) {
    if (!enabled || !(scale > 0.0f) || road_speed_ms <= kReverseShiftDamageSpeedMs) return 0.0f;
    float mult = (road_speed_ms - kReverseShiftDamageSpeedMs) / 8.0f + 0.5f;
    if (mult < 0.5f) mult = 0.5f;
    if (mult > 3.0f) mult = 3.0f;
    return kReverseSlamBase * mult * scale;
}

inline float apply_engine_damage_floor(float current_hp, float damage_hp) {
    if (!(damage_hp > 0.0f) || current_hp <= kEngineDamageFloor) return current_hp;
    const float next = current_hp - damage_hp;
    return next < kEngineDamageFloor ? kEngineDamageFloor : next;
}

inline std::int16_t compute_creep_trigger(bool enabled, bool clutch, std::int16_t raw_lt, float road_speed_ms,
                                          float target_ms, float torque_scale, bool parked = false,
                                          float strength = 1.0f) {
    if (!enabled || parked || clutch || raw_lt > kBrakeCancelRawLt || !(target_ms > 0.0f) || road_speed_ms >= target_ms)
        return 0;
    const float deficit = (target_ms - (road_speed_ms > 0.0f ? road_speed_ms : 0.0f)) / target_ms;
    const float scale = torque_scale > 0.0f ? (torque_scale < 1.0f ? torque_scale : 1.0f) : 0.0f;
    const float mult = strength > 0.2f ? (strength < 2.0f ? strength : 2.0f) : 0.2f;
    const float raw = static_cast<float>(kCreepMaxTrigger) * deficit * scale * mult;
    const int v = static_cast<int>(raw + 0.5f);
    if (v <= 0) return 0;
    return v > kCreepAbsMaxTrigger ? kCreepAbsMaxTrigger : static_cast<std::int16_t>(v);
}

struct TriggerOut {
    std::int16_t lt = 0;
    std::int16_t rt = 0;
    bool operator==(const TriggerOut&) const = default;
};

inline TriggerOut route_manual_triggers(std::int16_t raw_lt, std::int16_t raw_rt, bool in_reverse, float road_speed_ms,
                                        std::int16_t creep_trigger = 0, bool parked = false, bool clutch = false,
                                        std::optional<float> forward_speed_ms = std::nullopt,
                                        bool burnout_active = false, bool has_reverse_gear = true,
                                        float throttle_cap = 1.0f) {
    const float signed_spd =
        forward_speed_ms.has_value() ? *forward_speed_ms : (in_reverse ? -road_speed_ms : road_speed_ms);
    const bool moving_fwd = signed_spd > kStoppedSpeedMs;
    const bool moving_bwd = signed_spd < -kStoppedSpeedMs;
    const bool braking = raw_lt > kBrakeCancelRawLt;
    const std::int16_t cap_rt = (throttle_cap < 0.999f)
                                    ? static_cast<std::int16_t>(std::clamp(throttle_cap, 0.0f, 1.0f) * 32767.0f + 0.5f)
                                    : std::int16_t{32767};
    const std::int16_t eff_rt = std::min(raw_rt, cap_rt);
    if (parked) {
        return {0, eff_rt};
    }
    if (in_reverse) {
        // Respect idle_creep / clutch: never inject a hidden LT floor when creep_trigger is 0,
        // otherwise Reverse creeps backwards even when Idle Creep is disabled.
        const std::int16_t idle_floor = (!braking && !clutch && creep_trigger > 0) ? creep_trigger : std::int16_t{0};
        const std::int16_t rev_lt = eff_rt > idle_floor ? eff_rt : idle_floor;
        if (braking) {
            if (moving_bwd) return {std::int16_t{0}, raw_lt};
            if (moving_fwd) return {raw_lt, std::int16_t{0}};
            return {eff_rt, std::int16_t{0}};
        }
        return {rev_lt, std::int16_t{0}};
    }
    const std::int16_t coast_floor = (clutch && !braking) ? kClutchCoastRt : std::int16_t{0};
    const std::int16_t floor_rt = creep_trigger > coast_floor ? creep_trigger : coast_floor;
    if (braking) {
        if (burnout_active && raw_rt >= 19000) return {raw_lt, raw_rt};
        if (!has_reverse_gear) return {raw_lt, eff_rt};
        if (moving_fwd) return {raw_lt, eff_rt};
        if (moving_bwd) {
            return {std::int16_t{0}, raw_lt > eff_rt ? raw_lt : eff_rt};
        }
        // Stopped in a forward gear with firm Brake + Gas: pass both triggers through so
        // the game's native standing burnout holds the front brakes solidly without flickering.
        if (raw_rt >= 19000) return {raw_lt, eff_rt};
        return {std::int16_t{0}, eff_rt};
    }
    const std::int16_t fwd_rt = eff_rt > floor_rt ? eff_rt : floor_rt;
    return {std::int16_t{0}, (throttle_cap < 0.999f) ? std::min(fwd_rt, cap_rt) : fwd_rt};
}

struct ParkStep {
    bool parked = false;
    std::int32_t held = -1;
    std::int32_t pending = 0;
    bool operator==(const ParkStep&) const = default;
};

inline ParkStep step_park_state(bool is_parked, std::int32_t held_in, std::int32_t pending, bool req_park,
                                float road_speed_ms, std::int32_t first_gear, std::int32_t reverse_gear) {
    if (req_park && road_speed_ms <= kStoppedSpeedMs) {
        return {true, held_in, 0};
    }
    if (is_parked && pending != 0) {
        std::int32_t next_held = first_gear;
        if (pending < 0 && reverse_gear >= 0 && reverse_gear < first_gear) {
            next_held = reverse_gear;
        }
        return {false, next_held, 0};
    }
    return {is_parked, held_in, pending};
}

struct ManualNeutralStep {
    bool neutral = false;
    std::int32_t held = -1;
    std::int32_t pending = 0;

    bool operator==(const ManualNeutralStep&) const = default;
};

// Manual-mode Neutral (N) gear state machine placed between Reverse (R) and 1st gear (1):
//   1st --(shift down)--> N --(shift down)--> R (blocked if moving forward with lockout on)
//   R   --(shift up)----> N --(shift up)----> 1st
// In Neutral, the drivetrain is decoupled identically to holding the clutch (free-revving engine,
// free-roll on hills, zero idle creep).
inline ManualNeutralStep step_manual_neutral(bool is_parked, bool is_neutral, std::int32_t held_in,
                                             std::int32_t engaged, std::int32_t pending, std::int32_t first_gear,
                                             std::int32_t reverse_gear, bool reverse_lockout_moving,
                                             float fwd_speed_ms) noexcept {
    if (is_parked) return {false, held_in, pending};
    const bool has_rev = (reverse_gear >= 0 && reverse_gear < first_gear);
    const bool rev_blocked = reverse_lockout_moving && fwd_speed_ms > 1.35f;
    if (pending == 0) {
        return {is_neutral, is_neutral ? first_gear : held_in, 0};
    }

    const std::int32_t cur_idx = (held_in >= 0) ? held_in : engaged;

    if (is_neutral) {
        if (pending > 0) {
            return {false, first_gear, pending - 1};
        }
        if (has_rev && !rev_blocked) {
            return {false, reverse_gear, 0};
        }
        return {true, first_gear, 0};
    }

    if (has_rev && cur_idx == reverse_gear && pending > 0) {
        if (pending == 1) {
            return {true, first_gear, 0};
        }
        return {false, first_gear, pending - 2};
    }

    if (cur_idx >= first_gear && pending < 0) {
        const std::int32_t steps_to_first = cur_idx - first_gear;
        const std::int32_t past_first = (-pending) - steps_to_first;
        if (past_first >= 1) {
            if (past_first >= 2 && has_rev && !rev_blocked) {
                return {false, reverse_gear, 0};
            }
            return {true, first_gear, 0};
        }
    }

    return {false, held_in, pending};
}

inline bool is_moving_reverse_slam(bool is_parked, std::int32_t pending, std::int32_t engaged, std::int32_t next_gear,
                                   std::int32_t first_gear, std::int32_t reverse_gear, float road_speed_ms) {
    return !is_parked && pending < 0 && next_gear != engaged && reverse_gear >= 0 && engaged >= first_gear &&
           next_gear == reverse_gear && road_speed_ms > kReverseShiftDamageSpeedMs;
}

inline float compute_effective_throttle(float throttle, float raw_rt, bool raw_brake_only, bool shift_cut, bool clutch,
                                        bool in_reverse, bool rev_creep_now) {
    const bool clutch_coast_nudge = clutch && raw_rt < 0.05f;
    if (raw_brake_only || shift_cut || clutch_coast_nudge || (in_reverse && raw_rt < 0.05f && !rev_creep_now)) {
        return 0.0f;
    }
    return throttle;
}

enum class EngineCmd : std::uint8_t { None, KeepOff, Restart };

struct StallStep {
    bool stalled = false;
    float stall_sec = 0.0f;
    EngineCmd cmd = EngineCmd::None;
    bool operator==(const StallStep&) const = default;
};

inline StallStep step_stall_state(bool stalled, float stall_sec, bool engine_on, bool manual_driving, bool parked,
                                  bool clutch, std::int32_t gear, float road_speed_ms, float raw_rt, float dt_sec) {
    if (stalled) {
        const bool want_restart = raw_rt > 0.15f && (clutch || parked || gear <= 1);
        if (want_restart) return {false, 0.0f, EngineCmd::Restart};
        return {true, 0.0f, EngineCmd::KeepOff};
    }
    if (engine_on && manual_driving) {
        const bool lugging = !parked && !clutch && road_speed_ms <= kStoppedSpeedMs &&
                             ((gear >= 2 && raw_rt < 0.15f) || (gear >= 3 && raw_rt > 0.25f));
        if (lugging) {
            const float next_sec = stall_sec + (dt_sec > 0.0f ? dt_sec : 0.0f);
            if (next_sec >= kStallHoldSec) return {true, 0.0f, EngineCmd::KeepOff};
            return {false, next_sec, EngineCmd::None};
        }
    }
    return {false, 0.0f, EngineCmd::None};
}

// Returns true when Hold Gear on Coast (or Sport Mode S) should cap kHighest = engaged
// to prevent early upshifts:
// - Off-gas coasting (< 5%): holds current gear (never short-shifts up while decelerating/coasting).
// - In 2nd+ gear under any throttle: holds current gear until RPM reaches 88% of redline so
//   neither light cruising throttle nor squeezing/gunning the gas ever triggers an unwanted early
//   upshift (e.g. 4 -> 5 or 5 -> 6 -> 5).
// - In 1st gear under gas: holds until 72% redline (light gas) or 88% (firm gas) when RPM is known.
inline bool should_hold_auto_gear(bool enabled, float driver_gas, float engine_throttle, float driver_brake,
                                  float road_speed_ms, std::int32_t engaged, std::int32_t first, std::int32_t count,
                                  float rpm = 0.0f, float top_rpm = 0.0f) {
    if (!enabled || driver_brake > kBrakeCancelNorm || road_speed_ms <= 4.0f || engaged < first || engaged >= count) {
        return false;
    }
    if (driver_gas < 0.05f && engine_throttle < 0.05f) {
        return true;
    }
    if (top_rpm <= 100.0f) {
        return false;
    }
    if (engaged > first) {
        return rpm < top_rpm * 0.97f;
    }
    const float first_thresh = (driver_gas >= 0.50f) ? 0.96f : 0.72f;
    return rpm < top_rpm * first_thresh;
}

// Returns true when Real Auto fast-shift acceleration should step engaged toward wanted.
// Never forces an upshift while hold_gear is active or while RPM is below 95% redline
// (eliminating premature upshift/downshift hunting when rolling back onto the throttle).
inline bool should_auto_fast_shift(bool enabled, bool hold_gear, float road_speed_ms, std::int32_t engaged,
                                   std::int32_t wanted, std::int32_t first, std::int32_t count, float rpm = 0.0f,
                                   float top_rpm = 0.0f, float driver_gas = 1.0f) {
    if (!enabled || road_speed_ms <= 2.0f || engaged < first || wanted < first || wanted >= count ||
        wanted == engaged) {
        return false;
    }
    if (wanted > engaged) {
        if (hold_gear) return false;
        if (top_rpm > 100.0f && rpm < top_rpm * 0.95f) return false;
        return true;
    }
    // Downshifts: only accelerate genuine firm-throttle kickdowns (>= 70% gas); let the game's
    // native gearbox handle calm deceleration downshifts smoothly without gear hunting.
    return driver_gas >= 0.70f;
}

struct RealAutoShiftPolicy {
    bool fast_shifts = false;
    bool hold_gear = false;
    bool operator==(const RealAutoShiftPolicy&) const = default;
};

// Resolves effective Real Auto shift & coast-hold policy for D vs S:
// - When Sport Mode (PRNDS) is Off, Drive (D) uses the user's Auto Fast Shifts and
//   Hold Gear on Coast toggles directly.
// - When Sport Mode (PRNDS) is On, Drive (D) cruises calmly like stock automatic
//   (no fast shifts or coast hold), and Sport (S) engages both fast shifts and powerband hold.
inline RealAutoShiftPolicy resolve_real_auto_shift_policy(bool sport_enabled, bool in_sport, bool user_fast_shifts,
                                                          bool user_hold_gear) {
    if (!sport_enabled) {
        return {user_fast_shifts, user_hold_gear};
    }
    if (!in_sport) {
        return {false, false};
    }
    return {true, true};
}

inline bool should_apply_gas_cap(float gas_cap, float driver_gas) {
    return gas_cap < 0.99f && driver_gas > gas_cap;
}

// Combines physics-thread engine torque multipliers in Manual mode (0x519cf90).
// Manual upshift throttle cut is applied here (fuel/ignition cut) rather than zeroing
// the game's gas pedal (kPedalGasKey) so active NOS never cuts off or falls back to horn.
inline float compute_manual_engine_torque_mult(float limiter_mult, float launch_stage_torque_cap, bool shift_cut,
                                               float clutch_dump_mult) noexcept {
    if (shift_cut) return 0.0f;
    return std::clamp(limiter_mult * launch_stage_torque_cap * clutch_dump_mult, 0.0f, 2.0f);
}

// Minimum vehicle pitch |sin(theta)| to treat terrain as a genuine hill/slope (~2.5 deg).
inline constexpr float kSlopeGradeMinSin = 0.044f;

// Smoothly caps engine RPM down to true idle while the slope standstill-release nudge is active
// with the driver's foot off the gas, preventing the ~8% trigger nudge from revving a decoupled
// engine up to ~2,000 RPM. Returns 0 when inactive.
inline float step_coast_idle_rpm_cap(bool active, float current_rpm, float idle_rpm, float dt_sec, float& cap_rpm) {
    if (!active) {
        cap_rpm = 0.0f;
        return 0.0f;
    }
    const float idle = (std::isfinite(idle_rpm) && idle_rpm >= 400.0f && idle_rpm <= 2200.0f) ? idle_rpm : 850.0f;
    const float cur = (std::isfinite(current_rpm) && current_rpm > 0.0f) ? current_rpm : idle;
    if (cap_rpm <= 0.0f) {
        cap_rpm = std::max(idle, cur);
    } else {
        const float dt = (std::isfinite(dt_sec) && dt_sec > 0.0f) ? std::min(dt_sec, 0.1f) : 0.0f;
        cap_rpm = std::max(idle, cap_rpm - 4000.0f * dt);
    }
    return cap_rpm;
}

// Computes direct engine RPM climb when free-revving while rolling backwards in Neutral or
// Manual Clutch-In (where pad RT is suppressed so RAGE does not treat RT as the foot brake).
// Returns 0 when inactive, off-gas, or already at/above the throttle target.
inline float step_backward_free_rev_rpm(bool active, float driver_gas, float current_rpm, float idle_rpm, float top_rpm,
                                        float dt_sec) {
    if (!active || !std::isfinite(driver_gas) || driver_gas < 0.05f || !std::isfinite(top_rpm) || top_rpm <= 100.0f) {
        return 0.0f;
    }
    const float idle = (std::isfinite(idle_rpm) && idle_rpm >= 400.0f && idle_rpm <= 2200.0f) ? idle_rpm : 850.0f;
    const float cur = (std::isfinite(current_rpm) && current_rpm > 0.0f) ? current_rpm : idle;
    const float gas = std::clamp(driver_gas, 0.0f, 1.0f);
    const float target = idle + (top_rpm - idle) * gas;
    if (cur >= target) return 0.0f;
    const float dt = (std::isfinite(dt_sec) && dt_sec > 0.0f) ? std::min(dt_sec, 0.1f) : 0.0f;
    const float rate = std::max(2500.0f, (top_rpm - idle) * 1.45f * gas);
    return std::min(target, cur + rate * dt);
}

// GameInput keyboard reading entry (official GameInputKeyState ABI, 12 bytes).
struct GameInputKeyEntry {
    std::uint32_t scan_code = 0;
    std::uint32_t code_point = 0;
    std::uint8_t virtual_key = 0;
    bool is_dead_key = false;
    bool operator==(const GameInputKeyEntry&) const = default;
};
static_assert(sizeof(GameInputKeyEntry) == 12);

inline constexpr float kKbStopThreshMs = 0.85f;
inline constexpr float kRevKbInjectBrakeMinSpeedMs = 1.5f;

struct KbKeyRoute {
    bool active = false;
    bool in_reverse = false;
    bool parked = false;
    bool burnout_active = false;
    float road_speed_ms = 0.0f;
    std::optional<float> forward_speed_ms = std::nullopt;
    float stop_thresh_ms = kKbStopThreshMs;
    std::uint32_t w_scan_code = 0x11u;
    std::uint32_t s_scan_code = 0x1Fu;
};

inline std::size_t transform_gameinput_keys(GameInputKeyEntry* keys, std::size_t count, const KbKeyRoute& r) {
    if (!r.active || keys == nullptr || count == 0u) return count;
    auto is_w = [&](const GameInputKeyEntry& k) {
        return k.virtual_key == 'W' || (k.virtual_key == 0u && r.w_scan_code != 0u && k.scan_code == r.w_scan_code);
    };
    auto is_s = [&](const GameInputKeyEntry& k) {
        return k.virtual_key == 'S' || (k.virtual_key == 0u && r.s_scan_code != 0u && k.scan_code == r.s_scan_code);
    };
    bool has_w = false;
    bool has_s = false;
    for (std::size_t i = 0; i < count; ++i) {
        if (is_w(keys[i])) has_w = true;
        if (is_s(keys[i])) has_s = true;
    }
    if (!has_w && !has_s) return count;

    const float signed_spd =
        r.forward_speed_ms.has_value() ? *r.forward_speed_ms : (r.in_reverse ? -r.road_speed_ms : r.road_speed_ms);
    const bool stopped = r.road_speed_ms <= r.stop_thresh_ms;
    const bool moving_bwd = signed_spd < -kStoppedSpeedMs;

    enum class KeyAction : std::uint8_t { Keep, Drop, SwapToW, SwapToS };
    KeyAction w_act = KeyAction::Keep;
    KeyAction s_act = KeyAction::Keep;

    if (r.parked) {
        if (has_s) s_act = KeyAction::Drop;
    } else if (r.in_reverse) {
        if (has_s) {
            w_act = KeyAction::Drop;
            s_act =
                (moving_bwd && r.road_speed_ms > kRevKbInjectBrakeMinSpeedMs) ? KeyAction::SwapToW : KeyAction::Drop;
        } else if (has_w) {
            w_act = KeyAction::SwapToS;
        }
    } else if (has_s && !r.burnout_active && (stopped || moving_bwd)) {
        s_act = KeyAction::Drop;
    }

    if (w_act == KeyAction::Keep && s_act == KeyAction::Keep) return count;

    std::size_t out_n = 0;
    bool emitted_w = false;
    bool emitted_s = false;
    for (std::size_t i = 0; i < count; ++i) {
        GameInputKeyEntry e = keys[i];
        if (is_w(e)) {
            if (w_act == KeyAction::Drop) continue;
            if (w_act == KeyAction::SwapToS) {
                if (emitted_s) continue;
                e = GameInputKeyEntry{r.s_scan_code, 0u, static_cast<std::uint8_t>('S'), false};
                emitted_s = true;
            } else {
                if (emitted_w) continue;
                emitted_w = true;
            }
        } else if (is_s(e)) {
            if (s_act == KeyAction::Drop) continue;
            if (s_act == KeyAction::SwapToW) {
                if (emitted_w) continue;
                e = GameInputKeyEntry{r.w_scan_code, 0u, static_cast<std::uint8_t>('W'), false};
                emitted_w = true;
            } else {
                if (emitted_s) continue;
                emitted_s = true;
            }
        }
        keys[out_n++] = e;
    }
    for (std::size_t i = out_n; i < count; ++i) {
        keys[i] = GameInputKeyEntry{};
    }
    return out_n;
}

inline bool should_hold_auto_brake_lights(bool enabled, bool in_vehicle, bool manual, bool engine_on, bool was_active,
                                          float road_speed_ms, float raw_rt, float raw_lt, float engine_throttle) {
    if (!enabled || !in_vehicle || manual || !engine_on) return false;
    if (raw_rt >= 0.05f || raw_lt >= 0.05f || engine_throttle >= 0.05f) return false;
    const float thresh = was_active ? kAutoBrakeLightExitSpeedMs : kAutoBrakeLightEnterSpeedMs;
    return road_speed_ms <= thresh;
}

inline bool should_hold_reverse_lights(bool controlled_mode, bool in_vehicle, bool driver_seat, bool engine_on,
                                       bool in_reverse, bool parked, bool neutral) noexcept {
    return controlled_mode && in_vehicle && driver_seat && engine_on && in_reverse && !parked && !neutral;
}

}  // namespace mt
