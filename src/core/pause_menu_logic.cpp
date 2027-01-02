#include "core/pause_menu_logic.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

#include "core/hud_layout.hpp"
#include "core/settings_lang.hpp"

namespace mt {
namespace {

float clampf(float v, float lo, float hi) {
    return std::clamp(v, lo, hi);
}
float round_step(float v, float step) {
    return std::round(v / step) * step;
}

std::string fmt_fixed1(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(v));
    return buf;
}

std::string fmt_fixed2(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(v));
    return buf;
}

std::string fmt_pct(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::lround(v * 100.0f)));
    return buf;
}

std::string lower_ascii(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string_view trim_view(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

constexpr int kOverRevSteps = 21;  // 0 = Off, 1 = 1.00 .. 21 = 2.00

int over_rev_to_slot(float v) {
    if (v <= 0.0f) return 0;
    const float clamped = clampf(v, 1.0f, 2.0f);
    return 1 + static_cast<int>(std::lround((clamped - 1.0f) / 0.05f));
}

float slot_to_over_rev(int slot) {
    if (slot <= 0) return 0.0f;
    const int s = std::clamp(slot, 1, kOverRevSteps);
    return round_step(1.0f + static_cast<float>(s - 1) * 0.05f, 0.05f);
}

template <typename E>
E cycle_enum(E cur, int delta, int count) {
    const int next = (static_cast<int>(cur) + delta + count) % count;
    return static_cast<E>(next);
}

// Safe gamepad buttons available for in-game rebinding (excludes LS+RS / menu traps).
constexpr std::array<std::uint32_t, 12> kBindablePadButtons = {
    button::kA,  button::kB,    button::kX,    button::kY,     button::kLB, button::kRB,
    button::kUp, button::kDown, button::kLeft, button::kRight, button::kLS, button::kRS,
};

// Allowed controller buttons for Hands-Off Mode Switch (A avoids marker conflicts; R3 kept as option).
constexpr std::array<std::uint32_t, 2> kBindableModeSwitchPadButtons = {
    button::kA,
    button::kRS,
};

// Popular keyboard & mouse VK codes available for in-game rebinding (in addition to whatever the user set in INI).
constexpr std::array<std::uint8_t, 24> kBindableKeys = {
    key::kLBracket /* [ */,
    key::kRBracket /* ] */,
    key::kP /* P */,
    key::kMinus /* - */,
    key::kEquals /* = */,
    key::k0 /* 0 */,
    key::kMouse4 /* Mouse4 */,
    key::kMouse5 /* Mouse5 */,
    key::kMouse3 /* Mouse3 */,
    'E',
    'Q',
    'R',
    'F',
    'Z',
    'X',
    'C',
    'V',
    'G',
    'H',
    key::kPgUp /* PgUp */,
    key::kPgDn /* PgDn */,
    key::kNumAdd /* Num+ */,
    key::kNumSub /* Num- */,
    key::kUp /* Up */,
};

template <std::size_t N>
std::uint32_t cycle_pad_from(const std::array<std::uint32_t, N>& choices, std::uint32_t cur, int dir, bool allow_off,
                             std::uint32_t forbidden_mask) {
    std::vector<std::uint32_t> pool;
    pool.reserve(choices.size() + 1);
    if (allow_off) pool.push_back(0u);
    for (std::uint32_t b : choices) {
        if ((forbidden_mask & b) == 0 || b == cur) pool.push_back(b);
    }
    if (pool.empty()) return cur;
    std::size_t idx = 0;
    for (std::size_t i = 0; i < pool.size(); ++i) {
        if (pool[i] == cur) {
            idx = i;
            break;
        }
    }
    const std::size_t next = (idx + pool.size() + static_cast<std::size_t>(dir > 0 ? 1 : -1)) % pool.size();
    return pool[next];
}

template <std::size_t N>
std::pair<std::size_t, std::size_t> pad_pos_from(const std::array<std::uint32_t, N>& choices, std::uint32_t cur,
                                                 bool allow_off, std::uint32_t forbidden_mask) {
    std::size_t total = 0;
    std::size_t pos = 1;
    if (allow_off) {
        ++total;
        if (cur == 0u) pos = total;
    }
    for (std::uint32_t b : choices) {
        if ((forbidden_mask & b) == 0 || b == cur) {
            ++total;
            if (b == cur) pos = total;
        }
    }
    return {pos, total};
}

std::uint32_t cycle_pad_button(std::uint32_t cur, int dir, bool allow_off, std::uint32_t forbidden_mask) {
    return cycle_pad_from(kBindablePadButtons, cur, dir, allow_off, forbidden_mask);
}

std::pair<std::size_t, std::size_t> pad_button_pos(std::uint32_t cur, bool allow_off, std::uint32_t forbidden_mask) {
    return pad_pos_from(kBindablePadButtons, cur, allow_off, forbidden_mask);
}

std::uint8_t cycle_key_binding(std::uint8_t cur, int dir, bool allow_off, const std::array<std::uint8_t, 5>& used) {
    auto is_used = [&](std::uint8_t k) {
        return k != 0 && k != cur && std::ranges::any_of(used, [k](std::uint8_t u) { return u == k; });
    };
    std::vector<std::uint8_t> pool;
    pool.reserve(kBindableKeys.size() + 2);
    if (allow_off) pool.push_back(0u);
    bool cur_in_pool = (cur == 0u && allow_off);
    for (std::uint8_t k : kBindableKeys) {
        if (!is_used(k)) {
            pool.push_back(k);
            if (k == cur) cur_in_pool = true;
        }
    }
    if (!cur_in_pool && cur != 0u) pool.push_back(cur);
    if (pool.empty()) return cur;
    std::size_t idx = 0;
    for (std::size_t i = 0; i < pool.size(); ++i) {
        if (pool[i] == cur) {
            idx = i;
            break;
        }
    }
    const std::size_t next = (idx + pool.size() + static_cast<std::size_t>(dir > 0 ? 1 : -1)) % pool.size();
    return pool[next];
}

std::pair<std::size_t, std::size_t> key_binding_pos(std::uint8_t cur, bool allow_off,
                                                    const std::array<std::uint8_t, 5>& used) {
    auto is_used = [&](std::uint8_t k) {
        return k != 0 && k != cur && std::ranges::any_of(used, [k](std::uint8_t u) { return u == k; });
    };
    std::size_t total = 0;
    std::size_t pos = 1;
    bool cur_seen = false;
    if (allow_off) {
        ++total;
        if (cur == 0u) {
            pos = total;
            cur_seen = true;
        }
    }
    for (std::uint8_t k : kBindableKeys) {
        if (!is_used(k)) {
            ++total;
            if (k == cur) {
                pos = total;
                cur_seen = true;
            }
        }
    }
    if (!cur_seen && cur != 0u) {
        ++total;
        pos = total;
    }
    return {pos, total};
}

std::string format_pad_button_for_kind(std::uint32_t b, std::uint8_t kind) {
    if (b == 0u) return "Off";
    if (kind == 1) {  // PlayStation
        switch (b) {
            case button::kA:
                return "Cross";
            case button::kB:
                return "Circle";
            case button::kX:
                return "Square";
            case button::kY:
                return "Triangle";
            case button::kLB:
                return "L1";
            case button::kRB:
                return "R1";
            case button::kLS:
                return "L3";
            case button::kRS:
                return "R3";
            case button::kUp:
                return "D-Pad Up";
            case button::kDown:
                return "D-Pad Down";
            case button::kLeft:
                return "D-Pad Left";
            case button::kRight:
                return "D-Pad Right";
            default:
                break;
        }
    } else if (kind == 2) {  // Nintendo Switch
        switch (b) {
            case button::kA:
                return "B";
            case button::kB:
                return "A";
            case button::kX:
                return "Y";
            case button::kY:
                return "X";
            case button::kLB:
                return "L";
            case button::kRB:
                return "R";
            case button::kLS:
                return "L Stick";
            case button::kRS:
                return "R Stick";
            case button::kUp:
                return "D-Pad Up";
            case button::kDown:
                return "D-Pad Down";
            case button::kLeft:
                return "D-Pad Left";
            case button::kRight:
                return "D-Pad Right";
            default:
                break;
        }
    } else {  // Xbox
        switch (b) {
            case button::kUp:
                return "D-Pad Up";
            case button::kDown:
                return "D-Pad Down";
            case button::kLeft:
                return "D-Pad Left";
            case button::kRight:
                return "D-Pad Right";
            default:
                break;
        }
    }
    return std::string(button_name(b));
}

}  // namespace

std::string_view pause_tab_label(PauseTab tab) {
    switch (tab) {
        case PauseTab::Transmission:
            return "TRANSMISSION";
        case PauseTab::Performance:
            return "PERFORMANCE";
        case PauseTab::Exhaust:
            return "EXHAUST";
        case PauseTab::Assists:
            return "ASSISTS";
        case PauseTab::HudGauges:
            return "HUD & GAUGES";
        case PauseTab::System:
            return "CONTROLS";
    }
    return "TRANSMISSION";
}

namespace {

struct PauseRowMetaEntry {
    PauseRow row = PauseRow::StartManual;
    PauseRowMeta meta{};
};

constexpr PauseRowMetaEntry kPauseRowMetaTable[] = {
    // ---- TAB 0: TRANSMISSION ----
    {PauseRow::StartManual,
     {"Start Mode", "STARTUP TRANSMISSION MODE",
      "Choose the mode active when you start a session: Native Auto, Real Auto (PRND), or Manual.",
      "Switch modes anytime with Shift Up + Shift Down (or keyboard toggle).", "MODE & STARTUP", false, false, true}},
    {PauseRow::RealAutoMode,
     {"3-Mode Cycle (Real Auto)", "3-MODE CYCLE (PRND REAL AUTO)",
      "Cycles through 3 modes: Native Auto, Real Auto (PRND), and Manual.",
      "In Real Auto, tap shifts R/N/D, hold Shift Down while stopped for Park (P), and LT only brakes.", "", false,
      true, false}},
    {PauseRow::StartGear,
     {"Start Gear", "START GEAR (1ST / NEUTRAL / PARK / SPORT)",
      "Gear selected when entering Manual or Real Auto: 1st, Neutral (N), Park (P), or Sport (S).",
      "Sport (S) starts Real Auto directly in Sport mode and automatically falls back to 1st / Drive when Sport "
      "mode is off or in Manual.",
      "", false, false, true}},
    {PauseRow::RequireClutchToShift,
     {"Require Clutch to Shift", "REQUIRE CLUTCH TO SHIFT",
      "Refuses manual gear changes unless the clutch button is held down.",
      "Great for realistic stick-shift driving with LB or keyboard Shift.", "MANUAL & CLUTCH", false, true, false}},
    {PauseRow::AutoDownshiftFirst,
     {"Auto-Downshift to 1st", "AUTO-DOWNSHIFT TO 1ST ON STOP",
      "In manual mode, braking to a sudden stop automatically drops back into 1st gear.",
      "Ideal for red lights and sudden traffic cut-offs without mashing downshift.", "", false, true, false}},
    {PauseRow::ReverseLockoutMoving,
     {"Prevent Reverse Moving", "REVERSE LOCKOUT WHILE MOVING",
      "Blocks downshifting from 1st into Reverse while still rolling forward (> 3 mph).",
      "Prevents panic-braking downshifts from accidentally slamming into Reverse.", "", false, true, false}},
    {PauseRow::AutoParkServiceMenu,
     {"Auto-Park at Gas Station", "AUTO-PARK AT GAS STATION",
      "Automatically shifts into Park when opening gas station service menus while stopped.",
      "Applies to Real Auto (PRND) and Manual mode and stays in Park until you shift back into gear.", "", false, true,
      false}},
    {PauseRow::ClutchBite,
     {"Clutch Bite Point", "CLUTCH BITE POINT",
      "Controls how progressively the clutch catches when released (10% to 90%).",
      "Lower values snap quickly; higher values slip smoothly on launch.", "", true, false, false}},
    {PauseRow::RevRetention,
     {"Rev Retention", "REV RETENTION", "Preserves engine RPM momentum across shifts and clutch launches.",
      "Keeps revs from dropping flat between fast gear changes.", "", false, true, false}},
    {PauseRow::OverRevLimit,
     {"Over-Rev Protection", "OVER-REV PROTECTION", "Refuses downshifts that would rev past this multiple of redline.",
      "Slide all the way left to turn Off and allow money-shifts.", "", true, false, false}},
    {PauseRow::AutoFastShifts,
     {"Auto Fast Shifts", "REAL AUTO FAST SHIFTS", "Snappier shift timing when driving in Real Auto (D) mode.",
      "Eliminates sluggish stock upshift pauses without altering Native Auto.", "", false, true, false}},
    {PauseRow::AutoTempManual,
     {"Temp Manual in Stock Auto", "TEMPORARY MANUAL OVERRIDE (STOCK AUTO)",
      "Tap Shift Up or Shift Down while in Native Auto to temporarily hold a chosen gear (D-MAN).",
      "Returns to automatic shifting after 6 seconds of steady cruising or coming to a stop.", "", false, true, false}},
    {PauseRow::AutoHoldGear,
     {"Hold Gear on Coast", "HOLD GEAR ON COAST (REAL AUTO)",
      "Holds the current gear in the powerband while coasting or cruising in Real Auto (Off / On).",
      "Prevents early short-shifting until near redline while still downshifting cleanly as speed drops.", "", false,
      true, false}},
    {PauseRow::AutoSportMode,
     {"Sport Mode (PRNDS)", "REAL AUTO SPORT MODE (P R N D S)",
      "Appends Sport (S) after Drive (D). D cruises calmly like stock auto while S gets the upgrades.",
      "S activates Fast Shifts, Hold Gear on Coast, and open exhaust valves (+3.5 dB).", "AUTOMATIC & SPORT", false,
      true, false}},
    {PauseRow::IdleCreep,
     {"Idle Creep", "IDLE CREEP", "Gentle automatic creep in 1st, 2nd, and Reverse when off brakes and clutch.",
      "Disabled automatically in Park (P) and 3rd+ gears.", "", false, true, false}},
    {PauseRow::CreepStrength,
     {"Creep Strength", "CREEP STRENGTH", "Scales how strongly the car pulls forward or backward during idle creep.",
      "Range 0.2x to 2.0x (default 1.0x).", "", true, false, false, true}},
    {PauseRow::ShiftThrottleCut,
     {"Shift Throttle Cut", "SHIFT THROTTLE CUT",
      "Briefly cuts engine throttle during manual upshifts for a crisp rev drop.",
      "Toggle Off for full flat-foot shifting.", "SHIFT & COAST FEEL", false, true, false}},
    {PauseRow::ShiftThrottleCutMs,
     {"Shift Cut Duration", "SHIFT CUT DURATION",
      "Throttle-cut and upshift completion time on manual upshifts (20 ms to 500 ms).",
      "Default 120 ms. Shorter snaps into gear faster; overridden by Fast Manual Shifts.", "", true, false, false,
      true}},
    {PauseRow::FastManualShifts,
     {"Fast Manual Shifts", "FAST MANUAL SHIFTS",
      "Snaps manual gear changes instantly like a sequential or dual-clutch box.",
      "Overrides Shift Throttle Cut when On. Off uses stock or Shift Cut timing.", "", false, true, false}},
    {PauseRow::EngineBraking,
     {"Engine Braking", "ENGINE BRAKING",
      "Physics-based driven-wheel engine braking (Off / Subtle / Realistic / Strong).",
      "Calculated from RPM, gear ratio, vehicle mass, and wheel radius, with zero brake lights.", "", false, false,
      true}},
    {PauseRow::EngineBrakingInAutoD,
     {"Engine Braking in Drive (D)", "ENGINE BRAKING IN AUTO DRIVE (D)",
      "Applies engine braking while coasting in non-Sport Real Auto Drive (D).",
      "Off lets Drive (D) coast freely while Manual and Sport (S) still use engine braking.", "", false, true, false}},
    {PauseRow::AutoBrakeLights,
     {"Auto Brake Lights", "AUTO BRAKE LIGHTS", "Keeps brake lights illuminated while fully stopped in automatic mode.",
      "Turns off automatically as you accelerate, reverse, or shut off the engine.", "", false, true, false}},

    // ---- TAB 1: PERFORMANCE ----
    {PauseRow::TyreHeat,
     {"Tyre Heat Simulation", "TYRE HEAT SIMULATION",
      "Sustained wheelspin and hard sliding heat individual tyres, softening grip by up to 15%.",
      "Auto-defers to DriveLab when installed. Restores stock grip immediately when Off.", "CHASSIS & BRAKES", false,
      true, false}},
    {PauseRow::BrakeHeatFade,
     {"Brake Heat & Fade", "BRAKE HEAT & FADE",
      "Syncs native glowing rotors and brake fade to mass, speed, and airflow (Manual & Real Auto).",
      "Carbon Ceramic (mild) | Cast Iron (realistic street) | Heavy Heat Soak (fast heat, deep fade).", "", false,
      false, true}},
    {PauseRow::BrakeFadeFeedback,
     {"Brake Fade Feedback", "BRAKE FADE TRIGGER FEEDBACK",
      "Left-trigger brake fade pulse pattern (requires Trigger Grip Feedback).",
      "3-Burst Alert (quick) | Slow Pulse (continuous) | Timed Pulse (2.5s per press).", "", false, false, true}},
    {PauseRow::RearWheelSteering,
     {"Rear-Wheel Steering (4WS)", "SPEED-SENSITIVE REAR-WHEEL STEERING",
      "Active 4-wheel steering: opposite-phase at low speed, same-phase at highway speed.",
      "Auto-defers to DriveLab when installed. Supported on 10 performance vehicles.", "", false, true, false}},
    {PauseRow::LaunchControl,
     {"Launch Control", "LAUNCH CONTROL", "Hold Brake/Handbrake (or Clutch) + Gas while stopped to stage launch RPM.",
      "Anti-bog RPM hold on release: Classic (smooth 85%) | Sport (brisk 94%) | Aggressive (full 100%).",
      "LAUNCH CONTROL", false, false, true}},
    {PauseRow::LaunchTriggerRow,
     {"Launch Trigger", "LAUNCH CONTROL TRIGGER",
      "Choose how to stage Launch Control: {brake} + {throttle} or {handbrake} + {throttle}.",
      "{handbrake} + {throttle} leaves {brake} + {throttle} free for native standing burnouts.", "", false, false, true,
      true}},
    {PauseRow::LaunchRpmPct,
     {"Launch Target RPM", "LAUNCH TARGET RPM", "Adaptive launch staging target as a percentage of each car's redline.",
      "Range 30% to 90% (default 55%). Adapts automatically to every vehicle.", "", true, false, false, true}},
    {PauseRow::LaunchTurboSpool,
     {"Launch Turbo Spool", "LAUNCH TURBO SPOOL AUDIO",
      "Builds live turbocharger spool audio while staging on Launch Control.",
      "Works on turbo-fitted vehicles using the game's own turbo voice.", "", false, true, false, true}},
    {PauseRow::RevLimiter,
     {"Rev Limiter Style", "REV LIMITER STYLE",
      "Stock: game default | Soft: smooth ceiling | Hard: crisp bouncing fuel cut.",
      "Hard cut pairs with Exhaust Pops & Backfire Flames at redline.", "REV LIMITER & ENGINE", false, false, true}},
    {PauseRow::FreeRevAudio,
     {"Free-Rev Audio Pitch", "FREE-REV NEUTRAL AUDIO",
      "Drives smooth engine audio pitch when revving in Neutral, Park, or clutch-in.",
      "No lugging or silent revs when the drivetrain is decoupled.", "", false, true, false}},

    // ---- TAB 2: EXHAUST ----
    {PauseRow::ExhaustVolumeBoost,
     {"Exhaust Volume Boost", "NATIVE EXHAUST VOLUME BOOST",
      "Boosts the car's native continuous exhaust & engine volume (0.0 to 8.0 dB).",
      "Sport (S) and Open Valves (Manual) add +3.5 dB (capped at 8.0 dB total). Leaves pops untouched.",
      "VOLUME & ACOUSTICS", true, false, false}},
    {PauseRow::ExhaustOpenValvesManual,
     {"Open Valves (Manual)", "OPEN EXHAUST VALVES IN MANUAL",
      "Opens exhaust valves (+3.5 dB, matching Sport mode) while driving in Manual mode.",
      "Combines with Exhaust Volume Boost up to a hard 8.0 dB ceiling.", "", false, true, false}},
    {PauseRow::ExhaustOnStock,
     {"Allow Exhaust FX on Stock", "ALLOW EXHAUST FX ON STOCK CARS",
      "Allow pops, burbles & flames on cars without at least a Stage 1 Engine upgrade.",
      "Off (default): requires at least Stage 1 Engine. On: enables on stock cars too.", "", false, true, false}},
    {PauseRow::ExhaustDynamics,
     {"Exhaust Dynamics", "EXHAUST ACOUSTIC DYNAMICS",
      "Adds realistic tunnel, underpass, and wall acoustics to exhaust pops & bangs (Off / Subtle / Realistic / Loud).",
      "Open air stays crisp; enclosed spaces boost echo and bass on pops & bangs without exaggerating overrun burble.",
      "", false, false, true}},
    {PauseRow::ExhaustPops,
     {"Exhaust Pops & Bangs", "EXHAUST POPS & BANGS (SHIFTS, LIFT & LIMITER)",
      "Fires loud native bangs + your car's own/mod-shop flames on shifts, lift-offs & limiter.",
      "Uses the game's native exhaust event so mod-shop flame colors stay untouched.", "POPS & BANGS", false, true,
      false}},
    {PauseRow::ExhaustPopMin,
     {"Pops Min (Shift)", "MINIMUM POPS PER BURST", "Minimum pops fired per qualifying shift or lift-off (0 to 6).",
      "Set 0..Max so some shifts/lifts stay quiet while others fire up to Max pops.", "", true, false, false, true}},
    {PauseRow::ExhaustPopMax,
     {"Pops Max (Shift)", "MAXIMUM POPS PER SHIFT", "Maximum pops fired per qualifying gear shift (1 to 6).",
      "Each shift picks a random count in [Min..Max]. Above 1 reveals Burst Interval.", "", true, false, false, true}},
    {PauseRow::ExhaustPopIntervalMs,
     {"Pop Burst Interval", "POP BURST INTERVAL",
      "Fixed delay between consecutive pops inside a multi-pop shift burst (50 ms to 300 ms).",
      "Default 110 ms. Toggle Randomize Interval below for a min/max range.", "", true, false, false, true}},
    {PauseRow::ExhaustPopIntervalRandom,
     {"Randomize Interval", "RANDOMIZE POP BURST INTERVAL",
      "Off = fixed Pop Burst Interval. On = pick a random delay between Min and Max per pop.",
      "Gives multi-pop bursts a natural, uneven crackle instead of evenly spaced bangs.", "", false, true, false}},
    {PauseRow::ExhaustPopIntervalMinMs,
     {"Interval Min", "POP BURST INTERVAL MINIMUM",
      "Minimum random delay between consecutive pops in a burst (50 ms to 300 ms).",
      "Each pop gap picks a random duration between Interval Min and Interval Max.", "", true, false, false, true}},
    {PauseRow::ExhaustPopIntervalMaxMs,
     {"Interval Max", "POP BURST INTERVAL MAXIMUM",
      "Maximum random delay between consecutive pops in a burst (50 ms to 300 ms).",
      "Each pop gap picks a random duration between Interval Min and Interval Max.", "", true, false, false, true}},
    {PauseRow::ExhaustPopMinRpm,
     {"Pop Min RPM", "EXHAUST POP MINIMUM RPM",
      "Minimum share of redline required for shifts to fire an exhaust pop (30% to 95%).",
      "Lower values pop on casual shifts; higher values pop only near redline.", "", true, false, false, true}},
    {PauseRow::ExhaustPopChance,
     {"Pop Frequency", "EXHAUST POP CHANCE",
      "Probability of firing a pop on qualifying shifts & hard limiter (10% to 100%).",
      "Default 80%. Lower values make bangs more occasional and organic.", "", true, false, false, true}},
    {PauseRow::OverrunBurble,
     {"Overrun Burble on Lift", "OVERRUN BURBLE ON LIFT (OFF-THROTTLE)",
      "Plays audio-only off-throttle exhaust crackles & burbles when you lift off the gas.",
      "Zero flames; pair with Exhaust Pops & Bangs or Exhaust Flames if you want visuals.", "OVERRUN BURBLE", false,
      true, false}},
    {PauseRow::BurbleMaxPops,
     {"Burble Max Pops", "MAX BURBLE POPS PER LIFT",
      "Maximum number of crackle pops fired during a single throttle lift-off (1 to 12).",
      "Default 6. Stops early if you get back on the gas or RPM drops.", "", true, false, false, true}},
    {PauseRow::BurbleIntensity,
     {"Burble Intensity", "BURBLE INTENSITY", "Controls crackle cadence and pop density during overrun (10% to 100%).",
      "Higher values fire faster, denser pops on throttle lift.", "", true, false, false, true}},
    {PauseRow::BurbleDurationMs,
     {"Burble Duration", "BURBLE DURATION",
      "How long overrun burble persists after lifting off the gas (200 to 3000 ms).",
      "Default 1200 ms. Cancels immediately when you get back on the throttle.", "", true, false, false, true}},
    {PauseRow::BurbleMinRpmPct,
     {"Burble Min RPM", "BURBLE MINIMUM RPM",
      "Minimum share of redline required to trigger overrun burble (20% to 85%).",
      "Raise this to keep low-RPM cruising quiet and only pop when pushing hard.", "", true, false, false, true}},
    {PauseRow::BurbleMinSpeedMph,
     {"Burble Min Speed", "BURBLE MINIMUM SPEED",
      "Minimum road speed (MPH) required before overrun burble activates (0 to 80).",
      "Set to 0 to allow stationary rev-lift burbles.", "", true, false, false, true}},
    {PauseRow::ExhaustFlames,
     {"Exhaust Flames", "SUPPLEMENTAL TAILPIPE FLAMES",
      "Adds stock exhaust flames for cars that don't spit flames natively (Off / Quickshift / Backfire).",
      "Leave Off if your car already has mod-shop colored flames (use Exhaust Pops & Bangs instead).", "FLAMES & SMOKE",
      false, false, true}},
    {PauseRow::ExhaustFlameScale,
     {"Flame Size", "EXHAUST FLAME SCALE", "Scales the native exhaust flame particle size (25% to 200%).",
      "Default 100%. Applies live to every exhaust outlet on the vehicle.", "", true, false, false, true}},
    {PauseRow::ExhaustFlameIntervalMs,
     {"Flame Interval", "EXHAUST FLAME INTERVAL",
      "Minimum delay between consecutive flame flashes (100 ms to 1200 ms).",
      "Default 320 ms. Lower values allow rapid-fire backfire chains.", "", true, false, false, true}},
    {PauseRow::ExhaustSmoke,
     {"Exhaust Smoke", "EXHAUST SMOKE", "Emits exhaust smoke puffs on Free Rev or Under Heavy Load.",
      "Extra-thick plumes on heavy diesel trucks and commercial vehicles.", "", false, false, true}},

    // ---- TAB 3: ASSISTS ----
    {PauseRow::TcsMode,
     {"Traction Control (TCS)", "TRACTION CONTROL (TCS)",
      "Monitors grounded driven-wheel slip (FWD/RWD/AWD) with 20 MPH launch exemption.",
      "Sport: playful slip | Full: tight grip. Auto-pauses during burnouts.", "TRACTION & STABILITY", false, false,
      true}},
    {PauseRow::EscMode,
     {"Stability Control (ESC)", "ELECTRONIC STABILITY CONTROL",
      "Detects oversteer slides and brakes the outer front wheel to stabilize.",
      "Sport: high slip threshold | Full: strict yaw correction.", "", false, false, true}},
    {PauseRow::AbsMode,
     {"Anti-Lock Brakes (ABS)", "ANTI-LOCK BRAKES & CORNERING CONTROL (ABS-CBC)",
      "Prevents per-wheel lockup on cars & bikes, with Cornering Brake Control (CBC) for turning grip.",
      "Sport: threshold/trail braking | Full: max grip + CBC steering stability. Yields to handbrake.", "", false,
      false, true}},
    {PauseRow::DriftAssist,
     {"Look-Ahead Drift Assist", "LOOK-AHEAD DRIFT ASSIST",
      "Tracks body slip rate (+0.25s look-ahead) above 25 MPH to keep slides from spinning out.",
      "Counter-steering passes 100%; auto-defers to DriveLab when installed.", "", false, false, true}},
    {PauseRow::TriggerGripFeedback,
     {"Trigger Grip Feedback", "CONTROLLER TRIGGER GRIP FEEDBACK",
      "Sends tire-slip hum, 7.5 Hz TCS beat, ABS lockup, and Brake Fade pulses to impulse triggers.",
      "With DriveLab installed, keeps Brake Fade feedback active while deferring tire-slip rumble.", "", false, false,
      true}},
    {PauseRow::RevLimiterVibration,
     {"Rev Limiter Vibration", "REV LIMITER & SHIFT-POINT VIBRATION",
      "Fine-tuned to each car's peak shift point, pulsing at the optimal shift point as well as the limiter.",
      "Adapts live to gear ratios and RPM climb rate (compatible with custom tunes, e.g., DriveLab).", "", false, false,
      true}},
    {PauseRow::PowerSlideProtection,
     {"Power-Slide Protection", "POWER-SLIDE PROTECTION",
      "Trims throttle during deep uncontrolled slides to help recover stability while holding your gear.",
      "Helps catch tank-slappers without spinning out.", "", false, true, false}},
    {PauseRow::AutoClutchArmed,
     {"Auto-Clutch When Armed", "AUTO-CLUTCH WHEN ARMED",
      "Returns the clutch button (LB) to the game for drive-by aiming when armed.",
      "Phone use, carjacking, and grapples are also automatically protected.", "COMBAT & REALISM", false, true, false}},
    {PauseRow::AutoSwitchWeaponManual,
     {"Auto-Switch on Weapon", "AUTO-SWITCH TO AUTO WHEN ARMED",
      "Temporarily switches from Manual to Native Auto while a weapon is equipped in a vehicle.",
      "Restores Manual when you holster so drive-by shooting has no button conflicts.", "", false, true, false}},
    {PauseRow::AutoSwitchPhoneManual,
     {"Auto-Switch on Phone", "AUTO-SWITCH TO AUTO ON PHONE",
      "Temporarily switches Manual to Native Auto while using the phone or on a call.",
      "Restores Manual when you hang up. Non-conflicting keyboard shift keys still work on calls.", "", false, true,
      false}},
    {PauseRow::StallEngine,
     {"Stall Engine", "STALL ENGINE", "Stalls the engine if lugged to a stop in 2nd+ gear without clutch.",
      "Hold clutch + RT, or shift to Park/1st and tap RT to restart.", "", false, true, false}},
    {PauseRow::EngineDamage,
     {"Engine Wear", "ENGINE WEAR & DAMAGE", "Light manual-mode engine wear from sustained redlining and bad shifts.",
      "Clamped at 10% health floor so the vehicle never explodes.", "", false, true, false}},
    {PauseRow::EngineDamageScale,
     {"Engine Wear Scale", "ENGINE WEAR SCALE", "Multiplier for engine wear rate (0.1x gentle to 5.0x punishing).",
      "Default 1.0x (~1.0% per second pinned at gear peak after 3.0s grace).", "", true, false, false, true}},
    {PauseRow::TruckRangeSplitter,
     {"Range & Splitter", "HEAVY TRUCK RANGE & SPLITTER",
      "Press L for Low/High Range (1.55x hill-climb torque) and K for Splitter Lo/Hi half-steps.",
      "Auto: activates on commercial/industrial/utility trucks. HUD shows LO/HI+ badge.", "HEAVY TRUCKS & UTILITY",
      false, false, true}},
    {PauseRow::JakeBrake,
     {"Jake Brake", "JAKE BRAKE ENGINE RETARDER",
      "Release the gas above ~11 mph in gear on a heavy truck to slow down via engine compression.",
      "No extra button needed: engages automatically off-throttle and shows JAKE on the HUD.", "", false, true, false}},
    {PauseRow::PlaneThrottleHold,
     {"Plane Throttle Hold", "AIRCRAFT THROTTLE HOLD (OPT-IN)",
      "Holds aircraft cruise throttle at a set % while flying.",
      "Toggle with = (or Shift Up+Down on pad); step +/-10% with shift keys; double-tap gas or brake to cancel.",
      "AIRCRAFT", false, true, false}},
    {PauseRow::PlaneThrottlePreset,
     {"Plane Hold Level", "DEFAULT PLANE THROTTLE HOLD",
      "Starting cruise throttle percentage when engaging Plane Throttle Hold (20% to 90%).",
      "Default 50%. Step +/-10% live while flying with Shift Up / Shift Down.", "", true, false, false, true}},

    // ---- TAB 3: HUD & GAUGES ----
    {PauseRow::SpeedUnit,
     {"Speed Unit", "SPEED UNIT", "Display road speed on the gauge in MPH or KM/H.",
      "Applies live to the speedometer and drag timers.", "CORE GAUGE", false, false, true}},
    {PauseRow::HudStartMode,
     {"Startup Gauge", "STARTUP GAUGE MODE",
      "Default gauge phase on launch: Verbose (full dial), Minimal (gear), or Off.",
      "Hold D-Pad Down + B (or 0 on keyboard) to cycle anytime.", "", false, false, true}},
    {PauseRow::HudThemeRow,
     {"HUD Design", "HUD VISUAL DESIGN",
      "10 styles: Tach, Classic, Modern, Minimal, Sport, Retro, Cyber, Horizon, Rally, Ring.",
      "Matches both the main dial and every telemetry widget in real time.", "APPEARANCE", false, false, true}},
    {PauseRow::HudAccentColorRow,
     {"Accent Color", "HUD ACCENT COLOR",
      "Accent color for unit labels, modern bezel highlights, and active indicators.",
      "Choose from Pink, White, Cyan, Red, Amber, Green, Blue, or Purple.", "", false, false, true}},
    {PauseRow::HudNeedleColorRow,
     {"Needle & RPM Color", "NEEDLE & RPM BAR COLOR",
      "Color for the Classic needle, Modern RPM arc, and Minimal RPM progress bar.",
      "Redzone always highlights in red as you approach the rev limiter.", "", false, false, true}},
    {PauseRow::HudTextColorRow,
     {"Primary Text Color", "SPEEDOMETER & DIAL TEXT COLOR",
      "Color for speedometer digits and dial markings across all HUD designs.",
      "Updates live in the HUD preview below.", "", false, false, true}},
    {PauseRow::HudFontRow,
     {"HUD Font", "HUD FONT STYLE",
      "Classic (Segoe UI Italic), Modern (Bahnschrift), Digital (Consolas), Bold (Arial Black), or Custom.",
      "Custom uses scripts/NativeTransmission/gauge.ttf if you drop in your own font.", "", false, false, true}},
    {PauseRow::HudStatusBadges,
     {"Status Badge Strip", "ASSIST & STATUS BADGE STRIP",
      "Shows active ABS, ABS-CBC, TCS, ESC, Launch Control, Burnout, and Brake Fade alerts.",
      "Customize position and size under HUD Layout.", "STATUS BADGES", false, true, false}},
    {PauseRow::HudBadgeStyleRow,
     {"Status Badge Style", "STATUS BADGE PRESENTATION",
      "Text draws clean floating labels; Pills draws dark-tinted rounded chips per active alert.",
      "Updates live in the HUD preview below.", "", false, false, true, true}},
    {PauseRow::HudBadgeColorRow,
     {"Status Badge Color", "STATUS BADGE COLOR",
      "Color for active assist and status badges (Match Accent follows your HUD Accent Color).",
      "Updates live in the HUD preview below.", "", false, false, true, true}},
    {PauseRow::HudSpeedometer,
     {"Show Speedometer", "SHOW SPEEDOMETER", "Displays road speed and unit beside the RPM dial.",
      "Turn Off to hide speed while keeping RPM and gear if you use another speedometer mod.", "", false, true, false}},
    {PauseRow::HudSize,
     {"Gauge Size", "GAUGE SIZE", "Diameter of the core tachometer dial at 1080p (75 px to 400 px).",
      "Scales automatically with your screen resolution without moving widgets.", "", true, false, false}},
    {PauseRow::HudWidgetScale,
     {"Telemetry Widget Scale", "TELEMETRY & INSTRUMENT SCALE",
      "Independently scales Boost, Fuel, Engine Sensors, G-Force Globe, Drift, and Drag cards.",
      "Range 0.75x to 2.00x (default 1.35x). Auto-clamps cleanly inside the screen bounds.", "", true, false, false}},
    {PauseRow::HudPassengerMode,
     {"Passenger Mode", "PASSENGER MODE", "When Off, hides the gauge whenever you ride as a passenger.",
      "Turn On to keep viewing vehicle telemetry from passenger seats.", "", false, true, false}},
    {PauseRow::HudBoostGauge,
     {"Boost Gauge", "TURBO BOOST GAUGE", "Displays live turbocharger boost (PSI) and peak boost on turbo cars.",
      "Automatically hides on naturally aspirated and electric vehicles.", "INSTRUMENTS", false, true, false}},
    {PauseRow::HudFuelGauge,
     {"Fuel Gauge", "FUEL GAUGE", "Displays live fuel tank level bar and remaining percentage.",
      "Flashes amber/red when fuel drops below the low-fuel warning threshold.", "", false, true, false}},
    {PauseRow::HudFuelWarnPct,
     {"Low-Fuel Warning", "LOW-FUEL WARNING THRESHOLD",
      "Fuel percentage at which the fuel gauge highlights a low-fuel alert.", "Range 5% to 40% (default 15%).", "",
      true, false, false, true}},
    {PauseRow::HudEngineSensors,
     {"Engine & Climate Sensors", "UNDER-THE-HOOD SENSORS",
      "Shows live HP/lb-ft or BHP/Nm output, coolant and brake temps, engine health %, tire slip %, volts, and "
      "ambient temp.",
      "Toggle On to choose Temperature Unit and Power & Torque Unit directly below.", "", false, true, false}},
    {PauseRow::TempUnitRow,
     {"Temperature Unit", "SENSOR TEMPERATURE UNIT",
      "Choose Celsius (\xC2\xB0"
      "C) or Fahrenheit (\xC2\xB0"
      "F) for coolant, brake rotor, and ambient temperatures.",
      "Applies immediately to the Engine & Climate Sensors HUD card.", "", false, false, true, true}},
    {PauseRow::PowerUnitRow,
     {"Power & Torque Unit", "ENGINE OUTPUT UNIT",
      "Choose US Imperial (HP & lb-ft) or Metric/EU (BHP & Nm) for live engine output.",
      "Applies immediately to the Engine & Climate Sensors HUD card.", "", false, false, true, true}},
    {PauseRow::HudShiftLight,
     {"Shift Light & Launch LED", "SHIFT LIGHT & LAUNCH INDICATOR",
      "Progressive RPM LED strip above the gauge plus Launch Control Ready light.",
      "Flashes red near redline for instant peripheral shift cues.", "TELEMETRY & TIMERS", false, true, false}},
    {PauseRow::HudPedalBars,
     {"Pedal Bars", "LIVE PEDAL BARS", "Compact vertical Gas (green), Brake (red), and Clutch (blue) input bars.",
      "Great for dialing in clutch bite, heel-toe, and smooth trail braking.", "", false, true, false}},
    {PauseRow::HudGforceGlobe,
     {"G-Force Globe", "2D G-FORCE GLOBE", "Live lateral and longitudinal acceleration plot with peak G readout.",
      "Visualizes cornering grip, braking force, and launch pull.", "", false, true, false}},
    {PauseRow::HudDriftTelemetry,
     {"Drift Angle & Timer", "DRIFT SLIDE ANGLE & TIMER",
      "Displays live slip angle in degrees and active drift chain duration.",
      "Appears cleanly whenever the rear steps out past 8 degrees.", "", false, true, false}},
    {PauseRow::HudDragTimers,
     {"Drag & Accel Timers", "ACCELERATION & BRAKING TIMERS",
      "Automatic 0-60, 0-100, 60-130, 1/4-mile trap, and 60-0 braking splits.",
      "Arms automatically whenever you come to a full stop.", "", false, true, false}},
    {PauseRow::HudEditPositions,
     {"Customize HUD Positions", "CUSTOMIZE HUD POSITIONS",
      "Independently place the RPM dial, Speedometer, Speed Unit, Shift Light, Pedals, and every widget.",
      "Full pixel-accurate X/Y range clamped cleanly inside the game window. Press X anytime here.",
      "LAYOUT & POSITION", false, false, false}},

    // ---- SUBMENU: HUD LAYOUT & POSITIONS ----
    {PauseRow::PosCoreX,
     {"RPM & Gear X", "RPM & GEAR GAUGE X (PIXELS)",
      "Horizontal position of the RPM dial with gear indicator inside (0 px to right edge).",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "RPM & GEAR GAUGE", false, false, true}},
    {PauseRow::PosCoreY,
     {"RPM & Gear Y", "RPM & GEAR GAUGE Y (PIXELS)",
      "Vertical position of the RPM dial with gear indicator inside (0 px to bottom edge).",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true}},
    {PauseRow::PosSpeedMode,
     {"Speedometer Placement", "SPEEDOMETER PLACEMENT",
      "Auto anchors the speed digits beside the RPM dial; Custom unlocks free X/Y placement.",
      "Switch to Custom to move the speedometer digits anywhere on screen.", "SPEEDOMETER", false, false, true}},
    {PauseRow::PosSpeedX,
     {"Speedometer X", "SPEEDOMETER X (PIXELS)",
      "Horizontal position of the speed readout in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosSpeedY,
     {"Speedometer Y", "SPEEDOMETER Y (PIXELS)",
      "Vertical position of the speed readout in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosSpeedUnitMode,
     {"Speed Unit Placement", "SPEED UNIT PLACEMENT (MPH / KM/H)",
      "Auto anchors MPH / KM/H directly above the speedometer; Custom unlocks free placement.",
      "Switch to Custom to place the speed unit label anywhere on screen.", "SPEED UNIT", false, false, true}},
    {PauseRow::PosSpeedUnitX,
     {"Speed Unit X", "SPEED UNIT X (PIXELS)",
      "Horizontal position of the MPH / KM/H label in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosSpeedUnitY,
     {"Speed Unit Y", "SPEED UNIT Y (PIXELS)",
      "Vertical position of the MPH / KM/H label in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosShiftLightMode,
     {"Shift Light Placement", "SHIFT LIGHT & LAUNCH LED PLACEMENT",
      "Auto centers the RPM shift LED strip above the dial; Custom unlocks free placement.",
      "Switch to Custom to move the shift light bar anywhere on screen.", "SHIFT LIGHT", false, false, true}},
    {PauseRow::PosShiftLightX,
     {"Shift Light X", "SHIFT LIGHT X (PIXELS)",
      "Horizontal position of the shift light bar in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosShiftLightY,
     {"Shift Light Y", "SHIFT LIGHT Y (PIXELS)",
      "Vertical position of the shift light bar in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosPedalsMode,
     {"Pedal Bars Placement", "PEDAL BARS PLACEMENT",
      "Auto attaches Pedal Bars beside the RPM dial; Custom unlocks free X/Y placement.",
      "Switch to Custom to place Pedal Bars anywhere on screen.", "PEDAL BARS", false, false, true}},
    {PauseRow::PosPedalsX,
     {"Pedal Bars X", "PEDAL BARS X (PIXELS)",
      "Horizontal position in pixels (0 px to right edge), clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosPedalsY,
     {"Pedal Bars Y", "PEDAL BARS Y (PIXELS)",
      "Vertical position in pixels (0 px to bottom edge), clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosBadgesMode,
     {"Status Badges Placement", "STATUS BADGE STRIP PLACEMENT",
      "Auto centers the status badge strip below the dial; Custom unlocks free X/Y placement.",
      "Switch to Custom to place active assist badges anywhere on screen.", "STATUS BADGES", false, false, true}},
    {PauseRow::PosBadgesX,
     {"Status Badges X", "STATUS BADGES X (PIXELS)",
      "Horizontal position of the status badge strip in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosBadgesY,
     {"Status Badges Y", "STATUS BADGES Y (PIXELS)",
      "Vertical position of the status badge strip in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosTelemetryMode,
     {"Telemetry Stack Placement", "COLLECTIVE TELEMETRY STACK PLACEMENT",
      "Auto flows all telemetry cards beside the dial and pushes them aside if you move the speedometer.",
      "Switch to Custom to move Boost, Fuel, Preview, Sensors, Drift, G-Force, and Drag together.", "TELEMETRY STACK",
      false, false, true}},
    {PauseRow::PosTelemetryX,
     {"Telemetry Stack X", "TELEMETRY STACK X (PIXELS)",
      "Moves every Auto-placed telemetry card together horizontally without breaking their stack.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosTelemetryY,
     {"Telemetry Stack Y", "TELEMETRY STACK Y (PIXELS)",
      "Moves every Auto-placed telemetry card together vertically without breaking their stack.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosBoostMode,
     {"Boost Gauge Placement", "BOOST GAUGE PLACEMENT",
      "Auto stacks Boost Gauge beside the dial; Custom unlocks free X/Y placement.",
      "Switch to Custom to place Boost Gauge anywhere on screen.", "BOOST GAUGE", false, false, true}},
    {PauseRow::PosBoostX,
     {"Boost Gauge X", "BOOST GAUGE X (PIXELS)",
      "Horizontal position of the Boost Gauge card in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosBoostY,
     {"Boost Gauge Y", "BOOST GAUGE Y (PIXELS)",
      "Vertical position of the Boost Gauge card in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosFuelMode,
     {"Fuel Gauge Placement", "FUEL GAUGE PLACEMENT",
      "Auto stacks Fuel Gauge beside the dial; Custom unlocks free X/Y placement.",
      "Switch to Custom to place Fuel Gauge anywhere on screen.", "FUEL GAUGE", false, false, true}},
    {PauseRow::PosFuelX,
     {"Fuel Gauge X", "FUEL GAUGE X (PIXELS)",
      "Horizontal position of the Fuel Gauge card in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosFuelY,
     {"Fuel Gauge Y", "FUEL GAUGE Y (PIXELS)",
      "Vertical position of the Fuel Gauge card in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosSensorsMode,
     {"Engine Sensors Placement", "ENGINE & CLIMATE SENSORS PLACEMENT",
      "Auto stacks Engine & Climate Sensors beside the dial; Custom unlocks free placement.",
      "Switch to Custom to place this card anywhere on screen.", "ENGINE & CLIMATE", false, false, true}},
    {PauseRow::PosSensorsX,
     {"Engine Sensors X", "ENGINE & CLIMATE SENSORS X (PIXELS)",
      "Horizontal position in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosSensorsY,
     {"Engine Sensors Y", "ENGINE & CLIMATE SENSORS Y (PIXELS)", "Vertical position in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosDriftMode,
     {"Drift Telemetry Placement", "DRIFT ANGLE & TIMER PLACEMENT",
      "Auto stacks Drift Angle & Timer beside the dial; Custom unlocks free placement.",
      "Switch to Custom to place this card anywhere on screen.", "DRIFT ANGLE & TIMER", false, false, true}},
    {PauseRow::PosDriftX,
     {"Drift Telemetry X", "DRIFT ANGLE & TIMER X (PIXELS)", "Horizontal position in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosDriftY,
     {"Drift Telemetry Y", "DRIFT ANGLE & TIMER Y (PIXELS)", "Vertical position in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosGforceMode,
     {"G-Force Globe Placement", "2D G-FORCE GLOBE PLACEMENT",
      "Auto docks the G-Force Globe on the right; Custom unlocks free X/Y placement.",
      "Switch to Custom to place the G-Force Globe anywhere on screen.", "G-FORCE GLOBE", false, false, true}},
    {PauseRow::PosGforceX,
     {"G-Force Globe X", "G-FORCE GLOBE X (PIXELS)",
      "Horizontal position of the G-Force Globe in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosGforceY,
     {"G-Force Globe Y", "G-FORCE GLOBE Y (PIXELS)",
      "Vertical position of the G-Force Globe in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosDragMode,
     {"Drag Timers Placement", "DRAG & ACCEL TIMERS PLACEMENT",
      "Auto docks Drag & Accel Timers below G-Force; Custom unlocks free X/Y placement.",
      "Switch to Custom to place Drag & Accel Timers anywhere on screen.", "DRAG & ACCEL TIMERS", false, false, true}},
    {PauseRow::PosDragX,
     {"Drag Timers X", "DRAG & ACCEL TIMERS X (PIXELS)", "Horizontal position in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosDragY,
     {"Drag Timers Y", "DRAG & ACCEL TIMERS Y (PIXELS)", "Vertical position in pixels, clamped inside window.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosGearOnlyMode,
     {"Minimal Gauge Placement", "MINIMAL GAUGE (GEAR ONLY) PLACEMENT",
      "Auto centers the gear-only ring inside the Core Gauge footprint; Custom unlocks free X/Y placement.",
      "Hides other preview elements while selected so you see the exact Minimal (Gear-Only) view.",
      "MINIMAL GAUGE (GEAR ONLY)", false, false, true}},
    {PauseRow::PosGearOnlyX,
     {"Minimal Gauge X", "MINIMAL GAUGE X (PIXELS)", "Horizontal position of the gear-only ring in pixels.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosGearOnlyY,
     {"Minimal Gauge Y", "MINIMAL GAUGE Y (PIXELS)", "Vertical position of the gear-only ring in pixels.",
      "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true}},
    {PauseRow::PosCoreScale,
     {"Core Gauge Size", "CORE GAUGE SIZE",
      "Independently scales the circular RPM & Gear dial (0.50x to 2.50x) without resizing other HUD elements.",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosSpeedScale,
     {"Speedometer Size", "SPEEDOMETER SIZE", "Independently scales the Speedometer digits (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosSpeedUnitScale,
     {"Speed Unit Size", "SPEED UNIT SIZE", "Independently scales the MPH / KM/H label (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosShiftLightScale,
     {"Shift Light Size", "SHIFT LIGHT SIZE", "Independently scales the Shift Light LED bar (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosPedalsScale,
     {"Pedal Bars Size", "PEDAL BARS SIZE",
      "Independently scales the live throttle, brake, and clutch bars (0.50x to 2.50x).",
      "Default 1.30x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosBadgesScale,
     {"Status Badges Size", "STATUS BADGE STRIP SIZE",
      "Independently scales the active assist and status badge strip (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosBoostScale,
     {"Boost Gauge Size", "BOOST GAUGE SIZE", "Independently scales the Boost Gauge card (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosFuelScale,
     {"Fuel Gauge Size", "FUEL GAUGE SIZE", "Independently scales the Fuel Gauge card (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosSensorsScale,
     {"Engine Sensors Size", "ENGINE SENSORS SIZE",
      "Independently scales the Engine & Climate Sensors card (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosDriftScale,
     {"Drift Telemetry Size", "DRIFT TELEMETRY SIZE",
      "Independently scales the Drift Angle & Timer card (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosGforceScale,
     {"G-Force Globe Size", "G-FORCE GLOBE SIZE", "Independently scales the 2D G-Force Globe (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosDragScale,
     {"Drag Timers Size", "DRAG & ACCEL TIMERS SIZE",
      "Independently scales the Drag & Accel Timers card (0.50x to 2.50x).",
      "Default 1.00x. Saves immediately to NativeTransmission.ini.", "", true, false, false}},
    {PauseRow::PosGearOnlyScale,
     {"Minimal Gauge Size", "MINIMAL GAUGE (GEAR ONLY) SIZE",
      "Independently scales the standalone gear-only ring (0.50x to 2.50x).",
      "Default 1.00x. Hides other preview elements so you see the exact Minimal view.", "", true, false, false}},
    {PauseRow::PosResetAll,
     {"Reset All HUD Positions", "RESET ALL HUD POSITIONS",
      "Restores RPM & Gear Gauge to default (18.5%, 96.5%) and every other element back to Auto.",
      "Press Accept to reset the entire HUD layout immediately.", "RESET", false, false, false}},

    // ---- TAB 4: CONTROLS & SYSTEM ----
    {PauseRow::InputModeRow,
     {"Input Mode", "INPUT MODE", "Auto lets controller and keyboard work together at the same time.",
      "Choose Gamepad or Keyboard to restrict shifting to one device.", "CONTROLS", false, false, true}},
    {PauseRow::PadShiftUp,
     {"Shift Up (Pad)", "GAMEPAD SHIFT UP",
      "Tap to shift up a gear. Press Shift Up + Shift Down together to toggle Manual / Auto.",
      "Applies immediately and saves to NativeTransmission.ini.", "", false, false, true}},
    {PauseRow::PadShiftDown,
     {"Shift Down (Pad)", "GAMEPAD SHIFT DOWN", "Tap to shift down. Hold ~1.2s while stopped to engage Park (P).",
      "Press Shift Up + Shift Down together to toggle Manual / Auto.", "", false, false, true}},
    {PauseRow::PadClutch,
     {"Clutch (Pad)", "GAMEPAD CLUTCH", "Hold to disengage the clutch in manual mode (or set to Off).",
      "Applies live. Automatically returns to the game when armed if Auto-Clutch is On.", "", false, false, true}},
    {PauseRow::PadHandsOff,
     {"Hands-Off (Pad)", "GAMEPAD HANDS-OFF BUTTON",
      "While held, all shift/clutch buttons pass through to normal game actions.",
      "Also reveals the Gauge Cycle prompt when held inside a vehicle.", "", false, false, true}},
    {PauseRow::PadGaugeToggle,
     {"Gauge Cycle (B)", "GAMEPAD GAUGE CYCLE (B)", "Hold Hands-Off and press B in a car to cycle Full, Gear, and Off.",
      "Set to Off to disable controller gauge cycling.", "", false, true, false}},
    {PauseRow::PadHandsOffModeSwitch,
     {"Hands-Off Mode Switch", "HANDS-OFF MODE SWITCH (OFF / A / R3)",
      "Hold Hands-Off and press A or R3 in a car to cycle transmission modes.",
      "Choose A to avoid conflicts with world markers, R3, or Off.", "", false, false, true}},
    {PauseRow::KeyShiftUp,
     {"Shift Up (Key)", "KEYBOARD / MOUSE SHIFT UP",
      "Keyboard or mouse button (including Mouse4 / Mouse5) to shift up a gear.",
      "Applies immediately and saves to NativeTransmission.ini.", "KEYBOARD & MOUSE", false, false, true}},
    {PauseRow::KeyShiftDown,
     {"Shift Down (Key)", "KEYBOARD / MOUSE SHIFT DOWN",
      "Keyboard or mouse button to shift down. Hold ~1.2s while stopped for Park (P).",
      "Applies immediately and saves to NativeTransmission.ini.", "", false, false, true}},
    {PauseRow::KeyPark,
     {"Park Toggle (Key)", "KEYBOARD PARK (P) TOGGLE",
      "Dedicated key to toggle Park (P) while stopped in Manual or Real Auto (default P, or Off).",
      "Press while stopped to park; press again or shift to leave Park.", "", false, false, true}},
    {PauseRow::KeyClutch,
     {"Clutch (Key)", "KEYBOARD CLUTCH", "Hold to disengage the clutch on keyboard (or set to Off).", "Applies live.",
      "", false, false, true}},
    {PauseRow::KeyToggle,
     {"Manual/Auto (Key)", "KEYBOARD MANUAL / AUTO TOGGLE",
      "Switches between Manual and Automatic mode on keyboard (or set to Off).", "Applies live.", "", false, false,
      true}},
    {PauseRow::KeyGauge,
     {"Gauge Cycle (Key)", "KEYBOARD GAUGE CYCLE", "Cycles the HUD gauge between Full, Gear-Only, and Off on keyboard.",
      "Applies live.", "", false, false, true}},
    {PauseRow::KbSoftThrottle,
     {"Keyboard Soft Throttle", "KEYBOARD SOFT / CRUISE THROTTLE",
      "Single W hold cruises at partial throttle like a gentle trigger press; double-tap W for 100% full gas.",
      "Applies in Manual and Real Auto without affecting Native Auto or controllers.", "", false, true, false}},
    {PauseRow::KbSoftThrottleCap,
     {"Soft Throttle Cap", "KEYBOARD SOFT THROTTLE CEILING",
      "Throttle percentage applied on a single W hold before double-tapping for full gas (20% to 85%).",
      "Default 45%. Double-tap and hold W anytime for instant 100% throttle.", "", true, false, false, true}},
    {PauseRow::PauseMenuEntry,
     {"Show Pause Menu Entry", "SHOW PAUSE MENU ENTRY",
      "Controls whether Native Transmission appears in the Pause Menu.",
      "If turned Off, set pause_menu = true in NativeTransmission.ini to restore.", "SYSTEM", false, true, false}},
    {PauseRow::CheckUpdates,
     {"Check for Updates", "CHECK FOR UPDATES",
      "One-shot startup check for newer NativeTransmission releases on GitHub.",
      "Never runs during gameplay; shows a single notice if an update is out.", "", false, true, false}},
    {PauseRow::WarnOutdatedVise,
     {"Warn Outdated VISE", "WARN OUTDATED VISE",
      "Alerts on startup if your installed VISE version is below the recommended pin.",
      "Keeps you informed when a VISE update unlocks new features or fixes.", "", false, true, false}},
    {PauseRow::DiagnosticLog,
     {"Diagnostic Logging", "DIAGNOSTIC LOGGING",
      "Writes live gearbox and sensor snapshots to vise.log twice a second.",
      "Leave Off for normal play; turn On when capturing a bug report.", "", false, true, false}},
    {PauseRow::Language,
     {"Language", "LANGUAGE", "Language for this Settings page. Auto follows the game's own language.",
      "Re-open this page after changing Language to apply it.", "LANGUAGE", false, false, true}},
    {PauseRow::ResetDefaults,
     {"Reset All to Defaults", "RESET ALL TO DEFAULTS",
      "Restores every Native Transmission setting to its recommended default.",
      "Press Accept to reset immediately and write NativeTransmission.ini.", "MAINTENANCE", false, false, false}},
};

}  // namespace

PauseRowMeta pause_row_meta(PauseRow row) {
    for (const auto& entry : kPauseRowMetaTable) {
        if (entry.row == row) return entry.meta;
    }
    return {"", "", "", "", "", false, false, false};
}

bool is_pixel_stepper_row(PauseRow row) {
    switch (row) {
        case PauseRow::PosCoreX:
        case PauseRow::PosCoreY:
        case PauseRow::PosSpeedX:
        case PauseRow::PosSpeedY:
        case PauseRow::PosSpeedUnitX:
        case PauseRow::PosSpeedUnitY:
        case PauseRow::PosShiftLightX:
        case PauseRow::PosShiftLightY:
        case PauseRow::PosPedalsX:
        case PauseRow::PosPedalsY:
        case PauseRow::PosBadgesX:
        case PauseRow::PosBadgesY:
        case PauseRow::PosTelemetryX:
        case PauseRow::PosTelemetryY:
        case PauseRow::PosBoostX:
        case PauseRow::PosBoostY:
        case PauseRow::PosFuelX:
        case PauseRow::PosFuelY:
        case PauseRow::PosSensorsX:
        case PauseRow::PosSensorsY:
        case PauseRow::PosDriftX:
        case PauseRow::PosDriftY:
        case PauseRow::PosGforceX:
        case PauseRow::PosGforceY:
        case PauseRow::PosDragX:
        case PauseRow::PosDragY:
            return true;
        default:
            return false;
    }
}

bool is_drivelab_deferred_row(PauseRow row) noexcept {
    return row == PauseRow::TyreHeat || row == PauseRow::RearWheelSteering || row == PauseRow::DriftAssist;
}

void PauseMenuState::load_from(const Config& c) {
    cfg = c;
}
void PauseMenuState::apply_to(Config& c) const {
    c = cfg;
}

void PauseMenuState::open_with(const Config& c) {
    load_from(c);
    open = true;
    hud_layout_mode = false;
    active_tab = 0;
    selected = 0;
    saved_hud_selected = 0;
    dirty = false;
    close_requested = false;
}

void PauseMenuState::close() {
    open = false;
    hud_layout_mode = false;
    close_requested = false;
}

namespace {

struct WidgetPosDescriptor {
    PauseRow mode_row;
    PauseRow x_row;
    PauseRow y_row;
    PauseRow scale_row;
    float Config::* x_member;
    float Config::* y_member;
    HudRect HudLayout::* rect_member;
    float pad;
};

constexpr WidgetPosDescriptor kWidgetPosTable[] = {
    {PauseRow::PosSpeedMode, PauseRow::PosSpeedX, PauseRow::PosSpeedY, PauseRow::PosSpeedScale, &Config::hud_speed_x,
     &Config::hud_speed_y, &HudLayout::speed, 10.0f},
    {PauseRow::PosSpeedUnitMode, PauseRow::PosSpeedUnitX, PauseRow::PosSpeedUnitY, PauseRow::PosSpeedUnitScale,
     &Config::hud_speed_unit_x, &Config::hud_speed_unit_y, &HudLayout::speed_unit, 10.0f},
    {PauseRow::PosShiftLightMode, PauseRow::PosShiftLightX, PauseRow::PosShiftLightY, PauseRow::PosShiftLightScale,
     &Config::hud_shift_light_x, &Config::hud_shift_light_y, &HudLayout::shift_light, 10.0f},
    {PauseRow::PosPedalsMode, PauseRow::PosPedalsX, PauseRow::PosPedalsY, PauseRow::PosPedalsScale,
     &Config::hud_pedals_x, &Config::hud_pedals_y, &HudLayout::pedals, 12.0f},
    {PauseRow::PosBadgesMode, PauseRow::PosBadgesX, PauseRow::PosBadgesY, PauseRow::PosBadgesScale,
     &Config::hud_badges_x, &Config::hud_badges_y, &HudLayout::badges, 8.0f},
    {PauseRow::PosTelemetryMode, PauseRow::PosTelemetryX, PauseRow::PosTelemetryY, PauseRow::HudWidgetScale,
     &Config::hud_telemetry_x, &Config::hud_telemetry_y, &HudLayout::telemetry_stack, 16.0f},
    {PauseRow::PosBoostMode, PauseRow::PosBoostX, PauseRow::PosBoostY, PauseRow::PosBoostScale, &Config::hud_boost_x,
     &Config::hud_boost_y, &HudLayout::boost, 16.0f},
    {PauseRow::PosFuelMode, PauseRow::PosFuelX, PauseRow::PosFuelY, PauseRow::PosFuelScale, &Config::hud_fuel_x,
     &Config::hud_fuel_y, &HudLayout::fuel, 16.0f},
    {PauseRow::PosSensorsMode, PauseRow::PosSensorsX, PauseRow::PosSensorsY, PauseRow::PosSensorsScale,
     &Config::hud_sensors_x, &Config::hud_sensors_y, &HudLayout::sensors, 16.0f},
    {PauseRow::PosDriftMode, PauseRow::PosDriftX, PauseRow::PosDriftY, PauseRow::PosDriftScale, &Config::hud_drift_x,
     &Config::hud_drift_y, &HudLayout::drift, 16.0f},
    {PauseRow::PosGforceMode, PauseRow::PosGforceX, PauseRow::PosGforceY, PauseRow::PosGforceScale,
     &Config::hud_gforce_x, &Config::hud_gforce_y, &HudLayout::gforce, 16.0f},
    {PauseRow::PosDragMode, PauseRow::PosDragX, PauseRow::PosDragY, PauseRow::PosDragScale, &Config::hud_drag_x,
     &Config::hud_drag_y, &HudLayout::drag, 16.0f},
    {PauseRow::PosGearOnlyMode, PauseRow::PosGearOnlyX, PauseRow::PosGearOnlyY, PauseRow::PosGearOnlyScale,
     &Config::hud_gear_only_x, &Config::hud_gear_only_y, &HudLayout::gear_only, 10.0f},
};

struct WidgetScaleDescriptor {
    PauseRow row;
    float Config::* member;
    std::string_view ini_key;
};

constexpr WidgetScaleDescriptor kWidgetScaleTable[] = {
    {PauseRow::PosCoreScale, &Config::hud_core_scale, "hud_core_scale"},
    {PauseRow::PosSpeedScale, &Config::hud_speed_scale, "hud_speed_scale"},
    {PauseRow::PosSpeedUnitScale, &Config::hud_speed_unit_scale, "hud_speed_unit_scale"},
    {PauseRow::PosShiftLightScale, &Config::hud_shift_light_scale, "hud_shift_light_scale"},
    {PauseRow::PosPedalsScale, &Config::hud_pedals_scale, "hud_pedals_scale"},
    {PauseRow::PosBadgesScale, &Config::hud_badges_scale, "hud_badges_scale"},
    {PauseRow::PosBoostScale, &Config::hud_boost_scale, "hud_boost_scale"},
    {PauseRow::PosFuelScale, &Config::hud_fuel_scale, "hud_fuel_scale"},
    {PauseRow::PosSensorsScale, &Config::hud_sensors_scale, "hud_sensors_scale"},
    {PauseRow::PosDriftScale, &Config::hud_drift_scale, "hud_drift_scale"},
    {PauseRow::PosGforceScale, &Config::hud_gforce_scale, "hud_gforce_scale"},
    {PauseRow::PosDragScale, &Config::hud_drag_scale, "hud_drag_scale"},
    {PauseRow::PosGearOnlyScale, &Config::hud_gear_only_scale, "hud_gear_only_scale"},
};

struct ToggleRowBinding {
    PauseRow row;
    bool Config::* member;
};

constexpr ToggleRowBinding kToggleRowBindings[] = {
    {PauseRow::RealAutoMode, &Config::real_auto_mode},
    {PauseRow::RequireClutchToShift, &Config::require_clutch_to_shift},
    {PauseRow::AutoDownshiftFirst, &Config::auto_downshift_first},
    {PauseRow::ReverseLockoutMoving, &Config::reverse_lockout_moving},
    {PauseRow::AutoParkServiceMenu, &Config::auto_park_service_menu},
    {PauseRow::RevRetention, &Config::rev_retention},
    {PauseRow::AutoFastShifts, &Config::auto_fast_shifts},
    {PauseRow::AutoTempManual, &Config::auto_temp_manual},
    {PauseRow::AutoHoldGear, &Config::auto_hold_gear},
    {PauseRow::AutoSportMode, &Config::auto_sport_mode},
    {PauseRow::TyreHeat, &Config::tyre_heat},
    {PauseRow::RearWheelSteering, &Config::rear_wheel_steering},
    {PauseRow::IdleCreep, &Config::idle_creep},
    {PauseRow::ShiftThrottleCut, &Config::shift_throttle_cut},
    {PauseRow::FastManualShifts, &Config::fast_manual_shifts},
    {PauseRow::EngineBrakingInAutoD, &Config::engine_braking_in_auto_d},
    {PauseRow::AutoBrakeLights, &Config::auto_brake_lights},
    {PauseRow::LaunchTurboSpool, &Config::launch_turbo_spool},
    {PauseRow::FreeRevAudio, &Config::free_rev_audio},
    {PauseRow::ExhaustOpenValvesManual, &Config::exhaust_open_valves_manual},
    {PauseRow::ExhaustOnStock, &Config::exhaust_on_stock},
    {PauseRow::ExhaustPops, &Config::exhaust_pops},
    {PauseRow::ExhaustPopIntervalRandom, &Config::exhaust_pop_interval_random},
    {PauseRow::OverrunBurble, &Config::overrun_burble},
    {PauseRow::PowerSlideProtection, &Config::power_slide_protection},
    {PauseRow::AutoClutchArmed, &Config::auto_clutch_when_armed},
    {PauseRow::AutoSwitchWeaponManual, &Config::auto_switch_weapon_manual},
    {PauseRow::AutoSwitchPhoneManual, &Config::auto_switch_phone_manual},
    {PauseRow::StallEngine, &Config::stall_engine},
    {PauseRow::EngineDamage, &Config::engine_damage},
    {PauseRow::JakeBrake, &Config::jake_brake},
    {PauseRow::PlaneThrottleHold, &Config::plane_throttle_hold},
    {PauseRow::KbSoftThrottle, &Config::kb_soft_throttle},
    {PauseRow::HudSpeedometer, &Config::hud_speedometer},
    {PauseRow::HudStatusBadges, &Config::hud_status_badges},
    {PauseRow::HudPassengerMode, &Config::hud_passenger_mode},
    {PauseRow::HudBoostGauge, &Config::hud_boost_gauge},
    {PauseRow::HudFuelGauge, &Config::hud_fuel_gauge},
    {PauseRow::HudEngineSensors, &Config::hud_engine_sensors},
    {PauseRow::HudShiftLight, &Config::hud_shift_light},
    {PauseRow::HudPedalBars, &Config::hud_pedal_bars},
    {PauseRow::HudGforceGlobe, &Config::hud_gforce_globe},
    {PauseRow::HudDriftTelemetry, &Config::hud_drift_telemetry},
    {PauseRow::HudDragTimers, &Config::hud_drag_timers},
    {PauseRow::PauseMenuEntry, &Config::pause_menu},
    {PauseRow::CheckUpdates, &Config::check_updates},
    {PauseRow::WarnOutdatedVise, &Config::warn_outdated_vise},
    {PauseRow::DiagnosticLog, &Config::log},
};

struct FloatSliderRowBinding {
    PauseRow row;
    float Config::* member;
    float step;
    float lo;
    float hi;
};

constexpr FloatSliderRowBinding kFloatSliderRows[] = {
    {PauseRow::ClutchBite, &Config::clutch_bite, 0.05f, 0.10f, 0.90f},
    {PauseRow::CreepStrength, &Config::creep_strength, 0.1f, 0.2f, 2.0f},
    {PauseRow::LaunchRpmPct, &Config::launch_rpm_pct, 0.05f, 0.30f, 0.90f},
    {PauseRow::ExhaustVolumeBoost, &Config::exhaust_volume_boost, 0.5f, 0.0f, 8.0f},
    {PauseRow::ExhaustPopMinRpm, &Config::exhaust_pop_min_rpm_pct, 0.05f, 0.30f, 0.95f},
    {PauseRow::ExhaustPopChance, &Config::exhaust_pop_chance, 0.05f, 0.10f, 1.00f},
    {PauseRow::BurbleIntensity, &Config::burble_intensity, 0.05f, 0.10f, 1.00f},
    {PauseRow::BurbleMinRpmPct, &Config::burble_min_rpm_pct, 0.05f, 0.20f, 0.85f},
    {PauseRow::BurbleMinSpeedMph, &Config::burble_min_speed_mph, 5.0f, 0.0f, 80.0f},
    {PauseRow::ExhaustFlameScale, &Config::exhaust_flame_scale, 0.05f, 0.25f, 2.00f},
    {PauseRow::EngineDamageScale, &Config::engine_damage_scale, 0.1f, 0.1f, 5.0f},
    {PauseRow::PlaneThrottlePreset, &Config::plane_throttle_preset, 0.05f, 0.20f, 0.90f},
    {PauseRow::KbSoftThrottleCap, &Config::kb_soft_throttle_cap, 0.05f, 0.20f, 0.85f},
    {PauseRow::HudSize, &Config::hud_size, 5.0f, 75.0f, 400.0f},
    {PauseRow::HudWidgetScale, &Config::hud_widget_scale, 0.05f, 0.75f, 2.00f},
    {PauseRow::HudFuelWarnPct, &Config::hud_fuel_warn_pct, 5.0f, 5.0f, 40.0f},
    {PauseRow::PosCoreScale, &Config::hud_core_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosSpeedScale, &Config::hud_speed_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosSpeedUnitScale, &Config::hud_speed_unit_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosShiftLightScale, &Config::hud_shift_light_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosPedalsScale, &Config::hud_pedals_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosBadgesScale, &Config::hud_badges_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosBoostScale, &Config::hud_boost_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosFuelScale, &Config::hud_fuel_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosSensorsScale, &Config::hud_sensors_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosDriftScale, &Config::hud_drift_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosGforceScale, &Config::hud_gforce_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosDragScale, &Config::hud_drag_scale, 0.05f, 0.50f, 2.50f},
    {PauseRow::PosGearOnlyScale, &Config::hud_gear_only_scale, 0.05f, 0.50f, 2.50f},
};

struct U32SliderRowBinding {
    PauseRow row;
    std::uint32_t Config::* member;
    int step;
    int lo;
    int hi;
};

constexpr U32SliderRowBinding kU32SliderRows[] = {
    {PauseRow::ShiftThrottleCutMs, &Config::shift_throttle_cut_ms, 10, 20, 500},
    {PauseRow::ExhaustPopIntervalMs, &Config::exhaust_pop_interval_ms, 10, 50, 300},
    {PauseRow::BurbleDurationMs, &Config::burble_duration_ms, 100, 200, 3000},
    {PauseRow::ExhaustFlameIntervalMs, &Config::exhaust_flame_interval_ms, 20, 100, 1200},
};

void append_hud_layout_rows(const Config& cfg, std::vector<PauseRow>& rows) {
    rows.push_back(PauseRow::PosCoreX);
    rows.push_back(PauseRow::PosCoreY);
    rows.push_back(PauseRow::PosCoreScale);
    for (const auto& w : kWidgetPosTable) {
        rows.push_back(w.mode_row);
        if (cfg.*(w.x_member) >= 0.0f && cfg.*(w.y_member) >= 0.0f) {
            rows.push_back(w.x_row);
            rows.push_back(w.y_row);
        }
        rows.push_back(w.scale_row);
    }
    rows.push_back(PauseRow::PosResetAll);
}

void append_transmission_rows(const Config& cfg, std::vector<PauseRow>& rows) {
    rows.insert(rows.end(), {PauseRow::StartManual, PauseRow::RealAutoMode, PauseRow::StartGear,
                             PauseRow::AutoParkServiceMenu, PauseRow::RequireClutchToShift, PauseRow::ClutchBite,
                             PauseRow::RevRetention, PauseRow::OverRevLimit, PauseRow::AutoDownshiftFirst,
                             PauseRow::ReverseLockoutMoving, PauseRow::AutoSportMode, PauseRow::AutoFastShifts,
                             PauseRow::AutoHoldGear, PauseRow::AutoTempManual, PauseRow::ShiftThrottleCut});
    if (cfg.shift_throttle_cut) rows.push_back(PauseRow::ShiftThrottleCutMs);
    rows.push_back(PauseRow::FastManualShifts);
    rows.push_back(PauseRow::IdleCreep);
    if (cfg.idle_creep) rows.push_back(PauseRow::CreepStrength);
    rows.push_back(PauseRow::EngineBraking);
    if (cfg.engine_braking != EngineBrakeMode::Off) rows.push_back(PauseRow::EngineBrakingInAutoD);
    rows.push_back(PauseRow::AutoBrakeLights);
}

void append_performance_rows(const Config& cfg, bool drivelab_detected, std::vector<PauseRow>& rows) {
    if (!drivelab_detected) rows.push_back(PauseRow::TyreHeat);
    rows.push_back(PauseRow::BrakeHeatFade);
    if (cfg.brake_heat_fade != BrakeFadeMode::Off) {
        rows.push_back(PauseRow::BrakeFadeFeedback);
    }
    if (!drivelab_detected) rows.push_back(PauseRow::RearWheelSteering);
    rows.push_back(PauseRow::LaunchControl);
    if (cfg.launch_control != LaunchMode::Off) {
        rows.push_back(PauseRow::LaunchTriggerRow);
        rows.push_back(PauseRow::LaunchRpmPct);
        rows.push_back(PauseRow::LaunchTurboSpool);
    }
    rows.push_back(PauseRow::RevLimiter);
    rows.push_back(PauseRow::FreeRevAudio);
}

void append_exhaust_rows(const Config& cfg, std::vector<PauseRow>& rows) {
    rows.insert(rows.end(), {PauseRow::ExhaustVolumeBoost, PauseRow::ExhaustOpenValvesManual, PauseRow::ExhaustDynamics,
                             PauseRow::ExhaustOnStock, PauseRow::ExhaustPops});
    if (cfg.exhaust_pops) {
        rows.push_back(PauseRow::ExhaustPopMin);
        rows.push_back(PauseRow::ExhaustPopMax);
        if (cfg.exhaust_pop_max > 1u) {
            if (!cfg.exhaust_pop_interval_random) rows.push_back(PauseRow::ExhaustPopIntervalMs);
            rows.push_back(PauseRow::ExhaustPopIntervalRandom);
            if (cfg.exhaust_pop_interval_random) {
                rows.push_back(PauseRow::ExhaustPopIntervalMinMs);
                rows.push_back(PauseRow::ExhaustPopIntervalMaxMs);
            }
        }
        rows.push_back(PauseRow::ExhaustPopMinRpm);
        rows.push_back(PauseRow::ExhaustPopChance);
    }
    rows.push_back(PauseRow::OverrunBurble);
    if (cfg.overrun_burble) {
        rows.insert(rows.end(), {PauseRow::BurbleMaxPops, PauseRow::BurbleIntensity, PauseRow::BurbleDurationMs,
                                 PauseRow::BurbleMinRpmPct, PauseRow::BurbleMinSpeedMph});
    }
    rows.push_back(PauseRow::ExhaustFlames);
    if (cfg.exhaust_flames != ExhaustFlameMode::Off) {
        rows.push_back(PauseRow::ExhaustFlameScale);
        rows.push_back(PauseRow::ExhaustFlameIntervalMs);
    }
    rows.push_back(PauseRow::ExhaustSmoke);
}

void append_hud_and_system_rows(PauseTab tab, const Config& cfg, std::vector<PauseRow>& rows) {
    if (tab == PauseTab::HudGauges) {
        rows.insert(rows.end(), {PauseRow::SpeedUnit, PauseRow::HudStartMode, PauseRow::HudThemeRow,
                                 PauseRow::HudAccentColorRow, PauseRow::HudNeedleColorRow, PauseRow::HudTextColorRow,
                                 PauseRow::HudFontRow, PauseRow::HudStatusBadges});
        if (cfg.hud_status_badges) {
            rows.push_back(PauseRow::HudBadgeStyleRow);
            rows.push_back(PauseRow::HudBadgeColorRow);
        }
        rows.insert(rows.end(), {PauseRow::HudSpeedometer, PauseRow::HudSize, PauseRow::HudWidgetScale,
                                 PauseRow::HudPassengerMode, PauseRow::HudBoostGauge, PauseRow::HudFuelGauge});
        if (cfg.hud_fuel_gauge) rows.push_back(PauseRow::HudFuelWarnPct);
        rows.push_back(PauseRow::HudEngineSensors);
        if (cfg.hud_engine_sensors) {
            rows.push_back(PauseRow::TempUnitRow);
            rows.push_back(PauseRow::PowerUnitRow);
        }
        rows.insert(rows.end(), {PauseRow::HudShiftLight, PauseRow::HudPedalBars, PauseRow::HudGforceGlobe,
                                 PauseRow::HudDriftTelemetry, PauseRow::HudDragTimers, PauseRow::HudEditPositions});
        return;
    }
    rows.push_back(PauseRow::InputModeRow);
    if (cfg.input != InputMode::Keyboard) {
        rows.insert(rows.end(), {PauseRow::PadShiftUp, PauseRow::PadShiftDown, PauseRow::PadClutch,
                                 PauseRow::PadHandsOff, PauseRow::PadGaugeToggle, PauseRow::PadHandsOffModeSwitch});
    }
    if (cfg.input != InputMode::Gamepad) {
        rows.insert(rows.end(), {PauseRow::KeyShiftUp, PauseRow::KeyShiftDown, PauseRow::KeyPark, PauseRow::KeyClutch,
                                 PauseRow::KeyToggle, PauseRow::KeyGauge, PauseRow::KbSoftThrottle});
        if (cfg.kb_soft_throttle) rows.push_back(PauseRow::KbSoftThrottleCap);
    }
    rows.insert(rows.end(), {PauseRow::PauseMenuEntry, PauseRow::CheckUpdates, PauseRow::WarnOutdatedVise,
                             PauseRow::DiagnosticLog, PauseRow::Language, PauseRow::ResetDefaults});
}

bool reset_binding_pause_row(Config& cfg, PauseRow row, const Config& def) {
    switch (row) {
        case PauseRow::PosCoreX:
            cfg.hud_x = def.hud_x;
            return true;
        case PauseRow::PosCoreY:
            cfg.hud_y = def.hud_y;
            return true;
        case PauseRow::InputModeRow:
            cfg.input = def.input;
            return true;
        case PauseRow::PadShiftUp:
            cfg.shift_up = def.shift_up;
            return true;
        case PauseRow::PadShiftDown:
            cfg.shift_down = def.shift_down;
            return true;
        case PauseRow::PadClutch:
            cfg.clutch = def.clutch;
            return true;
        case PauseRow::PadHandsOff:
            cfg.hands_off = def.hands_off;
            return true;
        case PauseRow::PadGaugeToggle:
            cfg.gauge_toggle = def.gauge_toggle;
            return true;
        case PauseRow::PadHandsOffModeSwitch:
            cfg.hands_off_mode_switch = def.hands_off_mode_switch;
            return true;
        case PauseRow::KeyShiftUp:
            cfg.keys.up = def.keys.up;
            return true;
        case PauseRow::KeyShiftDown:
            cfg.keys.down = def.keys.down;
            return true;
        case PauseRow::KeyPark:
            cfg.keys.park = def.keys.park;
            return true;
        case PauseRow::KeyClutch:
            cfg.keys.clutch = def.keys.clutch;
            return true;
        case PauseRow::KeyToggle:
            cfg.keys.toggle = def.keys.toggle;
            return true;
        case PauseRow::KeyGauge:
            cfg.keys.gauge = def.keys.gauge;
            return true;
        case PauseRow::Language:
            cfg.language = def.language;
            return true;
        default:
            return false;
    }
}

bool reset_table_pause_row(Config& cfg, PauseRow row, const Config& def) {
    for (const auto& t : kToggleRowBindings) {
        if (row == t.row) {
            cfg.*(t.member) = def.*(t.member);
            return true;
        }
    }
    for (const auto& s : kFloatSliderRows) {
        if (row == s.row) {
            cfg.*(s.member) = def.*(s.member);
            return true;
        }
    }
    for (const auto& u : kU32SliderRows) {
        if (row == u.row) {
            cfg.*(u.member) = def.*(u.member);
            return true;
        }
    }
    for (const auto& w : kWidgetPosTable) {
        if (row == w.mode_row || row == w.x_row || row == w.y_row) {
            cfg.*(w.x_member) = -1.0f;
            cfg.*(w.y_member) = -1.0f;
            return true;
        }
    }
    return reset_binding_pause_row(cfg, row, def);
}

bool reset_hud_style_pause_row(Config& cfg, PauseRow row, const Config& def) {
    switch (row) {
        case PauseRow::HudThemeRow:
            cfg.hud_theme = def.hud_theme;
            return true;
        case PauseRow::HudAccentColorRow:
            cfg.hud_accent_color = def.hud_accent_color;
            return true;
        case PauseRow::HudNeedleColorRow:
            cfg.hud_needle_color = def.hud_needle_color;
            return true;
        case PauseRow::HudTextColorRow:
            cfg.hud_text_color = def.hud_text_color;
            return true;
        case PauseRow::HudFontRow:
            cfg.hud_font = def.hud_font;
            return true;
        case PauseRow::HudBadgeStyleRow:
            cfg.hud_badge_style = def.hud_badge_style;
            return true;
        case PauseRow::HudBadgeColorRow:
            cfg.hud_badge_color = def.hud_badge_color;
            return true;
        default:
            return false;
    }
}

bool reset_single_pause_row(Config& cfg, PauseRow row) {
    const Config def{};
    if (reset_table_pause_row(cfg, row, def) || reset_hud_style_pause_row(cfg, row, def)) return true;
    switch (row) {
        case PauseRow::StartManual:
            cfg.start_mode = def.start_mode;
            cfg.start_manual = def.start_manual;
            return true;
        case PauseRow::StartGear:
            cfg.start_gear = def.start_gear;
            return true;
        case PauseRow::OverRevLimit:
            cfg.over_rev_limit = def.over_rev_limit;
            return true;
        case PauseRow::EngineBraking:
            cfg.engine_braking = def.engine_braking;
            return true;
        case PauseRow::BrakeHeatFade:
            cfg.brake_heat_fade = def.brake_heat_fade;
            return true;
        case PauseRow::BrakeFadeFeedback:
            cfg.brake_fade_feedback = def.brake_fade_feedback;
            return true;
        case PauseRow::LaunchControl:
            cfg.launch_control = def.launch_control;
            return true;
        case PauseRow::LaunchTriggerRow:
            cfg.launch_trigger = def.launch_trigger;
            return true;
        case PauseRow::RevLimiter:
            cfg.rev_limiter = def.rev_limiter;
            return true;
        case PauseRow::ExhaustPopMin:
            cfg.exhaust_pop_min = def.exhaust_pop_min;
            cfg.exhaust_pop_max = std::max(cfg.exhaust_pop_max, cfg.exhaust_pop_min);
            return true;
        case PauseRow::ExhaustPopMax:
            cfg.exhaust_pop_max = def.exhaust_pop_max;
            cfg.exhaust_pop_min = std::min(cfg.exhaust_pop_min, cfg.exhaust_pop_max);
            return true;
        case PauseRow::ExhaustPopIntervalMinMs:
            cfg.exhaust_pop_interval_min_ms = def.exhaust_pop_interval_min_ms;
            cfg.exhaust_pop_interval_max_ms =
                std::max(cfg.exhaust_pop_interval_max_ms, cfg.exhaust_pop_interval_min_ms);
            return true;
        case PauseRow::ExhaustPopIntervalMaxMs:
            cfg.exhaust_pop_interval_max_ms = def.exhaust_pop_interval_max_ms;
            cfg.exhaust_pop_interval_min_ms =
                std::min(cfg.exhaust_pop_interval_min_ms, cfg.exhaust_pop_interval_max_ms);
            return true;
        case PauseRow::BurbleMaxPops:
            cfg.burble_max_pops = def.burble_max_pops;
            return true;
        case PauseRow::ExhaustDynamics:
            cfg.exhaust_dynamics = def.exhaust_dynamics;
            return true;
        case PauseRow::ExhaustFlames:
            cfg.exhaust_flames = def.exhaust_flames;
            return true;
        case PauseRow::ExhaustSmoke:
            cfg.exhaust_smoke = def.exhaust_smoke;
            return true;
        case PauseRow::TcsMode:
            cfg.tcs_mode = def.tcs_mode;
            return true;
        case PauseRow::EscMode:
            cfg.esc_mode = def.esc_mode;
            return true;
        case PauseRow::AbsMode:
            cfg.abs_mode = def.abs_mode;
            return true;
        case PauseRow::DriftAssist:
            cfg.drift_assist = def.drift_assist;
            return true;
        case PauseRow::TriggerGripFeedback:
            cfg.trigger_grip_feedback = def.trigger_grip_feedback;
            return true;
        case PauseRow::RevLimiterVibration:
            cfg.rev_limiter_vibration = def.rev_limiter_vibration;
            return true;
        case PauseRow::TruckRangeSplitter:
            cfg.truck_range_splitter = def.truck_range_splitter;
            return true;
        case PauseRow::SpeedUnit:
            cfg.speed_unit = def.speed_unit;
            return true;
        case PauseRow::HudStartMode:
            cfg.hud_start_mode = def.hud_start_mode;
            return true;
        case PauseRow::TempUnitRow:
            cfg.temp_unit = def.temp_unit;
            return true;
        case PauseRow::PowerUnitRow:
            cfg.power_unit = def.power_unit;
            return true;
        default:
            return false;
    }
}

void step_hud_position_pct(float& pct, float dim, float box_sz, float pad, bool bottom_anchor, float step_px) {
    const float hi = std::max(pad, dim - box_sz - pad);
    float cur_px = bottom_anchor ? (pct * 0.01f * dim - box_sz) : (pct * 0.01f * dim);
    cur_px = clampf(std::round(cur_px) + step_px, pad, hi);
    pct = bottom_anchor ? clampf(((cur_px + box_sz) / dim) * 100.0f, 0.0f, 100.0f)
                        : clampf((cur_px / dim) * 100.0f, 0.0f, 100.0f);
}

HudLayout compute_current_hud_layout(const PauseMenuState& st, float vw, float vh) {
    return compute_hud_layout(vw, vh, st.cfg, st.cfg.hud_boost_gauge, st.cfg.hud_fuel_gauge, st.cfg.hud_engine_sensors,
                              st.cfg.hud_drift_telemetry, st.cfg.hud_gforce_globe, st.cfg.hud_drag_timers);
}

void toggle_widget_custom_mode(PauseMenuState& st, const WidgetPosDescriptor& w, float vw, float vh) {
    const HudLayout lay = compute_current_hud_layout(st, vw, vh);
    float& cx = st.cfg.*(w.x_member);
    float& cy = st.cfg.*(w.y_member);
    if (cx < 0.0f || cy < 0.0f) {
        const HudRect& cur = lay.*(w.rect_member);
        cx = clampf((cur.x / vw) * 100.0f, 0.0f, 100.0f);
        cy = clampf((cur.y / vh) * 100.0f, 0.0f, 100.0f);
    } else {
        cx = -1.0f;
        cy = -1.0f;
    }
    st.dirty = true;
}

void step_widget_custom_pos(PauseMenuState& st, const WidgetPosDescriptor& w, bool is_x, float vw, float vh,
                            float step_px) {
    const HudLayout lay = compute_current_hud_layout(st, vw, vh);
    const HudRect& r = lay.*(w.rect_member);
    if (is_x)
        step_hud_position_pct(st.cfg.*(w.x_member), vw, r.w, w.pad, false, step_px);
    else
        step_hud_position_pct(st.cfg.*(w.y_member), vh, r.h, w.pad, false, step_px);
    st.dirty = true;
}

void reset_all_hud_positions(PauseMenuState& st) {
    const Config def{};
    st.cfg.hud_x = def.hud_x;
    st.cfg.hud_y = def.hud_y;
    for (const auto& w : kWidgetPosTable) {
        st.cfg.*(w.x_member) = -1.0f;
        st.cfg.*(w.y_member) = -1.0f;
    }
    for (const auto& s : kWidgetScaleTable) {
        st.cfg.*(s.member) = def.*(s.member);
    }
    st.dirty = true;
}

bool apply_hud_layout_action(PauseMenuState& st, PauseRow row, int dir, bool lr, bool accept, bool fast) {
    const float vw = std::max(640.0f, st.view_w);
    const float vh = std::max(360.0f, st.view_h);
    const auto step_px = static_cast<float>(dir * (fast ? 50 : 10));
    if (row == PauseRow::PosCoreX || row == PauseRow::PosCoreY) {
        if (!lr) return true;
        const HudLayout lay = compute_current_hud_layout(st, vw, vh);
        if (row == PauseRow::PosCoreX)
            step_hud_position_pct(st.cfg.hud_x, vw, lay.core.w, 10.0f, false, step_px);
        else
            step_hud_position_pct(st.cfg.hud_y, vh, lay.core.h, 10.0f, true, step_px);
        st.dirty = true;
        return true;
    }
    if (row == PauseRow::PosResetAll) {
        if (accept) reset_all_hud_positions(st);
        return true;
    }
    for (const auto& w : kWidgetPosTable) {
        if (row == w.mode_row) {
            if (lr || accept) toggle_widget_custom_mode(st, w, vw, vh);
            return true;
        }
        if (row == w.x_row || row == w.y_row) {
            if (lr) step_widget_custom_pos(st, w, row == w.x_row, vw, vh, step_px);
            return true;
        }
    }
    return false;
}

bool apply_binding_action(Config& cfg, PauseRow row, int dir, bool lr, bool accept) {
    if (!lr && !accept) return false;
    switch (row) {
        case PauseRow::InputModeRow:
            cfg.input = cycle_enum(cfg.input, dir, 3);
            return true;
        case PauseRow::PadShiftUp:
            cfg.shift_up = cycle_pad_button(cfg.shift_up, dir, false, cfg.shift_down | cfg.hands_off);
            return true;
        case PauseRow::PadShiftDown:
            cfg.shift_down = cycle_pad_button(cfg.shift_down, dir, false, cfg.shift_up | cfg.hands_off);
            return true;
        case PauseRow::PadClutch:
            cfg.clutch = cycle_pad_button(cfg.clutch, dir, true, cfg.hands_off);
            return true;
        case PauseRow::PadHandsOff:
            cfg.hands_off = cycle_pad_button(cfg.hands_off, dir, true,
                                             cfg.shift_up | cfg.shift_down | cfg.clutch | cfg.gauge_toggle);
            return true;
        case PauseRow::PadGaugeToggle:
            cfg.gauge_toggle = (cfg.gauge_toggle != 0u) ? 0u : (cfg.hands_off == button::kB ? 0u : button::kB);
            return true;
        case PauseRow::PadHandsOffModeSwitch:
            cfg.hands_off_mode_switch =
                cycle_pad_from(kBindableModeSwitchPadButtons, cfg.hands_off_mode_switch, dir, true, cfg.hands_off);
            return true;
        case PauseRow::KeyShiftUp:
            cfg.keys.up =
                cycle_key_binding(cfg.keys.up, dir, false,
                                  {cfg.keys.down, cfg.keys.park, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
            return true;
        case PauseRow::KeyShiftDown:
            cfg.keys.down =
                cycle_key_binding(cfg.keys.down, dir, false,
                                  {cfg.keys.up, cfg.keys.park, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
            return true;
        case PauseRow::KeyPark:
            cfg.keys.park =
                cycle_key_binding(cfg.keys.park, dir, true,
                                  {cfg.keys.up, cfg.keys.down, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
            return true;
        case PauseRow::KeyClutch:
            cfg.keys.clutch =
                cycle_key_binding(cfg.keys.clutch, dir, true,
                                  {cfg.keys.up, cfg.keys.down, cfg.keys.park, cfg.keys.toggle, cfg.keys.gauge});
            return true;
        case PauseRow::KeyToggle:
            cfg.keys.toggle =
                cycle_key_binding(cfg.keys.toggle, dir, true,
                                  {cfg.keys.up, cfg.keys.down, cfg.keys.park, cfg.keys.clutch, cfg.keys.gauge});
            return true;
        case PauseRow::KeyGauge:
            cfg.keys.gauge =
                cycle_key_binding(cfg.keys.gauge, dir, true,
                                  {cfg.keys.up, cfg.keys.down, cfg.keys.park, cfg.keys.clutch, cfg.keys.toggle});
            return true;
        default:
            return false;
    }
}

bool apply_enum_action(Config& cfg, PauseRow row, int dir, bool lr, bool accept) {
    if (!lr && !accept) return false;
    switch (row) {
        case PauseRow::StartManual:
            cfg.start_mode = cycle_enum(cfg.start_mode, dir, 3);
            cfg.start_manual = (cfg.start_mode == StartMode::Manual);
            return true;
        case PauseRow::StartGear:
            cfg.start_gear = cycle_enum(cfg.start_gear, dir, 4);
            return true;
        case PauseRow::EngineBraking:
            cfg.engine_braking = cycle_enum(cfg.engine_braking, dir, 4);
            return true;
        case PauseRow::BrakeHeatFade:
            cfg.brake_heat_fade = cycle_enum(cfg.brake_heat_fade, dir, 4);
            return true;
        case PauseRow::BrakeFadeFeedback:
            cfg.brake_fade_feedback = cycle_enum(cfg.brake_fade_feedback, dir, 4);
            return true;
        case PauseRow::LaunchControl:
            cfg.launch_control = cycle_enum(cfg.launch_control, dir, 4);
            return true;
        case PauseRow::LaunchTriggerRow:
            cfg.launch_trigger = cycle_enum(cfg.launch_trigger, dir, 2);
            return true;
        case PauseRow::RevLimiter:
            cfg.rev_limiter = cycle_enum(cfg.rev_limiter, dir, 3);
            return true;
        case PauseRow::ExhaustDynamics:
            cfg.exhaust_dynamics = cycle_enum(cfg.exhaust_dynamics, dir, 4);
            return true;
        case PauseRow::ExhaustFlames:
            cfg.exhaust_flames = cycle_enum(cfg.exhaust_flames, dir, 3);
            return true;
        case PauseRow::ExhaustSmoke:
            cfg.exhaust_smoke = cycle_enum(cfg.exhaust_smoke, dir, 3);
            return true;
        case PauseRow::TcsMode:
            cfg.tcs_mode = cycle_enum(cfg.tcs_mode, dir, 3);
            return true;
        case PauseRow::EscMode:
            cfg.esc_mode = cycle_enum(cfg.esc_mode, dir, 3);
            return true;
        case PauseRow::AbsMode:
            cfg.abs_mode = cycle_enum(cfg.abs_mode, dir, 3);
            return true;
        case PauseRow::DriftAssist:
            cfg.drift_assist = cycle_enum(cfg.drift_assist, dir, 4);
            return true;
        case PauseRow::TriggerGripFeedback:
            cfg.trigger_grip_feedback = cycle_enum(cfg.trigger_grip_feedback, dir, 4);
            return true;
        case PauseRow::RevLimiterVibration:
            cfg.rev_limiter_vibration = cycle_enum(cfg.rev_limiter_vibration, dir, 4);
            return true;
        case PauseRow::TruckRangeSplitter:
            cfg.truck_range_splitter = cycle_enum(cfg.truck_range_splitter, dir, 3);
            return true;
        case PauseRow::SpeedUnit:
            cfg.speed_unit = (cfg.speed_unit == SpeedUnit::Mph) ? SpeedUnit::Kmh : SpeedUnit::Mph;
            return true;
        case PauseRow::HudStartMode:
            cfg.hud_start_mode = cycle_enum(cfg.hud_start_mode, dir, 3);
            return true;
        case PauseRow::HudThemeRow:
            cfg.hud_theme = cycle_enum(cfg.hud_theme, dir, 10);
            return true;
        case PauseRow::HudAccentColorRow:
            cfg.hud_accent_color = cycle_enum(cfg.hud_accent_color, dir, 8);
            return true;
        case PauseRow::HudNeedleColorRow:
            cfg.hud_needle_color = cycle_enum(cfg.hud_needle_color, dir, 8);
            return true;
        case PauseRow::HudTextColorRow:
            cfg.hud_text_color = cycle_enum(cfg.hud_text_color, dir, 8);
            return true;
        case PauseRow::HudFontRow:
            cfg.hud_font = cycle_enum(cfg.hud_font, dir, 5);
            return true;
        case PauseRow::HudBadgeStyleRow:
            cfg.hud_badge_style = cycle_enum(cfg.hud_badge_style, dir, 2);
            return true;
        case PauseRow::HudBadgeColorRow:
            cfg.hud_badge_color = cycle_enum(cfg.hud_badge_color, dir, 7);
            return true;
        case PauseRow::TempUnitRow:
            cfg.temp_unit = (cfg.temp_unit == TempUnit::Celsius) ? TempUnit::Fahrenheit : TempUnit::Celsius;
            return true;
        case PauseRow::PowerUnitRow:
            cfg.power_unit = (cfg.power_unit == PowerUnit::Imperial) ? PowerUnit::Metric : PowerUnit::Imperial;
            return true;
        case PauseRow::Language: {
            constexpr int kCount = static_cast<int>(kLangCount) + 1;
            const int next = (lang_to_list_index(cfg.language) + dir + kCount) % kCount;
            cfg.language = list_index_to_lang(next);
            return true;
        }
        default:
            return false;
    }
}

bool apply_numeric_row_action(Config& cfg, PauseRow row, int dir, int mult, bool lr, bool fast) {
    if (!lr) return false;
    const auto delta = static_cast<float>(dir * mult);
    for (const auto& s : kFloatSliderRows) {
        if (row == s.row) {
            cfg.*(s.member) = round_step(clampf(cfg.*(s.member) + delta * s.step, s.lo, s.hi), s.step);
            return true;
        }
    }
    for (const auto& u : kU32SliderRows) {
        if (row == u.row) {
            const int next = std::clamp(static_cast<int>(cfg.*(u.member)) + dir * u.step * mult, u.lo, u.hi);
            cfg.*(u.member) = static_cast<std::uint32_t>(next);
            return true;
        }
    }
    if (row == PauseRow::OverRevLimit) {
        cfg.over_rev_limit =
            slot_to_over_rev(std::clamp(over_rev_to_slot(cfg.over_rev_limit) + dir * mult, 0, kOverRevSteps));
        return true;
    }
    if (row == PauseRow::ExhaustPopMin) {
        cfg.exhaust_pop_min = static_cast<std::uint32_t>(std::clamp(static_cast<int>(cfg.exhaust_pop_min) + dir, 0, 6));
        cfg.exhaust_pop_max = std::max(cfg.exhaust_pop_max, cfg.exhaust_pop_min);
        return true;
    }
    if (row == PauseRow::ExhaustPopMax) {
        cfg.exhaust_pop_max = static_cast<std::uint32_t>(std::clamp(static_cast<int>(cfg.exhaust_pop_max) + dir, 1, 6));
        cfg.exhaust_pop_min = std::min(cfg.exhaust_pop_min, cfg.exhaust_pop_max);
        return true;
    }
    if (row == PauseRow::ExhaustPopIntervalMinMs) {
        const int next =
            std::clamp(static_cast<int>(cfg.exhaust_pop_interval_min_ms) + dir * (fast ? 30 : 10), 50, 300);
        cfg.exhaust_pop_interval_min_ms = static_cast<std::uint32_t>(next);
        cfg.exhaust_pop_interval_max_ms = std::max(cfg.exhaust_pop_interval_max_ms, cfg.exhaust_pop_interval_min_ms);
        return true;
    }
    if (row == PauseRow::ExhaustPopIntervalMaxMs) {
        const int next =
            std::clamp(static_cast<int>(cfg.exhaust_pop_interval_max_ms) + dir * (fast ? 30 : 10), 50, 300);
        cfg.exhaust_pop_interval_max_ms = static_cast<std::uint32_t>(next);
        cfg.exhaust_pop_interval_min_ms = std::min(cfg.exhaust_pop_interval_min_ms, cfg.exhaust_pop_interval_max_ms);
        return true;
    }
    if (row == PauseRow::BurbleMaxPops) {
        const int next = std::clamp(static_cast<int>(cfg.burble_max_pops) + dir * (fast ? 3 : 1), 1, 12);
        cfg.burble_max_pops = static_cast<std::uint32_t>(next);
        return true;
    }
    return false;
}

void reset_all_gameplay_defaults(Config& cfg) {
    // Preserve user key/button bindings & hud position while resetting gameplay/HUD defaults
    const auto saved_input = cfg.input;
    const auto saved_keys = cfg.keys;
    const auto saved_up = cfg.shift_up;
    const auto saved_down = cfg.shift_down;
    const auto saved_clutch = cfg.clutch;
    const auto saved_hands = cfg.hands_off;
    const auto saved_gtog = cfg.gauge_toggle;
    const auto saved_hx = cfg.hud_x;
    const auto saved_hy = cfg.hud_y;
    cfg = Config{};
    cfg.input = saved_input;
    cfg.keys = saved_keys;
    cfg.shift_up = saved_up;
    cfg.shift_down = saved_down;
    cfg.clutch = saved_clutch;
    cfg.hands_off = saved_hands;
    cfg.gauge_toggle = saved_gtog;
    cfg.hud_x = saved_hx;
    cfg.hud_y = saved_hy;
}

void apply_selected_row_edit(PauseMenuState& st, PauseRow row, PauseAction action) {
    if (action.kind == PauseActionKind::ResetRow) {
        if (reset_single_pause_row(st.cfg, row)) st.dirty = true;
        return;
    }
    const int dir = action.kind == PauseActionKind::Left ? -1 : 1;
    const bool lr = action.kind == PauseActionKind::Left || action.kind == PauseActionKind::Right;
    const bool accept = action.kind == PauseActionKind::Accept;
    const int mult = action.fast ? 5 : 1;

    if (row == PauseRow::HudEditPositions) {
        if (accept) {
            st.saved_hud_selected = st.selected;
            st.hud_layout_mode = true;
            st.selected = 0;
        }
        return;
    }
    if (row == PauseRow::ResetDefaults) {
        if (accept) {
            reset_all_gameplay_defaults(st.cfg);
            st.dirty = true;
        }
        return;
    }
    if (apply_hud_layout_action(st, row, dir, lr, accept, action.fast)) return;
    if (apply_numeric_row_action(st.cfg, row, dir, mult, lr, action.fast) ||
        apply_enum_action(st.cfg, row, dir, lr, accept) || apply_binding_action(st.cfg, row, dir, lr, accept)) {
        st.dirty = true;
        return;
    }
    if (!lr && !accept) return;
    for (const auto& t : kToggleRowBindings) {
        if (row == t.row) {
            st.cfg.*(t.member) = !(st.cfg.*(t.member));
            st.dirty = true;
            return;
        }
    }
}

bool apply_navigation_action(PauseMenuState& st, PauseActionKind kind) {
    if (kind == PauseActionKind::Back) {
        if (st.hud_layout_mode) {
            st.hud_layout_mode = false;
            st.selected = st.saved_hud_selected;
            const auto back_rows = st.visible_rows();
            if (!back_rows.empty() && st.selected >= back_rows.size()) st.selected = back_rows.size() - 1;
            return true;
        }
        st.close_requested = true;
        return true;
    }
    if (kind == PauseActionKind::HudPositions) {
        if (!st.hud_layout_mode && st.active_tab == static_cast<std::size_t>(PauseTab::HudGauges)) {
            st.saved_hud_selected = st.selected;
            st.hud_layout_mode = true;
            st.selected = 0;
        }
        return true;
    }
    if (kind == PauseActionKind::PrevTab || kind == PauseActionKind::NextTab) {
        if (!st.hud_layout_mode) {
            const std::size_t step = (kind == PauseActionKind::PrevTab) ? (kPauseTabCount - 1) : 1;
            st.active_tab = (st.active_tab + step) % kPauseTabCount;
            st.selected = 0;
        }
        return true;
    }
    return false;
}

}  // namespace

std::vector<PauseRow> PauseMenuState::visible_rows() const {
    std::vector<PauseRow> rows;
    rows.reserve(16);
    if (hud_layout_mode) {
        append_hud_layout_rows(cfg, rows);
        return rows;
    }
    const auto tab = static_cast<PauseTab>(active_tab);
    switch (tab) {
        case PauseTab::Transmission:
            append_transmission_rows(cfg, rows);
            break;
        case PauseTab::Performance:
            append_performance_rows(cfg, drivelab_detected, rows);
            break;
        case PauseTab::Exhaust:
            append_exhaust_rows(cfg, rows);
            break;
        case PauseTab::Assists:
            rows.insert(rows.end(), {PauseRow::TcsMode, PauseRow::EscMode, PauseRow::AbsMode});
            if (!drivelab_detected) rows.push_back(PauseRow::DriftAssist);
            rows.insert(rows.end(),
                        {PauseRow::TriggerGripFeedback, PauseRow::RevLimiterVibration, PauseRow::PowerSlideProtection,
                         PauseRow::AutoClutchArmed, PauseRow::AutoSwitchWeaponManual, PauseRow::AutoSwitchPhoneManual,
                         PauseRow::StallEngine, PauseRow::EngineDamage});
            if (cfg.engine_damage) rows.push_back(PauseRow::EngineDamageScale);
            rows.push_back(PauseRow::TruckRangeSplitter);
            rows.push_back(PauseRow::JakeBrake);
            rows.push_back(PauseRow::PlaneThrottleHold);
            if (cfg.plane_throttle_hold) rows.push_back(PauseRow::PlaneThrottlePreset);
            break;
        case PauseTab::HudGauges:
        case PauseTab::System:
            append_hud_and_system_rows(tab, cfg, rows);
            break;
    }
    return rows;
}

PauseRow PauseMenuState::current_row() const {
    const auto rows = visible_rows();
    if (rows.empty()) return PauseRow::StartManual;
    return rows[std::min(selected, rows.size() - 1)];
}

void PauseMenuState::select_tab(std::size_t tab_idx) {
    hud_layout_mode = false;
    active_tab = tab_idx % kPauseTabCount;
    selected = 0;
}

void PauseMenuState::apply(PauseAction action) {
    if (!open || apply_navigation_action(*this, action.kind)) return;

    const auto rows = visible_rows();
    if (rows.empty()) return;
    if (selected >= rows.size()) selected = rows.size() - 1;

    if (action.kind == PauseActionKind::Up || action.kind == PauseActionKind::Down) {
        const std::size_t step = (action.kind == PauseActionKind::Up) ? (rows.size() - 1) : 1;
        selected = (selected + step) % rows.size();
        return;
    }

    apply_selected_row_edit(*this, rows[selected], action);

    // Clamp selection if progressive disclosure collapsed rows below the current selection.
    const auto next_rows = visible_rows();
    if (!next_rows.empty() && selected >= next_rows.size()) {
        selected = next_rows.size() - 1;
    }
}

bool set_exhaust_slider_fraction(Config& cfg, PauseRow row, float f) {
    switch (row) {
        case PauseRow::ExhaustPopMin:
            cfg.exhaust_pop_min = static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(f * 6.0f)), 0, 6));
            cfg.exhaust_pop_max = std::max(cfg.exhaust_pop_max, cfg.exhaust_pop_min);
            return true;
        case PauseRow::ExhaustPopMax:
            cfg.exhaust_pop_max =
                static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(1.0f + f * 5.0f)), 1, 6));
            cfg.exhaust_pop_min = std::min(cfg.exhaust_pop_min, cfg.exhaust_pop_max);
            return true;
        case PauseRow::ExhaustPopIntervalMs:
            cfg.exhaust_pop_interval_ms = static_cast<std::uint32_t>(std::lround((50.0f + f * 250.0f) / 10.0f) * 10);
            return true;
        case PauseRow::ExhaustPopIntervalMinMs:
            cfg.exhaust_pop_interval_min_ms = static_cast<std::uint32_t>(
                std::clamp(static_cast<int>(std::lround((50.0f + f * 250.0f) / 10.0f) * 10), 50, 300));
            cfg.exhaust_pop_interval_max_ms =
                std::max(cfg.exhaust_pop_interval_max_ms, cfg.exhaust_pop_interval_min_ms);
            return true;
        case PauseRow::ExhaustPopIntervalMaxMs:
            cfg.exhaust_pop_interval_max_ms = static_cast<std::uint32_t>(
                std::clamp(static_cast<int>(std::lround((50.0f + f * 250.0f) / 10.0f) * 10), 50, 300));
            cfg.exhaust_pop_interval_min_ms =
                std::min(cfg.exhaust_pop_interval_min_ms, cfg.exhaust_pop_interval_max_ms);
            return true;
        case PauseRow::ExhaustPopMinRpm:
            cfg.exhaust_pop_min_rpm_pct = round_step(0.30f + f * 0.65f, 0.05f);
            return true;
        case PauseRow::ExhaustPopChance:
            cfg.exhaust_pop_chance = round_step(0.10f + f * 0.90f, 0.05f);
            return true;
        case PauseRow::BurbleMaxPops:
            cfg.burble_max_pops =
                static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(1.0f + f * 11.0f)), 1, 12));
            return true;
        case PauseRow::BurbleIntensity:
            cfg.burble_intensity = round_step(0.10f + f * 0.90f, 0.05f);
            return true;
        case PauseRow::BurbleDurationMs:
            cfg.burble_duration_ms = static_cast<std::uint32_t>(std::lround((200.0f + f * 2800.0f) / 100.0f) * 100);
            return true;
        case PauseRow::BurbleMinRpmPct:
            cfg.burble_min_rpm_pct = round_step(0.20f + f * 0.65f, 0.05f);
            return true;
        case PauseRow::BurbleMinSpeedMph:
            cfg.burble_min_speed_mph = round_step(f * 80.0f, 5.0f);
            return true;
        case PauseRow::ExhaustFlameScale:
            cfg.exhaust_flame_scale = round_step(0.25f + f * 1.75f, 0.05f);
            return true;
        case PauseRow::ExhaustFlameIntervalMs:
            cfg.exhaust_flame_interval_ms =
                static_cast<std::uint32_t>(std::lround((100.0f + f * 1100.0f) / 20.0f) * 20);
            return true;
        case PauseRow::ExhaustVolumeBoost:
            cfg.exhaust_volume_boost = round_step(f * 8.0f, 0.5f);
            return true;
        default:
            return false;
    }
}

void PauseMenuState::set_slider_fraction(PauseRow row, float frac) {
    const float f = clampf(frac, 0.0f, 1.0f);
    if (set_exhaust_slider_fraction(cfg, row, f)) {
        dirty = true;
        return;
    }
    switch (row) {
        case PauseRow::ClutchBite:
            cfg.clutch_bite = round_step(0.10f + f * 0.80f, 0.05f);
            dirty = true;
            break;
        case PauseRow::OverRevLimit:
            cfg.over_rev_limit = slot_to_over_rev(static_cast<int>(std::lround(f * kOverRevSteps)));
            dirty = true;
            break;
        case PauseRow::CreepStrength:
            cfg.creep_strength = round_step(0.2f + f * 1.8f, 0.1f);
            dirty = true;
            break;
        case PauseRow::ShiftThrottleCutMs:
            cfg.shift_throttle_cut_ms = static_cast<std::uint32_t>(std::lround((20.0f + f * 480.0f) / 10.0f) * 10);
            dirty = true;
            break;
        case PauseRow::LaunchRpmPct:
            cfg.launch_rpm_pct = round_step(0.30f + f * 0.60f, 0.05f);
            dirty = true;
            break;
        case PauseRow::EngineDamageScale:
            cfg.engine_damage_scale = round_step(0.1f + f * 4.9f, 0.1f);
            dirty = true;
            break;
        case PauseRow::PlaneThrottlePreset:
            cfg.plane_throttle_preset = round_step(0.20f + f * 0.70f, 0.05f);
            dirty = true;
            break;
        case PauseRow::KbSoftThrottleCap:
            cfg.kb_soft_throttle_cap = round_step(0.20f + f * 0.65f, 0.05f);
            dirty = true;
            break;
        case PauseRow::HudSize:
            cfg.hud_size = round_step(75.0f + f * 325.0f, 5.0f);
            dirty = true;
            break;
        case PauseRow::HudWidgetScale:
            cfg.hud_widget_scale = round_step(0.75f + f * 1.25f, 0.05f);
            dirty = true;
            break;
        case PauseRow::HudFuelWarnPct:
            cfg.hud_fuel_warn_pct = round_step(5.0f + f * 35.0f, 5.0f);
            dirty = true;
            break;
        default:
            for (const auto& s : kWidgetScaleTable) {
                if (row == s.row) {
                    cfg.*(s.member) = round_step(0.50f + f * 2.00f, 0.05f);
                    dirty = true;
                    break;
                }
            }
            break;
    }
}

float PauseMenuState::slider_fraction(PauseRow row) const {
    switch (row) {
        case PauseRow::ClutchBite:
            return clampf((cfg.clutch_bite - 0.10f) / 0.80f, 0.0f, 1.0f);
        case PauseRow::OverRevLimit:
            return static_cast<float>(over_rev_to_slot(cfg.over_rev_limit)) / static_cast<float>(kOverRevSteps);
        case PauseRow::CreepStrength:
            return clampf((cfg.creep_strength - 0.2f) / 1.8f, 0.0f, 1.0f);
        case PauseRow::ShiftThrottleCutMs:
            return clampf((static_cast<float>(cfg.shift_throttle_cut_ms) - 20.0f) / 480.0f, 0.0f, 1.0f);
        case PauseRow::LaunchRpmPct:
            return clampf((cfg.launch_rpm_pct - 0.30f) / 0.60f, 0.0f, 1.0f);
        case PauseRow::ExhaustVolumeBoost:
            return clampf(cfg.exhaust_volume_boost / 8.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopMin:
            return clampf(static_cast<float>(cfg.exhaust_pop_min) / 6.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopMax:
            return clampf((static_cast<float>(cfg.exhaust_pop_max) - 1.0f) / 5.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopIntervalMs:
            return clampf((static_cast<float>(cfg.exhaust_pop_interval_ms) - 50.0f) / 250.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopIntervalMinMs:
            return clampf((static_cast<float>(cfg.exhaust_pop_interval_min_ms) - 50.0f) / 250.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopIntervalMaxMs:
            return clampf((static_cast<float>(cfg.exhaust_pop_interval_max_ms) - 50.0f) / 250.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopMinRpm:
            return clampf((cfg.exhaust_pop_min_rpm_pct - 0.30f) / 0.65f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopChance:
            return clampf((cfg.exhaust_pop_chance - 0.10f) / 0.90f, 0.0f, 1.0f);
        case PauseRow::BurbleMaxPops:
            return clampf((static_cast<float>(cfg.burble_max_pops) - 1.0f) / 11.0f, 0.0f, 1.0f);
        case PauseRow::BurbleIntensity:
            return clampf((cfg.burble_intensity - 0.10f) / 0.90f, 0.0f, 1.0f);
        case PauseRow::BurbleDurationMs:
            return clampf((static_cast<float>(cfg.burble_duration_ms) - 200.0f) / 2800.0f, 0.0f, 1.0f);
        case PauseRow::BurbleMinRpmPct:
            return clampf((cfg.burble_min_rpm_pct - 0.20f) / 0.65f, 0.0f, 1.0f);
        case PauseRow::BurbleMinSpeedMph:
            return clampf(cfg.burble_min_speed_mph / 80.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlameScale:
            return clampf((cfg.exhaust_flame_scale - 0.25f) / 1.75f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlameIntervalMs:
            return clampf((static_cast<float>(cfg.exhaust_flame_interval_ms) - 100.0f) / 1100.0f, 0.0f, 1.0f);
        case PauseRow::EngineDamageScale:
            return clampf((cfg.engine_damage_scale - 0.1f) / 4.9f, 0.0f, 1.0f);
        case PauseRow::PlaneThrottlePreset:
            return clampf((cfg.plane_throttle_preset - 0.20f) / 0.70f, 0.0f, 1.0f);
        case PauseRow::KbSoftThrottleCap:
            return clampf((cfg.kb_soft_throttle_cap - 0.20f) / 0.65f, 0.0f, 1.0f);
        case PauseRow::HudSize:
            return clampf((cfg.hud_size - 75.0f) / 325.0f, 0.0f, 1.0f);
        case PauseRow::HudWidgetScale:
            return clampf((cfg.hud_widget_scale - 0.75f) / 1.25f, 0.0f, 1.0f);
        case PauseRow::HudFuelWarnPct:
            return clampf((cfg.hud_fuel_warn_pct - 5.0f) / 35.0f, 0.0f, 1.0f);
        default:
            for (const auto& s : kWidgetScaleTable) {
                if (row == s.row) return clampf((cfg.*(s.member) - 0.50f) / 2.00f, 0.0f, 1.0f);
            }
            return 0.0f;
    }
}

bool PauseMenuState::toggle_value(PauseRow row) const {
    if (row == PauseRow::StartManual) return cfg.start_manual;
    if (row == PauseRow::PadGaugeToggle) return cfg.gauge_toggle != 0u;
    for (const auto& b : kToggleRowBindings) {
        if (b.row == row) return cfg.*(b.member);
    }
    return false;
}

std::pair<std::size_t, std::size_t> widget_mode_selector_position(const Config& cfg, PauseRow row) {
    for (const auto& w : kWidgetPosTable) {
        if (row == w.mode_row) return {cfg.*(w.x_member) < 0.0f ? 1u : 2u, 2};
    }
    return {0, 0};
}

std::pair<std::size_t, std::size_t> PauseMenuState::selector_position(PauseRow row) const {
    if (const auto wpos = widget_mode_selector_position(cfg, row); wpos.second != 0) return wpos;
    switch (row) {
        case PauseRow::StartManual:
            return {static_cast<std::size_t>(cfg.start_mode) + 1, 3};
        case PauseRow::StartGear:
            return {static_cast<std::size_t>(cfg.start_gear) + 1, 4};
        case PauseRow::EngineBraking:
            return {static_cast<std::size_t>(cfg.engine_braking) + 1, 4};
        case PauseRow::BrakeHeatFade:
            return {static_cast<std::size_t>(cfg.brake_heat_fade) + 1, 4};
        case PauseRow::BrakeFadeFeedback:
            return {static_cast<std::size_t>(cfg.brake_fade_feedback) + 1, 4};
        case PauseRow::LaunchControl:
            return {static_cast<std::size_t>(cfg.launch_control) + 1, 4};
        case PauseRow::LaunchTriggerRow:
            return {static_cast<std::size_t>(cfg.launch_trigger) + 1, 2};
        case PauseRow::RevLimiter:
            return {static_cast<std::size_t>(cfg.rev_limiter) + 1, 3};
        case PauseRow::ExhaustDynamics:
            return {static_cast<std::size_t>(cfg.exhaust_dynamics) + 1, 4};
        case PauseRow::ExhaustFlames:
            return {static_cast<std::size_t>(cfg.exhaust_flames) + 1, 3};
        case PauseRow::ExhaustSmoke:
            return {static_cast<std::size_t>(cfg.exhaust_smoke) + 1, 3};
        case PauseRow::TcsMode:
            return {static_cast<std::size_t>(cfg.tcs_mode) + 1, 3};
        case PauseRow::EscMode:
            return {static_cast<std::size_t>(cfg.esc_mode) + 1, 3};
        case PauseRow::AbsMode:
            return {static_cast<std::size_t>(cfg.abs_mode) + 1, 3};
        case PauseRow::DriftAssist:
            return {static_cast<std::size_t>(cfg.drift_assist) + 1, 4};
        case PauseRow::TriggerGripFeedback:
            return {static_cast<std::size_t>(cfg.trigger_grip_feedback) + 1, 4};
        case PauseRow::RevLimiterVibration:
            return {static_cast<std::size_t>(cfg.rev_limiter_vibration) + 1, 4};
        case PauseRow::TruckRangeSplitter:
            return {static_cast<std::size_t>(cfg.truck_range_splitter) + 1, 3};
        case PauseRow::SpeedUnit:
            return {cfg.speed_unit == SpeedUnit::Mph ? 1u : 2u, 2};
        case PauseRow::TempUnitRow:
            return {cfg.temp_unit == TempUnit::Celsius ? 1u : 2u, 2};
        case PauseRow::PowerUnitRow:
            return {cfg.power_unit == PowerUnit::Imperial ? 1u : 2u, 2};
        case PauseRow::HudStartMode:
            return {static_cast<std::size_t>(cfg.hud_start_mode) + 1, 3};
        case PauseRow::HudThemeRow:
            return {static_cast<std::size_t>(cfg.hud_theme) + 1, 10};
        case PauseRow::HudAccentColorRow:
            return {static_cast<std::size_t>(cfg.hud_accent_color) + 1, 8};
        case PauseRow::HudNeedleColorRow:
            return {static_cast<std::size_t>(cfg.hud_needle_color) + 1, 8};
        case PauseRow::HudTextColorRow:
            return {static_cast<std::size_t>(cfg.hud_text_color) + 1, 8};
        case PauseRow::HudFontRow:
            return {static_cast<std::size_t>(cfg.hud_font) + 1, 5};
        case PauseRow::HudBadgeStyleRow:
            return {static_cast<std::size_t>(cfg.hud_badge_style) + 1, 2};
        case PauseRow::HudBadgeColorRow:
            return {static_cast<std::size_t>(cfg.hud_badge_color) + 1, 7};
        case PauseRow::InputModeRow:
            return {static_cast<std::size_t>(cfg.input) + 1, 3};
        case PauseRow::PadShiftUp:
            return pad_button_pos(cfg.shift_up, false, cfg.shift_down | cfg.hands_off);
        case PauseRow::PadShiftDown:
            return pad_button_pos(cfg.shift_down, false, cfg.shift_up | cfg.hands_off);
        case PauseRow::PadClutch:
            return pad_button_pos(cfg.clutch, true, cfg.hands_off);
        case PauseRow::PadHandsOff:
            return pad_button_pos(
                cfg.hands_off, true,
                cfg.shift_up | cfg.shift_down | cfg.clutch | cfg.gauge_toggle | cfg.hands_off_mode_switch);
        case PauseRow::PadHandsOffModeSwitch:
            return pad_pos_from(kBindableModeSwitchPadButtons, cfg.hands_off_mode_switch, true, cfg.hands_off);
        case PauseRow::KeyShiftUp:
            return key_binding_pos(cfg.keys.up, false,
                                   {cfg.keys.down, cfg.keys.park, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
        case PauseRow::KeyShiftDown:
            return key_binding_pos(cfg.keys.down, false,
                                   {cfg.keys.up, cfg.keys.park, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
        case PauseRow::KeyPark:
            return key_binding_pos(cfg.keys.park, true,
                                   {cfg.keys.up, cfg.keys.down, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
        case PauseRow::KeyClutch:
            return key_binding_pos(cfg.keys.clutch, true,
                                   {cfg.keys.up, cfg.keys.down, cfg.keys.park, cfg.keys.toggle, cfg.keys.gauge});
        case PauseRow::KeyToggle:
            return key_binding_pos(cfg.keys.toggle, true,
                                   {cfg.keys.up, cfg.keys.down, cfg.keys.park, cfg.keys.clutch, cfg.keys.gauge});
        case PauseRow::KeyGauge:
            return key_binding_pos(cfg.keys.gauge, true,
                                   {cfg.keys.up, cfg.keys.down, cfg.keys.park, cfg.keys.clutch, cfg.keys.toggle});
        case PauseRow::Language:
            return {static_cast<std::size_t>(lang_to_list_index(cfg.language)) + 1u, kLangCount + 1u};
        default:
            return {0, 0};
    }
}

bool PauseMenuState::is_pad_binding_row(PauseRow row) {
    return row == PauseRow::PadShiftUp || row == PauseRow::PadShiftDown || row == PauseRow::PadClutch ||
           row == PauseRow::PadHandsOff || row == PauseRow::PadHandsOffModeSwitch;
}

std::uint32_t PauseMenuState::pad_binding_button(PauseRow row) const {
    switch (row) {
        case PauseRow::PadShiftUp:
            return cfg.shift_up;
        case PauseRow::PadShiftDown:
            return cfg.shift_down;
        case PauseRow::PadClutch:
            return cfg.clutch;
        case PauseRow::PadHandsOff:
            return cfg.hands_off;
        case PauseRow::PadHandsOffModeSwitch:
            return cfg.hands_off_mode_switch;
        default:
            return 0u;
    }
}

bool PauseMenuState::is_key_binding_row(PauseRow row) {
    return row == PauseRow::KeyShiftUp || row == PauseRow::KeyShiftDown || row == PauseRow::KeyPark ||
           row == PauseRow::KeyClutch || row == PauseRow::KeyToggle || row == PauseRow::KeyGauge;
}

std::uint8_t PauseMenuState::key_binding_vk(PauseRow row) const {
    switch (row) {
        case PauseRow::KeyShiftUp:
            return cfg.keys.up;
        case PauseRow::KeyShiftDown:
            return cfg.keys.down;
        case PauseRow::KeyPark:
            return cfg.keys.park;
        case PauseRow::KeyClutch:
            return cfg.keys.clutch;
        case PauseRow::KeyToggle:
            return cfg.keys.toggle;
        case PauseRow::KeyGauge:
            return cfg.keys.gauge;
        default:
            return 0u;
    }
}

namespace {

std::optional<std::string> format_hud_pos_label(const PauseMenuState& st, PauseRow row, bool is_gamepad) {
    if (row == PauseRow::PosCoreX) {
        const float vw = std::max(640.0f, st.view_w);
        return std::to_string(static_cast<int>(std::lround(st.cfg.hud_x * 0.01f * vw))) + " px";
    }
    if (row == PauseRow::PosCoreY) {
        const float vh = std::max(360.0f, st.view_h);
        const float unit = st.cfg.hud_size * (vh / 1080.0f);
        const int py = std::max(0, static_cast<int>(std::lround(st.cfg.hud_y * 0.01f * vh - unit)));
        return std::to_string(py) + " px";
    }
    if (row == PauseRow::PosResetAll) return is_gamepad ? "Press A" : "Enter";
    for (const auto& w : kWidgetPosTable) {
        if (row == w.mode_row) return (st.cfg.*(w.x_member) < 0.0f) ? "Auto" : "Custom";
        if (row == w.x_row) {
            return std::to_string(
                       static_cast<int>(std::lround(st.cfg.*(w.x_member) * 0.01f * std::max(640.0f, st.view_w)))) +
                   " px";
        }
        if (row == w.y_row) {
            return std::to_string(
                       static_cast<int>(std::lround(st.cfg.*(w.y_member) * 0.01f * std::max(360.0f, st.view_h)))) +
                   " px";
        }
    }
    for (const auto& s : kWidgetScaleTable) {
        if (row == s.row) return fmt_fixed2(st.cfg.*(s.member)) + "x";
    }
    return std::nullopt;
}

std::optional<std::string> format_exhaust_label(const Config& cfg, PauseRow row) {
    switch (row) {
        case PauseRow::ExhaustPopMin:
            return std::to_string(cfg.exhaust_pop_min);
        case PauseRow::ExhaustPopMax:
            return std::to_string(cfg.exhaust_pop_max);
        case PauseRow::ExhaustPopIntervalMs:
            return std::to_string(cfg.exhaust_pop_interval_ms) + " ms";
        case PauseRow::ExhaustPopIntervalMinMs:
            return std::to_string(cfg.exhaust_pop_interval_min_ms) + " ms";
        case PauseRow::ExhaustPopIntervalMaxMs:
            return std::to_string(cfg.exhaust_pop_interval_max_ms) + " ms";
        case PauseRow::ExhaustPopMinRpm:
            return fmt_pct(cfg.exhaust_pop_min_rpm_pct);
        case PauseRow::ExhaustPopChance:
            return fmt_pct(cfg.exhaust_pop_chance);
        case PauseRow::BurbleMaxPops:
            return std::to_string(cfg.burble_max_pops);
        case PauseRow::BurbleIntensity:
            return fmt_pct(cfg.burble_intensity);
        case PauseRow::BurbleDurationMs:
            return std::to_string(cfg.burble_duration_ms) + " ms";
        case PauseRow::BurbleMinRpmPct:
            return fmt_pct(cfg.burble_min_rpm_pct);
        case PauseRow::BurbleMinSpeedMph:
            return std::to_string(static_cast<int>(std::lround(cfg.burble_min_speed_mph))) + " mph";
        case PauseRow::ExhaustDynamics:
            switch (cfg.exhaust_dynamics) {
                case ExhaustReverbMode::Off:
                    return "Off";
                case ExhaustReverbMode::Subtle:
                    return "Subtle";
                case ExhaustReverbMode::Realistic:
                    return "Realistic";
                case ExhaustReverbMode::Loud:
                    return "Loud";
            }
            return "Subtle";
        case PauseRow::ExhaustFlames:
            return cfg.exhaust_flames == ExhaustFlameMode::Off
                       ? "Off"
                       : (cfg.exhaust_flames == ExhaustFlameMode::Quickshift ? "Quickshift" : "Backfire");
        case PauseRow::ExhaustFlameScale:
            return fmt_pct(cfg.exhaust_flame_scale);
        case PauseRow::ExhaustFlameIntervalMs:
            return std::to_string(cfg.exhaust_flame_interval_ms) + " ms";
        case PauseRow::ExhaustSmoke:
            return cfg.exhaust_smoke == ExhaustSmokeMode::Off
                       ? "Off"
                       : (cfg.exhaust_smoke == ExhaustSmokeMode::FreeRev ? "Free Rev" : "Under Load");
        default:
            return std::nullopt;
    }
}

const char* start_mode_label(StartMode m) {
    if (m == StartMode::NativeAuto) return "Native Auto";
    return m == StartMode::RealAuto ? "Real Auto" : "Manual";
}

const char* start_gear_label(StartGear g) {
    if (g == StartGear::First) return "1st";
    if (g == StartGear::Neutral) return "Neutral";
    return g == StartGear::Park ? "Park" : "Sport (S)";
}

const char* engine_brake_label(EngineBrakeMode m) {
    if (m == EngineBrakeMode::Off) return "Off";
    if (m == EngineBrakeMode::Subtle) return "Subtle";
    return m == EngineBrakeMode::Realistic ? "Realistic" : "Strong";
}

const char* engine_brake_ini_value(EngineBrakeMode m) noexcept {
    static constexpr std::array<const char*, 4> kVals = {"off", "subtle", "realistic", "strong"};
    const auto idx = static_cast<std::size_t>(m);
    return idx < kVals.size() ? kVals[idx] : "off";
}

const char* brake_fade_label(BrakeFadeMode m) noexcept {
    static constexpr std::array<const char*, 4> kLabels = {"Off", "Carbon Ceramic", "Cast Iron", "Heavy Heat Soak"};
    const auto idx = static_cast<std::size_t>(m);
    return idx < kLabels.size() ? kLabels[idx] : "Off";
}

const char* brake_fade_ini_value(BrakeFadeMode m) noexcept {
    static constexpr std::array<const char*, 4> kVals = {"off", "carbon_ceramic", "cast_iron", "heavy_heat_soak"};
    const auto idx = static_cast<std::size_t>(m);
    return idx < kVals.size() ? kVals[idx] : "off";
}

const char* brake_fade_fb_label(BrakeFadeFeedbackMode m) noexcept {
    static constexpr std::array<const char*, 4> kLabels = {"Off", "3-Burst Alert", "Slow Pulse", "Timed Pulse"};
    const auto idx = static_cast<std::size_t>(m);
    return idx < kLabels.size() ? kLabels[idx] : "Slow Pulse";
}

const char* brake_fade_fb_ini_value(BrakeFadeFeedbackMode m) noexcept {
    static constexpr std::array<const char*, 4> kVals = {"off", "three_burst", "slow_pulse", "timed_pulse"};
    const auto idx = static_cast<std::size_t>(m);
    return idx < kVals.size() ? kVals[idx] : "slow_pulse";
}

const char* launch_mode_label(LaunchMode m) {
    switch (m) {
        case LaunchMode::Classic:
            return "Classic";
        case LaunchMode::Sport:
            return "Sport";
        case LaunchMode::Aggressive:
            return "Aggressive";
        case LaunchMode::Off:
        default:
            return "Off";
    }
}

const char* rev_limiter_label(RevLimiterMode m) {
    if (m == RevLimiterMode::Stock) return "Stock";
    return m == RevLimiterMode::Soft ? "Soft" : "Hard Cut";
}

const char* assist_label(AssistLevel a) {
    if (a == AssistLevel::Off) return "Off";
    return a == AssistLevel::Sport ? "Sport" : "Full";
}

const char* drift_assist_label(DriftAssistLevel d) {
    if (d == DriftAssistLevel::Off) return "Off";
    if (d == DriftAssistLevel::Light) return "Light";
    return d == DriftAssistLevel::Balanced ? "Balanced" : "Strong";
}

const char* trigger_feedback_label(TriggerFeedbackMode m) {
    if (m == TriggerFeedbackMode::Off) return "Off";
    if (m == TriggerFeedbackMode::Subtle) return "Subtle";
    return m == TriggerFeedbackMode::Realistic ? "Realistic" : "Strong";
}

const char* truck_mode_label(TruckMode m) {
    if (m == TruckMode::Off) return "Off";
    return m == TruckMode::Auto ? "Auto" : "Always";
}

const char* gauge_start_label(GaugeMode m) {
    if (m == GaugeMode::Full) return "Verbose";
    return m == GaugeMode::GearOnly ? "Minimal" : "Off";
}

std::optional<std::string> format_drivetrain_label(const Config& cfg, PauseRow row) {
    if (auto ex = format_exhaust_label(cfg, row)) return ex;
    switch (row) {
        case PauseRow::StartManual:
            return start_mode_label(cfg.start_mode);
        case PauseRow::StartGear:
            return start_gear_label(cfg.start_gear);
        case PauseRow::ClutchBite:
            return fmt_pct(cfg.clutch_bite);
        case PauseRow::OverRevLimit:
            return cfg.over_rev_limit <= 0.0f ? "Off" : (fmt_fixed2(cfg.over_rev_limit) + "x");
        case PauseRow::CreepStrength:
            return fmt_fixed1(cfg.creep_strength) + "x";
        case PauseRow::ShiftThrottleCutMs:
            return std::to_string(cfg.shift_throttle_cut_ms) + " ms";
        case PauseRow::EngineBraking:
            return engine_brake_label(cfg.engine_braking);
        case PauseRow::BrakeHeatFade:
            return brake_fade_label(cfg.brake_heat_fade);
        case PauseRow::BrakeFadeFeedback:
            return brake_fade_fb_label(cfg.brake_fade_feedback);
        case PauseRow::LaunchControl:
            return launch_mode_label(cfg.launch_control);
        case PauseRow::LaunchTriggerRow:
            return cfg.launch_trigger == LaunchTrigger::HandbrakeGas ? "A + RT" : "LT + RT";
        case PauseRow::LaunchRpmPct:
            return fmt_pct(cfg.launch_rpm_pct);
        case PauseRow::ExhaustVolumeBoost:
            return cfg.exhaust_volume_boost <= 0.05f ? "Off" : ("+" + fmt_fixed1(cfg.exhaust_volume_boost) + " dB");
        case PauseRow::RevLimiter:
            return rev_limiter_label(cfg.rev_limiter);
        default:
            return std::nullopt;
    }
}

std::optional<std::string> format_binding_label(const Config& cfg, PauseRow row, std::uint8_t gamepad_kind) {
    switch (row) {
        case PauseRow::InputModeRow:
            return cfg.input == InputMode::Auto ? "Auto" : (cfg.input == InputMode::Gamepad ? "Gamepad" : "Keyboard");
        case PauseRow::PadShiftUp:
            return format_pad_button_for_kind(cfg.shift_up, gamepad_kind);
        case PauseRow::PadShiftDown:
            return format_pad_button_for_kind(cfg.shift_down, gamepad_kind);
        case PauseRow::PadClutch:
            return format_pad_button_for_kind(cfg.clutch, gamepad_kind);
        case PauseRow::PadHandsOff:
            return format_pad_button_for_kind(cfg.hands_off, gamepad_kind);
        case PauseRow::PadGaugeToggle:
            return cfg.gauge_toggle != 0u ? "On" : "Off";
        case PauseRow::PadHandsOffModeSwitch:
            return format_pad_button_for_kind(cfg.hands_off_mode_switch, gamepad_kind);
        case PauseRow::KeyShiftUp:
            return cfg.keys.up ? key_name(cfg.keys.up) : "Off";
        case PauseRow::KeyShiftDown:
            return cfg.keys.down ? key_name(cfg.keys.down) : "Off";
        case PauseRow::KeyPark:
            return cfg.keys.park ? key_name(cfg.keys.park) : "Off";
        case PauseRow::KeyClutch:
            return cfg.keys.clutch ? key_name(cfg.keys.clutch) : "Off";
        case PauseRow::KeyToggle:
            return cfg.keys.toggle ? key_name(cfg.keys.toggle) : "Off";
        case PauseRow::KeyGauge:
            return cfg.keys.gauge ? key_name(cfg.keys.gauge) : "Off";
        default:
            return std::nullopt;
    }
}

std::optional<std::string> format_hud_style_label(const Config& cfg, PauseRow row) {
    static constexpr const char* kThemes[10] = {"Classic", "Modern", "Minimal", "Sport", "Retro",
                                                "Tach",    "Cyber",  "Horizon", "Rally", "Ring"};
    static constexpr const char* kCols[8] = {"Pink", "White", "Cyan", "Red", "Amber", "Green", "Blue", "Purple"};
    static constexpr const char* kFonts[5] = {"Classic", "Modern", "Digital", "Bold", "Custom"};
    static constexpr const char* kBCols[7] = {"Match Accent", "Pink", "White", "Cyan", "Amber", "Red", "Green"};
    switch (row) {
        case PauseRow::HudThemeRow:
            return kThemes[std::min<std::size_t>(static_cast<std::size_t>(cfg.hud_theme), 9u)];
        case PauseRow::HudAccentColorRow:
            return kCols[std::min<std::size_t>(static_cast<std::size_t>(cfg.hud_accent_color), 7u)];
        case PauseRow::HudNeedleColorRow:
            return kCols[std::min<std::size_t>(static_cast<std::size_t>(cfg.hud_needle_color), 7u)];
        case PauseRow::HudTextColorRow:
            return kCols[std::min<std::size_t>(static_cast<std::size_t>(cfg.hud_text_color), 7u)];
        case PauseRow::HudFontRow:
            return kFonts[std::min<std::size_t>(static_cast<std::size_t>(cfg.hud_font), 4u)];
        case PauseRow::HudBadgeStyleRow:
            return cfg.hud_badge_style == HudBadgeStyle::Pills ? "Pills" : "Text";
        case PauseRow::HudBadgeColorRow:
            return kBCols[std::min<std::size_t>(static_cast<std::size_t>(cfg.hud_badge_color), 6u)];
        default:
            return std::nullopt;
    }
}

std::string format_system_label(const Config& cfg, PauseRow row, bool is_gamepad, std::uint8_t gamepad_kind) {
    if (auto bind = format_binding_label(cfg, row, gamepad_kind)) return std::move(*bind);
    if (auto hud_lbl = format_hud_style_label(cfg, row)) return std::move(*hud_lbl);
    switch (row) {
        case PauseRow::TcsMode:
            return assist_label(cfg.tcs_mode);
        case PauseRow::EscMode:
            return assist_label(cfg.esc_mode);
        case PauseRow::AbsMode:
            return assist_label(cfg.abs_mode);
        case PauseRow::DriftAssist:
            return drift_assist_label(cfg.drift_assist);
        case PauseRow::TriggerGripFeedback:
            return trigger_feedback_label(cfg.trigger_grip_feedback);
        case PauseRow::RevLimiterVibration:
            return trigger_feedback_label(cfg.rev_limiter_vibration);
        case PauseRow::EngineDamageScale:
            return fmt_fixed1(cfg.engine_damage_scale) + "x";
        case PauseRow::PlaneThrottlePreset:
            return fmt_pct(cfg.plane_throttle_preset);
        case PauseRow::KbSoftThrottleCap:
            return fmt_pct(cfg.kb_soft_throttle_cap);
        case PauseRow::TruckRangeSplitter:
            return truck_mode_label(cfg.truck_range_splitter);
        case PauseRow::SpeedUnit:
            return cfg.speed_unit == SpeedUnit::Mph ? "MPH" : "KM/H";
        case PauseRow::TempUnitRow:
            return cfg.temp_unit == TempUnit::Celsius ? "Celsius (\xC2\xB0"
                                                        "C)"
                                                      : "Fahrenheit (\xC2\xB0"
                                                        "F)";
        case PauseRow::PowerUnitRow:
            return cfg.power_unit == PowerUnit::Imperial ? "HP & lb-ft" : "BHP & Nm";
        case PauseRow::HudStartMode:
            return gauge_start_label(cfg.hud_start_mode);
        case PauseRow::HudSize:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_size))) + " px";
        case PauseRow::HudWidgetScale:
            return fmt_fixed2(cfg.hud_widget_scale) + "x";
        case PauseRow::HudFuelWarnPct:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_fuel_warn_pct))) + "%";
        case PauseRow::HudEditPositions:
            return is_gamepad ? "Press X / A" : "Enter";
        case PauseRow::Language: {
            const auto idx = static_cast<std::size_t>(lang_to_list_index(cfg.language));
            return idx == 0u ? "Auto" : std::string(kLanguageAutonyms[idx - 1u]);
        }
        case PauseRow::ResetDefaults:
            return is_gamepad ? "Press A" : "Enter";
        default:
            return "";
    }
}

std::string ini_bool(bool b) {
    return b ? "true" : "false";
}

std::string ini_pos(float v) {
    return v < 0.0f ? "auto" : fmt_fixed1(v);
}

std::string ini_assist(AssistLevel a) {
    return a == AssistLevel::Off ? "off" : (a == AssistLevel::Sport ? "sport" : "full");
}

std::string ini_drift_assist(DriftAssistLevel d) {
    if (d == DriftAssistLevel::Off) return "off";
    if (d == DriftAssistLevel::Light) return "light";
    return d == DriftAssistLevel::Balanced ? "balanced" : "strong";
}

std::string ini_trigger_feedback(TriggerFeedbackMode m) {
    if (m == TriggerFeedbackMode::Off) return "off";
    if (m == TriggerFeedbackMode::Subtle) return "subtle";
    return m == TriggerFeedbackMode::Realistic ? "realistic" : "strong";
}

std::string ini_launch(LaunchMode m) {
    switch (m) {
        case LaunchMode::Off:
            return "off";
        case LaunchMode::Classic:
            return "classic";
        case LaunchMode::Sport:
            return "sport";
        case LaunchMode::Aggressive:
            return "aggressive";
    }
    return "off";
}

void append_core_ini_updates(const Config& c, std::vector<std::pair<std::string_view, std::string>>& u) {
    const StartMode eff = (c.start_manual && c.start_mode == StartMode::NativeAuto) ? StartMode::Manual : c.start_mode;
    u.emplace_back("start_mode", eff == StartMode::NativeAuto ? "native_auto"
                                                              : (eff == StartMode::RealAuto ? "real_auto" : "manual"));
    u.emplace_back("real_auto_mode", ini_bool(c.real_auto_mode));
    u.emplace_back("auto_downshift_first", ini_bool(c.auto_downshift_first));
    u.emplace_back("reverse_lockout_moving", ini_bool(c.reverse_lockout_moving));
    u.emplace_back("auto_park_service_menu", ini_bool(c.auto_park_service_menu));
    u.emplace_back(
        "start_gear",
        c.start_gear == StartGear::First
            ? "first"
            : (c.start_gear == StartGear::Neutral ? "neutral" : (c.start_gear == StartGear::Park ? "park" : "sport")));
    u.emplace_back("require_clutch_to_shift", ini_bool(c.require_clutch_to_shift));
    u.emplace_back("clutch_bite", fmt_fixed2(c.clutch_bite));
    u.emplace_back("rev_retention", ini_bool(c.rev_retention));
    u.emplace_back("rev_limiter", c.rev_limiter == RevLimiterMode::Stock
                                      ? "stock"
                                      : (c.rev_limiter == RevLimiterMode::Soft ? "soft" : "hard"));
    u.emplace_back("engine_braking", engine_brake_ini_value(c.engine_braking));
    u.emplace_back("engine_braking_in_auto_d", ini_bool(c.engine_braking_in_auto_d));
    u.emplace_back("auto_fast_shifts", ini_bool(c.auto_fast_shifts));
    u.emplace_back("auto_temp_manual", ini_bool(c.auto_temp_manual));
    u.emplace_back("auto_hold_gear", ini_bool(c.auto_hold_gear));
    u.emplace_back("auto_sport_mode", ini_bool(c.auto_sport_mode));
    u.emplace_back("tyre_heat", ini_bool(c.tyre_heat));
    u.emplace_back("brake_heat_fade", brake_fade_ini_value(c.brake_heat_fade));
    u.emplace_back("brake_fade_feedback", brake_fade_fb_ini_value(c.brake_fade_feedback));
    u.emplace_back("rear_wheel_steering", ini_bool(c.rear_wheel_steering));
    u.emplace_back("launch_control", ini_launch(c.launch_control));
    u.emplace_back("launch_trigger", c.launch_trigger == LaunchTrigger::HandbrakeGas ? "handbrake_gas" : "brake_gas");
    u.emplace_back("launch_rpm_pct", fmt_fixed2(c.launch_rpm_pct));
    u.emplace_back("launch_turbo_spool", ini_bool(c.launch_turbo_spool));
    u.emplace_back("free_rev_audio", ini_bool(c.free_rev_audio));
    u.emplace_back("exhaust_volume_boost", fmt_fixed1(c.exhaust_volume_boost));
    u.emplace_back("exhaust_open_valves_manual", ini_bool(c.exhaust_open_valves_manual));
    u.emplace_back("exhaust_on_stock", ini_bool(c.exhaust_on_stock));
    u.emplace_back("exhaust_pops", ini_bool(c.exhaust_pops));
    u.emplace_back("exhaust_pop_min", std::to_string(c.exhaust_pop_min));
    u.emplace_back("exhaust_pop_max", std::to_string(c.exhaust_pop_max));
    u.emplace_back("exhaust_pop_interval_ms", std::to_string(c.exhaust_pop_interval_ms));
    u.emplace_back("exhaust_pop_interval_random", ini_bool(c.exhaust_pop_interval_random));
    u.emplace_back("exhaust_pop_interval_min_ms", std::to_string(c.exhaust_pop_interval_min_ms));
    u.emplace_back("exhaust_pop_interval_max_ms", std::to_string(c.exhaust_pop_interval_max_ms));
    u.emplace_back("exhaust_pop_min_rpm_pct", fmt_fixed2(c.exhaust_pop_min_rpm_pct));
    u.emplace_back("exhaust_pop_chance", fmt_fixed2(c.exhaust_pop_chance));
    u.emplace_back("overrun_burble", ini_bool(c.overrun_burble));
    u.emplace_back("burble_max_pops", std::to_string(c.burble_max_pops));
    u.emplace_back("burble_intensity", fmt_fixed2(c.burble_intensity));
    u.emplace_back("burble_duration_ms", std::to_string(c.burble_duration_ms));
    u.emplace_back("burble_min_rpm_pct", fmt_fixed2(c.burble_min_rpm_pct));
    u.emplace_back("burble_min_speed_mph", fmt_fixed1(c.burble_min_speed_mph));
    static constexpr std::array<const char*, 4> kReverbIni = {"off", "subtle", "realistic", "loud"};
    const auto rev_idx = static_cast<std::size_t>(c.exhaust_dynamics);
    u.emplace_back("exhaust_dynamics", rev_idx < kReverbIni.size() ? kReverbIni[rev_idx] : "realistic");
    u.emplace_back("exhaust_flames",
                   c.exhaust_flames == ExhaustFlameMode::Off
                       ? "off"
                       : (c.exhaust_flames == ExhaustFlameMode::Quickshift ? "quickshift" : "backfire"));
    u.emplace_back("exhaust_flame_scale", fmt_fixed2(c.exhaust_flame_scale));
    u.emplace_back("exhaust_flame_interval_ms", std::to_string(c.exhaust_flame_interval_ms));
    u.emplace_back("exhaust_smoke", c.exhaust_smoke == ExhaustSmokeMode::Off
                                        ? "off"
                                        : (c.exhaust_smoke == ExhaustSmokeMode::FreeRev ? "free_rev" : "under_load"));
}

void append_hud_and_system_ini_updates(const Config& c, std::vector<std::pair<std::string_view, std::string>>& u) {
    u.emplace_back("tcs_mode", ini_assist(c.tcs_mode));
    u.emplace_back("esc_mode", ini_assist(c.esc_mode));
    u.emplace_back("abs_mode", ini_assist(c.abs_mode));
    u.emplace_back("drift_assist", ini_drift_assist(c.drift_assist));
    u.emplace_back("trigger_grip_feedback", ini_trigger_feedback(c.trigger_grip_feedback));
    u.emplace_back("rev_limiter_vibration", ini_trigger_feedback(c.rev_limiter_vibration));
    u.emplace_back("power_slide_protection", ini_bool(c.power_slide_protection));
    u.emplace_back("truck_range_splitter", c.truck_range_splitter == TruckMode::Off
                                               ? "off"
                                               : (c.truck_range_splitter == TruckMode::Auto ? "auto" : "always"));
    u.emplace_back("jake_brake", ini_bool(c.jake_brake));
    u.emplace_back("hud_speedometer", ini_bool(c.hud_speedometer));
    u.emplace_back("hud_widget_scale", fmt_fixed2(c.hud_widget_scale));
    u.emplace_back("hud_passenger_mode", ini_bool(c.hud_passenger_mode));
    u.emplace_back("hud_boost_gauge", ini_bool(c.hud_boost_gauge));
    u.emplace_back("hud_fuel_gauge", ini_bool(c.hud_fuel_gauge));
    u.emplace_back("hud_fuel_warn_pct", fmt_fixed1(c.hud_fuel_warn_pct));
    u.emplace_back("hud_engine_sensors", ini_bool(c.hud_engine_sensors));
    u.emplace_back("temp_unit", c.temp_unit == TempUnit::Celsius ? "celsius" : "fahrenheit");
    u.emplace_back("power_unit", c.power_unit == PowerUnit::Imperial ? "imperial" : "metric");
    u.emplace_back("hud_shift_light", ini_bool(c.hud_shift_light));
    u.emplace_back("hud_pedal_bars", ini_bool(c.hud_pedal_bars));
    u.emplace_back("hud_gforce_globe", ini_bool(c.hud_gforce_globe));
    u.emplace_back("hud_drift_telemetry", ini_bool(c.hud_drift_telemetry));
    u.emplace_back("hud_drag_timers", ini_bool(c.hud_drag_timers));
    {
        static constexpr const char* kThemes[10] = {"classic", "modern", "minimal", "sport", "retro",
                                                    "tach",    "cyber",  "horizon", "rally", "ring"};
        static constexpr const char* kCols[8] = {"pink", "white", "cyan", "red", "amber", "green", "blue", "purple"};
        static constexpr const char* kBCols[7] = {"match_accent", "pink", "white", "cyan", "amber", "red", "green"};
        static constexpr const char* kFonts[5] = {"classic", "modern", "digital", "bold", "custom"};
        const auto ti = static_cast<std::size_t>(c.hud_theme);
        const auto ai = static_cast<std::size_t>(c.hud_accent_color);
        const auto ni = static_cast<std::size_t>(c.hud_needle_color);
        const auto xi = static_cast<std::size_t>(c.hud_text_color);
        const auto fi = static_cast<std::size_t>(c.hud_font);
        const auto bi = static_cast<std::size_t>(c.hud_badge_color);
        u.emplace_back("hud_theme", kThemes[ti < 10u ? ti : 5u]);
        u.emplace_back("hud_accent_color", kCols[ai < 8u ? ai : 0u]);
        u.emplace_back("hud_needle_color", kCols[ni < 8u ? ni : 1u]);
        u.emplace_back("hud_text_color", kCols[xi < 8u ? xi : 1u]);
        u.emplace_back("hud_font", kFonts[fi < 5u ? fi : 0u]);
        u.emplace_back("hud_status_badges", ini_bool(c.hud_status_badges));
        u.emplace_back("hud_badge_style", c.hud_badge_style == HudBadgeStyle::Pills ? "pills" : "text");
        u.emplace_back("hud_badge_color", kBCols[bi < 7u ? bi : 0u]);
    }
    u.emplace_back("speed_unit", c.speed_unit == SpeedUnit::Mph ? "mph" : "kmh");
    u.emplace_back("auto_brake_lights", ini_bool(c.auto_brake_lights));
    u.emplace_back("idle_creep", ini_bool(c.idle_creep));
    u.emplace_back("creep_strength", fmt_fixed1(c.creep_strength));
    u.emplace_back("shift_throttle_cut", ini_bool(c.shift_throttle_cut));
    u.emplace_back("shift_throttle_cut_ms", std::to_string(c.shift_throttle_cut_ms));
    u.emplace_back("fast_manual_shifts", ini_bool(c.fast_manual_shifts));
    u.emplace_back("auto_clutch_when_armed", ini_bool(c.auto_clutch_when_armed));
    u.emplace_back("auto_switch_weapon_manual", ini_bool(c.auto_switch_weapon_manual));
    u.emplace_back("auto_switch_phone_manual", ini_bool(c.auto_switch_phone_manual));
    u.emplace_back("stall_engine", ini_bool(c.stall_engine));
    u.emplace_back("engine_damage", ini_bool(c.engine_damage));
    u.emplace_back("engine_damage_scale", fmt_fixed1(c.engine_damage_scale));
    u.emplace_back("over_rev_limit", c.over_rev_limit <= 0.0f ? "off" : fmt_fixed2(c.over_rev_limit));
    u.emplace_back("hud_start_mode", c.hud_start_mode == GaugeMode::Full
                                         ? "verbose"
                                         : (c.hud_start_mode == GaugeMode::GearOnly ? "minimal" : "off"));
    u.emplace_back("hud_size", std::to_string(static_cast<int>(std::lround(c.hud_size))));
    u.emplace_back("hud_x", fmt_fixed1(c.hud_x));
    u.emplace_back("hud_y", fmt_fixed1(c.hud_y));
}

void append_pos_and_binding_ini_updates(const Config& c, std::vector<std::pair<std::string_view, std::string>>& u) {
    struct PosKeyPair {
        std::string_view x_key;
        std::string_view y_key;
        float Config::* x_member;
        float Config::* y_member;
    };
    static constexpr PosKeyPair kPosKeys[] = {
        {"hud_speed_x", "hud_speed_y", &Config::hud_speed_x, &Config::hud_speed_y},
        {"hud_speed_unit_x", "hud_speed_unit_y", &Config::hud_speed_unit_x, &Config::hud_speed_unit_y},
        {"hud_shift_light_x", "hud_shift_light_y", &Config::hud_shift_light_x, &Config::hud_shift_light_y},
        {"hud_pedals_x", "hud_pedals_y", &Config::hud_pedals_x, &Config::hud_pedals_y},
        {"hud_badges_x", "hud_badges_y", &Config::hud_badges_x, &Config::hud_badges_y},
        {"hud_telemetry_x", "hud_telemetry_y", &Config::hud_telemetry_x, &Config::hud_telemetry_y},
        {"hud_boost_x", "hud_boost_y", &Config::hud_boost_x, &Config::hud_boost_y},
        {"hud_fuel_x", "hud_fuel_y", &Config::hud_fuel_x, &Config::hud_fuel_y},
        {"hud_sensors_x", "hud_sensors_y", &Config::hud_sensors_x, &Config::hud_sensors_y},
        {"hud_drift_x", "hud_drift_y", &Config::hud_drift_x, &Config::hud_drift_y},
        {"hud_gforce_x", "hud_gforce_y", &Config::hud_gforce_x, &Config::hud_gforce_y},
        {"hud_drag_x", "hud_drag_y", &Config::hud_drag_x, &Config::hud_drag_y},
        {"hud_gear_only_x", "hud_gear_only_y", &Config::hud_gear_only_x, &Config::hud_gear_only_y},
    };
    for (const auto& p : kPosKeys) {
        u.emplace_back(p.x_key, ini_pos(c.*(p.x_member)));
        u.emplace_back(p.y_key, ini_pos(c.*(p.y_member)));
    }
    for (const auto& s : kWidgetScaleTable) {
        u.emplace_back(s.ini_key, fmt_fixed2(c.*(s.member)));
    }
    u.emplace_back("pause_menu", ini_bool(c.pause_menu));
    u.emplace_back("input",
                   c.input == InputMode::Auto ? "auto" : (c.input == InputMode::Gamepad ? "gamepad" : "keyboard"));
    u.emplace_back("shift_up", std::string(button_name(c.shift_up)));
    u.emplace_back("shift_down", std::string(button_name(c.shift_down)));
    u.emplace_back("clutch", c.clutch ? std::string(button_name(c.clutch)) : "off");
    u.emplace_back("hands_off", c.hands_off ? std::string(button_name(c.hands_off)) : "off");
    u.emplace_back("gauge_toggle", c.gauge_toggle ? std::string(button_name(c.gauge_toggle)) : "off");
    u.emplace_back("hands_off_mode_switch",
                   c.hands_off_mode_switch != 0u ? std::string(button_name(c.hands_off_mode_switch)) : "off");
    u.emplace_back("key_up", key_name(c.keys.up));
    u.emplace_back("key_down", key_name(c.keys.down));
    u.emplace_back("key_park", c.keys.park ? key_name(c.keys.park) : "off");
    u.emplace_back("key_clutch", c.keys.clutch ? key_name(c.keys.clutch) : "off");
    u.emplace_back("key_toggle", c.keys.toggle ? key_name(c.keys.toggle) : "off");
    u.emplace_back("key_gauge", c.keys.gauge ? key_name(c.keys.gauge) : "off");
    u.emplace_back("kb_soft_throttle", ini_bool(c.kb_soft_throttle));
    u.emplace_back("kb_soft_throttle_cap", fmt_fixed2(c.kb_soft_throttle_cap));
    u.emplace_back("plane_throttle_hold", ini_bool(c.plane_throttle_hold));
    u.emplace_back("plane_throttle_preset", fmt_fixed2(c.plane_throttle_preset));
    u.emplace_back("check_updates", ini_bool(c.check_updates));
    u.emplace_back("warn_outdated_vise", ini_bool(c.warn_outdated_vise));
    u.emplace_back("log", ini_bool(c.log));
    u.emplace_back("language", c.language ? std::string(lang_code(*c.language)) : std::string("auto"));
}

void rewrite_ini_line(std::string_view bom, std::string_view line,
                      const std::vector<std::pair<std::string_view, std::string>>& updates, std::vector<bool>& written,
                      std::string& out) {
    std::string_view code = line;
    std::string_view comment;
    if (const std::size_t cpos = line.find_first_of(";#"); cpos != std::string_view::npos) {
        code = line.substr(0, cpos);
        comment = line.substr(cpos);
    }
    const std::size_t eq = code.find('=');
    if (eq != std::string_view::npos) {
        const std::string key = lower_ascii(trim_view(code.substr(0, eq)));
        for (std::size_t i = 0; i < updates.size(); ++i) {
            if (updates[i].first == key) {
                out.append(bom);
                out.append(updates[i].first);
                out.append(" = ");
                out.append(updates[i].second);
                if (!comment.empty()) {
                    out.push_back(' ');
                    out.append(comment);
                }
                written[i] = true;
                return;
            }
        }
    }
    out.append(bom);
    out.append(line);
}

}  // namespace

std::string PauseMenuState::value_label(PauseRow row, bool is_gamepad, std::uint8_t gamepad_kind) const {
    const auto meta = pause_row_meta(row);
    if (meta.is_toggle) return toggle_value(row) ? "On" : "Off";
    if (auto pos = format_hud_pos_label(*this, row, is_gamepad)) return std::move(*pos);
    if (auto dt = format_drivetrain_label(cfg, row)) return std::move(*dt);
    return format_system_label(cfg, row, is_gamepad, gamepad_kind);
}

std::string update_ini_from_pause_state(std::string_view ini_text, const PauseMenuState& st) {
    std::vector<std::pair<std::string_view, std::string>> updates;
    updates.reserve(112);
    append_core_ini_updates(st.cfg, updates);
    append_hud_and_system_ini_updates(st.cfg, updates);
    append_pos_and_binding_ini_updates(st.cfg, updates);

    const std::string_view nl = ini_text.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
    std::vector<bool> written(updates.size(), false);
    std::string out;
    out.reserve(ini_text.size() + 512);

    std::size_t pos = 0;
    bool first_line = true;
    while (pos < ini_text.size()) {
        const std::size_t line_end = ini_text.find('\n', pos);
        const std::size_t raw_end = (line_end == std::string_view::npos) ? ini_text.size() : line_end;
        std::string_view line = ini_text.substr(pos, raw_end - pos);
        const bool had_cr = !line.empty() && line.back() == '\r';
        if (had_cr) line.remove_suffix(1);

        std::string_view bom;
        if (first_line && line.starts_with("\xEF\xBB\xBF")) {
            bom = line.substr(0, 3);
            line.remove_prefix(3);
        }
        first_line = false;

        rewrite_ini_line(bom, line, updates, written, out);
        if (line_end == std::string_view::npos) break;
        out.append(had_cr ? "\r\n" : "\n");
        pos = line_end + 1;
    }

    if (std::ranges::any_of(written, [](bool w) { return !w; })) {
        if (!out.empty() && out.back() != '\n') out.append(nl);
        if (ini_text.find("[NativeTransmission]") == std::string_view::npos) {
            out.append("[NativeTransmission]");
            out.append(nl);
        }
        for (std::size_t i = 0; i < updates.size(); ++i) {
            if (!written[i]) {
                out.append(updates[i].first);
                out.append(" = ");
                out.append(updates[i].second);
                out.append(nl);
            }
        }
    }
    return out;
}

namespace {

const char* pick_family(std::uint8_t gk, const char* xbox, const char* ps, const char* nin) noexcept {
    if (gk == 1) return ps;
    if (gk == 2) return nin;
    return xbox;
}

InlineToken face_badge(std::uint8_t gk, const char* xbox, const char* ps, const char* nin) {
    return {pick_family(gk, xbox, ps, nin), true, gk == 1, true};
}

}  // namespace

InlineToken pad_badge_for_button(std::uint32_t bit, std::uint8_t gk) {
    switch (bit) {
        case button::kA:
            return face_badge(gk, "A", "X", "B");
        case button::kB:
            return face_badge(gk, "B", "O", "A");
        case button::kX:
            return face_badge(gk, "X", "SQ", "Y");
        case button::kY:
            return face_badge(gk, "Y", "TRI", "X");
        case button::kLB:
            return {pick_family(gk, "LB", "L1", "L"), false, false, true};
        case button::kRB:
            return {pick_family(gk, "RB", "R1", "R"), false, false, true};
        case button::kLS:
            return {"L3", true, false, true};
        case button::kRS:
            return {"R3", true, false, true};
        case button::kDown:
            return {"DPAD_DOWN", false, false, true};
        case button::kUp:
            return {"D-Up", false, false, true};
        case button::kLeft:
            return {"D-Left", false, false, true};
        case button::kRight:
            return {"D-Right", false, false, true};
        case button::kView:
            return {pick_family(gk, "View", "Share", "-"), false, false, true};
        case button::kMenu:
            return {pick_family(gk, "Menu", "Options", "+"), false, false, true};
        default:
            return {bit != 0 ? std::string(button_name(bit)) : "Off", false, false, true};
    }
}

InlineToken key_badge_for_vk(std::uint8_t vk) {
    return {vk != 0 ? key_name(vk) : "Off", false, false, false};
}

bool is_known_inline_token(std::string_view tok) noexcept {
    static constexpr std::array<std::string_view, 26> kTokens = {
        "accept",    "back",      "pos_key", "shift_up",  "shift_down", "pad_clutch",      "hands_off",
        "gauge_pad", "dpad_down", "key_up",  "key_down",  "key_park",   "key_clutch",      "key_toggle",
        "key_gauge", "key_w",     "key_n",   "key_l",     "key_k",      "active_shift_up", "active_shift_down",
        "clutch",    "throttle",  "brake",   "handbrake", "dpad_lr",
    };
    if (tok == "fast_step" || tok == "rb" || tok == "rs" || tok == "a" || tok == "b") return true;
    return std::ranges::find(kTokens, tok) != kTokens.end();
}

namespace {

InlineToken resolve_kb_action_token(std::string_view tok, const Config& cfg) {
    if (tok == "accept") return {"Enter", false, false, false};
    if (tok == "back") return {"Esc", false, false, false};
    if (tok == "pos_key") return {"X", false, false, false};
    if (tok == "fast_step") return {"Shift", false, false, false};
    if (tok == "throttle") return {"W", false, false, false};
    if (tok == "brake") return {"S", false, false, false};
    if (tok == "handbrake") return {"Space", false, false, false};
    if (tok == "active_shift_up") return key_badge_for_vk(cfg.keys.up);
    if (tok == "active_shift_down") return key_badge_for_vk(cfg.keys.down);
    if (tok == "clutch") return key_badge_for_vk(cfg.keys.clutch);
    return {std::string(tok), false, false, false};
}

InlineToken resolve_action_token(std::string_view tok, bool is_pad, std::uint8_t gk, const Config& cfg) {
    if (!is_pad) return resolve_kb_action_token(tok, cfg);
    if (tok == "accept") return face_badge(gk, "A", "X", "B");
    if (tok == "back") return face_badge(gk, "B", "O", "A");
    if (tok == "pos_key") return face_badge(gk, "X", "SQ", "Y");
    if (tok == "fast_step") return face_badge(gk, "A", "X", "B");
    if (tok == "throttle") return {pick_family(gk, "RT", "R2", "ZR"), false, false, true};
    if (tok == "brake") return {pick_family(gk, "LT", "L2", "ZL"), false, false, true};
    if (tok == "handbrake") return face_badge(gk, "A", "X", "B");
    if (tok == "active_shift_up") return pad_badge_for_button(cfg.shift_up, gk);
    if (tok == "active_shift_down") return pad_badge_for_button(cfg.shift_down, gk);
    if (tok == "clutch") return pad_badge_for_button(cfg.clutch, gk);
    return {std::string(tok), false, false, true};
}

}  // namespace

InlineToken resolve_inline_token(std::string_view tok, bool is_pad, std::uint8_t gk, const Config& cfg) {
    if (tok == "shift_up") return pad_badge_for_button(cfg.shift_up, gk);
    if (tok == "shift_down") return pad_badge_for_button(cfg.shift_down, gk);
    if (tok == "pad_clutch") return pad_badge_for_button(cfg.clutch, gk);
    if (tok == "hands_off") return pad_badge_for_button(cfg.hands_off, gk);
    if (tok == "gauge_pad") return pad_badge_for_button(cfg.gauge_toggle, gk);
    if (tok == "rb") return pad_badge_for_button(button::kRB, gk);
    if (tok == "rs") return pad_badge_for_button(button::kRS, gk);
    if (tok == "a") return pad_badge_for_button(button::kA, gk);
    if (tok == "b") return pad_badge_for_button(button::kB, gk);
    if (tok == "dpad_down") return {"DPAD_DOWN", false, false, true};
    if (tok == "dpad_lr") return {"DPAD_LR", false, false, is_pad};
    if (tok == "key_up") return key_badge_for_vk(cfg.keys.up);
    if (tok == "key_down") return key_badge_for_vk(cfg.keys.down);
    if (tok == "key_park") return key_badge_for_vk(cfg.keys.park);
    if (tok == "key_clutch") return key_badge_for_vk(cfg.keys.clutch);
    if (tok == "key_toggle") return key_badge_for_vk(cfg.keys.toggle);
    if (tok == "key_gauge") return key_badge_for_vk(cfg.keys.gauge);
    if (tok == "key_w") return {"W", false, false, false};
    if (tok == "key_n") return {"N", false, false, false};
    if (tok == "key_l") return {"L", false, false, false};
    if (tok == "key_k") return {"K", false, false, false};
    return resolve_action_token(tok, is_pad, gk, cfg);
}

namespace {

void apply_real_auto_desc(const Config& cfg, bool is_pad, PauseRowDesc& out) {
    if (is_pad) {
        out.desc1 = "Press {shift_up} + {shift_down} to cycle Native Auto, Real Auto (PRND), and Manual.";
        out.desc2 = "Tap {shift_up} / {shift_down} for R/N/D, hold {shift_down} stopped for Park, {brake} brakes.";
        return;
    }
    out.desc1 = cfg.keys.toggle != 0 ? "Press {key_toggle} to cycle Native Auto, Real Auto (PRND), and Manual."
                                     : "Cycles Native Auto, Real Auto (PRND), and Manual (bind toggle in Controls).";
    out.desc2 = cfg.keys.park != 0
                    ? "Tap {key_up} / {key_down} for R/N/D, {key_park} (or hold {key_down}) for Park, {brake} brakes."
                    : "Tap {key_up} / {key_down} for R/N/D, hold {key_down} stopped for Park, {brake} brakes.";
}

void apply_clutch_hint_desc(const Config& cfg, bool is_pad, PauseRowDesc& out) {
    if (is_pad) {
        out.desc2 = cfg.clutch != 0 ? "Hold {pad_clutch} while shifting with {shift_up} / {shift_down}."
                                    : "Gamepad clutch is Off (assign a button in Controls).";
        return;
    }
    out.desc2 = cfg.keys.clutch != 0 ? "Hold {key_clutch} while shifting with {key_up} / {key_down}."
                                     : "Keyboard clutch is Off (assign a key in Controls).";
}

void apply_launch_desc(const Config& cfg, bool is_pad, PauseRowDesc& out) {
    const bool hb = cfg.launch_trigger == LaunchTrigger::HandbrakeGas;
    if (is_pad) {
        if (hb) {
            out.desc1 = cfg.clutch != 0
                            ? "Hold {handbrake} (or {pad_clutch}) + {throttle} while stopped to stage 2-step RPM."
                            : "Hold {handbrake} + {throttle} while stopped to stage 2-step launch RPM.";
        } else {
            out.desc1 = cfg.clutch != 0
                            ? "Hold {brake} (or {pad_clutch}) + {throttle} while stopped to stage 2-step RPM."
                            : "Hold {brake} + {throttle} while stopped to stage 2-step launch RPM.";
        }
        return;
    }
    if (hb) {
        out.desc1 = cfg.keys.clutch != 0
                        ? "Hold {handbrake} (or {key_clutch}) + {throttle} while stopped to stage 2-step RPM."
                        : "Hold {handbrake} + {throttle} while stopped to stage 2-step launch RPM.";
    } else {
        out.desc1 = cfg.keys.clutch != 0
                        ? "Hold {brake} (or {key_clutch}) + {throttle} while stopped to stage 2-step RPM."
                        : "Hold {brake} + {throttle} while stopped to stage 2-step launch RPM.";
    }
}

void apply_plane_hold_desc(const Config& cfg, bool is_pad, PauseRowDesc& out) {
    if (is_pad) {
        out.desc2 =
            "Toggle: {shift_up}+{shift_down}. Step +/-10%: {shift_up}/{shift_down}. 2x {throttle} or {brake} cancels.";
        return;
    }
    out.desc2 = cfg.keys.toggle != 0
                    ? "Toggle: {key_toggle}. Step +/-10%: {key_up}/{key_down}. 2x {throttle} or {brake} cancels."
                    : "Bind toggle in Controls. Step +/-10%: {key_up}/{key_down}. 2x {throttle} or {brake} cancels.";
}

bool apply_drivetrain_desc(const Config& cfg, PauseRow row, bool is_pad, PauseRowDesc& out) {
    switch (row) {
        case PauseRow::StartManual:
            out.desc2 = is_pad ? "Switch modes anytime with {shift_up} + {shift_down}."
                               : (cfg.keys.toggle != 0 ? "Switch modes anytime with {key_toggle}."
                                                       : "Keyboard toggle key is Off (bind it in Controls).");
            return true;
        case PauseRow::RealAutoMode:
            apply_real_auto_desc(cfg, is_pad, out);
            return true;
        case PauseRow::StartGear:
            out.desc2 =
                is_pad ? "In Neutral (N), rev freely with {throttle} on slopes; tap {shift_up} / {shift_down} to shift."
                       : "In Neutral (N), rev freely with {throttle} and roll on slopes; press {key_n} anytime.";
            return true;
        case PauseRow::RequireClutchToShift:
            apply_clutch_hint_desc(cfg, is_pad, out);
            return true;
        case PauseRow::LaunchControl:
            apply_launch_desc(cfg, is_pad, out);
            return true;
        case PauseRow::TruckRangeSplitter:
            out.desc1 = "Press {key_l} for Low/High Range (1.55x torque) and {key_k} for Splitter Lo/Hi half-steps.";
            return true;
        case PauseRow::PlaneThrottleHold:
            apply_plane_hold_desc(cfg, is_pad, out);
            return true;
        case PauseRow::PlaneThrottlePreset:
            out.desc2 = is_pad ? "Default 50%. Step live with {shift_up} / {shift_down}."
                               : "Default 50%. Step live with {key_up} / {key_down}.";
            return true;
        case PauseRow::AutoTempManual:
            out.desc1 = is_pad ? "Tap {shift_up} / {shift_down} in Native Auto to temporarily hold a gear (D-MAN)."
                               : "Tap {key_up} / {key_down} in Native Auto to temporarily hold a gear (D-MAN).";
            return true;
        default:
            return false;
    }
}

std::string_view mode_switch_desc1(std::uint32_t btn) noexcept {
    if (btn == button::kA) return "Hold {hands_off} + press {a} in a car to cycle transmission modes.";
    if (btn == button::kRS) return "Hold {hands_off} + press {rs} in a car to cycle transmission modes.";
    return "Hold {hands_off} + press {a} or {rs} in a car to cycle transmission modes.";
}

bool apply_pad_binding_desc(const Config& cfg, PauseRow row, PauseRowDesc& out) {
    switch (row) {
        case PauseRow::PadShiftUp:
            out.desc1 = "Tap {shift_up} to shift up. Press {shift_up} + {shift_down} together to toggle Manual / Auto.";
            out.desc2 = "Use {dpad_lr} to rebind live. Saves automatically to NativeTransmission.ini.";
            return true;
        case PauseRow::PadShiftDown:
            out.desc1 = "Tap {shift_down} to shift down. Hold {shift_down} while stopped for Park (P).";
            out.desc2 = "Press {shift_up} + {shift_down} together to switch Manual / Auto.";
            return true;
        case PauseRow::PadClutch:
            out.desc1 = cfg.clutch != 0 ? "Hold {pad_clutch} to disengage the clutch in manual mode."
                                        : "Gamepad clutch is currently Off. Use {dpad_lr} to assign a button.";
            out.desc2 = "Applies immediately without restarting the game.";
            return true;
        case PauseRow::PadHandsOff:
            out.desc1 = cfg.hands_off != 0 ? "Hold {hands_off} to pass shift & clutch buttons through to the game."
                                           : "Hands-Off button is currently Off. Use {dpad_lr} to assign a button.";
            out.desc2 = (cfg.hands_off != 0 && cfg.gauge_toggle != 0)
                            ? "Also reveals the Gauge Cycle prompt ({hands_off} + {gauge_pad}) while held in a car."
                            : "Also reveals the Gauge Cycle prompt when a Gauge Cycle button is assigned.";
            return true;
        case PauseRow::PadGaugeToggle:
            out.desc1 = (cfg.hands_off != 0 && cfg.gauge_toggle != 0)
                            ? "Hold {hands_off} + press {gauge_pad} in a car to cycle the HUD gauge."
                            : "Gauge Cycle is Off. Toggle On to cycle the HUD gauge with {hands_off} + {b}.";
            out.desc2 = "Applies immediately and saves to NativeTransmission.ini.";
            return true;
        case PauseRow::PadHandsOffModeSwitch:
            out.desc1 = mode_switch_desc1(cfg.hands_off_mode_switch);
            out.desc2 = "Choose {a} to avoid marker conflicts, {rs}, or Off (requires Hands-Off assigned).";
            return true;
        default:
            return false;
    }
}

bool apply_binding_desc(const Config& cfg, PauseRow row, bool is_pad, PauseRowDesc& out) {
    if (apply_pad_binding_desc(cfg, row, out)) return true;
    switch (row) {
        case PauseRow::KeyShiftUp:
            out.desc1 = "Press {key_up} to shift up a gear (supports keyboard & Mouse3/4/5).";
            out.desc2 = "Use {dpad_lr} to rebind live. Saves automatically to NativeTransmission.ini.";
            return true;
        case PauseRow::KeyShiftDown:
            out.desc1 = "Press {key_down} to shift down. Hold {key_down} while stopped for Park (P).";
            out.desc2 = "Use {dpad_lr} to rebind live. Saves automatically to NativeTransmission.ini.";
            return true;
        case PauseRow::KeyPark:
            out.desc1 = cfg.keys.park != 0 ? "Press {key_park} while stopped in Manual or Real Auto to toggle Park (P)."
                                           : "Dedicated Park key is Off. Use {dpad_lr} to assign a key.";
            out.desc2 = "You can also hold {key_down} while stopped to enter Park.";
            return true;
        case PauseRow::KeyClutch:
            out.desc1 = cfg.keys.clutch != 0 ? "Hold {key_clutch} to disengage the clutch on keyboard."
                                             : "Keyboard clutch is Off. Use {dpad_lr} to assign a key.";
            out.desc2 = "Use {dpad_lr} to rebind live. Applies immediately without restarting.";
            return true;
        case PauseRow::KeyToggle:
            out.desc1 = cfg.keys.toggle != 0 ? "Press {key_toggle} to cycle transmission modes on keyboard."
                                             : "Keyboard mode toggle is Off. Use {dpad_lr} to assign a key.";
            out.desc2 = "Use {dpad_lr} to rebind live. Also toggles Plane Throttle Hold if enabled.";
            return true;
        case PauseRow::KeyGauge:
            out.desc1 = cfg.keys.gauge != 0 ? "Press {key_gauge} in a car to cycle the HUD gauge: Full, Gear, and Off."
                                            : "Keyboard gauge key is Off. Use {dpad_lr} to assign a key.";
            out.desc2 = "Use {dpad_lr} to rebind live. Applies immediately.";
            return true;
        case PauseRow::KbSoftThrottle:
            out.desc1 = "Single {key_w} hold cruises at partial throttle; double-tap {key_w} for 100% full gas.";
            return true;
        case PauseRow::KbSoftThrottleCap:
            out.desc1 = "Throttle applied on a single {key_w} hold before double-tapping {key_w} (20% to 85%).";
            out.desc2 = "Default 45%.";
            return true;
        case PauseRow::AutoClutchArmed:
            out.desc1 = cfg.clutch != 0 ? "Returns the gamepad clutch button ({pad_clutch}) to the game when armed."
                                        : "Gamepad clutch button is Off (assign one in Controls).";
            return true;
        case PauseRow::StallEngine: {
            const bool has_clutch = is_pad ? (cfg.clutch != 0) : (cfg.keys.clutch != 0);
            out.desc2 = has_clutch ? "Press {throttle} with {clutch} (or in P/1st) to restart."
                                   : "Shift to P or 1st and press {throttle} to restart.";
            return true;
        }
        default:
            return false;
    }
}

bool apply_exhaust_slider_desc(PauseRow row, PauseRowDesc& out) {
    switch (row) {
        case PauseRow::ExhaustPopMin:
            out.desc2 = "Range 0..Max pops per burst.";
            return true;
        case PauseRow::ExhaustPopMax:
            out.desc2 = "Range 1..6 pops per shift.";
            return true;
        case PauseRow::ExhaustPopIntervalMs:
            out.desc2 = "Default 110 ms (50-300 ms).";
            return true;
        case PauseRow::ExhaustPopIntervalMinMs:
            out.desc2 = "Default 60 ms (50-300 ms, <= Max).";
            return true;
        case PauseRow::ExhaustPopIntervalMaxMs:
            out.desc2 = "Default 160 ms (50-300 ms, >= Min).";
            return true;
        case PauseRow::ExhaustPopMinRpm:
            out.desc2 = "Range 30%-95% of redline.";
            return true;
        case PauseRow::ExhaustPopChance:
            out.desc2 = "Default 80% (10%-100%).";
            return true;
        case PauseRow::BurbleMaxPops:
            out.desc2 = "Default 6 (1-12 pops per lift).";
            return true;
        case PauseRow::BurbleIntensity:
            out.desc2 = "Range 10%-100% crackle density.";
            return true;
        case PauseRow::BurbleDurationMs:
            out.desc2 = "Default 1200 ms (200-3000 ms).";
            return true;
        case PauseRow::BurbleMinRpmPct:
            out.desc2 = "Range 20%-85% of redline.";
            return true;
        case PauseRow::BurbleMinSpeedMph:
            out.desc2 = "Range 0-80 MPH (0 = stationary).";
            return true;
        case PauseRow::ExhaustFlameScale:
            out.desc2 = "Default 100% (25%-200%).";
            return true;
        case PauseRow::ExhaustFlameIntervalMs:
            out.desc2 = "Default 320 ms (100-1200 ms).";
            return true;
        default:
            return false;
    }
}

void apply_tuning_desc(const Config& cfg, PauseRow row, bool is_pad, PauseRowDesc& out) {
    if (apply_exhaust_slider_desc(row, out)) return;
    switch (row) {
        case PauseRow::HudStartMode:
            out.desc2 = is_pad ? ((cfg.hands_off != 0 && cfg.gauge_toggle != 0)
                                      ? "In-game: hold {hands_off} + {gauge_pad} to cycle anytime."
                                      : "Bind Hands-Off & Gauge Cycle in Controls to cycle in-game.")
                               : (cfg.keys.gauge != 0 ? "In-game: press {key_gauge} to cycle anytime."
                                                      : "Keyboard gauge key is Off (bind in Controls).");
            break;
        case PauseRow::HudEditPositions:
            out.desc2 = "Full pixel-accurate X/Y range clamped inside the window. Press {pos_key} or {accept} to open.";
            break;
        case PauseRow::PosResetAll:
            out.desc2 = is_pad ? "Press {accept} to reset the entire HUD layout immediately."
                               : "Press {accept} or click to reset the entire HUD layout immediately.";
            break;
        case PauseRow::ResetDefaults:
            out.desc2 =
                is_pad ? "Press {accept} to reset immediately." : "Press {accept} or click to reset immediately.";
            break;
        case PauseRow::CreepStrength:
            out.desc2 = "Range 0.2x-2.0x (default 1.0x).";
            break;
        case PauseRow::ShiftThrottleCutMs:
            out.desc2 = "Default 120 ms.";
            break;
        case PauseRow::EngineDamageScale:
            out.desc2 = "Range 0.1x-5.0x (default 1.0x).";
            break;
        case PauseRow::OverRevLimit:
            out.desc2 = "Default 1.15x (Off = unrestricted).";
            break;
        case PauseRow::HudSize:
            out.desc2 = "Scales with display resolution.";
            break;
        case PauseRow::ClutchBite:
            out.desc2 = "Lower values snap quickly; higher slip smoothly.";
            break;
        case PauseRow::LaunchRpmPct:
            out.desc2 = "Range 30%-90% (default 55%).";
            break;
        case PauseRow::HudWidgetScale:
            out.desc2 = "Range 0.75x-2.00x (default 1.35x).";
            break;
        case PauseRow::HudFuelWarnPct:
            out.desc2 = "Range 5%-40% (default 15%).";
            break;
        default:
            break;
    }
}

}  // namespace

PauseRowDesc resolve_pause_row_desc(const Config& cfg, PauseRow row, bool is_pad) {
    const PauseRowMeta meta = pause_row_meta(row);
    PauseRowDesc out{meta.desc1, meta.desc2};
    if (is_pixel_stepper_row(row)) {
        out.desc2 = "{dpad_lr} steps 10 px.";
    }
    if (apply_drivetrain_desc(cfg, row, is_pad, out)) return out;
    if (apply_binding_desc(cfg, row, is_pad, out)) return out;
    apply_tuning_desc(cfg, row, is_pad, out);
    return out;
}

}  // namespace mt
