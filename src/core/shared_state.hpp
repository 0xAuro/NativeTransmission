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

#include "core/pedal_routing.hpp"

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
enum class PrndPos : std::int8_t { Park = 0, Reverse = 1, Neutral = 2, Drive = 3, Sport = 4 };

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)  // Intentional alignas(64) padding to prevent cross-thread false sharing.
#endif
struct SharedState {
    // Set once an input path hides buttons; without it the plugin never shifts.
    alignas(64) std::atomic<bool> input_ready{false};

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
    std::atomic<bool> mode_switch_prompt{false};       // hands-off is held in a car: show mode-switch button's prompt
    std::atomic<bool> hands_off_held{false};           // raw hands-off (DOWN) button is currently held
    std::atomic<std::uint64_t> hands_off_since_ms{0};  // when hands-off transitioned false -> true

    // HUD → input thread.
    std::atomic<bool> gauge_ready{false};      // a gauge is registered, so the gauge button has a job
    std::atomic<bool> pause_menu_open{false};  // NT's Pause Menu overlay is visible: passthrough all pad/kb hooks

    // GameInput hook → Pause Menu (render thread): latest raw GameInput navigation mask + timestamp.
    std::atomic<std::uint16_t> gi_pause_mask{0};
    std::atomic<std::uint64_t> gi_pause_seen_ms{0};

    // Physics thread → everyone.
    alignas(64) std::atomic<std::uint64_t> player{0};  // the player's gearbox (its address), 0 = none
    std::atomic<std::uint64_t> player_seen_ms{0};      // when it was last updated
    std::atomic<std::int32_t> held{-1};                // gear index held in manual, -1 = none yet
    std::atomic<bool> in_reverse{false};               // manual mode is currently holding reverse
    std::atomic<bool> has_reverse_gear{true};          // current vehicle gearbox exposes a reverse gear
    std::atomic<bool> parked{false};                   // manual mode is currently in Park (P)
    std::atomic<bool> in_top_gear{false};              // currently engaged in the gearbox's highest forward gear
    std::atomic<std::int32_t> gear{0};                 // the player's driver gear (-2 P, -1 R, 0 N, 1..), for the HUD
    AtomicFloat rpm;                                   // the player's engine speed, rpm, for the HUD
    AtomicFloat top_rpm;                               // the player's limiter (top speed), rpm, for the HUD
    AtomicFloat engine_throttle;                       // the player's live gearbox throttle (0..1)
    AtomicFloat creep_target_ms;                       // target idle creep speed (m/s) for current gear
    AtomicFloat creep_torque_scale;                    // relative creep torque (0..1)
    std::atomic<std::uint32_t> pending_shift_damage_mhp{0};  // accumulated bad-shift wear in milli-HP

    // Script tick → everyone.
    alignas(64) std::atomic<std::int8_t> in_vehicle{static_cast<std::int8_t>(InVehicle::Unknown)};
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
    std::atomic<std::uintptr_t> veh_ecs_engine{
        0};                                  // exact ECS engine pointer (eng_comp + 0xf0) for physics-thread RPM cap
    std::atomic<bool> neutral_gear{false};   // explicit Neutral gear selected (StartGear::Neutral or N)
    std::atomic<bool> on_slope{false};       // true when vehicle pitch >= ~2.5 deg (hill/ramp)
    std::atomic<bool> sport_active{false};   // Real Auto Sport (S) mode active
    std::atomic<bool> launch_staged{false};  // Launch Control actively holding staging RPM
    std::atomic<bool> launch_ready{false};   // Launch Control ready for release
    std::atomic<bool> burnout_active{false};
    std::atomic<bool> tcs_active{false};  // TCS actively trimming torque
    std::atomic<bool> esc_active{false};  // ESC actively intervening
    std::atomic<bool> abs_active{false};
    std::atomic<bool> abs_cbc_active{false};  // ABS actively preventing wheel lockup under braking
    std::atomic<bool> brake_hot_active{false};
    std::atomic<bool> brake_fade_active{false};
    std::atomic<float> brake_peak_temp_c{0.0f};
    std::atomic<bool> drift_assist_active{false};  // Look-Ahead Drift Assist actively catching a slide
    std::atomic<bool> yield_gear_lock{false};  // Power-Slide Protection: temporarily yield gear lock during deep slide
    std::atomic<bool> truck_low_range{false};  // Heavy truck low range active
    std::atomic<bool> truck_split_hi{false};   // Heavy truck splitter high active
    std::atomic<bool> jake_active{false};      // Jake brake retarder active
    std::atomic<std::int32_t> temp_manual_gear{0};  // Temporary manual gear override while in automatic mode (0 = none)

