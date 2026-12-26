// State shared between the plugin's threads: the input thread (the runner's
// SDL thread), the physics thread(s) running the gearbox update, and the
// script tick. Atomics only: no locks anywhere, and nothing here blocks.
// What "driving" and "in a car" mean, as pure functions so they are tested.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#if defined(_MSC_VER) || defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>
#endif

namespace mt {

// The game's word on whether the player sits in a vehicle (spike S4), or
// unknown while the probe has no answer (natives not live, a call failed).
enum class InVehicle : std::int8_t { Unknown = -1, No = 0, Yes = 1 };

// The vehicle probe's answer from the two natives: seated and not on foot.
// Getting in or out, both read false: that counts as not in a vehicle.
inline InVehicle in_vehicle_from(bool sitting, bool on_foot) {
    return sitting && !on_foot ? InVehicle::Yes : InVehicle::No;
}

// A player gearbox not updated for this long no longer counts as driving.
inline constexpr std::uint64_t kPlayerFreshMs = 300;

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
// Tiny RT nudge (~2.7%) sent while holding clutch off the brakes/gas so the game
// releases its built-in standstill auto-brake on slopes without nudging forward on flat ground.
inline constexpr std::int16_t kClutchCoastRt = 900;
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
inline constexpr float kEngineDamageFloor = 0.10f;         // 10% floor: smoking/struggling, never explodes at 0.0
inline constexpr float kRedlineGraceSec = 4.0f;            // sustained lower-gear limiter hold before wear begins
inline constexpr float kUnloadedRedlineGraceSec = 3.0f;    // neutral/park/clutch/handbrake rev-bomb grace
inline constexpr float kOverRevGraceSec = 0.35f;           // mechanical over-rev (> 102% top_rpm) grace
inline constexpr float kMechanicalOverRevShare = 1.02f;    // > 102% of top_rpm = true mechanical overspin
inline constexpr float kRedlineWearMinThrottle = 0.35f;    // must actually be on gas (coasting/engine-braking is safe)
inline constexpr float kRedlineBasePerSec = 0.004f;        // 0.4%/sec at scale 1.0 (~4% per 10s on limiter)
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
    float scale = 1.0f;
    float rpm = 0.0f;
    float top_rpm = 0.0f;
    float throttle = 0.0f;         // raw driver throttle 0..1
    float coolant_temp_c = 90.0f;  // ECS coolant temp C (NaN = unknown -> 1.0x)
    float dt_sec = 0.0f;
};

struct RedlineWearResult {
    float damage_hp = 0.0f;
    RedlineWearCause cause = RedlineWearCause::None;
};

// Car-by-car redline wear threshold derived from each vehicle's actual top_rpm:
// low-revving diesels/trucks (<= 5500 RPM) sit at 97.0%, high-revving sports/supercars
// (>= 8500 RPM) scale smoothly up to 98.5%. Hard rev-limiter mode bounces at 95.5%.
inline float redline_wear_threshold_for(float top_rpm, bool hard_limiter) {
    if (hard_limiter) return 0.955f;
    const float t = std::clamp((top_rpm - 5500.0f) / 3000.0f, 0.0f, 1.0f);
    return 0.970f + 0.015f * t;
}

// Thermal wear multiplier from live ECS coolant temperature (1.0x up to 105 C, up to 1.5x at >= 130 C).
inline float redline_thermal_multiplier(float coolant_temp_c) {
    if (!std::isfinite(coolant_temp_c) || coolant_temp_c <= 105.0f) return 1.0f;
    const float t = std::clamp((coolant_temp_c - 105.0f) / 25.0f, 0.0f, 1.0f);
    return 1.0f + 0.5f * t;
}

// Smart car-aware redline wear evaluation:
// - Normal top-gear cruising, off-throttle coasting/engine-braking, soft-limiter protection, and EVs take 0 wear.
// - Intentional abuse (unloaded Park/N/clutch/handbrake rev-bombing, or holding a lower gear pinned on the car's
//   redline) accumulates grace smoothly and applies light scaled wear only after sustained abuse.
// - True mechanical over-rev (> 102% of top_rpm, e.g. money-shift) applies accelerated wear after a short grace.
inline RedlineWearResult evaluate_redline_wear(const RedlineWearInput& in, float& redline_timer_sec) {
    if (!in.enabled || in.is_electric || !(in.scale > 0.0f) || !(in.top_rpm > 100.0f) || !(in.dt_sec > 0.0f)) {
        redline_timer_sec = 0.0f;
        return {};
    }
    const float share = in.rpm / in.top_rpm;
    const float thermal = redline_thermal_multiplier(in.coolant_temp_c);

    if (share > kMechanicalOverRevShare) {
        redline_timer_sec += in.dt_sec;
        if (redline_timer_sec <= kOverRevGraceSec) return {};
        const float over_mult = std::clamp(1.5f + (share - kMechanicalOverRevShare) * 5.0f, 1.5f, 3.0f);
        return {kRedlineBasePerSec * in.scale * over_mult * thermal * in.dt_sec, RedlineWearCause::MechanicalOverRev};
    }

    auto cool_down = [&]() -> RedlineWearResult {
        redline_timer_sec -= in.dt_sec * 2.5f;
        if (redline_timer_sec < 0.0f) redline_timer_sec = 0.0f;
        return {};
    };

    if (in.soft_limiter || (in.in_top_gear && !in.unloaded) || in.throttle < kRedlineWearMinThrottle) {
        return cool_down();
    }

    const float threshold = redline_wear_threshold_for(in.top_rpm, in.hard_limiter);
    const bool at_redline = share >= threshold || (in.hard_limiter && in.limiter_cutting && share >= 0.945f);
    if (!at_redline) return cool_down();

    const float grace = in.unloaded ? kUnloadedRedlineGraceSec : kRedlineGraceSec;
    redline_timer_sec += in.dt_sec;
    if (redline_timer_sec <= grace) return {};

    const float rate_mult = in.unloaded ? 1.15f : 1.0f;
    const RedlineWearCause cause = in.unloaded ? RedlineWearCause::UnloadedRev : RedlineWearCause::SustainedRedline;
    return {kRedlineBasePerSec * in.scale * rate_mult * thermal * in.dt_sec, cause};
}

// Computes normalized engine health lost [0..1] when slamming from a forward gear into Reverse
// while still moving forward faster than kReverseShiftDamageSpeedMs (~5 mph).
inline float compute_reverse_slam_damage_hp(bool enabled, float scale, float road_speed_ms) {
    if (!enabled || !(scale > 0.0f) || road_speed_ms <= kReverseShiftDamageSpeedMs) return 0.0f;
    float mult = (road_speed_ms - kReverseShiftDamageSpeedMs) / 8.0f + 0.5f;
    if (mult < 0.5f) mult = 0.5f;
    if (mult > 3.0f) mult = 3.0f;
    return kReverseSlamBase * mult * scale;
}

// Applies normalized engine health damage without dropping below kEngineDamageFloor.
inline float apply_engine_damage_floor(float current_hp, float damage_hp) {
    if (!(damage_hp > 0.0f) || current_hp <= kEngineDamageFloor) return current_hp;
    const float next = current_hp - damage_hp;
    return next < kEngineDamageFloor ? kEngineDamageFloor : next;
}

// Computes a smooth proportional creep trigger (0..kCreepAbsMaxTrigger) that tapers to 0
// as road_speed_ms reaches target_ms. Returns 0 whenever disabled, parked, clutch is held,
// brakes are held, or target_ms <= 0.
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

