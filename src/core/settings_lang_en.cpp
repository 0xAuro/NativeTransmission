#include "core/settings_lang.hpp"

namespace mt::detail {
namespace {

constexpr SettingsStrings kStrings = {
    .tabs = {"Transmission", "Performance", "Exhaust", "Assists", "HUD & Gauges", "HUD Layout", "Controls"},
    .sections =
        {
            "Mode & Startup",
            "Manual & Clutch",
            "Automatic & Sport",
            "Shift & Coast Feel",
            "Chassis & Brakes",
            "Launch Control",
            "Rev Limiter & Engine",
            "Volume & Acoustics",
            "Pops & Bangs",
            "Overrun Burble",
            "Flames & Smoke",
            "Traction & Stability",
            "Combat & Realism",
            "Heavy Trucks & Utility",
            "Aircraft",
            "Core Gauge",
            "Appearance",
            "Status Badges",
            "Instruments",
            "Telemetry & Timers",
            "Controls",
            "Keyboard & Mouse",
            "System",
            "Language",
        },
    .rows = {{
        // ---- Tab 0: Transmission (22) ----
        {"Start Mode",
         "Mode active at session start: Native Auto, Real Auto (PRND), or Manual. Switch anytime with "
         "{shift_up} + {shift_down} or {key_toggle}."},
        {"3-Mode Cycle (Real Auto)",
         "Cycles Native Auto, Real Auto (PRND), and Manual. In Real Auto, tap for R/N/D and hold {shift_down} "
         "stopped for Park (P)."},
        {"Start Gear",
         "Gear selected when entering Manual or Real Auto: 1st, Neutral (N), Park (P), or Sport (S). Falls "
         "back to 1st/Drive if Sport is off."},
        {"Auto-Park at Gas Station",
         "Automatically shifts into Park when opening gas station service menus while stopped in Real Auto or "
         "Manual."},
        {"Require Clutch to Shift",
         "Refuses manual gear changes unless the clutch button is held down while shifting."},
        {"Clutch Bite Point",
         "Controls how progressively the clutch catches when released (10% to 90%). Lower snaps quickly; "
         "higher slips smoothly."},
        {"Rev Retention",
         "Preserves engine RPM momentum across shifts and clutch launches so revs stay lively between gear "
         "changes."},
        {"Over-Rev Protection",
         "Refuses downshifts that would rev past this multiple of redline (default 1.15x). Set Off to allow "
         "money-shifts."},
        {"Auto-Downshift to 1st", "In manual mode, braking to a sudden stop automatically drops back into 1st gear."},
        {"Prevent Reverse Moving",
         "Blocks downshifting from 1st into Reverse while still rolling forward above 3 mph."},
        {"Sport Mode (PRNDS)",
         "Appends Sport (S) after Drive (D). S activates Fast Shifts, Hold Gear on Coast, and open exhaust "
         "valves (+3.5 dB)."},
        {"Auto Fast Shifts", "Snappier shift timing when driving in Real Auto (D) mode without altering Native Auto."},
        {"Hold Gear on Coast",
         "Holds the current gear in the powerband while coasting in Real Auto instead of early short-shifting."},
        {"Temp Manual in Stock Auto",
         "Tap {active_shift_up} / {active_shift_down} in Native Auto to temporarily hold a gear (D-MAN). "
         "Returns to auto after steady cruising."},
        {"Shift Throttle Cut",
         "Briefly cuts engine throttle during manual upshifts for a crisp rev drop. Turn Off for flat-foot "
         "shifting."},
        {"Shift Cut Duration",
         "Throttle-cut and upshift completion time on manual upshifts (20 ms to 500 ms; default 120 ms)."},
        {"Fast Manual Shifts",
         "Snaps manual gear changes instantly like a sequential or dual-clutch box, overriding Shift Throttle "
         "Cut."},
        {"Idle Creep",
         "Gentle automatic creep in 1st, 2nd, and Reverse when off brakes and clutch. Disabled in Park (P) "
         "and 3rd+ gears."},
        {"Creep Strength", "Scales how strongly the car pulls during idle creep (0.2x to 2.0x; default 1.0x)."},
        {"Engine Braking",
         "Physics-based driven-wheel engine braking calculated from RPM, gear ratio, mass, and wheel radius "
         "with zero brake lights."},
        {"Engine Braking in Drive (D)",
         "Applies engine braking while coasting in non-Sport Real Auto Drive (D). Off keeps it for Manual and "
         "Sport (S) only."},
        {"Auto Brake Lights",
         "Keeps brake lights illuminated while fully stopped in automatic mode until you accelerate, reverse, "
         "or shut off."},

        // ---- Tab 1: Performance (10) ----
        {"Tyre Heat Simulation",
         "Sustained wheelspin and hard sliding heat individual tyres, softening grip by up to 15%. Auto-defers "
         "to DriveLab."},
        {"Brake Heat & Fade",
         "Syncs native glowing rotors and brake fade to mass, speed, and airflow in Manual and Real Auto."},
        {"Brake Fade Feedback",
         "Left-trigger brake fade pulse pattern (requires Trigger Grip Feedback): 3-Burst, Slow Pulse, or "
         "Timed Pulse."},
        {"Rear-Wheel Steering (4WS)",
         "Speed-sensitive 4-wheel steering on supported performance cars: opposite-phase low speed, same-phase "
         "highway."},
        {"Launch Control",
         "Hold Brake/Handbrake (or Clutch) + {throttle} while stopped to stage launch RPM with anti-bog launch "
         "hold."},
        {"Launch Trigger",
         "Choose {brake} + {throttle} or {handbrake} + {throttle} to stage Launch Control ({handbrake} keeps "
         "{brake} free for burnouts)."},
        {"Launch Target RPM",
         "Adaptive launch staging target as a percentage of each car's redline (30% to 90%; default 55%)."},
        {"Launch Turbo Spool",
         "Builds live turbocharger spool audio while staging on Launch Control on turbo-fitted vehicles."},
        {"Rev Limiter Style",
         "Stock: game default | Soft: smooth ceiling | Hard: crisp bouncing fuel cut that pairs with pops and "
         "backfire flames."},
        {"Free-Rev Audio Pitch",
         "Drives smooth engine audio pitch when revving in Neutral, Park, or with the clutch held in."},

        // ---- Tab 2: Exhaust (23) ----
        {"Exhaust Volume Boost",
         "Boosts continuous native exhaust & engine volume (0.0 to 8.0 dB). Sport (S) and Open Valves add +3.5 "
         "dB up to 8.0 dB."},
        {"Open Valves (Manual)",
         "Opens exhaust valves (+3.5 dB, matching Sport mode) while driving in Manual mode up to an 8.0 dB "
         "ceiling."},
        {"Exhaust Dynamics",
         "Adds tunnel, underpass, and wall echo/bass acoustics to exhaust pops & bangs while keeping open air "
         "crisp."},
        {"Allow Exhaust FX on Stock",
         "Allow pops, burbles, and flames on stock cars without a Stage 1 Engine upgrade."},
        {"Exhaust Pops & Bangs",
         "Fires native exhaust bangs and your car's own mod-shop flames on high-RPM shifts, lift-offs, and "
         "redline."},
        {"Pops Min (Shift)",
         "Minimum pops fired per qualifying shift or lift-off (0 to 6; set 0..Max for occasional quiet shifts)."},
        {"Pops Max (Shift)",
         "Maximum pops fired per qualifying gear shift (1 to 6). Each shift picks a random count in [Min..Max]."},
        {"Pop Burst Interval",
         "Fixed delay between consecutive pops inside a multi-pop shift burst (50 ms to 300 ms; default 110 ms)."},
        {"Randomize Interval",
         "Off = fixed Pop Burst Interval. On = pick a random delay between Interval Min and Max per pop."},
        {"Interval Min", "Minimum random delay between consecutive pops in a burst (50 ms to 300 ms; default 60 ms)."},
        {"Interval Max", "Maximum random delay between consecutive pops in a burst (50 ms to 300 ms; default 160 ms)."},
        {"Pop Min RPM", "Minimum share of redline required for shifts to fire an exhaust pop (30% to 95%)."},
        {"Pop Frequency",
         "Probability of firing a pop on qualifying shifts & hard limiter (10% to 100%; default 80%)."},
        {"Overrun Burble on Lift",
         "Plays audio-only off-throttle exhaust crackles & burbles when lifting off the gas. Zero extra flames."},
        {"Burble Max Pops", "Maximum crackle pops fired during a single throttle lift-off (1 to 12; default 6)."},
        {"Burble Intensity",
         "Controls crackle cadence and pop density during overrun (10% to 100%). Higher values fire denser pops."},
        {"Burble Duration",
         "How long overrun burble persists after lifting off the gas (200 to 3000 ms; default 1200 ms)."},
        {"Burble Min RPM", "Minimum share of redline required to trigger overrun burble (20% to 85%)."},
        {"Burble Min Speed",
         "Minimum road speed (MPH) required before overrun burble activates (0 to 80; 0 allows stationary)."},
        {"Exhaust Flames",
         "Adds supplemental stock tailpipe flames for cars without native flames (leave Off to keep mod-shop "
         "flame colors)."},
        {"Flame Size", "Scales the supplemental exhaust flame particle size (25% to 200%; default 100%)."},
        {"Flame Interval", "Minimum delay between consecutive flame flashes (100 ms to 1200 ms; default 320 ms)."},
        {"Exhaust Smoke",
         "Emits exhaust smoke puffs on Free Rev or Under Load, with thicker plumes on heavy diesel trucks."},

        // ---- Tab 3: Assists (17) ----
        {"Traction Control (TCS)",
         "Monitors grounded driven-wheel slip with a 20 MPH launch exemption. Sport allows playful slip; Full "
         "locks in grip."},
        {"Stability Control (ESC)",
         "Detects oversteer slides and brakes the outer front wheel to stabilize. Sport: loose; Full: strict."},
        {"Anti-Lock Brakes (ABS)",
         "Prevents per-wheel lockup on cars & bikes with Cornering Brake Control (CBC). Yields to handbrake."},
        {"Look-Ahead Drift Assist",
         "Tracks body slip rate above 25 MPH to keep slides from spinning out. Counter-steering passes 100%."},
        {"Trigger Grip Feedback",
         "Sends tire-slip hum, TCS beat, ABS lockup, and Brake Fade pulses to controller impulse triggers."},
        {"Rev Limiter Vibration",
         "Pulses controller grip vibration at each car's optimal shift point and rev limiter."},
        {"Power-Slide Protection",
         "Trims throttle during deep uncontrolled slides to help recover stability while holding your gear."},
        {"Auto-Clutch When Armed",
         "Returns the gamepad clutch button ({pad_clutch}) to the game for drive-by aiming when armed."},
        {"Auto-Switch on Weapon",
         "Temporarily switches Manual to Native Auto while a weapon is equipped in a vehicle, then restores "
         "Manual when holstered."},
        {"Auto-Switch on Phone",
         "Temporarily switches Manual to Native Auto while using the phone or on a call, then restores Manual."},
        {"Stall Engine",
         "Stalls the engine if lugged to a stop in 2nd+ gear without clutch. Press {throttle} with {clutch} "
         "(or in P/1st) to restart."},
        {"Engine Wear",
         "Light manual-mode engine wear from sustained redlining and bad shifts, clamped at a 10% health floor."},
        {"Engine Wear Scale", "Multiplier for engine wear rate (0.1x gentle to 5.0x punishing; default 1.0x)."},
        {"Range & Splitter",
         "Press {key_l} for Low/High Range (1.55x torque) and {key_k} for Splitter Lo/Hi half-steps on heavy "
         "trucks."},
        {"Jake Brake", "Release the gas above ~11 mph in gear on a heavy truck to slow down via engine compression."},
        {"Plane Throttle Hold",
         "Holds aircraft cruise throttle at a set % while flying. Step +/-10% with shift keys; 2x {throttle} "
         "or {brake} cancels."},
        {"Plane Hold Level",
         "Starting cruise throttle percentage when engaging Plane Throttle Hold (20% to 90%; default 50%)."},

        // ---- Tab 4: HUD & Gauges (25) ----
        {"Speed Unit", "Display road speed on the gauge and drag timers in MPH or KM/H."},
        {"Startup Gauge",
         "Default gauge phase on launch: Full dial, Minimal (gear only), or Off. Cycle anytime in-game."},
        {"HUD Design", "Choose from 10 visual styles applied live to the main dial and every telemetry widget."},
        {"Accent Color", "Accent color for unit labels, modern bezel highlights, and active indicators."},
        {"Needle & RPM Color",
         "Color for the tachometer needle, Modern RPM arc, and progress bar. Redzone always highlights red."},
        {"Primary Text Color", "Color for speedometer digits and dial markings across all HUD designs."},
        {"HUD Font", "Choose Classic, Modern, Digital, Bold, or Custom (loads scripts/NativeTransmission/gauge.ttf)."},
        {"Status Badge Strip",
         "Shows active ABS, ABS-CBC, TCS, ESC, Launch Control, Burnout, and Brake Fade alerts on the HUD."},
        {"Status Badge Style",
         "Text draws clean floating labels; Pills draws dark-tinted rounded chips per active alert."},
        {"Status Badge Color",
         "Color for active assist and status badges (Match Accent follows your HUD Accent Color)."},
        {"Show Speedometer",
         "Displays road speed and unit beside the RPM dial. Turn Off if you use another speedometer mod."},
        {"Gauge Size",
         "Diameter of the core tachometer dial at 1080p (75 px to 400 px). Scales with display resolution."},
        {"Telemetry Widget Scale",
         "Independently scales Boost, Fuel, Sensors, G-Force, Drift, and Drag cards (0.75x to 2.00x; default "
         "1.35x)."},
        {"Passenger Mode", "When Off, hides the gauge whenever you ride as a passenger."},
        {"Boost Gauge",
         "Displays live turbocharger boost (PSI) and peak boost on turbo cars. Auto-hides on NA/EV vehicles."},
        {"Fuel Gauge",
         "Displays live fuel tank level bar and percentage. Flashes amber/red below the low-fuel threshold."},
        {"Low-Fuel Warning",
         "Fuel percentage at which the fuel gauge highlights a low-fuel alert (5% to 40%; default 15%)."},
        {"Engine & Climate Sensors",
         "Shows live power/torque output, coolant & brake temps, engine health, tire slip, volts, and ambient "
         "temp."},
        {"Temperature Unit",
         "Choose Celsius (°C) or Fahrenheit (°F) for coolant, brake rotor, and ambient temperatures."},
        {"Power & Torque Unit", "Choose US Imperial (HP & lb-ft) or Metric/EU (BHP & Nm) for live engine output."},
        {"Shift Light & Launch LED",
         "Progressive RPM LED strip above the gauge plus Launch Control Ready light. Flashes red near redline."},
        {"Pedal Bars", "Compact vertical Gas (green), Brake (red), and Clutch (blue) live input bars."},
        {"G-Force Globe", "Live 2D lateral and longitudinal acceleration plot with peak G readout."},
        {"Drift Angle & Timer",
         "Displays live slip angle in degrees and active drift chain duration whenever sliding past 8 degrees."},
        {"Drag & Accel Timers",
         "Automatic 0-60, 0-100, 60-130, 1/4-mile trap, and 60-0 braking splits. Arms on every full stop."},

        // ---- Tab 6: Controls (20) ----
        {"Input Mode",
         "Auto lets controller and keyboard work together. Choose Gamepad or Keyboard to restrict to one "
         "device."},
        {"Shift Up (Pad)",
         "Tap {shift_up} to shift up. Press {shift_up} + {shift_down} together to switch Manual / Auto. Use "
         "{dpad_lr} to rebind."},
        {"Shift Down (Pad)",
         "Tap {shift_down} to shift down. Hold {shift_down} stopped for Park (P). Press {shift_up} + "
         "{shift_down} to switch modes."},
        {"Clutch (Pad)", "Hold {pad_clutch} to disengage the clutch in manual mode (or set Off). Applies immediately."},
        {"Hands-Off (Pad)",
         "Hold {hands_off} to pass shift & clutch buttons through to the game and show the Gauge Cycle prompt."},
        {"Gauge Cycle (B)",
         "Hold {hands_off} + press {b} in a car to cycle the HUD gauge between Full, Gear, and Off."},
        {"Hands-Off Mode Switch",
         "Hold {hands_off} + press {a} or {rs} in a car to cycle transmission modes (Off, {a}, or {rs})."},
        {"Shift Up (Key)",
         "Press {key_up} to shift up a gear (supports keyboard & Mouse3/4/5). Use {dpad_lr} to rebind live."},
        {"Shift Down (Key)",
         "Press {key_down} to shift down. Hold {key_down} stopped for Park (P). Use {dpad_lr} to rebind live."},
        {"Park Toggle (Key)", "Press {key_park} while stopped in Manual or Real Auto to toggle Park (P), or set Off."},
        {"Clutch (Key)", "Hold {key_clutch} to disengage the clutch on keyboard (or set Off). Applies immediately."},
        {"Manual/Auto (Key)",
         "Press {key_toggle} to cycle transmission modes on keyboard (also toggles Plane Throttle Hold)."},
        {"Gauge Cycle (Key)", "Press {key_gauge} in a car to cycle the HUD gauge: Full, Gear, and Off."},
        {"Keyboard Soft Throttle",
         "Single {key_w} hold cruises at partial throttle; double-tap {key_w} for 100% full gas."},
        {"Soft Throttle Cap",
         "Throttle applied on a single {key_w} hold before double-tapping {key_w} (20% to 85%; default 45%)."},
        {"Show Pause Menu Entry",
         "Controls whether Native Transmission appears in the Pause Menu. Re-enable in NativeTransmission.ini "
         "if turned Off."},
        {"Check for Updates", "One-shot startup check for newer NativeTransmission releases on GitHub."},
        {"Warn Outdated VISE", "Alerts on startup if your installed VISE version is below the recommended pin."},
        {"Diagnostic Logging",
         "Writes live gearbox and sensor snapshots to vise.log twice a second. Leave Off for normal play."},
        {"Language",
         "Language for this Settings page. Auto follows the game's own language; re-open this page to apply a "
         "change."},
    }},
    .hud_layout =
        {
            .sections =
                {
                    "Core Gauge",
                    "Speedometer",
                    "Speed Unit",
                    "Shift Light",
                    "Pedal Bars",
                    "Status Badges",
                    "Telemetry Stack",
                    "Boost Gauge",
                    "Fuel Gauge",
                    "Engine Sensors",
                    "Drift Telemetry",
                    "G-Force Globe",
                    "Drag Timers",
                    "Minimal Gauge (Gear Only)",
                },
            .names =
                {
                    "Core Gauge",
                    "Speedometer",
                    "Speed Unit",
                    "Shift Light",
                    "Pedal Bars",
                    "Status Badges",
                    "Telemetry Stack",
                    "Boost Gauge",
                    "Fuel Gauge",
                    "Engine Sensors",
                    "Drift Telemetry",
                    "G-Force Globe",
                    "Drag Timers",
                    "Minimal Gauge",
                },
            .core_x_label = "Core Position X (%)",
            .core_y_label = "Core Position Y (%)",
            .core_size_label = "Core Gauge Size (x)",
            .custom_position_label = "Custom Position",
            .x_suffix = " X (%)",
            .y_suffix = " Y (%)",
            .size_suffix = " Size (x)",
            .core_pos_help =
                "Position of the circular RPM & Gear dial as a percentage of screen width/height (0% to 100%).",
            .core_size_help =
                "Independently scales the circular RPM & Gear dial (0.50x to 2.50x) without resizing other HUD "
                "elements.",
            .widget_custom_pos_help =
                "Off anchors this widget automatically beside the dial; On unlocks free X/Y placement anywhere on "
                "screen.",
            .widget_xy_help =
                "Screen position in percent (0% to 100%). Moving this slider automatically enables Custom "
                "Position.",
            .widget_size_help = "Independently scales this HUD widget (0.50x to 2.50x). Saves immediately to "
                                "NativeTransmission.ini.",
        },
    .options =
        {
            .off = "Off",
            .left_right = "Left/Right",
            .language_auto = "Auto (Follow Game)",
            .start_mode = {"Native Auto", "Real Auto (PRND)", "Manual"},
            .start_gear = {"1st Gear", "Neutral (N)", "Park (P)", "Sport (S)"},
            .engine_brake = {"Off", "Subtle", "Realistic", "Strong"},
            .brake_fade = {"Off", "Carbon Ceramic", "Cast Iron", "Heavy Heat Soak"},
            .brake_fade_fb = {"Off", "3-Burst Alert", "Slow Pulse", "Timed Pulse"},
            .launch_mode = {"Off", "Classic", "Sport", "Aggressive"},
            .launch_trigger = {"Brake + Gas", "Handbrake + Gas"},
            .rev_limiter = {"Stock", "Soft", "Hard"},
            .exhaust_flame = {"Off", "Quickshift", "Backfire"},
            .exhaust_dynamics = {"Off", "Subtle", "Realistic", "Loud"},
            .exhaust_smoke = {"Off", "Free Rev", "Under Load"},
            .assist_level = {"Off", "Sport", "Full"},
            .drift_assist = {"Off", "Light", "Balanced", "Strong"},
            .trigger_feedback = {"Off", "Subtle", "Realistic", "Strong"},
            .truck_mode = {"Off", "Auto", "Always"},
            .speed_unit = {"KM/H", "MPH"},
            .hud_start = {"Full", "Minimal", "Off"},
            .hud_theme = {"Classic", "Modern", "Minimal", "Sport", "Retro", "Tach", "Cyber", "Horizon", "Rally",
                          "Ring"},
            .hud_color = {"Pink", "White", "Cyan", "Red", "Amber", "Green", "Blue", "Purple"},
            .hud_font = {"Classic", "Modern", "Digital", "Bold", "Custom"},
            .hud_badge_style = {"Text", "Pills"},
            .hud_badge_color = {"Match Accent", "Pink", "White", "Cyan", "Amber", "Red", "Green"},
            .temp_unit = {"Celsius (C)", "Fahrenheit (F)"},
            .power_unit = {"HP & lb-ft", "BHP & Nm"},
            .input_mode = {"Auto", "Gamepad", "Keyboard"},
        },
};

}  // namespace

const SettingsStrings& settings_lang_en() noexcept {
    return kStrings;
}

}  // namespace mt::detail