    AtomicFloat free_rev_norm;                           // 0..1 normalized free-rev audio RPM pitch
    AtomicFloat limiter_throttle_cut;                    // 0..1 active rev-limiter fuel cut (0 = none, 1 = full cut)
    AtomicFloat limiter_target_rpm;                      // > 0: direct engine RPM cap/bounce target (no dead-pedal cut)
    std::atomic<bool> limiter_cutting{false};            // true while Soft/Hard rev limiter is actively engaged
    std::atomic<bool> limiter_cut_phase{false};          // true during Hard limiter fuel-cut trough (false on burst)
    AtomicFloat limiter_ceiling_rpm;                     // > 0: captured rev-limiter peak RPM while engaged
    std::atomic<bool> shift_throttle_cut_active{false};  // brief upshift gas-pedal cut in Manual mode
    AtomicFloat launch_throttle_cut;  // 0..1 active Launch Control staging/ramp throttle cut (0 = none, 1 = full cut)
    AtomicFloat launch_target_rpm;    // > 0: direct engine RPM target for 2-step staging / post-launch anti-bog floor
    AtomicFloat clutch_dump_target_rpm;  // > 0: anti-bog RPM floor during standing clutch dump
    AtomicFloat rev_retention_floor;     // 0..0.38 Manual-mode rev-retention throttle floor during shifts/clutch catch
    AtomicFloat steer_x;                 // -1..+1 live steering input (+1 = right) from controller
    AtomicFloat drift_steer_scale;     // 0.45..1.00 Look-Ahead Drift Assist steering scale (1.0 when counter-steering)
    AtomicFloat assist_throttle_cut;   // 0..1 combined TCS / ESC / Drift Assist throttle cut for pad triggers
    AtomicFloat driven_wheel_slip;     // 0..1 worst grounded driven-wheel slip ratio (for TCS & trigger haptics)
    AtomicFloat haptic_left_trigger;   // 0..0.60 ABS / brake-lockup trigger vibration demand
    AtomicFloat haptic_right_trigger;  // 0..0.60 tire-slip / TCS beat trigger vibration demand
    AtomicFloat haptic_rumble_low;     // 0..1.00 low-frequency grip motor demand (rev limiter vibration)
    AtomicFloat haptic_rumble_high;    // 0..1.00 high-frequency grip motor demand (rev limiter vibration)
    std::atomic<bool> direct_rumble_backend{false};  // true when GameInput/SDL3 drives grip motors directly
    AtomicFloat boost_psi;                           // current turbo boost (PSI)
    AtomicFloat boost_peak_psi;                      // session peak boost (PSI)
    std::atomic<bool> turbo_fitted{false};
    std::atomic<bool> drivetrain_modded{false};
    AtomicFloat fuel_level;                       // current fuel level
    AtomicFloat fuel_capacity;                    // fuel tank capacity (0 = unavailable)
    AtomicFloat coolant_temp_c;                   // engine coolant temp (C, NaN = unavailable)
    AtomicFloat oil_temp_c;                       // oil temp (C, NaN = unavailable)
    AtomicFloat outside_temp_c;                   // ambient outside temp (C, NaN = unavailable)
    AtomicFloat battery_volts;                    // battery/alternator voltage (V, NaN = unavailable)
    AtomicFloat engine_load_pct;                  // engine load (0..100%)
    AtomicFloat engine_torque_nm;                 // live delivered engine torque (Nm)
    AtomicFloat engine_hp;                        // live delivered mechanical horsepower (HP/BHP)
    std::atomic<float> engine_health_pct{-1.0f};  // normalized engine health (0..100%, < 0 = unavailable)
    AtomicFloat tire_slip_pct;                    // combined tire slip % (wheelspin, lockup, lateral drift)
    AtomicFloat g_lat;                            // lateral G-force
    AtomicFloat g_lon;                            // longitudinal G-force
    AtomicFloat drift_angle_deg;                  // current drift slip angle (degrees)
    AtomicFloat drift_timer_sec;                  // active drift chain duration (seconds)
    AtomicFloat shift_light_pre_rpm;              // optimal shift window: pre-warning onset RPM
    AtomicFloat shift_light_start_rpm;            // optimal shift window: red shift-now onset RPM
    AtomicFloat shift_light_opt_rpm;              // optimal shift window: flash/shift peak RPM
    AtomicFloat next_gear_ratio_step;             // live next_ratio / cur_ratio in (0, 1); 0 when top gear/unknown
    AtomicFloat gear_ratio_shortness;             // log-normalized current gear leverage in [0, 1] (1=1st, 0=top)
    AtomicFloat gear_ratio_mult;                  // current gear ratio / top gear ratio (>= 1.0; 0 when unknown)
    AtomicFloat total_drive_ratio;                // live cur_gear_ratio * final_drive (0 when unknown)
    AtomicFloat idle_rpm;                         // vehicle factory idle RPM from gearbox update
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
    std::atomic<bool> drivelab_detected{false};       // true when DriveLab is loaded in the same process

