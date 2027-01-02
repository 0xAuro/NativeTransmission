// ManualTransmission.ini → Config. The ini replaces Manual-6's VICTORY_MANUAL_*
// environment variables (D6: docs/decisions/0006-settings-ini.md).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/game_facts.hpp"
#include "core/keyboard.hpp"
#include "core/lang.hpp"
#include "core/pad.hpp"
#include "core/shared_state.hpp"

namespace mt {

// The unit road speed is shown in (the gauge and the log). The game gives m/s.
enum class SpeedUnit : std::uint8_t { Kmh, Mph };
enum class TempUnit : std::uint8_t { Celsius = 0, Fahrenheit = 1 };
enum class PowerUnit : std::uint8_t { Imperial = 0, Metric = 1 };
enum class StartMode : std::uint8_t { NativeAuto = 0, RealAuto = 1, Manual = 2 };

enum class StartGear : std::uint8_t { First = 0, Neutral = 1, Park = 2, Sport = 3 };
enum class RevLimiterMode : std::uint8_t { Stock = 0, Soft = 1, Hard = 2 };
enum class EngineBrakeMode : std::uint8_t { Off = 0, Subtle = 1, Realistic = 2, Strong = 3 };
enum class BrakeFadeMode : std::uint8_t { Off = 0, Subtle = 1, Realistic = 2, Strong = 3 };
enum class BrakeFadeFeedbackMode : std::uint8_t { Off = 0, ThreeBurst = 1, SlowPulse = 2, TimedPulse = 3 };
enum class LaunchMode : std::uint8_t { Off = 0, Classic = 1, Sport = 2, Aggressive = 3 };
enum class LaunchTrigger : std::uint8_t { BrakeGas = 0, HandbrakeGas = 1 };
enum class ExhaustFlameMode : std::uint8_t { Off = 0, Quickshift = 1, Backfire = 2 };
enum class ExhaustSmokeMode : std::uint8_t { Off = 0, FreeRev = 1, UnderLoad = 2 };
enum class ExhaustReverbMode : std::uint8_t { Off = 0, Subtle = 1, Realistic = 2, Loud = 3 };
enum class AssistLevel : std::uint8_t { Off = 0, Sport = 1, Full = 2 };
enum class DriftAssistLevel : std::uint8_t { Off = 0, Light = 1, Balanced = 2, Strong = 3 };
enum class TriggerFeedbackMode : std::uint8_t { Off = 0, Subtle = 1, Realistic = 2, Strong = 3 };
enum class TruckMode : std::uint8_t { Off = 0, Auto = 1, Always = 2 };
enum class HudTheme : std::uint8_t {
    Classic = 0,
    Modern = 1,
    Minimal = 2,
    Sport = 3,
    Retro = 4,
    Tach = 5,
    Cyber = 6,
    Horizon = 7,
    Rally = 8,
    Ring = 9
};
enum class HudColorPreset : std::uint8_t {
    Pink = 0,
    White = 1,
    Cyan = 2,
    Red = 3,
    Amber = 4,
    Green = 5,
    Blue = 6,
    Purple = 7
};
enum class HudBadgeColorPreset : std::uint8_t {
    MatchAccent = 0,
    Pink = 1,
    White = 2,
    Cyan = 3,
    Amber = 4,
    Red = 5,
    Green = 6
};
enum class HudBadgeStyle : std::uint8_t { Text = 0, Pills = 1 };
enum class HudFontPreset : std::uint8_t { Classic = 0, Modern = 1, Digital = 2, Bold = 3, Custom = 4 };

inline float speed_in(SpeedUnit u, float metres_per_second) {
    return metres_per_second * (u == SpeedUnit::Mph ? 2.2369363f : 3.6f);
}
inline std::string_view speed_unit_name(SpeedUnit u) {
    return u == SpeedUnit::Mph ? "mph" : "km/h";
}

struct Config {
    bool start_manual = false;                     // legacy mirror of start_mode == StartMode::Manual
    StartMode start_mode = StartMode::NativeAuto;  // startup mode: native_auto, real_auto, manual
    bool real_auto_mode = true;                    // 3-step mode cycle: Native Auto -> Manual -> Real Auto (PRND)
    bool auto_downshift_first = true;              // auto-drop to 1st gear when braking to a sudden stop in manual
    bool reverse_lockout_moving = true;            // prevent downshifting from 1st into Reverse while rolling forward
    bool auto_park_service_menu =
        false;  // opt-in: auto-shift into Park when opening a service menu while stopped in Real Auto or Manual
    StartGear start_gear =
        StartGear::First;                  // gear selected when entering Manual/Real Auto: first, neutral, park, sport
    bool require_clutch_to_shift = false;  // manual shift without clutch guard
    float clutch_bite = 0.35f;             // 0.10..0.90 progressive clutch engagement bite point
    bool rev_retention = true;             // preserve engine momentum across shifts and launches
    RevLimiterMode rev_limiter = RevLimiterMode::Stock;     // stock, soft, hard
    EngineBrakeMode engine_braking = EngineBrakeMode::Off;  // off, subtle, realistic, strong
    bool engine_braking_in_auto_d = true;                   // allow engine braking in non-Sport Real Auto Drive (D)
    bool auto_fast_shifts = false;                          // quicker shift timing in automatic mode
    bool auto_temp_manual = false;                          // temporary manual paddle override while in automatic mode
    bool auto_hold_gear = false;                            // hold gear in powerband (no early upshifts) in Real Auto
    bool auto_sport_mode = false;                           // Real Auto Sport mode (P R N D S)

