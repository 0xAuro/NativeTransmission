// State shared between the plugin's threads: the input thread (the runner's
// SDL thread), the physics thread(s) running the gearbox update, and the
// script tick. Atomics only: no locks anywhere, and nothing here blocks.
// What "driving" and "in a car" mean, as pure functions so they are tested.
#pragma once

#include <atomic>
#include <bit>
#include <cstdint>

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

// Small LT nudge (~6.25%) sent while idle/stopped in manual reverse so the game keeps
// the reverse lights lit; gearbox_hook zeroes engine throttle when physical RT is released
// (unless idle creep is actively creeping backwards).
inline constexpr std::int16_t kReverseLightLt = 2048;

// Idle creep tuning: base target speeds (m/s) and max gentle trigger output (~16% of 32767).
inline constexpr float kCreepFirstMs = 2.2f;     // ~5.0 mph in 1st gear
inline constexpr float kCreepReverseMs = 1.8f;   // ~4.0 mph in Reverse
inline constexpr std::int16_t kCreepMaxTrigger = 5200;

// Computes a smooth proportional creep trigger (0..kCreepMaxTrigger) that tapers to 0
// as road_speed_ms reaches target_ms. Returns 0 whenever disabled, clutch is held,
// brakes are held, or target_ms <= 0.
inline std::int16_t compute_creep_trigger(bool enabled, bool clutch, std::int16_t raw_lt,
                                          float road_speed_ms, float target_ms, float torque_scale) {
    if (!enabled || clutch || raw_lt > 500 || !(target_ms > 0.0f) || road_speed_ms >= target_ms) return 0;
    const float deficit = (target_ms - (road_speed_ms > 0.0f ? road_speed_ms : 0.0f)) / target_ms;
    const float scale = torque_scale > 0.0f ? (torque_scale < 1.0f ? torque_scale : 1.0f) : 0.0f;
    const float raw = static_cast<float>(kCreepMaxTrigger) * deficit * scale;
    const int v = static_cast<int>(raw + 0.5f);
    if (v <= 0) return 0;
    return v > kCreepMaxTrigger ? kCreepMaxTrigger : static_cast<std::int16_t>(v);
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

inline TriggerOut route_manual_triggers(std::int16_t raw_lt, std::int16_t raw_rt, bool in_reverse,
                                        float road_speed_ms, std::int16_t creep_trigger = 0) {
    const bool stopped = road_speed_ms <= kStoppedSpeedMs;
    if (in_reverse) {
        const std::int16_t idle_floor = creep_trigger > kReverseLightLt ? creep_trigger : kReverseLightLt;
        const std::int16_t rev_lt = raw_rt > idle_floor ? raw_rt : idle_floor;
        if (stopped) return {rev_lt, 0};
        return {raw_lt > 0 ? std::int16_t{0} : rev_lt, raw_lt};
    }
    const std::int16_t fwd_rt = raw_rt > creep_trigger ? raw_rt : creep_trigger;
    return {stopped ? std::int16_t{0} : raw_lt, fwd_rt};
}

// Whether the player drives a car with a gearbox right now: the game does
// not say they're out of a vehicle, and their gearbox was found and updated
// recently. (Manual-6's driving().)
inline bool is_driving(InVehicle in, std::uint64_t player, std::uint64_t player_seen_ms, std::uint64_t now_ms) {
    return in != InVehicle::No && player != 0 && now_ms >= player_seen_ms &&
           now_ms - player_seen_ms < kPlayerFreshMs;
}

// Gauge display phases cycled by the gauge toggle button/key: Full -> GearOnly -> Off -> Full.
enum class GaugeMode : std::int8_t { Full = 0, GearOnly = 1, Off = 2 };

inline GaugeMode next_gauge_mode(GaugeMode m) {
    switch (m) {
        case GaugeMode::Full: return GaugeMode::GearOnly;
        case GaugeMode::GearOnly: return GaugeMode::Off;
        case GaugeMode::Off: return GaugeMode::Full;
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

// A float in an atomic word (std::atomic<float> is fine too, but this keeps
// every field lock-free on every compiler).
class AtomicFloat {
public:
    void store(float v) { bits_.store(std::bit_cast<std::uint32_t>(v), std::memory_order_relaxed); }
    float load() const { return std::bit_cast<float>(bits_.load(std::memory_order_relaxed)); }

private:
    std::atomic<std::uint32_t> bits_{0};
};

struct SharedState {
    // Set once an input path hides buttons; without it the plugin never shifts.
    std::atomic<bool> input_ready{false};

    // Input thread → physics thread.
    std::atomic<bool> manual{false};
    std::atomic<std::int32_t> pending{0};  // shifts asked for and not yet applied: + up, - down
    std::atomic<bool> clutch{false};       // the clutch button is held (manual, in a car)
    AtomicFloat lt;                        // left trigger 0..1 (raw physical)
    AtomicFloat rt;                        // right trigger 0..1 (raw physical), for finding the player's car

    // Input thread → HUD (overlay thread).
    std::atomic<std::int8_t> gauge_mode{static_cast<std::int8_t>(GaugeMode::Full)};  // Full -> GearOnly -> Off
    std::atomic<bool> gauge_prompt{false};  // hands-off is held in a car: show the gauge button's prompt

    // HUD → input thread.
    std::atomic<bool> gauge_ready{false};  // a gauge is registered, so the gauge button has a job

    // Physics thread → everyone.
    std::atomic<std::uint64_t> player{0};          // the player's gearbox (its address), 0 = none
    std::atomic<std::uint64_t> player_seen_ms{0};  // when it was last updated
    std::atomic<std::int32_t> held{-1};            // gear index held in manual, -1 = none yet
    std::atomic<bool> in_reverse{false};           // manual mode is currently holding reverse
    std::atomic<std::int32_t> gear{0};             // the player's driver gear (-1 R, 0 N, 1..), for the HUD
    AtomicFloat rpm;                               // the player's engine speed, rpm, for the HUD
    AtomicFloat top_rpm;                           // the player's limiter (top speed), rpm, for the HUD
    AtomicFloat creep_target_ms;                   // target idle creep speed (m/s) for current gear
    AtomicFloat creep_torque_scale;                // relative creep torque (0..1) from native gear ratio

    // Script tick → everyone.
    std::atomic<std::int8_t> in_vehicle{static_cast<std::int8_t>(InVehicle::Unknown)};
    AtomicFloat road_speed;  // the player's speed in m/s (GET_ENTITY_SPEED), 0 when unknown
    std::atomic<bool> screen_hidden{false};  // a loading screen is up or the screen is faded out

    // Event counters for the log (the script tick logs what changed).
    std::atomic<std::uint32_t> toggles{0};
    std::atomic<std::uint32_t> refused{0};
    std::atomic<std::uint32_t> players_found{0};

    InVehicle vehicle() const { return static_cast<InVehicle>(in_vehicle.load(std::memory_order_relaxed)); }

    GaugeMode current_gauge_mode() const {
        return static_cast<GaugeMode>(gauge_mode.load(std::memory_order_relaxed));
    }

    void cycle_gauge_mode() {
        std::int8_t cur = gauge_mode.load(std::memory_order_relaxed);
        while (!gauge_mode.compare_exchange_weak(
            cur, static_cast<std::int8_t>(next_gauge_mode(static_cast<GaugeMode>(cur))),
            std::memory_order_relaxed)) {
        }
    }

    bool driving(std::uint64_t now_ms) const {
        return is_driving(vehicle(), player.load(std::memory_order_relaxed),
                          player_seen_ms.load(std::memory_order_relaxed), now_ms);
    }

    // The switch was pressed: flip manual and start from the gear in.
    void toggle() {
        manual.store(!manual.load(std::memory_order_relaxed), std::memory_order_relaxed);
        held.store(-1, std::memory_order_relaxed);
        in_reverse.store(false, std::memory_order_relaxed);
        pending.store(0, std::memory_order_relaxed);
        toggles.fetch_add(1, std::memory_order_relaxed);
    }

    // A different gearbox became the player's: start from its gear in.
    void new_player(std::uint64_t gearbox) {
        player.store(gearbox, std::memory_order_relaxed);
        held.store(-1, std::memory_order_relaxed);
        in_reverse.store(false, std::memory_order_relaxed);
        pending.store(0, std::memory_order_relaxed);
        players_found.fetch_add(1, std::memory_order_relaxed);
    }
};

}  // namespace mt