    // Live hot-reloaded gameplay & diagnostic settings (written by ini_watch, read lock-free).
    alignas(64) std::atomic<std::uint32_t> config_gen{0};  // bumped on every set_config() for live input rebinding
    std::atomic<std::uint8_t> live_input_mode{2};          // InputMode::Auto (0=Gamepad, 1=Keyboard, 2=Auto)
    std::atomic<bool> live_hud{true};
    std::atomic<bool> live_pause_menu{false};
    std::atomic<bool> live_real_auto_mode{false};
    std::atomic<bool> live_auto_downshift_first{true};
    std::atomic<bool> live_reverse_lockout_moving{true};
    std::atomic<bool> live_hud_speedometer{true};
    std::atomic<std::uint8_t> live_hud_theme{5};
    std::atomic<std::uint8_t> live_hud_accent_color{2};
    std::atomic<std::uint8_t> live_hud_needle_color{2};
    std::atomic<std::uint8_t> live_hud_text_color{1};
    std::atomic<std::uint8_t> live_hud_font{1};
    std::atomic<bool> live_hud_status_badges{true};
    std::atomic<std::uint8_t> live_hud_badge_style{1};
    std::atomic<std::uint8_t> live_hud_badge_color{4};
    AtomicFloat live_hud_widget_scale;
    AtomicFloat live_hud_speed_x;
    AtomicFloat live_hud_speed_y;
    AtomicFloat live_hud_speed_unit_x;
    AtomicFloat live_hud_speed_unit_y;
    AtomicFloat live_hud_shift_light_x;
    AtomicFloat live_hud_shift_light_y;
    AtomicFloat live_hud_pedals_x;
    AtomicFloat live_hud_pedals_y;
    AtomicFloat live_hud_badges_x;
    AtomicFloat live_hud_badges_y;
    AtomicFloat live_hud_telemetry_x;
    AtomicFloat live_hud_telemetry_y;
    AtomicFloat live_hud_boost_x;
    AtomicFloat live_hud_boost_y;
    AtomicFloat live_hud_fuel_x;
    AtomicFloat live_hud_fuel_y;
    AtomicFloat live_hud_sensors_x;
    AtomicFloat live_hud_sensors_y;
    AtomicFloat live_hud_drift_x;
    AtomicFloat live_hud_drift_y;
    AtomicFloat live_hud_gforce_x;
    AtomicFloat live_hud_gforce_y;
    AtomicFloat live_hud_drag_x;
    AtomicFloat live_hud_drag_y;
    AtomicFloat live_hud_gear_only_x;
    AtomicFloat live_hud_gear_only_y;
    AtomicFloat live_hud_core_scale;
    AtomicFloat live_hud_speed_scale;
    AtomicFloat live_hud_speed_unit_scale;
    AtomicFloat live_hud_shift_light_scale;
    AtomicFloat live_hud_pedals_scale;
    AtomicFloat live_hud_badges_scale;
    AtomicFloat live_hud_boost_scale;
    AtomicFloat live_hud_fuel_scale;
    AtomicFloat live_hud_sensors_scale;
    AtomicFloat live_hud_drift_scale;
    AtomicFloat live_hud_gforce_scale;
    AtomicFloat live_hud_drag_scale;
    AtomicFloat live_hud_gear_only_scale;
    std::atomic<std::uint8_t> live_start_gear{0};
    std::atomic<bool> live_auto_park_service_menu{false};
    std::atomic<bool> live_require_clutch{false};
    AtomicFloat live_clutch_bite;
    std::atomic<bool> live_rev_retention{true};
    std::atomic<std::uint8_t> live_rev_limiter{0};
    std::atomic<std::uint8_t> live_engine_braking{0};
    std::atomic<bool> live_engine_braking_in_auto_d{true};
    std::atomic<bool> live_auto_fast_shifts{false};
    std::atomic<bool> live_auto_temp_manual{false};
    std::atomic<bool> live_auto_hold_gear{false};
    std::atomic<bool> live_auto_sport_mode{false};
    std::atomic<bool> live_tyre_heat{false};
    std::atomic<std::uint8_t> live_brake_heat_fade{0};
    std::atomic<std::uint8_t> live_brake_fade_feedback{2};
    std::atomic<bool> live_rear_wheel_steering{false};
    std::atomic<std::uint8_t> live_launch_control{0};
    std::atomic<std::uint8_t> live_launch_trigger{0};
    AtomicFloat live_launch_rpm_pct;
    std::atomic<bool> live_launch_turbo_spool{true};
    std::atomic<bool> live_free_rev_audio{false};
    AtomicFloat live_exhaust_volume_boost;  // 0.0..8.0 dB continuous exhaust volume gain
    std::atomic<bool> live_exhaust_open_valves_manual{false};
    std::atomic<bool> live_exhaust_on_stock{false};
    std::atomic<bool> live_exhaust_pops{false};
    std::atomic<std::uint32_t> live_exhaust_pop_min{1};
    std::atomic<std::uint32_t> live_exhaust_pop_max{2};
    std::atomic<std::uint32_t> live_exhaust_pop_interval_ms{110};
    std::atomic<bool> live_exhaust_pop_interval_random{false};
    std::atomic<std::uint32_t> live_exhaust_pop_interval_min_ms{60};
    std::atomic<std::uint32_t> live_exhaust_pop_interval_max_ms{160};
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
    std::atomic<std::uint8_t> live_exhaust_dynamics{2};  // 0=Off, 1=Subtle, 2=Realistic, 3=Loud
    AtomicFloat live_exhaust_flame_scale;
    std::atomic<std::uint32_t> live_exhaust_flame_interval_ms{320};
    std::atomic<std::uint8_t> live_exhaust_smoke{0};
    std::atomic<std::uint8_t> live_tcs_mode{0};
    std::atomic<std::uint8_t> live_esc_mode{0};
    std::atomic<std::uint8_t> live_abs_mode{0};
    std::atomic<std::uint8_t> live_drift_assist{0};
    std::atomic<std::uint8_t> live_trigger_grip_feedback{0};
    std::atomic<std::uint8_t> live_rev_limiter_vibration{0};
    std::atomic<bool> live_power_slide_protection{false};
    std::atomic<std::uint8_t> live_truck_range_splitter{0};
    std::atomic<bool> live_jake_brake{false};
    std::atomic<bool> live_hud_passenger_mode{false};
    std::atomic<bool> live_hud_boost_gauge{false};
    std::atomic<bool> live_hud_fuel_gauge{false};
    AtomicFloat live_hud_fuel_warn_pct;
    std::atomic<bool> live_hud_engine_sensors{false};
    std::atomic<std::uint8_t> live_temp_unit{0};
    std::atomic<std::uint8_t> live_power_unit{0};
    std::atomic<bool> live_hud_shift_light{false};
    std::atomic<bool> live_hud_pedal_bars{false};
    std::atomic<bool> live_hud_gforce_globe{false};
    std::atomic<bool> live_hud_drift_telemetry{false};
    std::atomic<bool> live_hud_drag_timers{false};
    std::atomic<bool> live_auto_brake_lights{true};
    std::atomic<bool> live_idle_creep{true};
    AtomicFloat live_creep_strength;
    std::atomic<bool> live_shift_throttle_cut{true};
    std::atomic<std::uint32_t> live_shift_throttle_cut_ms{static_cast<std::uint32_t>(kShiftThrottleCutMs)};
    std::atomic<bool> live_fast_manual_shifts{false};
    std::atomic<bool> live_auto_clutch_when_armed{true};
    std::atomic<bool> live_auto_switch_weapon_manual{false};
    std::atomic<bool> live_auto_switch_phone_manual{true};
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
        limiter_target_rpm.store(0.0f);
        limiter_cutting.store(false, std::memory_order_relaxed);
        limiter_cut_phase.store(false, std::memory_order_relaxed);
        limiter_ceiling_rpm.store(0.0f);
        shift_throttle_cut_active.store(false, std::memory_order_relaxed);
        launch_throttle_cut.store(0.0f);
        launch_target_rpm.store(0.0f);
        clutch_dump_target_rpm.store(0.0f);
        rev_retention_floor.store(0.0f);
        free_rev_norm.store(0.0f);
        launch_staged.store(false, std::memory_order_relaxed);
        launch_ready.store(false, std::memory_order_relaxed);
        burnout_active.store(false, std::memory_order_relaxed);
        on_slope.store(false, std::memory_order_relaxed);
        sport_active.store(false, std::memory_order_relaxed);
        tcs_active.store(false, std::memory_order_relaxed);
        esc_active.store(false, std::memory_order_relaxed);
        abs_active.store(false, std::memory_order_relaxed);
        abs_cbc_active.store(false, std::memory_order_relaxed);
        brake_hot_active.store(false, std::memory_order_relaxed);
        brake_fade_active.store(false, std::memory_order_relaxed);
        brake_peak_temp_c.store(0.0f, std::memory_order_relaxed);
        drift_assist_active.store(false, std::memory_order_relaxed);
        drift_steer_scale.store(1.0f);
        assist_throttle_cut.store(0.0f);
        driven_wheel_slip.store(0.0f);
        haptic_left_trigger.store(0.0f);
        haptic_right_trigger.store(0.0f);
        haptic_rumble_low.store(0.0f);
        haptic_rumble_high.store(0.0f);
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
        const bool start_sport = !keep_reverse && !start_park && !start_neutral && next_real_auto && sg == 3u &&
                                 live_auto_sport_mode.load(std::memory_order_relaxed);
        manual.store(next_manual, std::memory_order_relaxed);
        held.store(-1, std::memory_order_relaxed);
        clear_clutch();
        in_reverse.store(keep_reverse, std::memory_order_relaxed);
        parked.store(start_park, std::memory_order_relaxed);
        neutral_gear.store(start_neutral, std::memory_order_relaxed);
        sport_active.store(start_sport, std::memory_order_relaxed);
        if (next_real_auto) {
            prnd_sel.store(
                static_cast<std::int8_t>(
                    keep_reverse ? PrndPos::Reverse
                                 : (start_park ? PrndPos::Park
                                               : (start_neutral ? PrndPos::Neutral
                                                                : (start_sport ? PrndPos::Sport : PrndPos::Drive)))),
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

    // Real Auto (PRND / PRNDS) selector step:
    // - Normal tap shifts move strictly between R (1) <-> N (2) <-> D (3) [ <-> S (4) when sport_enabled ].
    // - Holding Shift Down while stopped (req_park) is the only way to enter Park (P).
    // - From Park, tapping Shift Up enters Drive (D) and tapping Shift Down enters Reverse (R).
    static std::int8_t step_real_auto_prnd(std::int8_t sel, std::int32_t shift_delta, bool req_park,
                                           float road_speed_ms, bool rev_lock, bool sport_enabled = false) {
        const int max_sel = static_cast<int>(sport_enabled ? PrndPos::Sport : PrndPos::Drive);
        if (sel > max_sel) sel = static_cast<std::int8_t>(max_sel);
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
            if (next_sel > max_sel) next_sel = max_sel;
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
            const bool sport_enabled = live_auto_sport_mode.load(std::memory_order_relaxed);
            const std::int8_t sel = step_real_auto_prnd(prnd_sel.load(std::memory_order_relaxed), p, req_park,
                                                        road_speed_ms, rev_lock, sport_enabled);
            prnd_sel.store(sel, std::memory_order_relaxed);
            const bool ra_park = (sel == static_cast<std::int8_t>(PrndPos::Park));
            const bool ra_rev = (sel == static_cast<std::int8_t>(PrndPos::Reverse));
            const bool ra_neu = (sel == static_cast<std::int8_t>(PrndPos::Neutral));
            const bool ra_sport = sport_enabled && (sel == static_cast<std::int8_t>(PrndPos::Sport));
            parked.store(ra_park, std::memory_order_relaxed);
            in_reverse.store(ra_rev, std::memory_order_relaxed);
            neutral_gear.store(ra_neu, std::memory_order_relaxed);
            sport_active.store(ra_sport, std::memory_order_relaxed);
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

    // Applies the configured Start Gear (0=1st, 1=Neutral, 2=Park, 3=Sport with fallback to 1st/Drive)
    // for Manual / Real Auto on session init or vehicle re-entry.
    void apply_start_gear(DriveMode mode, std::uint8_t sg, bool allow_park = true) {
        in_reverse.store(false, std::memory_order_relaxed);
        if (mode == DriveMode::Stock) {
            parked.store(false, std::memory_order_relaxed);
            neutral_gear.store(false, std::memory_order_relaxed);
            sport_active.store(false, std::memory_order_relaxed);
            prnd_sel.store(static_cast<std::int8_t>(PrndPos::Drive), std::memory_order_relaxed);
            gear.store(0, std::memory_order_relaxed);
            return;
        }
        const bool start_park = allow_park && sg == 2u;
        const bool start_neutral = !start_park && sg == 1u;
        const bool start_sport = !start_park && !start_neutral && mode == DriveMode::RealAuto && sg == 3u &&
                                 live_auto_sport_mode.load(std::memory_order_relaxed);
        parked.store(start_park, std::memory_order_relaxed);
        neutral_gear.store(start_neutral, std::memory_order_relaxed);
        sport_active.store(start_sport, std::memory_order_relaxed);
        prnd_sel.store(
            static_cast<std::int8_t>(
                start_park ? PrndPos::Park
                           : (start_neutral ? PrndPos::Neutral : (start_sport ? PrndPos::Sport : PrndPos::Drive))),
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
        engine_torque_nm.store(0.0f);
        engine_hp.store(0.0f);
        engine_health_pct.store(-1.0f, std::memory_order_relaxed);
        tire_slip_pct.store(0.0f);
        forward_speed.store(0.0f);
        forward_speed_valid.store(false, std::memory_order_relaxed);
        gauge_prompt.store(false, std::memory_order_relaxed);
        mode_switch_prompt.store(false, std::memory_order_relaxed);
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
        veh_ecs_engine.store(0, std::memory_order_relaxed);
        truck_low_range.store(false, std::memory_order_relaxed);
        truck_split_hi.store(false, std::memory_order_relaxed);
        boost_psi.store(0.0f);
        boost_peak_psi.store(0.0f);
        turbo_fitted.store(false, std::memory_order_relaxed);
        drivetrain_modded.store(false, std::memory_order_relaxed);
        fuel_level.store(0.0f);
        fuel_capacity.store(0.0f);
        g_lat.store(0.0f);
        g_lon.store(0.0f);
        drift_angle_deg.store(0.0f);
        drift_timer_sec.store(0.0f);
        shift_light_pre_rpm.store(0.0f);
        shift_light_start_rpm.store(0.0f);
        shift_light_opt_rpm.store(0.0f);
        next_gear_ratio_step.store(0.0f);
        gear_ratio_shortness.store(0.0f);
        gear_ratio_mult.store(0.0f);
        total_drive_ratio.store(0.0f);
        veh_engine_was_on.store(false, std::memory_order_relaxed);
        stalled.store(false, std::memory_order_relaxed);
        pending.store(0, std::memory_order_relaxed);
    }
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

}  // namespace mt