    // Performance, launch, burnout & exhaust
    bool tyre_heat = false;                              // per-wheel tyre scrub heat grip simulation (MIT DriveLab)
    BrakeFadeMode brake_heat_fade = BrakeFadeMode::Off;  // per-wheel brake rotor heat & fade simulation (off,
                                                         // carbon_ceramic, cast_iron, heavy_heat_soak)
    BrakeFadeFeedbackMode brake_fade_feedback =
        BrakeFadeFeedbackMode::SlowPulse;  // left-trigger brake-fade pattern (off, three_burst, slow_pulse,
                                           // timed_pulse)
    bool rear_wheel_steering = false;      // speed-sensitive rear-wheel steering (4WS) on supported cars (MIT DriveLab)
    LaunchMode launch_control = LaunchMode::Off;             // off, classic, sport, aggressive
    LaunchTrigger launch_trigger = LaunchTrigger::BrakeGas;  // brake_gas (LT+RT) or handbrake_gas (A+RT)
    float launch_rpm_pct = 0.55f;                            // 0.30..0.90 adaptive % of vehicle redline
    bool launch_turbo_spool = true;                          // build turbo spool audio during launch staging
    bool free_rev_audio = false;                             // smooth free-rev audio pitch in Neutral / clutch-in
    float exhaust_volume_boost = 0.0f;                       // 0.0..8.0 dB continuous native exhaust/engine volume gain
    bool exhaust_open_valves_manual = false;  // apply open-valves (+3.5 dB, capped at 8.0 dB) in Manual mode
    bool exhaust_on_stock = false;            // allow exhaust pops/burbles/flames on stock (unmodded) cars
    ExhaustReverbMode exhaust_dynamics =
        ExhaustReverbMode::Realistic;                 // exhaust acoustic dynamics: off, subtle, realistic, loud
    bool exhaust_pops = false;                        // native exhaust pop/bang audio event on high-RPM shifts
    std::uint32_t exhaust_pop_min = 1;                // 0..6 minimum pops per shift/lift burst
    std::uint32_t exhaust_pop_max = 2;                // 1..6 maximum pops per shift burst (random range [min..max])
    std::uint32_t exhaust_pop_interval_ms = 110;      // 50..300 ms fixed spacing between pops in a burst
    bool exhaust_pop_interval_random = false;         // true = pick random spacing in [min..max] per pop
    std::uint32_t exhaust_pop_interval_min_ms = 60;   // 50..300 ms min spacing when randomized
    std::uint32_t exhaust_pop_interval_max_ms = 160;  // 50..300 ms max spacing when randomized
    float exhaust_pop_min_rpm_pct = 0.62f;            // 0.30..0.95 minimum RPM share for shift pops
    float exhaust_pop_chance = 0.80f;                 // 0.10..1.00 probability of popping on high-RPM shifts
    bool overrun_burble = false;                      // overrun burble crackles on throttle lift
    std::uint32_t burble_max_pops = 6;                // 1..12 maximum crackle pops per throttle lift
    float burble_intensity = 0.65f;                   // 0.10..1.00 burble cadence & pop density
    std::uint32_t burble_duration_ms = 1200;          // 200..3000 ms overrun window
    float burble_min_rpm_pct = 0.45f;                 // 0.20..0.85 minimum RPM share for burble
    float burble_min_speed_mph = 15.0f;               // 0..80 mph minimum speed for burble
    ExhaustFlameMode exhaust_flames = ExhaustFlameMode::Off;  // off, quickshift, backfire
    float exhaust_flame_scale = 1.0f;                         // 0.25..2.00 PTFX scale
    std::uint32_t exhaust_flame_interval_ms = 320;            // 100..1200 ms between flame pulses
    ExhaustSmokeMode exhaust_smoke = ExhaustSmokeMode::Off;   // off, free_rev, under_load