// Manual trigger routing: in forward gears, holding LT while stopped is suppressed so the
// game does not switch into reverse mode (reverse lights / engine revving), and idle creep
// gently drives RT when off brakes/clutch. In reverse gear, RT drives reverse (mapped to LT,
// floored at kReverseLightLt / creep when idle so reverse lights stay on) and LT brakes
// while moving (mapped to RT) or stays 0 when stopped so it never fights forward.
struct TriggerOut {
    std::int16_t lt = 0;
    std::int16_t rt = 0;
    bool operator==(const TriggerOut&) const = default;
};

inline TriggerOut route_manual_triggers(std::int16_t raw_lt, std::int16_t raw_rt, bool in_reverse, float road_speed_ms,
                                        std::int16_t creep_trigger = 0, bool parked = false, bool clutch = false,
                                        std::optional<float> forward_speed_ms = std::nullopt,
                                        bool burnout_two_pedal = false, bool has_reverse_gear = true,
                                        bool burnout_line_lock = false, float throttle_cap = 1.0f) {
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
        // In Park: suppress LT so the game never reverses; always pass RT so the engine
        // revs freely even while pressing the brake pedal, while gearbox_hook decouples
        // the drivetrain and native handbrake holds the car in place.
        return {0, eff_rt};
    }
    if (in_reverse) {
        const std::int16_t light_floor = braking ? kReverseLightBrakeLt : kReverseLightLt;
        const std::int16_t idle_floor = (!braking && creep_trigger > light_floor) ? creep_trigger : light_floor;
        const std::int16_t rev_lt = eff_rt > idle_floor ? eff_rt : idle_floor;
        if (braking) {
            if (moving_bwd) return {std::int16_t{0}, raw_lt};
            if (moving_fwd) return {raw_lt, std::int16_t{0}};
            return {rev_lt, std::int16_t{0}};
        }
        return {rev_lt, std::int16_t{0}};
    }
    const std::int16_t coast_floor = (clutch && !braking) ? kClutchCoastRt : std::int16_t{0};
    const std::int16_t floor_rt = creep_trigger > coast_floor ? creep_trigger : coast_floor;
    if (braking) {
        // Line-Lock burnout: check uncapped raw_rt before soft-throttle capping so 45% soft
        // throttle never disables burnout staging, and suppress rear brake trigger while
        // mid_hooks clamps front wheels.
        if (burnout_line_lock && raw_rt >= 19000) return {std::int16_t{0}, raw_rt};
        // Two-Pedal standing burnout: pass both brake (LT) and gas (RT) through while
        // gearbox_hook locks out Reverse so RAGE performs a native brake-stand burnout.
        if (burnout_two_pedal && raw_rt >= 19000) return {raw_lt, raw_rt};
        // Vehicles without a reverse gear (e.g. motorcycles) use LT to brake and walk back.
        if (!has_reverse_gear) return {raw_lt, eff_rt};
        if (moving_fwd) return {raw_lt, eff_rt};
        if (moving_bwd) {
            // Moving backward while in a forward gear or Neutral (e.g. rolling back on a hill
            // or switching from Native Auto reverse into Real Auto Drive): never pass LT through
            // because the game treats LT as reverse throttle whenever local_vy <= 0. Route the
            // brake pedal to RT (the game's backward-motion brake) while gearbox_hook zeroes
            // engine throttle and decouples the drivetrain on brake-only.
            return {std::int16_t{0}, raw_lt > eff_rt ? raw_lt : eff_rt};
        }
        return {std::int16_t{0}, eff_rt};
    }
    const std::int16_t fwd_rt = eff_rt > floor_rt ? eff_rt : floor_rt;
    return {std::int16_t{0}, fwd_rt};
}

// Park state machine step: refuses Park while moving faster than kStoppedSpeedMs;
// while parked, +shift moves into first gear and -shift moves into reverse (when available).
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

// True when a downshift from a forward gear into Reverse occurs while moving forward
// faster than kReverseShiftDamageSpeedMs (~5 mph).
inline bool is_moving_reverse_slam(bool is_parked, std::int32_t pending, std::int32_t engaged, std::int32_t next_gear,
                                   std::int32_t first_gear, std::int32_t reverse_gear, float road_speed_ms) {
    return !is_parked && pending < 0 && next_gear != engaged && reverse_gear >= 0 && engaged >= first_gear &&
           next_gear == reverse_gear && road_speed_ms > kReverseShiftDamageSpeedMs;
}

// Suppresses engine throttle while only braking, during upshift throttle cut, during the
// clutch-coast slope-roll nudge (clutch held, physical RT released), or while idle in
// reverse when not actively creeping backwards.
inline float compute_effective_throttle(float throttle, float raw_rt, bool raw_brake_only, bool shift_cut, bool clutch,
                                        bool in_reverse, bool rev_creep_now) {
    const bool clutch_coast_nudge = clutch && raw_rt < 0.05f;
    if (raw_brake_only || shift_cut || clutch_coast_nudge || (in_reverse && raw_rt < 0.05f && !rev_creep_now)) {
        return 0.0f;
    }
    return throttle;
}

// Opt-in manual engine stall & restart state machine step.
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

// True when Real Auto's Hold Gear on Coast should prevent early upshifting (capping kHighest
// only — never kLowest, so natural downshifts on braking/deceleration still happen cleanly).
inline bool should_hold_auto_gear(bool enabled, float driver_gas, float engine_throttle, float driver_brake,
                                  float road_speed_ms, std::int32_t engaged, std::int32_t first, std::int32_t count) {
    return enabled && driver_gas < 0.05f && engine_throttle < 0.05f && driver_brake <= kBrakeCancelNorm &&
           road_speed_ms > 4.0f && engaged >= first && engaged < count;
}