    // Driving assists & heavy trucks
    AssistLevel tcs_mode = AssistLevel::Off;                // traction control: off, sport, full
    AssistLevel esc_mode = AssistLevel::Off;                // electronic stability control: off, sport, full
    AssistLevel abs_mode = AssistLevel::Off;                // anti-lock brakes (cars & motorbikes): off, sport, full
    DriftAssistLevel drift_assist = DriftAssistLevel::Off;  // look-ahead drift assist: off, light, balanced, strong
    TriggerFeedbackMode trigger_grip_feedback =
        TriggerFeedbackMode::Off;  // controller trigger tire-slip / TCS / ABS haptics: off, subtle, realistic, strong
    TriggerFeedbackMode rev_limiter_vibration =
        TriggerFeedbackMode::Off;  // controller grip vibration near/at rev limiter: off, subtle, realistic, strong
    bool power_slide_protection = false;              // yield gear lock & trim torque during high-angle slides
    TruckMode truck_range_splitter = TruckMode::Off;  // heavy truck range & splitter: off, auto, always
    bool jake_brake = false;                          // heavy truck engine retarder braking

    // HUD telemetry & widgets (all opt-in toggles)
    HudTheme hud_theme = HudTheme::Tach;                     // classic, modern, minimal, sport, retro, tach, cyber, ...
    HudColorPreset hud_accent_color = HudColorPreset::Cyan;  // HUD theme accent & highlight color
    HudColorPreset hud_needle_color = HudColorPreset::Cyan;  // tachometer needle / RPM bar color
    HudColorPreset hud_text_color = HudColorPreset::White;   // primary speed & tick numeral text color
    HudFontPreset hud_font = HudFontPreset::Modern;          // classic, modern, digital, bold, custom
    bool hud_status_badges = true;                           // show active assist / launch / brake status strip
    HudBadgeStyle hud_badge_style = HudBadgeStyle::Pills;    // text or pills
    HudBadgeColorPreset hud_badge_color = HudBadgeColorPreset::Amber;  // match_accent, pink, white, ...
    bool hud_speedometer = true;             // show road speed & unit on the dial (false = RPM & gear only)
    float hud_widget_scale = 1.35f;          // 0.75..2.00 independent scale for telemetry/instrument widgets
    bool hud_passenger_mode = false;         // show gauge when riding as a passenger (false = hide)
    bool hud_boost_gauge = false;            // turbo boost PSI/bar readout
    bool hud_fuel_gauge = false;             // fuel level bar & percentage
    float hud_fuel_warn_pct = 15.0f;         // 5..40 % low-fuel alert threshold
    bool hud_engine_sensors = false;         // coolant, brake temp, engine health, HP/Nm, wheel slip, volts & ambient
    TempUnit temp_unit = TempUnit::Celsius;  // celsius (°C) or fahrenheit (°F) for engine & brake temperatures
    PowerUnit power_unit = PowerUnit::Imperial;  // imperial (HP & lb-ft) or metric (BHP & Nm) for live engine output
    bool hud_shift_light = false;                // RPM shift bar & launch-ready indicator
    bool hud_pedal_bars = false;                 // live throttle, brake & clutch input bars
    bool hud_gforce_globe = false;               // 2D lateral/longitudinal G-force meter
    bool hud_drift_telemetry = false;            // drift slide angle (deg) & active drift timer
    bool hud_drag_timers = false;                // 0-60, 0-100, 60-130, 1/4-mile & braking timers

    InputMode input = InputMode::Auto;    // auto (gamepad + keyboard), gamepad, or keyboard
    KeyBindings keys;                     // input = keyboard: [ up, ] down, P park, - clutch, = manual/auto, 0 gauge
    bool kb_soft_throttle = false;        // opt-in: single W press caps throttle; double-tap W gives 100%
    float kb_soft_throttle_cap = 0.45f;   // 0.20..0.85 cruise throttle cap for single W hold
    bool plane_throttle_hold = false;     // opt-in: cruise throttle hold while piloting a plane
    float plane_throttle_preset = 0.50f;  // 0.20..0.90 default plane throttle hold %
    // input = gamepad: shift_up, shift_down, clutch (hands_off and gauge_toggle work in both modes)
    std::uint32_t shift_up = button::kX;  // VICTORY_MANUAL_KEYS=up,down (Manual-6: B up, X down)
    std::uint32_t shift_down = button::kB;
    std::uint32_t clutch = button::kLB;          // VICTORY_MANUAL_CLUTCH; 0 = off
    std::uint32_t hands_off = button::kDown;     // held: all buttons are the game's; 0 = off (not in Manual-6)
    float over_rev_limit = game::kOverRevLimit;  // 1.0..2.0, or 0 ("off") to disable downshift guard
    bool hud = true;                             // on-screen gauge
    GaugeMode hud_start_mode =
        GaugeMode::Full;      // initial gauge phase at startup: verbose (Full), minimal (GearOnly), or off
    bool pause_menu = true;   // register Native Transmission settings page in Pause Menu (default on)
    float hud_size = 150.0f;  // the gauge's dial in pixels on a 1080p screen (scales with height)
    float hud_x = 18.5f;      // the gauge's left edge, % of the screen's width (beside the minimap)
    float hud_y = 96.5f;      // the gauge's bottom edge, % of the screen's height
    // Optional custom screen positions (% of screen width/height, 0..100; < 0 = Auto)
    float hud_speed_x = -1.0f;
    float hud_speed_y = -1.0f;
    float hud_speed_unit_x = -1.0f;
    float hud_speed_unit_y = -1.0f;
    float hud_shift_light_x = -1.0f;
    float hud_shift_light_y = -1.0f;
    float hud_pedals_x = -1.0f;
    float hud_pedals_y = -1.0f;
    float hud_badges_x = -1.0f;
    float hud_badges_y = -1.0f;
    float hud_telemetry_x = -1.0f;
    float hud_telemetry_y = -1.0f;
    float hud_boost_x = -1.0f;
    float hud_boost_y = -1.0f;
    float hud_fuel_x = -1.0f;
    float hud_fuel_y = -1.0f;
    float hud_sensors_x = -1.0f;
    float hud_sensors_y = -1.0f;
    float hud_drift_x = -1.0f;
    float hud_drift_y = -1.0f;
    float hud_gforce_x = -1.0f;
    float hud_gforce_y = -1.0f;
    float hud_drag_x = -1.0f;
    float hud_drag_y = -1.0f;
    float hud_gear_only_x = -1.0f;
    float hud_gear_only_y = -1.0f;
    // Per-component independent scale multipliers (0.50..2.50).
    float hud_core_scale = 1.0f;
    float hud_speed_scale = 1.0f;
    float hud_speed_unit_scale = 1.45f;
    float hud_shift_light_scale = 1.10f;
    float hud_pedals_scale = 1.30f;
    float hud_badges_scale = 1.20f;
    float hud_boost_scale = 1.0f;
    float hud_fuel_scale = 1.0f;
    float hud_sensors_scale = 1.0f;
    float hud_drift_scale = 1.0f;
    float hud_gforce_scale = 1.10f;
    float hud_drag_scale = 1.0f;
    float hud_gear_only_scale = 1.0f;
    std::uint32_t gauge_toggle = button::kB;    // in the hold-hands-off view, in a car: B toggles gauge; 0 = off
    std::uint32_t hands_off_mode_switch = 0u;   // opt-in: hold hands_off + A or R3 in a car to cycle trans mode
    SpeedUnit speed_unit = SpeedUnit::Mph;      // not in Manual-6
    bool auto_brake_lights = true;              // keep brake lights lit while fully stopped in automatic mode
    bool idle_creep = true;                     // gentle idle creep in 1st, 2nd, and Reverse when off brakes/clutch
    float creep_strength = 1.0f;                // multiplier (0.2..2.0) for idle creep pull
    bool shift_throttle_cut = true;             // brief throttle cut on upshifts for crisp rev drop
    std::uint32_t shift_throttle_cut_ms = 120;  // upshift throttle cut duration in ms (20..500)
    bool fast_manual_shifts = false;            // instant DCT/sequential gear snap on manual shifts
    bool auto_clutch_when_armed = true;         // return clutch button (LB) to game when driver holds a weapon
    bool auto_switch_weapon_manual = false;     // temporarily switch Manual -> Native Auto while armed in a vehicle
    bool auto_switch_phone_manual = true;       // temporarily switch Manual -> Native Auto while using phone / on call
    bool stall_engine = false;                  // opt-in: stall engine if lugged to a stop in 2nd+ gear without clutch
    bool engine_damage = true;                  // light engine wear from sustained redlining and bad downshifts
    float engine_damage_scale = 1.0f;           // multiplier (0.1..5.0); 1.0 is light/realistic wear
    bool check_updates = true;                  // one-shot startup GitHub release check
    bool warn_outdated_vise = true;             // startup VISE version check against vise-compat.json
    bool log = false;                           // VICTORY_MANUAL_LOG=1
    std::optional<Lang> language;               // std::nullopt = auto (follow game language)
};

struct ConfigResult {
    Config config;
    std::vector<std::string> warnings;  // one line per ignored key or bad value
    bool bindings_reset = false;        // true when any disallowed/conflicting pad binding was reset to default
};

// Parses ini text: `key = value`, `;`/`#` comments, [sections] ignored,
// keys case-insensitive. Unknown keys and bad values keep the default and
// add a warning; parsing never fails.
ConfigResult parse_config(std::string_view text);

struct IniAppendResult {
    std::string text;
    std::vector<std::string_view> added_keys;
    std::vector<std::string_view> removed_keys;
};

// Returns the full default NativeTransmission.ini template text.
std::string default_ini_text();

// Returns a new file body with any missing template keys inserted in canonical order
// and explicitly deprecated keys pruned (preserving all existing lines, comments, values,
// and CRLF/LF line endings), or std::nullopt when already up to date.
std::optional<IniAppendResult> append_missing_ini_keys(std::string_view existing);

inline constexpr float kDefaultPromptX = 98.0f;  // button column right edge, % of screen width
inline constexpr float kDefaultPromptY = 86.4f;  // base anchor (row 4), % of screen height

inline constexpr std::string_view kIniFileNameUtf8 = "NativeTransmission.ini";

// UTF-8 path helper: returns NativeTransmission.ini beside the loaded .asi, or in
// the parent folder when running from a .vise-hot shadow directory.
std::string ini_path_for_module_utf8(std::string_view module_path);

}  // namespace mt