// True when a throttle cap (TCS/ESC, rev limiter, or keyboard soft throttle) should write
// kPedalGasKey to trim active driver gas. Never injects positive gas when off-throttle.
inline bool should_apply_gas_cap(float gas_cap, float driver_gas) {
    return gas_cap < 0.99f && driver_gas > gas_cap;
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

inline constexpr float kKbStopThreshMs = 0.85f;  // ~1.9 mph; hand off S brake to native brake before RAGE reverses
inline constexpr float kRevKbInjectBrakeMinSpeedMs = 1.5f;  // ~3.3 mph; below this native brake stops cleanly

struct KbKeyRoute {
    bool active = false;
    bool in_reverse = false;
    bool parked = false;
    bool burnout_active = false;
    bool burnout_line_lock = false;
    float road_speed_ms = 0.0f;
    std::optional<float> forward_speed_ms = std::nullopt;
    float stop_thresh_ms = kKbStopThreshMs;
    std::uint32_t w_scan_code = 0x11u;
    std::uint32_t s_scan_code = 0x1Fu;
};

// Transforms IGameInputReading::GetKeyState entries in-place for Real Auto & Manual modes
// (controller parity at the pre-engine hardware reading boundary):
// - Forward / Neutral / Park: drops S below stop_thresh (or when rolling backward) so RAGE never
//   treats S as reverse throttle or revs against the held brakes; preserves S during standing burnouts.
// - Reverse: rewrites W -> S (gas drives backwards cleanly), rewrites S -> W while moving fast
//   backwards (> 1.5 m/s) for native braking, and drops both W & S once slowing/stopped so native
//   SET_VEHICLE_BRAKE brings the car to a calm idle stop with zero revving.
// - Non-pedal keys (A/D/Space/shift keys/etc.), motorcycles, and Native Auto pass through untouched.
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
    } else if (r.burnout_line_lock && has_w && has_s) {
        s_act = KeyAction::Drop;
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

// Whether automatic mode should keep the brake lights illuminated while the car
// is fully stopped with the engine running (after forward driving or reversing).
// Releases immediately on gas (RT), reverse/brake trigger (LT), gearbox throttle,
// engine off, manual mode, or once rolling past kAutoBrakeLightExitSpeedMs.
inline bool should_hold_auto_brake_lights(bool enabled, bool in_vehicle, bool manual, bool engine_on, bool was_active,
                                          float road_speed_ms, float raw_rt, float raw_lt, float engine_throttle) {
    if (!enabled || !in_vehicle || manual || !engine_on) return false;
    if (raw_rt >= 0.05f || raw_lt >= 0.05f || engine_throttle >= 0.05f) return false;
    const float thresh = was_active ? kAutoBrakeLightExitSpeedMs : kAutoBrakeLightEnterSpeedMs;
    return road_speed_ms <= thresh;
}

// Normalizes the gear shown on the HUD so automatic mode never shows Neutral (0)
// or stale Park (-2) at standstill/startup, and manual mode shows Park when parked
// or 1st/Reverse instead of Neutral before gearbox lock-on.
inline std::int32_t resolve_display_gear(bool manual, bool driving, bool parked, bool in_reverse,
                                         std::int32_t raw_gear) {
    if (!manual) {
        return (raw_gear == 0 || raw_gear == -2) ? 1 : raw_gear;
    }
    if (parked) return -2;
    if (!driving && raw_gear == 0) return in_reverse ? -1 : 1;
    return raw_gear;
}

// Whether the player drives a car with a gearbox right now: the game does
// not say they're out of a vehicle, and their gearbox was found and updated
// recently. (Manual-6's driving().)
inline bool is_driving(InVehicle in, std::uint64_t player, std::uint64_t player_seen_ms, std::uint64_t now_ms) {
    return in != InVehicle::No && player != 0 && now_ms >= player_seen_ms && now_ms - player_seen_ms < kPlayerFreshMs;
}

// Gauge display phases cycled by the gauge toggle button/key: Full -> GearOnly -> Off -> Full.
enum class GaugeMode : std::int8_t { Full = 0, GearOnly = 1, Off = 2 };

inline GaugeMode next_gauge_mode(GaugeMode m) {
    switch (m) {
        case GaugeMode::Full:
            return GaugeMode::GearOnly;
        case GaugeMode::GearOnly:
            return GaugeMode::Off;
        case GaugeMode::Off:
            return GaugeMode::Full;
    }
    return GaugeMode::Full;
}

// Whether the gauge shows: while driving, and not while the game shows a
// loading screen or has faded the screen out (spike S5: the player is seated
// and the car updating before the loading screen goes), and not when the
// player hid it (the gauge button in the hold-DOWN view).
inline bool gauge_shown(bool driving, bool screen_hidden, bool switched_on = true) {
    return driving && !screen_hidden && switched_on;
}

// Whether the player sits in a car, for the clutch button: the game's word
// when it has one, else whether they drive.
inline bool is_in_car(InVehicle in, bool driving) {
    return in == InVehicle::Unknown ? driving : in == InVehicle::Yes;
}

// The clutch replaces the gearbox's drive state only when it holds a state
// the game itself uses (0..4); anything else is left alone.
inline bool clutch_may_replace(std::int32_t drive_state) {
    return drive_state >= 0 && drive_state <= 4;
}

struct SavedDriveEntry {
    std::int32_t drive_state = 0;
    float clutch_now = 1.0f;
    float clutch_target = 1.0f;
    bool has_clutch = false;
};

// Per-gearbox table for restoring drive states (and optional progressive clutch values)
// replaced with kDriveStateNone or kDriveStateClutch. Prevents a car from being permanently
// orphaned when the player exits, pauses, or switches vehicles before its next physics step.
template <std::size_t Capacity = 16>
class DriveStateTable {
public:
    bool empty() const noexcept { return count_.load(std::memory_order_acquire) == 0; }
    std::size_t size() const noexcept { return count_.load(std::memory_order_acquire); }

    bool save(std::uintptr_t key, std::int32_t drive_state) noexcept {
        return save_entry(key, SavedDriveEntry{drive_state, 1.0f, 1.0f, false});
    }

    bool save_with_clutch(std::uintptr_t key, std::int32_t drive_state, float clutch_now,
                          float clutch_target) noexcept {
        return save_entry(key, SavedDriveEntry{drive_state, clutch_now, clutch_target, true});
    }

    std::optional<std::int32_t> take(std::uintptr_t key) noexcept {
        if (const auto entry = take_entry(key)) return entry->drive_state;
        return std::nullopt;
    }

    std::optional<SavedDriveEntry> take_entry(std::uintptr_t key) noexcept {
        if (key == 0 || count_.load(std::memory_order_acquire) == 0) return std::nullopt;
        lock();
        for (std::size_t i = 0; i < Capacity; ++i) {
            if (slots_[i].key == key) {
                const SavedDriveEntry entry = slots_[i].entry;
                slots_[i] = {};
                count_.fetch_sub(1, std::memory_order_release);
                unlock();
                return entry;
            }
        }
        unlock();
        return std::nullopt;
    }

    template <typename Fn>
    void drain(Fn&& fn) noexcept {
        drain_entries([&](std::uintptr_t key, const SavedDriveEntry& entry) { fn(key, entry.drive_state); });
    }

    template <typename Fn>
    void drain_entries(Fn&& fn) noexcept {
        std::array<Slot, Capacity> snapshot{};
        std::size_t n = 0;
        lock();
        for (auto& slot : slots_) {
            if (slot.key != 0) {
                snapshot[n++] = slot;
                slot = {};
            }
        }
        count_.store(0, std::memory_order_release);
        unlock();
        for (std::size_t i = 0; i < n; ++i) {
            fn(snapshot[i].key, snapshot[i].entry);
        }
    }

private:
    struct Slot {
        std::uintptr_t key = 0;
        SavedDriveEntry entry{};
    };

    bool save_entry(std::uintptr_t key, const SavedDriveEntry& entry) noexcept {
        if (key == 0 || !clutch_may_replace(entry.drive_state)) return false;
        lock();
        std::size_t free_idx = Capacity;
        for (std::size_t i = 0; i < Capacity; ++i) {
            if (slots_[i].key == key) {
                slots_[i].entry = entry;
                unlock();
                return true;
            }
            if (slots_[i].key == 0 && free_idx == Capacity) {
                free_idx = i;
            }
        }
        if (free_idx == Capacity) {
            unlock();
            return false;
        }
        slots_[free_idx].key = key;
        slots_[free_idx].entry = entry;
        count_.fetch_add(1, std::memory_order_release);
        unlock();
        return true;
    }

    void lock() noexcept {
        while (busy_.test_and_set(std::memory_order_acquire)) {
#if defined(_MSC_VER) || defined(__x86_64__) || defined(__i386__)
            _mm_pause();
#endif
        }
    }
    void unlock() noexcept { busy_.clear(std::memory_order_release); }

    std::array<Slot, Capacity> slots_{};
    std::atomic<std::size_t> count_{0};
    std::atomic_flag busy_ = ATOMIC_FLAG_INIT;
};

// A float in an atomic word (std::atomic<float> is fine too, but this keeps
// every field lock-free on every compiler).
class AtomicFloat {
public:
    void store(float v) { bits_.store(std::bit_cast<std::uint32_t>(v), std::memory_order_relaxed); }
    float load() const { return std::bit_cast<float>(bits_.load(std::memory_order_relaxed)); }

private:
    std::atomic<std::uint32_t> bits_{0};
};

// Transmission driving mode: Stock (game default), RealAuto (PRND selector), Manual (sequential).
enum class DriveMode : std::uint8_t { Stock = 0, RealAuto = 1, Manual = 2 };

// Full mode-aware display gear shared by the HUD and NativeTransmission_GetDriverGear().
// Returns -2 (Park), -1 (Reverse), 0 (Neutral), or 1..N (Forward).
inline std::int32_t resolve_display_gear(DriveMode mode, bool driving, bool parked, bool in_reverse, bool neutral,
                                         std::int32_t raw_gear) {
    if (mode == DriveMode::RealAuto) {
        if (parked) return -2;
        if (neutral) return 0;
        if (in_reverse) return -1;
        return raw_gear > 0 ? raw_gear : 1;
    }
    if (mode == DriveMode::Manual) {
        if (parked) return -2;
        if (neutral) return 0;
        return resolve_display_gear(true, driving, false, in_reverse, raw_gear);
    }
    return resolve_display_gear(false, driving, false, in_reverse, raw_gear);
}

// Real Automatic PRND selector positions.
enum class PrndPos : std::int8_t { Park = 0, Reverse = 1, Neutral = 2, Drive = 3 };

struct SharedState {
    // Set once an input path hides buttons; without it the plugin never shifts.
    std::atomic<bool> input_ready{false};

    // Input thread → physics thread.
    std::atomic<bool> manual{false};
    std::atomic<std::uint8_t> drive_mode{static_cast<std::uint8_t>(DriveMode::Stock)};
    std::atomic<std::int8_t> prnd_sel{static_cast<std::int8_t>(PrndPos::Drive)};
    std::atomic<std::int32_t> pending{0};     // shifts asked for and not yet applied: + up, - down
    std::atomic<bool> park_req{false};        // hold shift-down or dedicated Park key requested Park (P)
    std::atomic<bool> unpark_req{false};      // dedicated Park key requested leaving Park (P)
    std::atomic<bool> clutch{false};          // combined clutch state (pad_clutch || kb_clutch)
    std::atomic<bool> pad_clutch{false};      // gamepad clutch button is held
    std::atomic<bool> kb_clutch{false};       // keyboard clutch key is held
    std::atomic<bool> kb_soft_active{false};  // keyboard soft throttle currently capping W gas
    AtomicFloat kb_throttle_cap;              // active soft-throttle cap [0.20..0.85] when kb_soft_active
    std::atomic<bool> in_plane{false};        // player is piloting a plane with plane_throttle_hold enabled
    std::atomic<bool> plane_hold_active{false};
    AtomicFloat plane_hold_level;                 // held aircraft throttle [0.20..1.0] when plane_hold_active
    std::atomic<bool> plane_toggle_req{false};    // gamepad X+B toggle request while in a plane
    std::atomic<std::int32_t> plane_step_req{0};  // gamepad +/-10% step request while plane hold is active
    AtomicFloat lt;                               // left trigger 0..1 (raw physical gamepad)
    AtomicFloat rt;                               // right trigger 0..1 (raw physical gamepad)
    AtomicFloat kb_gas;                           // keyboard throttle (W) 0..1 when focused & driving
    AtomicFloat kb_brake;                         // keyboard brake (S) 0..1 when focused & driving
    std::atomic<bool> brake_hold_active{false};   // vehicle_probe standstill brake hysteresis active

    // Input thread → HUD (overlay thread).
    std::atomic<std::int8_t> gauge_mode{static_cast<std::int8_t>(GaugeMode::Full)};  // Full -> GearOnly -> Off
    std::atomic<bool> gauge_prompt{false};             // hands-off is held in a car: show the gauge button's prompt
    std::atomic<bool> hands_off_held{false};           // raw hands-off (DOWN) button is currently held
    std::atomic<std::uint64_t> hands_off_since_ms{0};  // when hands-off transitioned false -> true

    // HUD → input thread.
    std::atomic<bool> gauge_ready{false};      // a gauge is registered, so the gauge button has a job
    std::atomic<bool> pause_menu_open{false};  // NT's Pause Menu overlay is visible: passthrough all pad/kb hooks

    // GameInput hook → Pause Menu (render thread): latest raw GameInput navigation mask + timestamp.
    std::atomic<std::uint16_t> gi_pause_mask{0};
    std::atomic<std::uint64_t> gi_pause_seen_ms{0};

    // Physics thread → everyone.
    std::atomic<std::uint64_t> player{0};          // the player's gearbox (its address), 0 = none
    std::atomic<std::uint64_t> player_seen_ms{0};  // when it was last updated
    std::atomic<std::int32_t> held{-1};            // gear index held in manual, -1 = none yet
    std::atomic<bool> in_reverse{false};           // manual mode is currently holding reverse
    std::atomic<bool> has_reverse_gear{true};      // current vehicle gearbox exposes a reverse gear
    std::atomic<bool> parked{false};               // manual mode is currently in Park (P)
    std::atomic<bool> in_top_gear{false};          // currently engaged in the gearbox's highest forward gear
    std::atomic<std::int32_t> gear{0};             // the player's driver gear (-2 P, -1 R, 0 N, 1..), for the HUD
    AtomicFloat rpm;                               // the player's engine speed, rpm, for the HUD
    AtomicFloat top_rpm;                           // the player's limiter (top speed), rpm, for the HUD
    AtomicFloat engine_throttle;                   // the player's live gearbox throttle (0..1)
    AtomicFloat creep_target_ms;                   // target idle creep speed (m/s) for current gear
    AtomicFloat creep_torque_scale;                // relative creep torque (0..1)
    std::atomic<std::uint32_t> pending_shift_damage_mhp{0};  // accumulated bad-shift wear in milli-HP

    // Script tick → everyone.
    std::atomic<std::int8_t> in_vehicle{static_cast<std::int8_t>(InVehicle::Unknown)};
    std::atomic<std::uint64_t> probe_seen_ms{0};  // last script tick timestamp (pauses when game is paused)
    AtomicFloat road_speed;                       // the player's speed in m/s (GET_ENTITY_SPEED), 0 when unknown
    AtomicFloat forward_speed;                    // signed local longitudinal speed in m/s (+ forward, - backward)
    std::atomic<bool> forward_speed_valid{false};
    std::atomic<bool> screen_hidden{false};  // a loading screen is up or the screen is faded out
    std::atomic<bool> ped_armed{false};      // driver holds a firearm/projectile in vehicle (for LB drive-by)
    std::atomic<bool> phone_open{false};     // in-game phone or cell camera is active (return shift/clutch buttons)
    std::atomic<bool> in_struggle{false};    // carjacking or grapple active (+300ms release grace)
    std::atomic<bool> in_service_menu{
        false};  // in-vehicle service/shop/scripted menu active (release buttons & triggers)
    std::atomic<bool> in_shop_or_cutscene{
        false};                         // mod shop, scripted camera, cutscene, or player control off (full passthrough)
    std::atomic<bool> is_driver{true};  // true when player sits in driver seat (-1); false when passenger
    std::atomic<bool> is_heavy_truck{false};     // commercial/industrial/utility class for Range/Splitter & Jake Brake
    std::atomic<bool> is_motorcycle{false};      // two-wheeled motorcycle (foot-reverses via LT instead of R gear)
    std::atomic<bool> is_electric{false};        // electric powertrain detected via ECS
    std::atomic<bool> engine_running{true};      // current vehicle's engine is running (true when unknown)
    std::atomic<bool> veh_engine_was_on{false};  // engine has run at least once since entering this vehicle
    std::atomic<bool> stalled{false};            // engine stalled in manual mode (opt-in stall_engine)
    std::atomic<std::uint32_t> player_reset_seq{0};  // bumped on vehicle exit/switch to reset PlayerDetect

    // Vehicle ECS / Telemetry channels (updated by vehicle_probe & mid_hooks, read lock-free by HUD/gearbox).
    std::atomic<std::uint32_t> veh_ecs_id{0};
    std::atomic<std::uintptr_t> veh_ecs_gearbox{0};  // exact ECS gearbox pointer (trans + 0x10) for instant player lock
    std::atomic<bool> neutral_gear{false};           // explicit Neutral gear selected (StartGear::Neutral or N)
    std::atomic<bool> launch_staged{false};          // Launch Control actively holding staging RPM
    std::atomic<bool> launch_ready{false};           // Launch Control ready for release
    std::atomic<bool> burnout_active{false};
    std::atomic<bool> burnout_line_lock{false};
    std::atomic<bool> burnout_two_pedal{false};  // Two-pedal or line-lock burnout active
    std::atomic<bool> tcs_active{false};         // TCS actively trimming torque
    std::atomic<bool> esc_active{false};         // ESC actively intervening
    std::atomic<bool> yield_gear_lock{false};  // Power-Slide Protection: temporarily yield gear lock during deep slide
    std::atomic<bool> truck_low_range{false};  // Heavy truck low range active
    std::atomic<bool> truck_split_hi{false};   // Heavy truck splitter high active
    std::atomic<bool> jake_active{false};      // Jake brake retarder active
    std::atomic<std::int32_t> temp_manual_gear{0};  // Temporary manual gear override while in automatic mode (0 = none)

    AtomicFloat free_rev_norm;         // 0..1 normalized free-rev audio RPM pitch
    AtomicFloat limiter_throttle_cut;  // 0..1 active rev-limiter fuel cut (0 = none, 1 = full cut)
    AtomicFloat boost_psi;             // current turbo boost (PSI)
    AtomicFloat boost_peak_psi;        // session peak boost (PSI)
    std::atomic<bool> turbo_fitted{false};
    AtomicFloat fuel_level;                       // current fuel level
    AtomicFloat fuel_capacity;                    // fuel tank capacity (0 = unavailable)
    AtomicFloat coolant_temp_c;                   // engine coolant temp (C, NaN = unavailable)
    AtomicFloat oil_temp_c;                       // oil temp (C, NaN = unavailable)
    AtomicFloat outside_temp_c;                   // ambient outside temp (C, NaN = unavailable)
    AtomicFloat battery_volts;                    // battery/alternator voltage (V, NaN = unavailable)
    AtomicFloat engine_load_pct;                  // engine load (0..100%)
    AtomicFloat g_lat;                            // lateral G-force
    AtomicFloat g_lon;                            // longitudinal G-force
    AtomicFloat drift_angle_deg;                  // current drift slip angle (degrees)
    AtomicFloat drift_timer_sec;                  // active drift chain duration (seconds)
    AtomicFloat next_gear_rpm;                    // projected RPM in next upshift gear
    std::atomic<std::uint32_t> last_shift_ms{0};  // measured shift latency in milliseconds
    AtomicFloat drag_0_60_sec;                    // best/last 0-60 mph (or 0-100 km/h) time
    AtomicFloat drag_0_100_sec;                   // best/last 0-100 mph time
    AtomicFloat drag_60_130_sec;                  // best/last 60-130 mph time
    AtomicFloat drag_qmile_sec;                   // best/last 1/4 mile elapsed time
    AtomicFloat drag_qmile_trap;                  // 1/4 mile trap speed (m/s)
    AtomicFloat drag_brake_m;                     // last 60-0 braking distance (meters)
    std::atomic<bool> drag_armed{false};
    std::atomic<bool> drag_running{false};
    std::atomic<std::uint32_t> exhaust_pop_seq{0};    // bumped to trigger native exhaust pop
    std::atomic<std::uint32_t> exhaust_flame_seq{0};  // bumped to trigger native PTFX exhaust flame
    std::atomic<std::uint32_t> exhaust_smoke_seq{0};  // bumped to trigger exhaust smoke puff

    // Live hot-reloaded gameplay & diagnostic settings (written by ini_watch, read lock-free).
    std::atomic<std::uint32_t> config_gen{0};      // bumped on every set_config() for live input rebinding
    std::atomic<std::uint8_t> live_input_mode{2};  // InputMode::Auto (0=Gamepad, 1=Keyboard, 2=Auto)
    std::atomic<bool> live_hud{true};
    std::atomic<bool> live_pause_menu{false};
    std::atomic<bool> live_real_auto_mode{false};
    std::atomic<bool> live_auto_downshift_first{true};
    std::atomic<bool> live_reverse_lockout_moving{true};
    std::atomic<bool> live_hud_speedometer{true};
    AtomicFloat live_hud_widget_scale;
    AtomicFloat live_hud_speed_x;
    AtomicFloat live_hud_speed_y;
    AtomicFloat live_hud_speed_unit_x;
    AtomicFloat live_hud_speed_unit_y;
    AtomicFloat live_hud_shift_light_x;
    AtomicFloat live_hud_shift_light_y;
    AtomicFloat live_hud_pedals_x;
    AtomicFloat live_hud_pedals_y;
    AtomicFloat live_hud_boost_x;
    AtomicFloat live_hud_boost_y;
    AtomicFloat live_hud_fuel_x;
    AtomicFloat live_hud_fuel_y;
    AtomicFloat live_hud_preview_x;
    AtomicFloat live_hud_preview_y;
    AtomicFloat live_hud_sensors_x;
    AtomicFloat live_hud_sensors_y;
    AtomicFloat live_hud_drift_x;
    AtomicFloat live_hud_drift_y;
    AtomicFloat live_hud_gforce_x;
    AtomicFloat live_hud_gforce_y;
    AtomicFloat live_hud_drag_x;
    AtomicFloat live_hud_drag_y;
    std::atomic<std::uint8_t> live_start_gear{0};
    std::atomic<bool> live_auto_park_service_menu{false};
    std::atomic<bool> live_require_clutch{false};
    AtomicFloat live_clutch_bite;
    std::atomic<bool> live_rev_retention{true};
    std::atomic<std::uint8_t> live_rev_limiter{0};
    std::atomic<std::uint8_t> live_engine_braking{0};
    std::atomic<bool> live_auto_fast_shifts{false};
    std::atomic<bool> live_auto_temp_manual{false};
    std::atomic<bool> live_auto_hold_gear{false};
    std::atomic<std::uint8_t> live_launch_control{0};
    AtomicFloat live_launch_rpm_pct;
    std::atomic<bool> live_launch_turbo_spool{true};
    std::atomic<std::uint8_t> live_burnout_mode{0};
    std::atomic<bool> live_free_rev_audio{false};
    std::atomic<bool> live_exhaust_pops{false};
    std::atomic<std::uint32_t> live_exhaust_pop_min{1};
    std::atomic<std::uint32_t> live_exhaust_pop_max{2};
    std::atomic<std::uint32_t> live_exhaust_pop_interval_ms{110};
    AtomicFloat live_exhaust_pop_min_rpm_pct;
    AtomicFloat live_exhaust_pop_chance;
    std::atomic<bool> live_overrun_burble{false};
    std::atomic<std::uint32_t> live_burble_max_pops{6};
    std::atomic<bool> user_handbrake{false};
    AtomicFloat live_burble_intensity;
    std::atomic<std::uint32_t> live_burble_duration_ms{1200};
    AtomicFloat live_burble_min_rpm_pct;
    AtomicFloat live_burble_min_speed_mph;
    std::atomic<std::uint8_t> live_exhaust_flames{0};
    AtomicFloat live_exhaust_flame_scale;
    std::atomic<std::uint32_t> live_exhaust_flame_interval_ms{320};
    std::atomic<std::uint8_t> live_exhaust_smoke{0};
    std::atomic<std::uint8_t> live_tcs_mode{0};
    std::atomic<std::uint8_t> live_esc_mode{0};
    std::atomic<bool> live_power_slide_protection{false};
    std::atomic<std::uint8_t> live_truck_range_splitter{0};
    std::atomic<bool> live_jake_brake{false};
    std::atomic<bool> live_hud_passenger_mode{false};
    std::atomic<bool> live_hud_boost_gauge{false};
    std::atomic<bool> live_hud_fuel_gauge{false};
    AtomicFloat live_hud_fuel_warn_pct;
    std::atomic<bool> live_hud_engine_sensors{false};
    std::atomic<std::uint8_t> live_temp_unit{0};
    std::atomic<bool> live_hud_shift_light{false};
    std::atomic<bool> live_hud_pedal_bars{false};
    std::atomic<bool> live_hud_gforce_globe{false};
    std::atomic<bool> live_hud_drift_telemetry{false};
    std::atomic<bool> live_hud_shift_preview{false};
    std::atomic<bool> live_hud_drag_timers{false};
    std::atomic<bool> live_auto_brake_lights{true};
    std::atomic<bool> live_idle_creep{true};
    AtomicFloat live_creep_strength;
    std::atomic<bool> live_shift_throttle_cut{true};
    std::atomic<std::uint32_t> live_shift_throttle_cut_ms{static_cast<std::uint32_t>(kShiftThrottleCutMs)};
    std::atomic<bool> live_auto_clutch_when_armed{true};
    std::atomic<bool> live_stall_engine{false};
    std::atomic<bool> live_engine_damage{true};
    AtomicFloat live_engine_damage_scale;
    AtomicFloat live_over_rev_limit;
    std::atomic<bool> live_kb_soft_throttle{false};
    AtomicFloat live_kb_soft_throttle_cap;
    std::atomic<bool> live_plane_throttle_hold{false};
    AtomicFloat live_plane_throttle_preset;
    std::atomic<bool> live_log{false};

    // Event counters for the log (the script tick logs what changed).
    std::atomic<std::uint32_t> toggles{0};
    std::atomic<std::uint32_t> refused{0};
    std::atomic<std::uint32_t> players_found{0};

    InVehicle vehicle() const { return static_cast<InVehicle>(in_vehicle.load(std::memory_order_relaxed)); }

    GaugeMode current_gauge_mode() const { return static_cast<GaugeMode>(gauge_mode.load(std::memory_order_relaxed)); }

    void cycle_gauge_mode() {
        std::int8_t cur = gauge_mode.load(std::memory_order_relaxed);
        while (!gauge_mode.compare_exchange_weak(
            cur, static_cast<std::int8_t>(next_gauge_mode(static_cast<GaugeMode>(cur))), std::memory_order_relaxed)) {
        }
    }

    bool driving(std::uint64_t now_ms) const {
        return is_driving(vehicle(), player.load(std::memory_order_relaxed),
                          player_seen_ms.load(std::memory_order_relaxed), now_ms);
    }

    // Script tick pauses whenever the Pause Menu is open; stale probe_seen_ms means paused.
    // 200 ms tolerates ~100 ms single-frame hitches from other plugins while still hiding
    // the HUD and releasing Pause Menu buttons immediately on pause.
    bool probe_fresh(std::uint64_t now_ms) const {
        const std::uint64_t seen = probe_seen_ms.load(std::memory_order_relaxed);
        return seen != 0 && now_ms >= seen && (now_ms - seen) < 200;
    }

    // True once natives are live and the script tick has paused (Pause Menu open).
    // Preserves fallback mode (false) when probe_seen_ms == 0.
    bool is_paused(std::uint64_t now_ms) const {
        return probe_seen_ms.load(std::memory_order_relaxed) != 0 && !probe_fresh(now_ms);
    }

    void set_pad_clutch(bool held_now) {
        pad_clutch.store(held_now, std::memory_order_relaxed);
        clutch.store(held_now || kb_clutch.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    void set_kb_clutch(bool held_now) {
        kb_clutch.store(held_now, std::memory_order_relaxed);
        clutch.store(held_now || pad_clutch.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    void clear_clutch() {
        pad_clutch.store(false, std::memory_order_relaxed);
        kb_clutch.store(false, std::memory_order_relaxed);
        clutch.store(false, std::memory_order_relaxed);
    }

    // Combined physical driver gas / brake intent across gamepad triggers and keyboard W / S.
    float driver_gas() const { return std::max(rt.load(), kb_gas.load()); }
    float driver_brake() const { return std::max(lt.load(), kb_brake.load()); }

    // Effective driver gas after keyboard soft-throttle capping (for HUD pedal bars & telemetry).
    float effective_driver_gas() const {
        const float kb = kb_gas.load();
        const float eff_kb = kb_soft_active.load(std::memory_order_relaxed)
                                 ? std::min(kb, std::clamp(kb_throttle_cap.load(), 0.0f, 1.0f))
                                 : kb;
        return std::max(rt.load(), eff_kb);
    }

    // Clears all active drivetrain/assist overrides (called on entering Native Auto / Stock and vehicle exit).
    void clear_drivetrain_overrides() {
        creep_target_ms.store(0.0f);
        creep_torque_scale.store(0.0f);
        limiter_throttle_cut.store(0.0f);
        free_rev_norm.store(0.0f);
        launch_staged.store(false, std::memory_order_relaxed);
        launch_ready.store(false, std::memory_order_relaxed);
        burnout_active.store(false, std::memory_order_relaxed);
        burnout_line_lock.store(false, std::memory_order_relaxed);
        burnout_two_pedal.store(false, std::memory_order_relaxed);
        tcs_active.store(false, std::memory_order_relaxed);
        esc_active.store(false, std::memory_order_relaxed);
        yield_gear_lock.store(false, std::memory_order_relaxed);
        jake_active.store(false, std::memory_order_relaxed);
        temp_manual_gear.store(0, std::memory_order_relaxed);
        kb_soft_active.store(false, std::memory_order_relaxed);
        kb_throttle_cap.store(1.0f);
    }

    // Tight staleness window for HUD visibility so opening the Pause Menu hides
    // the gauge promptly while still tolerating normal frame spacing.
    bool hud_probe_fresh(std::uint64_t now_ms) const {
        const std::uint64_t seen = probe_seen_ms.load(std::memory_order_relaxed);
        return seen != 0 && now_ms >= seen && (now_ms - seen) < 150;
    }

    DriveMode current_drive_mode() const { return static_cast<DriveMode>(drive_mode.load(std::memory_order_relaxed)); }

    // True when the current vehicle uses a dedicated Reverse gear (cars/trucks/ATVs).
    // Motorcycles walk backward with the rider's feet via LT even when their gearbox
    // struct allocates a reverse slot, so they do not use a selectable R gear.
    bool uses_reverse_gear() const {
        return has_reverse_gear.load(std::memory_order_relaxed) && !is_motorcycle.load(std::memory_order_relaxed);
    }

    std::optional<float> signed_forward_speed() const {
        if (!forward_speed_valid.load(std::memory_order_relaxed)) return std::nullopt;
        return forward_speed.load();
    }

    float effective_forward_speed() const {
        if (forward_speed_valid.load(std::memory_order_relaxed)) return forward_speed.load();
        const float spd = road_speed.load();
        return in_reverse.load(std::memory_order_relaxed) ? -spd : spd;
    }

    // The switch was pressed: cycle Stock -> RealAuto (PRND) -> Manual (when real_auto_mode is on),
    // or Stock <-> Manual when real_auto_mode is off.
    void toggle() {
        const auto cur = current_drive_mode();
        const bool use_real_auto = live_real_auto_mode.load(std::memory_order_relaxed);
        DriveMode next = DriveMode::Manual;
        if (use_real_auto) {
            if (cur == DriveMode::Stock)
                next = DriveMode::RealAuto;
            else if (cur == DriveMode::RealAuto)
                next = DriveMode::Manual;
            else
                next = DriveMode::Stock;
        } else {
            next = (cur == DriveMode::Manual) ? DriveMode::Stock : DriveMode::Manual;
        }
        const bool next_manual = (next == DriveMode::Manual);
        const bool next_real_auto = (next == DriveMode::RealAuto);
        const bool was_reverse = in_reverse.load(std::memory_order_relaxed);
        const bool moving_backward = vehicle() == InVehicle::Yes &&
                                     forward_speed_valid.load(std::memory_order_relaxed) &&
                                     forward_speed.load() < -kStoppedSpeedMs;
        const bool keep_reverse = (next_real_auto && moving_backward) ||
                                  (next_manual && (moving_backward || (cur == DriveMode::RealAuto && was_reverse)));
        drive_mode.store(static_cast<std::uint8_t>(next), std::memory_order_relaxed);
        const std::uint8_t sg = live_start_gear.load(std::memory_order_relaxed);
        const bool park_off_engine = !keep_reverse && (next_manual || next_real_auto) && vehicle() == InVehicle::Yes &&
                                     !engine_running.load(std::memory_order_relaxed) &&
                                     !veh_engine_was_on.load(std::memory_order_relaxed) &&
                                     !stalled.load(std::memory_order_relaxed);
        const bool start_park = park_off_engine || (!keep_reverse && (next_manual || next_real_auto) && sg == 2u &&
                                                    road_speed.load() <= kStoppedSpeedMs);
        const bool start_neutral = !keep_reverse && !start_park && (next_manual || next_real_auto) && sg == 1u;
        manual.store(next_manual, std::memory_order_relaxed);
        held.store(-1, std::memory_order_relaxed);
        clear_clutch();
        in_reverse.store(keep_reverse, std::memory_order_relaxed);
        parked.store(start_park, std::memory_order_relaxed);
        neutral_gear.store(start_neutral, std::memory_order_relaxed);
        if (next_real_auto) {
            prnd_sel.store(
                static_cast<std::int8_t>(
                    keep_reverse ? PrndPos::Reverse
                                 : (start_park ? PrndPos::Park : (start_neutral ? PrndPos::Neutral : PrndPos::Drive))),
                std::memory_order_relaxed);
        } else {
            prnd_sel.store(static_cast<std::int8_t>(PrndPos::Drive), std::memory_order_relaxed);
        }
        if (keep_reverse) {
            gear.store(-1, std::memory_order_relaxed);
        } else if (start_park) {
            gear.store(-2, std::memory_order_relaxed);
        } else if (start_neutral) {
            gear.store(0, std::memory_order_relaxed);
        } else if ((next_manual || next_real_auto) && vehicle() == InVehicle::Yes &&
                   gear.load(std::memory_order_relaxed) == 0) {
            gear.store(1, std::memory_order_relaxed);
        }
        park_req.store(false, std::memory_order_relaxed);
        unpark_req.store(false, std::memory_order_relaxed);
        stalled.store(false, std::memory_order_relaxed);
        pending_shift_damage_mhp.store(0, std::memory_order_relaxed);
        pending.store(0, std::memory_order_relaxed);
        if (next == DriveMode::Stock) {
            clear_drivetrain_overrides();
        }
        toggles.fetch_add(1, std::memory_order_relaxed);
    }

    // A different gearbox became the player's: start from its gear in, preserving
    // Park and Reverse if manual mode already selected them before PlayerDetect locked.
    void new_player(std::uint64_t gearbox) {
        player.store(gearbox, std::memory_order_relaxed);
        held.store(-1, std::memory_order_relaxed);
        has_reverse_gear.store(true, std::memory_order_relaxed);
        engine_throttle.store(0.0f);
        if (!manual.load(std::memory_order_relaxed)) {
            in_reverse.store(false, std::memory_order_relaxed);
            parked.store(false, std::memory_order_relaxed);
        }
        in_top_gear.store(false, std::memory_order_relaxed);
        park_req.store(false, std::memory_order_relaxed);
        unpark_req.store(false, std::memory_order_relaxed);
        stalled.store(false, std::memory_order_relaxed);
        pending_shift_damage_mhp.store(0, std::memory_order_relaxed);
        pending.store(0, std::memory_order_relaxed);
        players_found.fetch_add(1, std::memory_order_relaxed);
    }

    // Real Auto (PRND) selector step:
    // - Normal tap shifts move strictly between R (1) <-> N (2) <-> D (3) (never dropping into Park).
    // - Holding Shift Down while stopped (req_park) is the only way to enter Park (P).
    // - From Park, tapping Shift Up enters Drive (D) and tapping Shift Down enters Reverse (R).
    static std::int8_t step_real_auto_prnd(std::int8_t sel, std::int32_t shift_delta, bool req_park,
                                           float road_speed_ms, bool rev_lock) {
        if (req_park && road_speed_ms <= kStoppedSpeedMs) {
            return static_cast<std::int8_t>(PrndPos::Park);
        }
        if (shift_delta == 0) return sel;
        const int steps = shift_delta > 0 ? shift_delta : -shift_delta;
        const int dir = shift_delta > 0 ? 1 : -1;
        for (int k = 0; k < steps; ++k) {
            if (sel == static_cast<std::int8_t>(PrndPos::Park)) {
                sel = static_cast<std::int8_t>(dir > 0 ? PrndPos::Drive
                                                       : (rev_lock ? PrndPos::Neutral : PrndPos::Reverse));
                continue;
            }
            int next_sel = static_cast<int>(sel) + dir;
            if (next_sel < static_cast<int>(PrndPos::Reverse)) next_sel = static_cast<int>(PrndPos::Reverse);
            if (next_sel > static_cast<int>(PrndPos::Drive)) next_sel = static_cast<int>(PrndPos::Drive);
            if (next_sel == static_cast<int>(PrndPos::Reverse) && rev_lock) {
                next_sel = static_cast<int>(PrndPos::Neutral);
            }
            sel = static_cast<std::int8_t>(next_sel);
        }
        return sel;
    }

    // Handles Park / Reverse / Neutral / Drive (Real Auto) and Park / 1st / Reverse /
    // downshift recovery (Manual) while seated before PlayerDetect has locked onto the
    // gearbox pointer (no RT press yet) or while the engine is stalled.
    void step_pre_drive_shift(float road_speed_ms) {
        const bool req_park = park_req.exchange(false, std::memory_order_relaxed);
        const bool req_unpark = unpark_req.exchange(false, std::memory_order_relaxed);
        std::int32_t p = pending.exchange(0, std::memory_order_relaxed);
        if (req_unpark && parked.load(std::memory_order_relaxed) && p == 0) {
            p = 1;
        }
        const bool can_rev = uses_reverse_gear();
        if (current_drive_mode() == DriveMode::RealAuto) {
            const float fwd_spd =
                forward_speed_valid.load(std::memory_order_relaxed) ? forward_speed.load() : road_speed_ms;
            const bool rev_lock =
                !can_rev || (live_reverse_lockout_moving.load(std::memory_order_relaxed) && fwd_spd > 1.35f);
            const std::int8_t sel =
                step_real_auto_prnd(prnd_sel.load(std::memory_order_relaxed), p, req_park, road_speed_ms, rev_lock);
            prnd_sel.store(sel, std::memory_order_relaxed);
            const bool ra_park = (sel == static_cast<std::int8_t>(PrndPos::Park));
            const bool ra_rev = (sel == static_cast<std::int8_t>(PrndPos::Reverse));
            const bool ra_neu = (sel == static_cast<std::int8_t>(PrndPos::Neutral));
            parked.store(ra_park, std::memory_order_relaxed);
            in_reverse.store(ra_rev, std::memory_order_relaxed);
            neutral_gear.store(ra_neu, std::memory_order_relaxed);
            gear.store(ra_park ? -2 : (ra_neu ? 0 : (ra_rev ? -1 : 1)), std::memory_order_relaxed);
            if (ra_park || ra_neu || stalled.load(std::memory_order_relaxed) ||
                !engine_running.load(std::memory_order_relaxed) || driver_brake() > kBrakeCancelNorm) {
                creep_target_ms.store(0.0f);
                creep_torque_scale.store(0.0f);
            } else if (ra_rev) {
                creep_target_ms.store(kCreepReverseMs);
                creep_torque_scale.store(0.75f);
            } else {
                creep_target_ms.store(kCreepFirstMs);
                creep_torque_scale.store(1.0f);
            }
            return;
        }
        if (req_park && road_speed_ms <= kStoppedSpeedMs) {
            parked.store(true, std::memory_order_relaxed);
            in_reverse.store(false, std::memory_order_relaxed);
            held.store(-1, std::memory_order_relaxed);
            gear.store(-2, std::memory_order_relaxed);
            creep_target_ms.store(0.0f);
            creep_torque_scale.store(0.0f);
            return;
        }
        bool is_parked = parked.load(std::memory_order_relaxed);
        bool is_rev = in_reverse.load(std::memory_order_relaxed);
        std::int32_t cur_gear = gear.load(std::memory_order_relaxed);
        if (!is_parked && !is_rev && cur_gear <= 0) {
            cur_gear = 1;
            gear.store(1, std::memory_order_relaxed);
        }
        if (p != 0) {
            if (is_parked) {
                is_parked = false;
                parked.store(false, std::memory_order_relaxed);
                held.store(-1, std::memory_order_relaxed);
                if (p < 0 && can_rev) {
                    is_rev = true;
                    cur_gear = -1;
                } else {
                    is_rev = false;
                    cur_gear = 1;
                }
                in_reverse.store(is_rev, std::memory_order_relaxed);
                gear.store(cur_gear, std::memory_order_relaxed);
            } else if (p < 0) {
                for (std::int32_t k = p; k < 0; ++k) {
                    if (is_rev) break;
                    if (cur_gear > 1) {
                        --cur_gear;
                        const std::int32_t h = held.load(std::memory_order_relaxed);
                        if (h > 0) held.store(h - 1, std::memory_order_relaxed);
                    } else if (can_rev) {
                        is_rev = true;
                        cur_gear = -1;
                        held.store(-1, std::memory_order_relaxed);
                    }
                }
                in_reverse.store(is_rev, std::memory_order_relaxed);
                gear.store(cur_gear, std::memory_order_relaxed);
            } else if (is_rev) {
                is_rev = false;
                cur_gear = 1;
                held.store(-1, std::memory_order_relaxed);
                in_reverse.store(false, std::memory_order_relaxed);
                gear.store(1, std::memory_order_relaxed);
            }
        }
        // Keep idle creep targets live in 1st / 2nd / Reverse even before PlayerDetect locks on.
        if (is_parked || stalled.load(std::memory_order_relaxed) || !engine_running.load(std::memory_order_relaxed) ||
            driver_brake() > kBrakeCancelNorm || clutch.load(std::memory_order_relaxed)) {
            creep_target_ms.store(0.0f);
            creep_torque_scale.store(0.0f);
        } else if (is_rev) {
            creep_target_ms.store(kCreepReverseMs);
            creep_torque_scale.store(0.75f);
        } else if (cur_gear == 1) {
            creep_target_ms.store(kCreepFirstMs);
            creep_torque_scale.store(1.0f);
        } else if (cur_gear == 2) {
            creep_target_ms.store(kCreepSecondMs);
            creep_torque_scale.store(0.72f);
        } else {
            creep_target_ms.store(0.0f);
            creep_torque_scale.store(0.0f);
        }
    }

    // Applies the configured Start Gear (0=1st, 1=Neutral, 2=Park) for Manual / Real Auto
    // on session init or vehicle re-entry.
    void apply_start_gear(DriveMode mode, std::uint8_t sg, bool allow_park = true) {
        in_reverse.store(false, std::memory_order_relaxed);
        if (mode == DriveMode::Stock) {
            parked.store(false, std::memory_order_relaxed);
            neutral_gear.store(false, std::memory_order_relaxed);
            prnd_sel.store(static_cast<std::int8_t>(PrndPos::Drive), std::memory_order_relaxed);
            gear.store(0, std::memory_order_relaxed);
            return;
        }
        const bool start_park = allow_park && sg == 2u;
        const bool start_neutral = !start_park && sg == 1u;
        parked.store(start_park, std::memory_order_relaxed);
        neutral_gear.store(start_neutral, std::memory_order_relaxed);
        prnd_sel.store(
            static_cast<std::int8_t>(start_park ? PrndPos::Park : (start_neutral ? PrndPos::Neutral : PrndPos::Drive)),
            std::memory_order_relaxed);
        gear.store(start_park ? -2 : (start_neutral ? 0 : 1), std::memory_order_relaxed);
    }

    // Player exited their vehicle: clear stale gear/reverse/clutch/player state, and reset
    // the starting gear according to live_start_gear for Manual / Real Auto.
    void on_exit_vehicle() {
        const DriveMode mode = manual.load(std::memory_order_relaxed) ? DriveMode::Manual : current_drive_mode();
        const std::uint8_t sg = live_start_gear.load(std::memory_order_relaxed);
        player.store(0, std::memory_order_relaxed);
        player_seen_ms.store(0, std::memory_order_relaxed);
        player_reset_seq.fetch_add(1, std::memory_order_relaxed);
        held.store(-1, std::memory_order_relaxed);
        has_reverse_gear.store(true, std::memory_order_relaxed);
        apply_start_gear(mode, sg, true);
        in_top_gear.store(false, std::memory_order_relaxed);
        rpm.store(0.0f);
        engine_throttle.store(0.0f);
        kb_gas.store(0.0f);
        kb_brake.store(0.0f);
        brake_hold_active.store(false, std::memory_order_relaxed);
        pending_shift_damage_mhp.store(0, std::memory_order_relaxed);
        park_req.store(false, std::memory_order_relaxed);
        unpark_req.store(false, std::memory_order_relaxed);
        clear_drivetrain_overrides();
        forward_speed.store(0.0f);
        forward_speed_valid.store(false, std::memory_order_relaxed);
        gauge_prompt.store(false, std::memory_order_relaxed);
        clear_clutch();
        phone_open.store(false, std::memory_order_relaxed);
        in_struggle.store(false, std::memory_order_relaxed);
        in_service_menu.store(false, std::memory_order_relaxed);
        in_shop_or_cutscene.store(false, std::memory_order_relaxed);
        is_driver.store(true, std::memory_order_relaxed);
        is_heavy_truck.store(false, std::memory_order_relaxed);
        is_motorcycle.store(false, std::memory_order_relaxed);
        is_electric.store(false, std::memory_order_relaxed);
        veh_ecs_id.store(0, std::memory_order_relaxed);
        veh_ecs_gearbox.store(0, std::memory_order_relaxed);
        truck_low_range.store(false, std::memory_order_relaxed);
        truck_split_hi.store(false, std::memory_order_relaxed);
        boost_psi.store(0.0f);
        boost_peak_psi.store(0.0f);
        turbo_fitted.store(false, std::memory_order_relaxed);
        fuel_level.store(0.0f);
        fuel_capacity.store(0.0f);
        g_lat.store(0.0f);
        g_lon.store(0.0f);
        drift_angle_deg.store(0.0f);
        drift_timer_sec.store(0.0f);
        next_gear_rpm.store(0.0f);
        veh_engine_was_on.store(false, std::memory_order_relaxed);
        stalled.store(false, std::memory_order_relaxed);
        pending.store(0, std::memory_order_relaxed);
    }
};

}  // namespace mt
