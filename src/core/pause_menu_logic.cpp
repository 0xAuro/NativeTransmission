#include "core/pause_menu_logic.hpp"
#include "core/hud_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace mt {
namespace {

float clampf(float v, float lo, float hi) { return std::clamp(v, lo, hi); }
float round_step(float v, float step) { return std::round(v / step) * step; }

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
    button::kA,    button::kB,     button::kX,    button::kY,
    button::kLB,   button::kRB,    button::kUp,   button::kDown,
    button::kLeft, button::kRight, button::kLS,   button::kRS,
};

// Popular keyboard VK codes available for in-game rebinding (in addition to whatever the user set in INI).
constexpr std::array<std::uint8_t, 20> kBindableKeys = {
    0xDBu /* [ */, 0xDDu /* ] */, 0xBDu /* - */, 0xBBu /* = */, '0',
    'E',           'Q',           'R',           'F',           'Z',
    'X',           'C',           'V',           'G',           'H',
    0x21u /* PgUp */, 0x22u /* PgDn */, 0x6Bu /* Num+ */, 0x6Du /* Num- */, 0x26u /* Up */,
};

std::uint32_t cycle_pad_button(std::uint32_t cur, int dir, bool allow_off, std::uint32_t forbidden_mask) {
    std::vector<std::uint32_t> pool;
    pool.reserve(kBindablePadButtons.size() + 1);
    if (allow_off) pool.push_back(0u);
    for (std::uint32_t b : kBindablePadButtons) {
        if ((forbidden_mask & b) == 0 || b == cur) pool.push_back(b);
    }
    if (pool.empty()) return cur;
    std::size_t idx = 0;
    for (std::size_t i = 0; i < pool.size(); ++i) {
        if (pool[i] == cur) { idx = i; break; }
    }
    const std::size_t next = (idx + pool.size() + static_cast<std::size_t>(dir > 0 ? 1 : -1)) % pool.size();
    return pool[next];
}

std::pair<std::size_t, std::size_t> pad_button_pos(std::uint32_t cur, bool allow_off, std::uint32_t forbidden_mask) {
    std::size_t total = 0;
    std::size_t pos = 1;
    if (allow_off) {
        ++total;
        if (cur == 0u) pos = total;
    }
    for (std::uint32_t b : kBindablePadButtons) {
        if ((forbidden_mask & b) == 0 || b == cur) {
            ++total;
            if (b == cur) pos = total;
        }
    }
    return {pos, total};
}

std::uint8_t cycle_key_binding(std::uint8_t cur, int dir, bool allow_off, const std::array<std::uint8_t, 4>& used) {
    auto is_used = [&](std::uint8_t k) {
        if (k == 0 || k == cur) return false;
        for (std::uint8_t u : used) if (u == k) return true;
        return false;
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
        if (pool[i] == cur) { idx = i; break; }
    }
    const std::size_t next = (idx + pool.size() + static_cast<std::size_t>(dir > 0 ? 1 : -1)) % pool.size();
    return pool[next];
}

std::pair<std::size_t, std::size_t> key_binding_pos(std::uint8_t cur, bool allow_off,
                                                    const std::array<std::uint8_t, 4>& used) {
    auto is_used = [&](std::uint8_t k) {
        if (k == 0 || k == cur) return false;
        for (std::uint8_t u : used) if (u == k) return true;
        return false;
    };
    std::size_t total = 0;
    std::size_t pos = 1;
    bool cur_seen = false;
    if (allow_off) {
        ++total;
        if (cur == 0u) { pos = total; cur_seen = true; }
    }
    for (std::uint8_t k : kBindableKeys) {
        if (!is_used(k)) {
            ++total;
            if (k == cur) { pos = total; cur_seen = true; }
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
            case button::kA: return "Cross";
            case button::kB: return "Circle";
            case button::kX: return "Square";
            case button::kY: return "Triangle";
            case button::kLB: return "L1";
            case button::kRB: return "R1";
            case button::kLS: return "L3";
            case button::kRS: return "R3";
            case button::kUp: return "D-Pad Up";
            case button::kDown: return "D-Pad Down";
            case button::kLeft: return "D-Pad Left";
            case button::kRight: return "D-Pad Right";
            default: break;
        }
    } else if (kind == 2) {  // Nintendo Switch
        switch (b) {
            case button::kA: return "B";
            case button::kB: return "A";
            case button::kX: return "Y";
            case button::kY: return "X";
            case button::kLB: return "L";
            case button::kRB: return "R";
            case button::kLS: return "L Stick";
            case button::kRS: return "R Stick";
            case button::kUp: return "D-Pad Up";
            case button::kDown: return "D-Pad Down";
            case button::kLeft: return "D-Pad Left";
            case button::kRight: return "D-Pad Right";
            default: break;
        }
    } else {  // Xbox
        switch (b) {
            case button::kUp: return "D-Pad Up";
            case button::kDown: return "D-Pad Down";
            case button::kLeft: return "D-Pad Left";
            case button::kRight: return "D-Pad Right";
            default: break;
        }
    }
    return std::string(button_name(b));
}

}  // namespace

std::string_view pause_tab_label(PauseTab tab) {
    switch (tab) {
        case PauseTab::Transmission: return "TRANSMISSION";
        case PauseTab::Performance: return "PERFORMANCE";
        case PauseTab::Assists: return "ASSISTS";
        case PauseTab::HudGauges: return "HUD & GAUGES";
        case PauseTab::System: return "CONTROLS";
    }
    return "TRANSMISSION";
}

PauseRowMeta pause_row_meta(PauseRow row) {
    switch (row) {
        // ---- TAB 0: TRANSMISSION ----
        case PauseRow::StartManual:
            return {"Start Mode", "STARTUP TRANSMISSION MODE",
                    "Choose the mode active when you start a session: Native Auto, Real Auto (PRND), or Manual.",
                    "Switch modes anytime with Shift Up + Shift Down (or keyboard toggle).", "GEARBOX & CLUTCH", false, false, true};
        case PauseRow::RealAutoMode:
            return {"3-Mode Cycle (Real Auto)", "3-MODE CYCLE (PRND REAL AUTO)",
                    "Cycles through 3 modes: Native Auto -> Real Auto (PRND) -> Manual.",
                    "In Real Auto, tap shifts R/N/D, hold Shift Down while stopped for Park (P), and LT only brakes.", "", false, true, false};
        case PauseRow::StartGear:
            return {"Start Gear", "START GEAR (1ST / NEUTRAL / PARK)",
                    "Gear selected when entering Manual or Real Auto: 1st, Neutral (N), or Park (P).",
                    "In Neutral (N) you can rev freely with smooth audio pitch and roll on slopes; press N on keyboard anytime.", "", false, false, true};
        case PauseRow::RequireClutchToShift:
            return {"Require Clutch to Shift", "REQUIRE CLUTCH TO SHIFT",
                    "Refuses manual gear changes unless the clutch button is held down.",
                    "Great for realistic stick-shift driving with LB or keyboard Shift.", "", false, true, false};
        case PauseRow::AutoDownshiftFirst:
            return {"Auto-Downshift to 1st", "AUTO-DOWNSHIFT TO 1ST ON STOP",
                    "In manual mode, braking to a sudden stop automatically drops back into 1st gear.",
                    "Ideal for red lights and sudden traffic cut-offs without mashing downshift.", "", false, true, false};
        case PauseRow::ReverseLockoutMoving:
            return {"Prevent Reverse Moving", "REVERSE LOCKOUT WHILE MOVING",
                    "Blocks downshifting from 1st into Reverse while still rolling forward (> 3 mph).",
                    "Prevents panic-braking downshifts from accidentally slamming into Reverse.", "", false, true, false};
        case PauseRow::ClutchBite:
            return {"Clutch Bite Point", "CLUTCH BITE POINT",
                    "Controls how progressively the clutch catches when released (10% to 90%).",
                    "Lower values snap quickly; higher values slip smoothly on launch.", "", true, false, false};
        case PauseRow::RevRetention:
            return {"Rev Retention", "REV RETENTION",
                    "Preserves engine RPM momentum across shifts and clutch launches.",
                    "Keeps revs from dropping flat between fast gear changes.", "", false, true, false};
        case PauseRow::OverRevLimit:
            return {"Over-Rev Protection", "OVER-REV PROTECTION",
                    "Refuses downshifts that would rev past this multiple of redline.",
                    "Slide all the way left to turn Off and allow money-shifts.", "", true, false, false};
        case PauseRow::AutoFastShifts:
            return {"Auto Fast Shifts", "AUTOMATIC FAST SHIFTS",
                    "Snappier shift timing when driving in automatic (D) mode.",
                    "Eliminates sluggish stock upshift pauses.", "AUTOMATIC UPGRADES", false, true, false};
        case PauseRow::AutoTempManual:
            return {"Temp Manual in D", "TEMPORARY MANUAL IN D",
                    "Native Auto (stock) only: does not apply to Real Auto (PRND).",
                    "Tap shift up/down to briefly hold a gear; returns to D after cruising or stopping.", "", false, true, false};
        case PauseRow::AutoHoldGear:
            return {"Hold Gear on Coast", "HOLD GEAR ON COAST (D)",
                    "Prevents automatic mode from upshifting early when you lift off the gas.",
                    "Keeps the car in the powerband through corners.", "", false, true, false};
        case PauseRow::IdleCreep:
            return {"Idle Creep", "IDLE CREEP",
                    "Gentle automatic creep in 1st, 2nd, and Reverse when off brakes and clutch.",
                    "Disabled automatically in Park (P) and 3rd+ gears.", "SHIFT & COAST FEEL", false, true, false};
        case PauseRow::CreepStrength:
            return {"Creep Strength", "CREEP STRENGTH",
                    "Scales how strongly the car pulls forward or backward during idle creep.",
                    "Range 0.2x to 2.0x (default 1.0x).", "", true, false, false, true};
        case PauseRow::ShiftThrottleCut:
            return {"Shift Throttle Cut", "SHIFT THROTTLE CUT",
                    "Briefly cuts engine throttle during manual upshifts for a crisp rev drop.",
                    "Toggle Off for full flat-foot shifting.", "", false, true, false};
        case PauseRow::ShiftThrottleCutMs:
            return {"Shift Cut Duration", "SHIFT CUT DURATION",
                    "How long throttle is cut on each manual upshift (20 ms to 500 ms).",
                    "Default 120 ms. Shorter feels snappier; longer drops revs further.", "", true, false, false, true};
        case PauseRow::EngineBraking:
            return {"Engine Braking", "ENGINE BRAKING",
                    "Adds natural off-throttle deceleration when coasting in gear (Off / Normal / Strong).",
                    "Downshifting slows the car cleanly without touching the brakes.", "", false, false, true};
        case PauseRow::AutoBrakeLights:
            return {"Auto Brake Lights", "AUTO BRAKE LIGHTS",
                    "Keeps brake lights illuminated while fully stopped in automatic mode.",
                    "Turns off automatically as you accelerate, reverse, or shut off the engine.", "", false, true, false};

        // ---- TAB 1: PERFORMANCE ----
        case PauseRow::LaunchControl:
            return {"Launch Control", "LAUNCH CONTROL",
                    "Hold Brake (or Clutch) + Gas while stopped to stage 2-step launch RPM.",
                    "Classic: smooth ramp | Sport: brisk | Aggressive: maximum bite.", "LAUNCH & BURNOUTS", false, false, true};
        case PauseRow::LaunchRpmPct:
            return {"Launch Target RPM", "LAUNCH TARGET RPM",
                    "Adaptive launch staging target as a percentage of each car's redline.",
                    "Range 30% to 90% (default 55%). Adapts automatically to every vehicle.", "", true, false, false, true};
        case PauseRow::LaunchTurboSpool:
            return {"Launch Turbo Spool", "LAUNCH TURBO SPOOL AUDIO",
                    "Builds live turbocharger spool audio while staging on Launch Control.",
                    "Works on turbo-fitted vehicles using the game's own turbo voice.", "", false, true, false, true};
        case PauseRow::BurnoutMode:
            return {"Standing Burnout", "STANDING BURNOUT MODE",
                    "Two-Pedal: brake+gas won't shift to reverse. Line-Lock: locks front wheels only!",
                    "Line-Lock clamps FL/FR via per-wheel physics so rear tires roast freely.", "", false, false, true};
        case PauseRow::RevLimiter:
            return {"Rev Limiter Style", "REV LIMITER STYLE",
                    "Stock: game default | Soft: smooth ceiling | Hard: crisp bouncing fuel cut.",
                    "Hard cut pairs with Exhaust Pops & Backfire Flames at redline.", "REVVING & EXHAUST", false, false, true};
        case PauseRow::FreeRevAudio:
            return {"Free-Rev Audio Pitch", "FREE-REV NEUTRAL AUDIO",
                    "Drives smooth engine audio pitch when revving in Neutral, Park, or clutch-in.",
                    "No lugging or silent revs when the drivetrain is decoupled.", "", false, true, false};
        case PauseRow::ExhaustPops:
            return {"Exhaust Pops & Bangs", "EXHAUST POPS & BANGS (SHIFTS & LIMITER)",
                    "Fires loud native exhaust pops on high-RPM gear shifts and hard rev limiter.",
                    "Pair with Exhaust Flames below to add supplemental tailpipe flame visuals.", "", false, true, false};
        case PauseRow::ExhaustPopMin:
            return {"Pops Min (Shift)", "MINIMUM POPS PER SHIFT",
                    "Minimum pops fired per qualifying gear shift (1 to 6).",
                    "Set Min < Max for organic random variation, or Min = Max for an exact count.", "", true, false, false, true};
        case PauseRow::ExhaustPopMax:
            return {"Pops Max (Shift)", "MAXIMUM POPS PER SHIFT",
                    "Maximum pops fired per qualifying gear shift (1 to 6).",
                    "Each shift picks a random count in [Min..Max]. Above 1 reveals Burst Interval.", "", true, false, false, true};
        case PauseRow::ExhaustPopIntervalMs:
            return {"Pop Burst Interval", "POP BURST INTERVAL",
                    "Delay between consecutive pops inside a multi-pop shift burst (50 ms to 300 ms).",
                    "Default 110 ms. Shorter values crackle rapidly; longer values space each bang.", "", true, false, false, true};
        case PauseRow::ExhaustPopMinRpm:
            return {"Pop Min RPM", "EXHAUST POP MINIMUM RPM",
                    "Minimum share of redline required for shifts to fire an exhaust pop (30% to 95%).",
                    "Lower values pop on casual shifts; higher values pop only near redline.", "", true, false, false, true};
        case PauseRow::ExhaustPopChance:
            return {"Pop Frequency", "EXHAUST POP CHANCE",
                    "Probability of firing a pop on qualifying shifts & hard limiter (10% to 100%).",
                    "Default 80%. Lower values make bangs more occasional and organic.", "", true, false, false, true};
        case PauseRow::OverrunBurble:
            return {"Overrun Burble on Lift", "OVERRUN BURBLE ON LIFT (OFF-THROTTLE)",
                    "Plays off-throttle exhaust crackles & burbles when you lift off the gas at speed.",
                    "Audio-only crackles; pair with Exhaust Flames to add flames without load or extend native flames.", "", false, true, false};
        case PauseRow::BurbleMaxPops:
            return {"Burble Max Pops", "MAX BURBLE POPS PER LIFT",
                    "Maximum number of crackle pops fired during a single throttle lift-off (1 to 12).",
                    "Default 6. Stops early if you get back on the gas or RPM drops.", "", true, false, false, true};
        case PauseRow::BurbleIntensity:
            return {"Burble Intensity", "BURBLE INTENSITY",
                    "Controls crackle cadence and pop density during overrun (10% to 100%).",
                    "Higher values fire faster, denser pops on throttle lift.", "", true, false, false, true};
        case PauseRow::BurbleDurationMs:
            return {"Burble Duration", "BURBLE DURATION",
                    "How long overrun burble persists after lifting off the gas (200 to 3000 ms).",
                    "Default 1200 ms. Cancels immediately when you get back on the throttle.", "", true, false, false, true};
        case PauseRow::BurbleMinRpmPct:
            return {"Burble Min RPM", "BURBLE MINIMUM RPM",
                    "Minimum share of redline required to trigger overrun burble (20% to 85%).",
                    "Raise this to keep low-RPM cruising quiet and only pop when pushing hard.", "", true, false, false, true};
        case PauseRow::BurbleMinSpeedMph:
            return {"Burble Min Speed", "BURBLE MINIMUM SPEED",
                    "Minimum road speed (MPH) required before overrun burble activates (0 to 80).",
                    "Set to 0 to allow stationary rev-lift burbles.", "", true, false, false, true};
        case PauseRow::ExhaustFlames:
            return {"Exhaust Flames", "TAILPIPE EXHAUST FLAMES & POP TUNE",
                    "Native: car's own/mod-shop flame + bang | Quickshift/Backfire: adds stock flames.",
                    "Non-flame pops play audio-only crackles; Flame Chance % fires loud bangs + flames.", "", false, false, true};
        case PauseRow::ExhaustFlamePopMin:
            return {"Flame Pops Min", "FLAME TUNE MINIMUM POPS",
                    "Minimum number of pops fired per qualifying lift-off or shift burst (1 to 6).",
                    "Picks a random count between Min and Max; each pop then rolls Flame Chance %.", "", true, false, false, true};
        case PauseRow::ExhaustFlamePopMax:
            return {"Flame Pops Max", "FLAME TUNE MAXIMUM POPS",
                    "Maximum number of pops fired per qualifying lift-off or shift burst (1 to 6).",
                    "Set equal to Min for an exact pop count per burst.", "", true, false, false, true};
        case PauseRow::ExhaustFlamePopIntervalMs:
            return {"Flame Pop Interval", "FLAME TUNE POP INTERVAL",
                    "Delay between consecutive pops inside a multi-pop burst (50 ms to 300 ms).",
                    "Default 110 ms. Lower values fire rapid crack-crack-crack bursts.", "", true, false, false, true};
        case PauseRow::ExhaustFlameMinRpm:
            return {"Flame Min RPM", "FLAME TUNE MINIMUM RPM",
                    "Minimum share of redline required for lift-offs & shifts to pop (30% to 95%).",
                    "Default 50%. Raise this to keep low-RPM cruising quiet.", "", true, false, false, true};
        case PauseRow::ExhaustFlamePopChance:
            return {"Flame Pop Frequency", "FLAME TUNE POP FREQUENCY",
                    "Chance that a qualifying lift-off or shift triggers a pop burst (10% to 100%).",
                    "Default 80%. Controls how often pops happen; Flame Chance % controls how many show flames.", "", true, false, false, true};
        case PauseRow::ExhaustFlameChance:
            return {"Flame Chance", "FLAME CHANCE PER POP",
                    "Percentage of pops that actually emit a visible tailpipe flame (5% to 100%, default 20%).",
                    "Audio-only bangs still play on non-flame pops for a realistic bang & flame tune.", "", true, false, false, true};
        case PauseRow::ExhaustFlameScale:
            return {"Flame Size", "EXHAUST FLAME SCALE",
                    "Scales the native exhaust flame particle size (25% to 200%).",
                    "Default 100%. Applies live to every exhaust outlet on the vehicle.", "", true, false, false, true};
        case PauseRow::ExhaustFlameIntervalMs:
            return {"Flame Interval", "EXHAUST FLAME INTERVAL",
                    "Minimum delay between consecutive flame flashes (100 ms to 1200 ms).",
                    "Default 320 ms. Lower values allow rapid-fire backfire chains.", "", true, false, false, true};
        case PauseRow::ExhaustSmoke:
            return {"Exhaust Smoke", "EXHAUST SMOKE",
                    "Emits exhaust smoke puffs on Free Rev or Under Heavy Load.",
                    "Extra-thick plumes on heavy diesel trucks and commercial vehicles.", "", false, false, true};

        // ---- TAB 2: ASSISTS ----
        case PauseRow::TcsMode:
            return {"Traction Control (TCS)", "TRACTION CONTROL (TCS)",
                    "Monitors real per-wheel speeds to trim throttle when rear tires spin.",
                    "Sport: allows playful slip | Full: tight grip. Auto-pauses during burnouts.", "DRIVING ASSISTS", false, false, true};
        case PauseRow::EscMode:
            return {"Stability Control (ESC)", "ELECTRONIC STABILITY CONTROL",
                    "Detects oversteer slides and brakes the outer front wheel to stabilize.",
                    "Sport: high slip threshold | Full: strict yaw correction.", "", false, false, true};
        case PauseRow::PowerSlideProtection:
            return {"Power-Slide Protection", "POWER-SLIDE PROTECTION",
                    "Yields gear lock and trims torque during deep uncontrolled slides.",
                    "Helps catch tank-slappers without spinning out.", "", false, true, false};
        case PauseRow::AutoClutchArmed:
            return {"Auto-Clutch When Armed", "AUTO-CLUTCH WHEN ARMED",
                    "Returns the clutch button (LB) to the game for drive-by aiming when armed.",
                    "Phone use, carjacking, and grapples are also automatically protected.", "REALISM & SAFETY", false, true, false};
        case PauseRow::StallEngine:
            return {"Stall Engine", "STALL ENGINE",
                    "Stalls the engine if lugged to a stop in 2nd+ gear without clutch.",
                    "Hold clutch + RT, or shift to Park/1st and tap RT to restart.", "", false, true, false};
        case PauseRow::EngineDamage:
            return {"Engine Wear", "ENGINE WEAR & DAMAGE",
                    "Light manual-mode engine wear from sustained redlining and bad shifts.",
                    "Clamped at 10% health floor so the vehicle never explodes.", "", false, true, false};
        case PauseRow::EngineDamageScale:
            return {"Engine Wear Scale", "ENGINE WEAR SCALE",
                    "Multiplier for engine wear rate (0.1x gentle to 5.0x punishing).",
                    "Default 1.0x (~0.4% per second on limiter after 2.5s grace).", "", true, false, false, true};
        case PauseRow::TruckRangeSplitter:
            return {"Range & Splitter", "HEAVY TRUCK RANGE & SPLITTER",
                    "Press L for Low/High Range (1.55x hill-climb torque) and K for Splitter Lo/Hi half-steps.",
                    "Auto: activates on commercial/industrial/utility trucks. HUD shows LO/HI+ badge.", "HEAVY TRUCKS & UTILITY", false, false, true};
        case PauseRow::JakeBrake:
            return {"Jake Brake", "JAKE BRAKE ENGINE RETARDER",
                    "Release the gas above ~11 mph in gear on a heavy truck to slow down via engine compression.",
                    "No extra button needed: engages automatically off-throttle and shows JAKE on the HUD.", "", false, true, false};

        // ---- TAB 3: HUD & GAUGES ----
        case PauseRow::SpeedUnit:
            return {"Speed Unit", "SPEED UNIT",
                    "Display road speed on the gauge in MPH or KM/H.",
                    "Applies live to the speedometer and drag timers.", "CORE GAUGE", false, false, true};
        case PauseRow::HudStartMode:
            return {"Startup Gauge", "STARTUP GAUGE MODE",
                    "Default gauge phase on launch: Verbose (full dial), Minimal (gear), or Off.",
                    "Hold D-Pad Down + B (or 0 on keyboard) to cycle anytime.", "", false, false, true};
        case PauseRow::HudSpeedometer:
            return {"Show Speedometer", "SHOW SPEEDOMETER",
                    "Displays road speed and unit beside the RPM dial.",
                    "Turn Off to hide speed while keeping RPM and gear if you use another speedometer mod.", "", false, true, false};
        case PauseRow::HudSize:
            return {"Gauge Size", "GAUGE SIZE",
                    "Diameter of the core tachometer dial at 1080p (75 px to 400 px).",
                    "Scales automatically with your screen resolution without moving widgets.", "", true, false, false};
        case PauseRow::HudWidgetScale:
            return {"Telemetry Widget Scale", "TELEMETRY & INSTRUMENT SCALE",
                    "Independently scales Boost, Fuel, Engine Sensors, G-Force Globe, Drift, and Drag cards.",
                    "Range 0.75x to 2.00x (default 1.35x). Auto-clamps cleanly inside the screen bounds.", "", true, false, false};
        case PauseRow::HudPassengerMode:
            return {"Passenger Mode", "PASSENGER MODE",
                    "When Off, hides the gauge whenever you ride as a passenger.",
                    "Turn On to keep viewing vehicle telemetry from passenger seats.", "", false, true, false};
        case PauseRow::HudBoostGauge:
            return {"Boost Gauge", "TURBO BOOST GAUGE",
                    "Displays live turbocharger boost (PSI) and peak boost on turbo cars.",
                    "Automatically hides on naturally aspirated and electric vehicles.", "INSTRUMENTS", false, true, false};
        case PauseRow::HudFuelGauge:
            return {"Fuel Gauge", "FUEL GAUGE",
                    "Displays live fuel tank level bar and remaining percentage.",
                    "Flashes amber/red when fuel drops below the low-fuel warning threshold.", "", false, true, false};
        case PauseRow::HudFuelWarnPct:
            return {"Low-Fuel Warning", "LOW-FUEL WARNING THRESHOLD",
                    "Fuel percentage at which the fuel gauge highlights a low-fuel alert.",
                    "Range 5% to 40% (default 15%).", "", true, false, false, true};
        case PauseRow::HudEngineSensors:
            return {"Engine & Climate Sensors", "UNDER-THE-HOOD SENSORS",
                    "Shows live coolant temp, engine load %, battery voltage, and ambient outside temp.",
                    "Toggle On to choose Celsius (\xC2\xB0""C) or Fahrenheit (\xC2\xB0""F) directly below.", "", false, true, false};
        case PauseRow::TempUnitRow:
            return {"Temperature Unit", "SENSOR TEMPERATURE UNIT",
                    "Choose Celsius (\xC2\xB0""C) or Fahrenheit (\xC2\xB0""F) for coolant and ambient temperatures.",
                    "Applies immediately to the Engine & Climate Sensors HUD card.", "", false, false, true, true};
        case PauseRow::HudShiftLight:
            return {"Shift Light & Launch LED", "SHIFT LIGHT & LAUNCH INDICATOR",
                    "Progressive RPM LED strip above the gauge plus Launch Control Ready light.",
                    "Flashes red near redline for instant peripheral shift cues.", "TELEMETRY & TIMERS", false, true, false};
        case PauseRow::HudPedalBars:
            return {"Pedal Bars", "LIVE PEDAL BARS",
                    "Compact vertical Gas (green), Brake (red), and Clutch (blue) input bars.",
                    "Great for dialing in clutch bite, heel-toe, and smooth trail braking.", "", false, true, false};
        case PauseRow::HudGforceGlobe:
            return {"G-Force Globe", "2D G-FORCE GLOBE",
                    "Live lateral and longitudinal acceleration plot with peak G readout.",
                    "Visualizes cornering grip, braking force, and launch pull.", "", false, true, false};
        case PauseRow::HudDriftTelemetry:
            return {"Drift Angle & Timer", "DRIFT SLIDE ANGLE & TIMER",
                    "Displays live slip angle in degrees and active drift chain duration.",
                    "Appears cleanly whenever the rear steps out past 8 degrees.", "", false, true, false};
        case PauseRow::HudShiftPreview:
            return {"Next-Gear RPM & Latency", "NEXT-GEAR RPM & SHIFT LATENCY",
                    "Shows projected RPM in the next gear and your last shift time in ms.",
                    "Helps time upshifts right into the meat of the powerband.", "", false, true, false};
        case PauseRow::HudDragTimers:
            return {"Drag & Accel Timers", "ACCELERATION & BRAKING TIMERS",
                    "Automatic 0-60, 0-100, 60-130, 1/4-mile trap, and 60-0 braking splits.",
                    "Arms automatically whenever you come to a full stop.", "", false, true, false};
        case PauseRow::HudEditPositions:
            return {"Customize HUD Positions", "CUSTOMIZE HUD POSITIONS",
                    "Independently place the RPM dial, Speedometer, Speed Unit, Shift Light, Pedals, and every widget.",
                    "Full pixel-accurate X/Y range clamped cleanly inside the game window. Press X anytime here.", "LAYOUT & POSITION", false, false, false};

        // ---- SUBMENU: HUD LAYOUT & POSITIONS ----
        case PauseRow::PosCoreX:
            return {"RPM & Gear X", "RPM & GEAR GAUGE X (PIXELS)",
                    "Horizontal position of the RPM dial with gear indicator inside (0 px to right edge).",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "RPM & GEAR GAUGE", false, false, true};
        case PauseRow::PosCoreY:
            return {"RPM & Gear Y", "RPM & GEAR GAUGE Y (PIXELS)",
                    "Vertical position of the RPM dial with gear indicator inside (0 px to bottom edge).",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true};
        case PauseRow::PosSpeedMode:
            return {"Speedometer Placement", "SPEEDOMETER PLACEMENT",
                    "Auto anchors the speed digits beside the RPM dial; Custom unlocks free X/Y placement.",
                    "Switch to Custom to move the speedometer digits anywhere on screen.", "SPEEDOMETER", false, false, true};
        case PauseRow::PosSpeedX:
            return {"Speedometer X", "SPEEDOMETER X (PIXELS)",
                    "Horizontal position of the speed readout in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosSpeedY:
            return {"Speedometer Y", "SPEEDOMETER Y (PIXELS)",
                    "Vertical position of the speed readout in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosSpeedUnitMode:
            return {"Speed Unit Placement", "SPEED UNIT PLACEMENT (MPH / KM/H)",
                    "Auto anchors MPH / KM/H directly above the speedometer; Custom unlocks free placement.",
                    "Switch to Custom to place the speed unit label anywhere on screen.", "SPEED UNIT", false, false, true};
        case PauseRow::PosSpeedUnitX:
            return {"Speed Unit X", "SPEED UNIT X (PIXELS)",
                    "Horizontal position of the MPH / KM/H label in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosSpeedUnitY:
            return {"Speed Unit Y", "SPEED UNIT Y (PIXELS)",
                    "Vertical position of the MPH / KM/H label in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosShiftLightMode:
            return {"Shift Light Placement", "SHIFT LIGHT & LAUNCH LED PLACEMENT",
                    "Auto centers the RPM shift LED strip above the dial; Custom unlocks free placement.",
                    "Switch to Custom to move the shift light bar anywhere on screen.", "SHIFT LIGHT", false, false, true};
        case PauseRow::PosShiftLightX:
            return {"Shift Light X", "SHIFT LIGHT X (PIXELS)",
                    "Horizontal position of the shift light bar in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosShiftLightY:
            return {"Shift Light Y", "SHIFT LIGHT Y (PIXELS)",
                    "Vertical position of the shift light bar in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosPedalsMode:
            return {"Pedal Bars Placement", "PEDAL BARS PLACEMENT",
                    "Auto attaches Pedal Bars beside the RPM dial; Custom unlocks free X/Y placement.",
                    "Switch to Custom to place Pedal Bars anywhere on screen.", "PEDAL BARS", false, false, true};
        case PauseRow::PosPedalsX:
            return {"Pedal Bars X", "PEDAL BARS X (PIXELS)",
                    "Horizontal position in pixels (0 px to right edge), clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosPedalsY:
            return {"Pedal Bars Y", "PEDAL BARS Y (PIXELS)",
                    "Vertical position in pixels (0 px to bottom edge), clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosBoostMode:
            return {"Boost Gauge Placement", "BOOST GAUGE PLACEMENT",
                    "Auto stacks Boost Gauge beside the dial; Custom unlocks free X/Y placement.",
                    "Switch to Custom to place Boost Gauge anywhere on screen.", "BOOST GAUGE", false, false, true};
        case PauseRow::PosBoostX:
            return {"Boost Gauge X", "BOOST GAUGE X (PIXELS)",
                    "Horizontal position of the Boost Gauge card in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosBoostY:
            return {"Boost Gauge Y", "BOOST GAUGE Y (PIXELS)",
                    "Vertical position of the Boost Gauge card in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosFuelMode:
            return {"Fuel Gauge Placement", "FUEL GAUGE PLACEMENT",
                    "Auto stacks Fuel Gauge beside the dial; Custom unlocks free X/Y placement.",
                    "Switch to Custom to place Fuel Gauge anywhere on screen.", "FUEL GAUGE", false, false, true};
        case PauseRow::PosFuelX:
            return {"Fuel Gauge X", "FUEL GAUGE X (PIXELS)",
                    "Horizontal position of the Fuel Gauge card in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosFuelY:
            return {"Fuel Gauge Y", "FUEL GAUGE Y (PIXELS)",
                    "Vertical position of the Fuel Gauge card in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosPreviewMode:
            return {"Next-Gear RPM Placement", "NEXT-GEAR RPM & LATENCY PLACEMENT",
                    "Auto stacks Next-Gear RPM & Shift Latency beside the dial; Custom unlocks free placement.",
                    "Switch to Custom to place this card anywhere on screen.", "NEXT-GEAR & LATENCY", false, false, true};
        case PauseRow::PosPreviewX:
            return {"Next-Gear RPM X", "NEXT-GEAR RPM & LATENCY X (PIXELS)",
                    "Horizontal position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosPreviewY:
            return {"Next-Gear RPM Y", "NEXT-GEAR RPM & LATENCY Y (PIXELS)",
                    "Vertical position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosSensorsMode:
            return {"Engine Sensors Placement", "ENGINE & CLIMATE SENSORS PLACEMENT",
                    "Auto stacks Engine & Climate Sensors beside the dial; Custom unlocks free placement.",
                    "Switch to Custom to place this card anywhere on screen.", "ENGINE & CLIMATE", false, false, true};
        case PauseRow::PosSensorsX:
            return {"Engine Sensors X", "ENGINE & CLIMATE SENSORS X (PIXELS)",
                    "Horizontal position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosSensorsY:
            return {"Engine Sensors Y", "ENGINE & CLIMATE SENSORS Y (PIXELS)",
                    "Vertical position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosDriftMode:
            return {"Drift Telemetry Placement", "DRIFT ANGLE & TIMER PLACEMENT",
                    "Auto stacks Drift Angle & Timer beside the dial; Custom unlocks free placement.",
                    "Switch to Custom to place this card anywhere on screen.", "DRIFT ANGLE & TIMER", false, false, true};
        case PauseRow::PosDriftX:
            return {"Drift Telemetry X", "DRIFT ANGLE & TIMER X (PIXELS)",
                    "Horizontal position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosDriftY:
            return {"Drift Telemetry Y", "DRIFT ANGLE & TIMER Y (PIXELS)",
                    "Vertical position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosGforceMode:
            return {"G-Force Globe Placement", "2D G-FORCE GLOBE PLACEMENT",
                    "Auto docks the G-Force Globe on the right; Custom unlocks free X/Y placement.",
                    "Switch to Custom to place the G-Force Globe anywhere on screen.", "G-FORCE GLOBE", false, false, true};
        case PauseRow::PosGforceX:
            return {"G-Force Globe X", "G-FORCE GLOBE X (PIXELS)",
                    "Horizontal position of the G-Force Globe in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosGforceY:
            return {"G-Force Globe Y", "G-FORCE GLOBE Y (PIXELS)",
                    "Vertical position of the G-Force Globe in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosDragMode:
            return {"Drag Timers Placement", "DRAG & ACCEL TIMERS PLACEMENT",
                    "Auto docks Drag & Accel Timers below G-Force; Custom unlocks free X/Y placement.",
                    "Switch to Custom to place Drag & Accel Timers anywhere on screen.", "DRAG & ACCEL TIMERS", false, false, true};
        case PauseRow::PosDragX:
            return {"Drag Timers X", "DRAG & ACCEL TIMERS X (PIXELS)",
                    "Horizontal position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosDragY:
            return {"Drag Timers Y", "DRAG & ACCEL TIMERS Y (PIXELS)",
                    "Vertical position in pixels, clamped inside window.",
                    "D-Pad Left/Right steps 10 px; Hold A + D-Pad Left/Right steps 50 px.", "", false, false, true, true};
        case PauseRow::PosResetAll:
            return {"Reset All HUD Positions", "RESET ALL HUD POSITIONS",
                    "Restores RPM & Gear Gauge to default (18.5%, 96.5%) and every other element back to Auto.",
                    "Press Accept to reset the entire HUD layout immediately.", "RESET", false, false, false};

        // ---- TAB 4: CONTROLS & SYSTEM ----
        case PauseRow::InputModeRow:
            return {"Input Mode", "INPUT MODE",
                    "Auto: both controller and keyboard work seamlessly together.",
                    "Choose Gamepad or Keyboard to restrict shifting to one device.", "CONTROLS", false, false, true};
        case PauseRow::PadShiftUp:
            return {"Shift Up (Pad)", "GAMEPAD SHIFT UP",
                    "Tap to shift up a gear. Press Shift Up + Shift Down together to toggle Manual / Auto.",
                    "Applies immediately and saves to NativeTransmission.ini.", "", false, false, true};
        case PauseRow::PadShiftDown:
            return {"Shift Down (Pad)", "GAMEPAD SHIFT DOWN",
                    "Tap to shift down. Hold ~1.2s while stopped to engage Park (P).",
                    "Press Shift Up + Shift Down together to toggle Manual / Auto.", "", false, false, true};
        case PauseRow::PadClutch:
            return {"Clutch (Pad)", "GAMEPAD CLUTCH",
                    "Hold to disengage the clutch in manual mode (or set to Off).",
                    "Applies live. Automatically returns to the game when armed if Auto-Clutch is On.", "", false, false, true};
        case PauseRow::PadHandsOff:
            return {"Hands-Off (Pad)", "GAMEPAD HANDS-OFF BUTTON",
                    "While held, all shift/clutch buttons pass through to normal game actions.",
                    "Also reveals the Gauge Cycle prompt when held inside a vehicle.", "", false, false, true};
        case PauseRow::PadGaugeToggle:
            return {"Gauge Cycle (Pad)", "GAMEPAD GAUGE CYCLE",
                    "Hold Hands-Off and press this button in a car to cycle Full -> Gear -> Off.",
                    "Set to Off to disable controller gauge cycling.", "", false, false, true};
        case PauseRow::KeyShiftUp:
            return {"Shift Up (Key)", "KEYBOARD SHIFT UP",
                    "Keyboard key to shift up a gear in manual mode (or Temp Manual in D).",
                    "Applies immediately and saves to NativeTransmission.ini.", "KEYBOARD", false, false, true};
        case PauseRow::KeyShiftDown:
            return {"Shift Down (Key)", "KEYBOARD SHIFT DOWN",
                    "Keyboard key to shift down. Hold ~1.2s while stopped for Park (P).",
                    "Applies immediately and saves to NativeTransmission.ini.", "", false, false, true};
        case PauseRow::KeyClutch:
            return {"Clutch (Key)", "KEYBOARD CLUTCH",
                    "Hold to disengage the clutch on keyboard (or set to Off).",
                    "Applies live.", "", false, false, true};
        case PauseRow::KeyToggle:
            return {"Manual/Auto (Key)", "KEYBOARD MANUAL / AUTO TOGGLE",
                    "Switches between Manual and Automatic mode on keyboard (or set to Off).",
                    "Applies live.", "", false, false, true};
        case PauseRow::KeyGauge:
            return {"Gauge Cycle (Key)", "KEYBOARD GAUGE CYCLE",
                    "Cycles the HUD gauge between Full, Gear-Only, and Off on keyboard.",
                    "Applies live.", "", false, false, true};
        case PauseRow::PauseMenuEntry:
            return {"Show Pause Menu Entry", "SHOW PAUSE MENU ENTRY",
                    "Controls whether Native Transmission appears in the Pause Menu.",
                    "If turned Off, set pause_menu = true in NativeTransmission.ini to restore.", "SYSTEM", false, true, false};
        case PauseRow::CheckUpdates:
            return {"Check for Updates", "CHECK FOR UPDATES",
                    "One-shot startup check for newer NativeTransmission releases on GitHub.",
                    "Never runs during gameplay; shows a single notice if an update is out.", "", false, true, false};
        case PauseRow::WarnOutdatedVise:
            return {"Warn Outdated VISE", "WARN OUTDATED VISE",
                    "Alerts on startup if your installed VISE version is below the recommended pin.",
                    "Keeps you informed when a VISE update unlocks new features or fixes.", "", false, true, false};
        case PauseRow::DiagnosticLog:
            return {"Diagnostic Logging", "DIAGNOSTIC LOGGING",
                    "Writes live gearbox and sensor snapshots to vise.log twice a second.",
                    "Leave Off for normal play; turn On when capturing a bug report.", "", false, true, false};
        case PauseRow::ResetDefaults:
            return {"Reset All to Defaults", "RESET ALL TO DEFAULTS",
                    "Restores every Native Transmission setting to its recommended default.",
                    "Press Accept to reset immediately and write NativeTransmission.ini.", "MAINTENANCE", false, false, false};
        default:
            return {"", "", "", "", "", false, false, false};
    }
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
        case PauseRow::PosBoostX:
        case PauseRow::PosBoostY:
        case PauseRow::PosFuelX:
        case PauseRow::PosFuelY:
        case PauseRow::PosPreviewX:
        case PauseRow::PosPreviewY:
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

void PauseMenuState::load_from(const Config& c) { cfg = c; }
void PauseMenuState::apply_to(Config& c) const { c = cfg; }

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

std::vector<PauseRow> PauseMenuState::visible_rows() const {
    std::vector<PauseRow> rows;
    rows.reserve(16);
    if (hud_layout_mode) {
        auto add_widget = [&](PauseRow mode_r, PauseRow x_r, PauseRow y_r, float cx, float cy) {
            rows.push_back(mode_r);
            if (cx >= 0.0f && cy >= 0.0f) {
                rows.push_back(x_r);
                rows.push_back(y_r);
            }
        };
        rows.push_back(PauseRow::PosCoreX);
        rows.push_back(PauseRow::PosCoreY);
        add_widget(PauseRow::PosSpeedMode, PauseRow::PosSpeedX, PauseRow::PosSpeedY, cfg.hud_speed_x, cfg.hud_speed_y);
        add_widget(PauseRow::PosSpeedUnitMode, PauseRow::PosSpeedUnitX, PauseRow::PosSpeedUnitY, cfg.hud_speed_unit_x, cfg.hud_speed_unit_y);
        add_widget(PauseRow::PosShiftLightMode, PauseRow::PosShiftLightX, PauseRow::PosShiftLightY, cfg.hud_shift_light_x, cfg.hud_shift_light_y);
        add_widget(PauseRow::PosPedalsMode, PauseRow::PosPedalsX, PauseRow::PosPedalsY, cfg.hud_pedals_x, cfg.hud_pedals_y);
        add_widget(PauseRow::PosBoostMode, PauseRow::PosBoostX, PauseRow::PosBoostY, cfg.hud_boost_x, cfg.hud_boost_y);
        add_widget(PauseRow::PosFuelMode, PauseRow::PosFuelX, PauseRow::PosFuelY, cfg.hud_fuel_x, cfg.hud_fuel_y);
        add_widget(PauseRow::PosPreviewMode, PauseRow::PosPreviewX, PauseRow::PosPreviewY, cfg.hud_preview_x, cfg.hud_preview_y);
        add_widget(PauseRow::PosSensorsMode, PauseRow::PosSensorsX, PauseRow::PosSensorsY, cfg.hud_sensors_x, cfg.hud_sensors_y);
        add_widget(PauseRow::PosDriftMode, PauseRow::PosDriftX, PauseRow::PosDriftY, cfg.hud_drift_x, cfg.hud_drift_y);
        add_widget(PauseRow::PosGforceMode, PauseRow::PosGforceX, PauseRow::PosGforceY, cfg.hud_gforce_x, cfg.hud_gforce_y);
        add_widget(PauseRow::PosDragMode, PauseRow::PosDragX, PauseRow::PosDragY, cfg.hud_drag_x, cfg.hud_drag_y);
        rows.push_back(PauseRow::PosResetAll);
        return rows;
    }
    switch (static_cast<PauseTab>(active_tab)) {
        case PauseTab::Transmission:
            rows.push_back(PauseRow::StartManual);
            rows.push_back(PauseRow::RealAutoMode);
            rows.push_back(PauseRow::StartGear);
            rows.push_back(PauseRow::RequireClutchToShift);
            rows.push_back(PauseRow::AutoDownshiftFirst);
            rows.push_back(PauseRow::ReverseLockoutMoving);
            rows.push_back(PauseRow::ClutchBite);
            rows.push_back(PauseRow::RevRetention);
            rows.push_back(PauseRow::OverRevLimit);
            rows.push_back(PauseRow::AutoFastShifts);
            rows.push_back(PauseRow::AutoTempManual);
            rows.push_back(PauseRow::AutoHoldGear);
            rows.push_back(PauseRow::IdleCreep);
            if (cfg.idle_creep) rows.push_back(PauseRow::CreepStrength);
            rows.push_back(PauseRow::ShiftThrottleCut);
            if (cfg.shift_throttle_cut) rows.push_back(PauseRow::ShiftThrottleCutMs);
            rows.push_back(PauseRow::EngineBraking);
            rows.push_back(PauseRow::AutoBrakeLights);
            break;

        case PauseTab::Performance:
            rows.push_back(PauseRow::LaunchControl);
            if (cfg.launch_control != LaunchMode::Off) {
                rows.push_back(PauseRow::LaunchRpmPct);
                rows.push_back(PauseRow::LaunchTurboSpool);
            }
            rows.push_back(PauseRow::BurnoutMode);
            rows.push_back(PauseRow::RevLimiter);
            rows.push_back(PauseRow::FreeRevAudio);
            rows.push_back(PauseRow::ExhaustPops);
            if (cfg.exhaust_pops) {
                rows.push_back(PauseRow::ExhaustPopMin);
                rows.push_back(PauseRow::ExhaustPopMax);
                if (cfg.exhaust_pop_max > 1u) rows.push_back(PauseRow::ExhaustPopIntervalMs);
                rows.push_back(PauseRow::ExhaustPopMinRpm);
                rows.push_back(PauseRow::ExhaustPopChance);
            }
            rows.push_back(PauseRow::OverrunBurble);
            if (cfg.overrun_burble) {
                rows.push_back(PauseRow::BurbleIntensity);
                rows.push_back(PauseRow::BurbleDurationMs);
                rows.push_back(PauseRow::BurbleMinRpmPct);
                rows.push_back(PauseRow::BurbleMinSpeedMph);
            }
            rows.push_back(PauseRow::ExhaustFlames);
            if (cfg.exhaust_flames != ExhaustFlameMode::Off) {
                rows.push_back(PauseRow::ExhaustFlamePopMin);
                rows.push_back(PauseRow::ExhaustFlamePopMax);
                if (cfg.exhaust_flame_pop_max > 1u) rows.push_back(PauseRow::ExhaustFlamePopIntervalMs);
                rows.push_back(PauseRow::ExhaustFlameMinRpm);
                rows.push_back(PauseRow::ExhaustFlamePopChance);
                rows.push_back(PauseRow::ExhaustFlameChance);
                if (cfg.exhaust_flames != ExhaustFlameMode::Native) {
                    rows.push_back(PauseRow::ExhaustFlameScale);
                }
                rows.push_back(PauseRow::ExhaustFlameIntervalMs);
            }
            rows.push_back(PauseRow::ExhaustSmoke);
            break;

        case PauseTab::Assists:
            rows.push_back(PauseRow::TcsMode);
            rows.push_back(PauseRow::EscMode);
            rows.push_back(PauseRow::PowerSlideProtection);
            rows.push_back(PauseRow::AutoClutchArmed);
            rows.push_back(PauseRow::StallEngine);
            rows.push_back(PauseRow::EngineDamage);
            if (cfg.engine_damage) rows.push_back(PauseRow::EngineDamageScale);
            rows.push_back(PauseRow::TruckRangeSplitter);
            rows.push_back(PauseRow::JakeBrake);
            break;

        case PauseTab::HudGauges:
            rows.push_back(PauseRow::SpeedUnit);
            rows.push_back(PauseRow::HudStartMode);
            rows.push_back(PauseRow::HudSpeedometer);
            rows.push_back(PauseRow::HudSize);
            rows.push_back(PauseRow::HudWidgetScale);
            rows.push_back(PauseRow::HudPassengerMode);
            rows.push_back(PauseRow::HudBoostGauge);
            rows.push_back(PauseRow::HudFuelGauge);
            if (cfg.hud_fuel_gauge) rows.push_back(PauseRow::HudFuelWarnPct);
            rows.push_back(PauseRow::HudEngineSensors);
            if (cfg.hud_engine_sensors) rows.push_back(PauseRow::TempUnitRow);
            rows.push_back(PauseRow::HudShiftLight);
            rows.push_back(PauseRow::HudPedalBars);
            rows.push_back(PauseRow::HudGforceGlobe);
            rows.push_back(PauseRow::HudDriftTelemetry);
            rows.push_back(PauseRow::HudShiftPreview);
            rows.push_back(PauseRow::HudDragTimers);
            rows.push_back(PauseRow::HudEditPositions);
            break;

        case PauseTab::System:
            rows.push_back(PauseRow::InputModeRow);
            if (cfg.input != InputMode::Keyboard) {
                rows.push_back(PauseRow::PadShiftUp);
                rows.push_back(PauseRow::PadShiftDown);
                rows.push_back(PauseRow::PadClutch);
                rows.push_back(PauseRow::PadHandsOff);
                rows.push_back(PauseRow::PadGaugeToggle);
            }
            if (cfg.input != InputMode::Gamepad) {
                rows.push_back(PauseRow::KeyShiftUp);
                rows.push_back(PauseRow::KeyShiftDown);
                rows.push_back(PauseRow::KeyClutch);
                rows.push_back(PauseRow::KeyToggle);
                rows.push_back(PauseRow::KeyGauge);
            }
            rows.push_back(PauseRow::PauseMenuEntry);
            rows.push_back(PauseRow::CheckUpdates);
            rows.push_back(PauseRow::WarnOutdatedVise);
            rows.push_back(PauseRow::DiagnosticLog);
            rows.push_back(PauseRow::ResetDefaults);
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
    if (!open) return;

    if (action.kind == PauseActionKind::Back) {
        if (hud_layout_mode) {
            hud_layout_mode = false;
            selected = saved_hud_selected;
            const auto back_rows = visible_rows();
            if (!back_rows.empty() && selected >= back_rows.size()) selected = back_rows.size() - 1;
            return;
        }
        close_requested = true;
        return;
    }
    if (action.kind == PauseActionKind::HudPositions) {
        if (!hud_layout_mode && active_tab == static_cast<std::size_t>(PauseTab::HudGauges)) {
            saved_hud_selected = selected;
            hud_layout_mode = true;
            selected = 0;
        }
        return;
    }
    if (action.kind == PauseActionKind::PrevTab) {
        if (hud_layout_mode) return;
        active_tab = (active_tab + kPauseTabCount - 1) % kPauseTabCount;
        selected = 0;
        return;
    }
    if (action.kind == PauseActionKind::NextTab) {
        if (hud_layout_mode) return;
        active_tab = (active_tab + 1) % kPauseTabCount;
        selected = 0;
        return;
    }

    auto rows = visible_rows();
    if (rows.empty()) return;
    if (selected >= rows.size()) selected = rows.size() - 1;

    if (action.kind == PauseActionKind::Up) {
        selected = (selected + rows.size() - 1) % rows.size();
        return;
    }
    if (action.kind == PauseActionKind::Down) {
        selected = (selected + 1) % rows.size();
        return;
    }

    const PauseRow row = rows[selected];
    if (action.kind == PauseActionKind::ResetRow) {
        const Config def{};
        switch (row) {
            case PauseRow::StartManual: cfg.start_mode = def.start_mode; cfg.start_manual = def.start_manual; dirty = true; break;
            case PauseRow::RealAutoMode: cfg.real_auto_mode = def.real_auto_mode; dirty = true; break;
            case PauseRow::StartGear: cfg.start_gear = def.start_gear; dirty = true; break;
            case PauseRow::RequireClutchToShift: cfg.require_clutch_to_shift = def.require_clutch_to_shift; dirty = true; break;
            case PauseRow::AutoDownshiftFirst: cfg.auto_downshift_first = def.auto_downshift_first; dirty = true; break;
            case PauseRow::ReverseLockoutMoving: cfg.reverse_lockout_moving = def.reverse_lockout_moving; dirty = true; break;
            case PauseRow::ClutchBite: cfg.clutch_bite = def.clutch_bite; dirty = true; break;
            case PauseRow::RevRetention: cfg.rev_retention = def.rev_retention; dirty = true; break;
            case PauseRow::OverRevLimit: cfg.over_rev_limit = def.over_rev_limit; dirty = true; break;
            case PauseRow::AutoFastShifts: cfg.auto_fast_shifts = def.auto_fast_shifts; dirty = true; break;
            case PauseRow::AutoTempManual: cfg.auto_temp_manual = def.auto_temp_manual; dirty = true; break;
            case PauseRow::AutoHoldGear: cfg.auto_hold_gear = def.auto_hold_gear; dirty = true; break;
            case PauseRow::IdleCreep: cfg.idle_creep = def.idle_creep; dirty = true; break;
            case PauseRow::CreepStrength: cfg.creep_strength = def.creep_strength; dirty = true; break;
            case PauseRow::ShiftThrottleCut: cfg.shift_throttle_cut = def.shift_throttle_cut; dirty = true; break;
            case PauseRow::ShiftThrottleCutMs: cfg.shift_throttle_cut_ms = def.shift_throttle_cut_ms; dirty = true; break;
            case PauseRow::EngineBraking: cfg.engine_braking = def.engine_braking; dirty = true; break;
            case PauseRow::AutoBrakeLights: cfg.auto_brake_lights = def.auto_brake_lights; dirty = true; break;
            case PauseRow::LaunchControl: cfg.launch_control = def.launch_control; dirty = true; break;
            case PauseRow::LaunchRpmPct: cfg.launch_rpm_pct = def.launch_rpm_pct; dirty = true; break;
            case PauseRow::LaunchTurboSpool: cfg.launch_turbo_spool = def.launch_turbo_spool; dirty = true; break;
            case PauseRow::BurnoutMode: cfg.burnout_mode = def.burnout_mode; dirty = true; break;
            case PauseRow::RevLimiter: cfg.rev_limiter = def.rev_limiter; dirty = true; break;
            case PauseRow::FreeRevAudio: cfg.free_rev_audio = def.free_rev_audio; dirty = true; break;
            case PauseRow::ExhaustPops: cfg.exhaust_pops = def.exhaust_pops; dirty = true; break;
            case PauseRow::ExhaustPopMin: cfg.exhaust_pop_min = def.exhaust_pop_min; if (cfg.exhaust_pop_max < cfg.exhaust_pop_min) cfg.exhaust_pop_max = cfg.exhaust_pop_min; dirty = true; break;
            case PauseRow::ExhaustPopMax: cfg.exhaust_pop_max = def.exhaust_pop_max; if (cfg.exhaust_pop_min > cfg.exhaust_pop_max) cfg.exhaust_pop_min = cfg.exhaust_pop_max; dirty = true; break;
            case PauseRow::ExhaustPopIntervalMs: cfg.exhaust_pop_interval_ms = def.exhaust_pop_interval_ms; dirty = true; break;
            case PauseRow::ExhaustPopMinRpm: cfg.exhaust_pop_min_rpm_pct = def.exhaust_pop_min_rpm_pct; dirty = true; break;
            case PauseRow::ExhaustPopChance: cfg.exhaust_pop_chance = def.exhaust_pop_chance; dirty = true; break;
            case PauseRow::OverrunBurble: cfg.overrun_burble = def.overrun_burble; dirty = true; break;
            case PauseRow::BurbleMaxPops: cfg.burble_max_pops = def.burble_max_pops; dirty = true; break;
            case PauseRow::BurbleIntensity: cfg.burble_intensity = def.burble_intensity; dirty = true; break;
            case PauseRow::BurbleDurationMs: cfg.burble_duration_ms = def.burble_duration_ms; dirty = true; break;
            case PauseRow::BurbleMinRpmPct: cfg.burble_min_rpm_pct = def.burble_min_rpm_pct; dirty = true; break;
            case PauseRow::BurbleMinSpeedMph: cfg.burble_min_speed_mph = def.burble_min_speed_mph; dirty = true; break;
            case PauseRow::ExhaustFlames: cfg.exhaust_flames = def.exhaust_flames; dirty = true; break;
            case PauseRow::ExhaustFlamePopMin:
                cfg.exhaust_flame_pop_min = def.exhaust_flame_pop_min;
                if (cfg.exhaust_flame_pop_max < cfg.exhaust_flame_pop_min) cfg.exhaust_flame_pop_max = cfg.exhaust_flame_pop_min;
                dirty = true; break;
            case PauseRow::ExhaustFlamePopMax:
                cfg.exhaust_flame_pop_max = def.exhaust_flame_pop_max;
                if (cfg.exhaust_flame_pop_min > cfg.exhaust_flame_pop_max) cfg.exhaust_flame_pop_min = cfg.exhaust_flame_pop_max;
                dirty = true; break;
            case PauseRow::ExhaustFlamePopIntervalMs: cfg.exhaust_flame_pop_interval_ms = def.exhaust_flame_pop_interval_ms; dirty = true; break;
            case PauseRow::ExhaustFlameMinRpm: cfg.exhaust_flame_min_rpm_pct = def.exhaust_flame_min_rpm_pct; dirty = true; break;
            case PauseRow::ExhaustFlamePopChance: cfg.exhaust_flame_pop_chance = def.exhaust_flame_pop_chance; dirty = true; break;
            case PauseRow::ExhaustFlameChance: cfg.exhaust_flame_chance = def.exhaust_flame_chance; dirty = true; break;
            case PauseRow::ExhaustFlameScale: cfg.exhaust_flame_scale = def.exhaust_flame_scale; dirty = true; break;
            case PauseRow::ExhaustFlameIntervalMs: cfg.exhaust_flame_interval_ms = def.exhaust_flame_interval_ms; dirty = true; break;
            case PauseRow::ExhaustSmoke: cfg.exhaust_smoke = def.exhaust_smoke; dirty = true; break;
            case PauseRow::TcsMode: cfg.tcs_mode = def.tcs_mode; dirty = true; break;
            case PauseRow::EscMode: cfg.esc_mode = def.esc_mode; dirty = true; break;
            case PauseRow::PowerSlideProtection: cfg.power_slide_protection = def.power_slide_protection; dirty = true; break;
            case PauseRow::AutoClutchArmed: cfg.auto_clutch_when_armed = def.auto_clutch_when_armed; dirty = true; break;
            case PauseRow::StallEngine: cfg.stall_engine = def.stall_engine; dirty = true; break;
            case PauseRow::EngineDamage: cfg.engine_damage = def.engine_damage; dirty = true; break;
            case PauseRow::EngineDamageScale: cfg.engine_damage_scale = def.engine_damage_scale; dirty = true; break;
            case PauseRow::TruckRangeSplitter: cfg.truck_range_splitter = def.truck_range_splitter; dirty = true; break;
            case PauseRow::JakeBrake: cfg.jake_brake = def.jake_brake; dirty = true; break;
            case PauseRow::SpeedUnit: cfg.speed_unit = def.speed_unit; dirty = true; break;
            case PauseRow::HudStartMode: cfg.hud_start_mode = def.hud_start_mode; dirty = true; break;
            case PauseRow::HudSpeedometer: cfg.hud_speedometer = def.hud_speedometer; dirty = true; break;
            case PauseRow::HudSize: cfg.hud_size = def.hud_size; dirty = true; break;
            case PauseRow::HudWidgetScale: cfg.hud_widget_scale = def.hud_widget_scale; dirty = true; break;
            case PauseRow::HudPassengerMode: cfg.hud_passenger_mode = def.hud_passenger_mode; dirty = true; break;
            case PauseRow::HudBoostGauge: cfg.hud_boost_gauge = def.hud_boost_gauge; dirty = true; break;
            case PauseRow::HudFuelGauge: cfg.hud_fuel_gauge = def.hud_fuel_gauge; dirty = true; break;
            case PauseRow::HudFuelWarnPct: cfg.hud_fuel_warn_pct = def.hud_fuel_warn_pct; dirty = true; break;
            case PauseRow::HudEngineSensors: cfg.hud_engine_sensors = def.hud_engine_sensors; dirty = true; break;
            case PauseRow::TempUnitRow: cfg.temp_unit = def.temp_unit; dirty = true; break;
            case PauseRow::HudShiftLight: cfg.hud_shift_light = def.hud_shift_light; dirty = true; break;
            case PauseRow::HudPedalBars: cfg.hud_pedal_bars = def.hud_pedal_bars; dirty = true; break;
            case PauseRow::HudGforceGlobe: cfg.hud_gforce_globe = def.hud_gforce_globe; dirty = true; break;
            case PauseRow::HudDriftTelemetry: cfg.hud_drift_telemetry = def.hud_drift_telemetry; dirty = true; break;
            case PauseRow::HudShiftPreview: cfg.hud_shift_preview = def.hud_shift_preview; dirty = true; break;
            case PauseRow::HudDragTimers: cfg.hud_drag_timers = def.hud_drag_timers; dirty = true; break;
            case PauseRow::PosCoreX: cfg.hud_x = def.hud_x; dirty = true; break;
            case PauseRow::PosCoreY: cfg.hud_y = def.hud_y; dirty = true; break;
            case PauseRow::PosSpeedMode: case PauseRow::PosSpeedX: case PauseRow::PosSpeedY:
                cfg.hud_speed_x = -1.0f; cfg.hud_speed_y = -1.0f; dirty = true; break;
            case PauseRow::PosSpeedUnitMode: case PauseRow::PosSpeedUnitX: case PauseRow::PosSpeedUnitY:
                cfg.hud_speed_unit_x = -1.0f; cfg.hud_speed_unit_y = -1.0f; dirty = true; break;
            case PauseRow::PosShiftLightMode: case PauseRow::PosShiftLightX: case PauseRow::PosShiftLightY:
                cfg.hud_shift_light_x = -1.0f; cfg.hud_shift_light_y = -1.0f; dirty = true; break;
            case PauseRow::PosPedalsMode: case PauseRow::PosPedalsX: case PauseRow::PosPedalsY:
                cfg.hud_pedals_x = -1.0f; cfg.hud_pedals_y = -1.0f; dirty = true; break;
            case PauseRow::PosBoostMode: case PauseRow::PosBoostX: case PauseRow::PosBoostY:
                cfg.hud_boost_x = -1.0f; cfg.hud_boost_y = -1.0f; dirty = true; break;
            case PauseRow::PosFuelMode: case PauseRow::PosFuelX: case PauseRow::PosFuelY:
                cfg.hud_fuel_x = -1.0f; cfg.hud_fuel_y = -1.0f; dirty = true; break;
            case PauseRow::PosPreviewMode: case PauseRow::PosPreviewX: case PauseRow::PosPreviewY:
                cfg.hud_preview_x = -1.0f; cfg.hud_preview_y = -1.0f; dirty = true; break;
            case PauseRow::PosSensorsMode: case PauseRow::PosSensorsX: case PauseRow::PosSensorsY:
                cfg.hud_sensors_x = -1.0f; cfg.hud_sensors_y = -1.0f; dirty = true; break;
            case PauseRow::PosDriftMode: case PauseRow::PosDriftX: case PauseRow::PosDriftY:
                cfg.hud_drift_x = -1.0f; cfg.hud_drift_y = -1.0f; dirty = true; break;
            case PauseRow::PosGforceMode: case PauseRow::PosGforceX: case PauseRow::PosGforceY:
                cfg.hud_gforce_x = -1.0f; cfg.hud_gforce_y = -1.0f; dirty = true; break;
            case PauseRow::PosDragMode: case PauseRow::PosDragX: case PauseRow::PosDragY:
                cfg.hud_drag_x = -1.0f; cfg.hud_drag_y = -1.0f; dirty = true; break;
            case PauseRow::InputModeRow: cfg.input = def.input; dirty = true; break;
            case PauseRow::PadShiftUp: cfg.shift_up = def.shift_up; dirty = true; break;
            case PauseRow::PadShiftDown: cfg.shift_down = def.shift_down; dirty = true; break;
            case PauseRow::PadClutch: cfg.clutch = def.clutch; dirty = true; break;
            case PauseRow::PadHandsOff: cfg.hands_off = def.hands_off; dirty = true; break;
            case PauseRow::PadGaugeToggle: cfg.gauge_toggle = def.gauge_toggle; dirty = true; break;
            case PauseRow::KeyShiftUp: cfg.keys.up = def.keys.up; dirty = true; break;
            case PauseRow::KeyShiftDown: cfg.keys.down = def.keys.down; dirty = true; break;
            case PauseRow::KeyClutch: cfg.keys.clutch = def.keys.clutch; dirty = true; break;
            case PauseRow::KeyToggle: cfg.keys.toggle = def.keys.toggle; dirty = true; break;
            case PauseRow::KeyGauge: cfg.keys.gauge = def.keys.gauge; dirty = true; break;
            case PauseRow::PauseMenuEntry: cfg.pause_menu = def.pause_menu; dirty = true; break;
            case PauseRow::CheckUpdates: cfg.check_updates = def.check_updates; dirty = true; break;
            case PauseRow::WarnOutdatedVise: cfg.warn_outdated_vise = def.warn_outdated_vise; dirty = true; break;
            case PauseRow::DiagnosticLog: cfg.log = def.log; dirty = true; break;
            default: break;
        }
        const auto next_rows = visible_rows();
        if (!next_rows.empty() && selected >= next_rows.size()) selected = next_rows.size() - 1;
        return;
    }
    const int dir = action.kind == PauseActionKind::Left ? -1 : 1;
    const bool lr = action.kind == PauseActionKind::Left || action.kind == PauseActionKind::Right;
    const bool accept = action.kind == PauseActionKind::Accept;
    const int mult = action.fast ? 5 : 1;

    auto flip = [&](bool& b) {
        if (lr || accept) {
            b = !b;
            dirty = true;
        }
    };

    switch (row) {
        case PauseRow::StartManual:
            if (lr || accept) {
                cfg.start_mode = cycle_enum(cfg.start_mode, dir, 3);
                cfg.start_manual = (cfg.start_mode == StartMode::Manual);
                dirty = true;
            }
            break;
        case PauseRow::RealAutoMode: flip(cfg.real_auto_mode); break;
        case PauseRow::StartGear:
            if (lr || accept) { cfg.start_gear = cycle_enum(cfg.start_gear, dir, 3); dirty = true; }
            break;
        case PauseRow::RequireClutchToShift: flip(cfg.require_clutch_to_shift); break;
        case PauseRow::AutoDownshiftFirst: flip(cfg.auto_downshift_first); break;
        case PauseRow::ReverseLockoutMoving: flip(cfg.reverse_lockout_moving); break;
        case PauseRow::ClutchBite:
            if (lr) { cfg.clutch_bite = round_step(clampf(cfg.clutch_bite + dir * 0.05f * mult, 0.10f, 0.90f), 0.05f); dirty = true; }
            break;
        case PauseRow::RevRetention: flip(cfg.rev_retention); break;
        case PauseRow::OverRevLimit:
            if (lr) { cfg.over_rev_limit = slot_to_over_rev(std::clamp(over_rev_to_slot(cfg.over_rev_limit) + dir * mult, 0, kOverRevSteps)); dirty = true; }
            break;
        case PauseRow::AutoFastShifts: flip(cfg.auto_fast_shifts); break;
        case PauseRow::AutoTempManual: flip(cfg.auto_temp_manual); break;
        case PauseRow::AutoHoldGear: flip(cfg.auto_hold_gear); break;
        case PauseRow::IdleCreep: flip(cfg.idle_creep); break;
        case PauseRow::CreepStrength:
            if (lr) { cfg.creep_strength = round_step(clampf(cfg.creep_strength + dir * 0.1f * mult, 0.2f, 2.0f), 0.1f); dirty = true; }
            break;
        case PauseRow::ShiftThrottleCut: flip(cfg.shift_throttle_cut); break;
        case PauseRow::ShiftThrottleCutMs:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.shift_throttle_cut_ms) + dir * 10 * mult, 20, 500);
                cfg.shift_throttle_cut_ms = static_cast<std::uint32_t>(next);
                dirty = true;
            }
            break;
        case PauseRow::EngineBraking:
            if (lr || accept) { cfg.engine_braking = cycle_enum(cfg.engine_braking, dir, 3); dirty = true; }
            break;
        case PauseRow::AutoBrakeLights: flip(cfg.auto_brake_lights); break;

        case PauseRow::LaunchControl:
            if (lr || accept) { cfg.launch_control = cycle_enum(cfg.launch_control, dir, 4); dirty = true; }
            break;
        case PauseRow::LaunchRpmPct:
            if (lr) { cfg.launch_rpm_pct = round_step(clampf(cfg.launch_rpm_pct + dir * 0.05f * mult, 0.30f, 0.90f), 0.05f); dirty = true; }
            break;
        case PauseRow::LaunchTurboSpool: flip(cfg.launch_turbo_spool); break;
        case PauseRow::BurnoutMode:
            if (lr || accept) { cfg.burnout_mode = cycle_enum(cfg.burnout_mode, dir, 3); dirty = true; }
            break;
        case PauseRow::RevLimiter:
            if (lr || accept) { cfg.rev_limiter = cycle_enum(cfg.rev_limiter, dir, 3); dirty = true; }
            break;
        case PauseRow::FreeRevAudio: flip(cfg.free_rev_audio); break;
        case PauseRow::ExhaustPops: flip(cfg.exhaust_pops); break;
        case PauseRow::ExhaustPopMin:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.exhaust_pop_min) + dir, 1, 6);
                cfg.exhaust_pop_min = static_cast<std::uint32_t>(next);
                if (cfg.exhaust_pop_max < cfg.exhaust_pop_min) cfg.exhaust_pop_max = cfg.exhaust_pop_min;
                dirty = true;
            }
            break;
        case PauseRow::ExhaustPopMax:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.exhaust_pop_max) + dir, 1, 6);
                cfg.exhaust_pop_max = static_cast<std::uint32_t>(next);
                if (cfg.exhaust_pop_min > cfg.exhaust_pop_max) cfg.exhaust_pop_min = cfg.exhaust_pop_max;
                dirty = true;
            }
            break;
        case PauseRow::ExhaustPopIntervalMs:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.exhaust_pop_interval_ms) + dir * 10 * mult, 50, 300);
                cfg.exhaust_pop_interval_ms = static_cast<std::uint32_t>(next);
                dirty = true;
            }
            break;
        case PauseRow::ExhaustPopMinRpm:
            if (lr) { cfg.exhaust_pop_min_rpm_pct = round_step(clampf(cfg.exhaust_pop_min_rpm_pct + dir * 0.05f * mult, 0.30f, 0.95f), 0.05f); dirty = true; }
            break;
        case PauseRow::ExhaustPopChance:
            if (lr) { cfg.exhaust_pop_chance = round_step(clampf(cfg.exhaust_pop_chance + dir * 0.05f * mult, 0.10f, 1.00f), 0.05f); dirty = true; }
            break;
        case PauseRow::OverrunBurble: flip(cfg.overrun_burble); break;
        case PauseRow::BurbleMaxPops:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.burble_max_pops) + dir * (action.fast ? 3 : 1), 1, 12);
                cfg.burble_max_pops = static_cast<std::uint32_t>(next);
                dirty = true;
            }
            break;
        case PauseRow::BurbleIntensity:
            if (lr) { cfg.burble_intensity = round_step(clampf(cfg.burble_intensity + dir * 0.05f * mult, 0.10f, 1.00f), 0.05f); dirty = true; }
            break;
        case PauseRow::BurbleDurationMs:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.burble_duration_ms) + dir * 100 * mult, 200, 3000);
                cfg.burble_duration_ms = static_cast<std::uint32_t>(next);
                dirty = true;
            }
            break;
        case PauseRow::BurbleMinRpmPct:
            if (lr) { cfg.burble_min_rpm_pct = round_step(clampf(cfg.burble_min_rpm_pct + dir * 0.05f * mult, 0.20f, 0.85f), 0.05f); dirty = true; }
            break;
        case PauseRow::BurbleMinSpeedMph:
            if (lr) { cfg.burble_min_speed_mph = round_step(clampf(cfg.burble_min_speed_mph + dir * 5.0f * mult, 0.0f, 80.0f), 5.0f); dirty = true; }
            break;
        case PauseRow::ExhaustFlames:
            if (lr || accept) { cfg.exhaust_flames = cycle_enum(cfg.exhaust_flames, dir, 4); dirty = true; }
            break;
        case PauseRow::ExhaustFlamePopMin:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.exhaust_flame_pop_min) + dir * (action.fast ? 2 : 1), 1, 6);
                cfg.exhaust_flame_pop_min = static_cast<std::uint32_t>(next);
                if (cfg.exhaust_flame_pop_max < cfg.exhaust_flame_pop_min) cfg.exhaust_flame_pop_max = cfg.exhaust_flame_pop_min;
                dirty = true;
            }
            break;
        case PauseRow::ExhaustFlamePopMax:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.exhaust_flame_pop_max) + dir * (action.fast ? 2 : 1), 1, 6);
                cfg.exhaust_flame_pop_max = static_cast<std::uint32_t>(next);
                if (cfg.exhaust_flame_pop_min > cfg.exhaust_flame_pop_max) cfg.exhaust_flame_pop_min = cfg.exhaust_flame_pop_max;
                dirty = true;
            }
            break;
        case PauseRow::ExhaustFlamePopIntervalMs:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.exhaust_flame_pop_interval_ms) + dir * 10 * mult, 50, 300);
                cfg.exhaust_flame_pop_interval_ms = static_cast<std::uint32_t>(next);
                dirty = true;
            }
            break;
        case PauseRow::ExhaustFlameMinRpm:
            if (lr) { cfg.exhaust_flame_min_rpm_pct = round_step(clampf(cfg.exhaust_flame_min_rpm_pct + dir * 0.05f * mult, 0.30f, 0.95f), 0.05f); dirty = true; }
            break;
        case PauseRow::ExhaustFlamePopChance:
            if (lr) { cfg.exhaust_flame_pop_chance = round_step(clampf(cfg.exhaust_flame_pop_chance + dir * 0.05f * mult, 0.10f, 1.00f), 0.05f); dirty = true; }
            break;
        case PauseRow::ExhaustFlameChance:
            if (lr) { cfg.exhaust_flame_chance = round_step(clampf(cfg.exhaust_flame_chance + dir * 0.05f * mult, 0.05f, 1.00f), 0.05f); dirty = true; }
            break;
        case PauseRow::ExhaustFlameScale:
            if (lr) { cfg.exhaust_flame_scale = round_step(clampf(cfg.exhaust_flame_scale + dir * 0.05f * mult, 0.25f, 2.00f), 0.05f); dirty = true; }
            break;
        case PauseRow::ExhaustFlameIntervalMs:
            if (lr) {
                const int next = std::clamp(static_cast<int>(cfg.exhaust_flame_interval_ms) + dir * 20 * mult, 100, 1200);
                cfg.exhaust_flame_interval_ms = static_cast<std::uint32_t>(next);
                dirty = true;
            }
            break;
        case PauseRow::ExhaustSmoke:
            if (lr || accept) { cfg.exhaust_smoke = cycle_enum(cfg.exhaust_smoke, dir, 3); dirty = true; }
            break;

        case PauseRow::TcsMode:
            if (lr || accept) { cfg.tcs_mode = cycle_enum(cfg.tcs_mode, dir, 3); dirty = true; }
            break;
        case PauseRow::EscMode:
            if (lr || accept) { cfg.esc_mode = cycle_enum(cfg.esc_mode, dir, 3); dirty = true; }
            break;
        case PauseRow::PowerSlideProtection: flip(cfg.power_slide_protection); break;
        case PauseRow::AutoClutchArmed: flip(cfg.auto_clutch_when_armed); break;
        case PauseRow::StallEngine: flip(cfg.stall_engine); break;
        case PauseRow::EngineDamage: flip(cfg.engine_damage); break;
        case PauseRow::EngineDamageScale:
            if (lr) { cfg.engine_damage_scale = round_step(clampf(cfg.engine_damage_scale + dir * 0.1f * mult, 0.1f, 5.0f), 0.1f); dirty = true; }
            break;
        case PauseRow::TruckRangeSplitter:
            if (lr || accept) { cfg.truck_range_splitter = cycle_enum(cfg.truck_range_splitter, dir, 3); dirty = true; }
            break;
        case PauseRow::JakeBrake: flip(cfg.jake_brake); break;

        case PauseRow::SpeedUnit:
            if (lr || accept) { cfg.speed_unit = (cfg.speed_unit == SpeedUnit::Mph) ? SpeedUnit::Kmh : SpeedUnit::Mph; dirty = true; }
            break;
        case PauseRow::HudStartMode:
            if (lr || accept) { cfg.hud_start_mode = cycle_enum(cfg.hud_start_mode, dir, 3); dirty = true; }
            break;
        case PauseRow::HudSpeedometer: flip(cfg.hud_speedometer); break;
        case PauseRow::HudSize:
            if (lr) { cfg.hud_size = round_step(clampf(cfg.hud_size + dir * 5.0f * mult, 75.0f, 400.0f), 5.0f); dirty = true; }
            break;
        case PauseRow::HudWidgetScale:
            if (lr) { cfg.hud_widget_scale = round_step(clampf(cfg.hud_widget_scale + dir * 0.05f * mult, 0.75f, 2.00f), 0.05f); dirty = true; }
            break;
        case PauseRow::HudPassengerMode: flip(cfg.hud_passenger_mode); break;
        case PauseRow::HudBoostGauge: flip(cfg.hud_boost_gauge); break;
        case PauseRow::HudFuelGauge: flip(cfg.hud_fuel_gauge); break;
        case PauseRow::HudFuelWarnPct:
            if (lr) { cfg.hud_fuel_warn_pct = round_step(clampf(cfg.hud_fuel_warn_pct + dir * 5.0f * mult, 5.0f, 40.0f), 5.0f); dirty = true; }
            break;
        case PauseRow::HudEngineSensors: flip(cfg.hud_engine_sensors); break;
        case PauseRow::TempUnitRow:
            if (lr || accept) {
                cfg.temp_unit = (cfg.temp_unit == TempUnit::Celsius) ? TempUnit::Fahrenheit : TempUnit::Celsius;
                dirty = true;
            }
            break;
        case PauseRow::HudShiftLight: flip(cfg.hud_shift_light); break;
        case PauseRow::HudPedalBars: flip(cfg.hud_pedal_bars); break;
        case PauseRow::HudGforceGlobe: flip(cfg.hud_gforce_globe); break;
        case PauseRow::HudDriftTelemetry: flip(cfg.hud_drift_telemetry); break;
        case PauseRow::HudShiftPreview: flip(cfg.hud_shift_preview); break;
        case PauseRow::HudDragTimers: flip(cfg.hud_drag_timers); break;
        case PauseRow::HudEditPositions:
            if (accept) {
                saved_hud_selected = selected;
                hud_layout_mode = true;
                selected = 0;
            }
            break;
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
        case PauseRow::PosBoostX:
        case PauseRow::PosBoostY:
        case PauseRow::PosFuelX:
        case PauseRow::PosFuelY:
        case PauseRow::PosPreviewX:
        case PauseRow::PosPreviewY:
        case PauseRow::PosSensorsX:
        case PauseRow::PosSensorsY:
        case PauseRow::PosDriftX:
        case PauseRow::PosDriftY:
        case PauseRow::PosGforceX:
        case PauseRow::PosGforceY:
        case PauseRow::PosDragX:
        case PauseRow::PosDragY:
            if (lr) {
                const float vw = std::max(640.0f, view_w);
                const float vh = std::max(360.0f, view_h);
                const HudLayout lay = compute_hud_layout(
                    vw, vh, cfg, cfg.hud_boost_gauge, cfg.hud_fuel_gauge, cfg.hud_shift_preview,
                    cfg.hud_engine_sensors, cfg.hud_drift_telemetry, cfg.hud_gforce_globe, cfg.hud_drag_timers);
                const float step_px = static_cast<float>(dir * (action.fast ? 50 : 10));
                auto step_pct = [&](float& pct, float dim, float box_sz, float pad, bool bottom_anchor) {
                    const float hi = std::max(pad, dim - box_sz - pad);
                    float cur_px = bottom_anchor ? (pct * 0.01f * dim - box_sz) : (pct * 0.01f * dim);
                    cur_px = clampf(std::round(cur_px) + step_px, pad, hi);
                    pct = bottom_anchor ? clampf(((cur_px + box_sz) / dim) * 100.0f, 0.0f, 100.0f)
                                        : clampf((cur_px / dim) * 100.0f, 0.0f, 100.0f);
                    dirty = true;
                };
                switch (row) {
                    case PauseRow::PosCoreX: step_pct(cfg.hud_x, vw, lay.core.w, 10.0f, false); break;
                    case PauseRow::PosCoreY: step_pct(cfg.hud_y, vh, lay.core.h, 10.0f, true); break;
                    case PauseRow::PosSpeedX: step_pct(cfg.hud_speed_x, vw, lay.speed.w, 10.0f, false); break;
                    case PauseRow::PosSpeedY: step_pct(cfg.hud_speed_y, vh, lay.speed.h, 10.0f, false); break;
                    case PauseRow::PosSpeedUnitX: step_pct(cfg.hud_speed_unit_x, vw, lay.speed_unit.w, 10.0f, false); break;
                    case PauseRow::PosSpeedUnitY: step_pct(cfg.hud_speed_unit_y, vh, lay.speed_unit.h, 10.0f, false); break;
                    case PauseRow::PosShiftLightX: step_pct(cfg.hud_shift_light_x, vw, lay.shift_light.w, 10.0f, false); break;
                    case PauseRow::PosShiftLightY: step_pct(cfg.hud_shift_light_y, vh, lay.shift_light.h, 10.0f, false); break;
                    case PauseRow::PosPedalsX: step_pct(cfg.hud_pedals_x, vw, lay.pedals.w, 12.0f, false); break;
                    case PauseRow::PosPedalsY: step_pct(cfg.hud_pedals_y, vh, lay.pedals.h, 12.0f, false); break;
                    case PauseRow::PosBoostX: step_pct(cfg.hud_boost_x, vw, lay.boost.w, 16.0f, false); break;
                    case PauseRow::PosBoostY: step_pct(cfg.hud_boost_y, vh, lay.boost.h, 16.0f, false); break;
                    case PauseRow::PosFuelX: step_pct(cfg.hud_fuel_x, vw, lay.fuel.w, 16.0f, false); break;
                    case PauseRow::PosFuelY: step_pct(cfg.hud_fuel_y, vh, lay.fuel.h, 16.0f, false); break;
                    case PauseRow::PosPreviewX: step_pct(cfg.hud_preview_x, vw, lay.preview.w, 16.0f, false); break;
                    case PauseRow::PosPreviewY: step_pct(cfg.hud_preview_y, vh, lay.preview.h, 16.0f, false); break;
                    case PauseRow::PosSensorsX: step_pct(cfg.hud_sensors_x, vw, lay.sensors.w, 16.0f, false); break;
                    case PauseRow::PosSensorsY: step_pct(cfg.hud_sensors_y, vh, lay.sensors.h, 16.0f, false); break;
                    case PauseRow::PosDriftX: step_pct(cfg.hud_drift_x, vw, lay.drift.w, 16.0f, false); break;
                    case PauseRow::PosDriftY: step_pct(cfg.hud_drift_y, vh, lay.drift.h, 16.0f, false); break;
                    case PauseRow::PosGforceX: step_pct(cfg.hud_gforce_x, vw, lay.gforce.w, 16.0f, false); break;
                    case PauseRow::PosGforceY: step_pct(cfg.hud_gforce_y, vh, lay.gforce.h, 16.0f, false); break;
                    case PauseRow::PosDragX: step_pct(cfg.hud_drag_x, vw, lay.drag.w, 16.0f, false); break;
                    case PauseRow::PosDragY: step_pct(cfg.hud_drag_y, vh, lay.drag.h, 16.0f, false); break;
                    default: break;
                }
            }
            break;
        case PauseRow::PosSpeedMode:
        case PauseRow::PosSpeedUnitMode:
        case PauseRow::PosShiftLightMode:
        case PauseRow::PosPedalsMode:
        case PauseRow::PosBoostMode:
        case PauseRow::PosFuelMode:
        case PauseRow::PosPreviewMode:
        case PauseRow::PosSensorsMode:
        case PauseRow::PosDriftMode:
        case PauseRow::PosGforceMode:
        case PauseRow::PosDragMode:
            if (lr || accept) {
                const float vw = std::max(640.0f, view_w);
                const float vh = std::max(360.0f, view_h);
                const HudLayout lay = compute_hud_layout(
                    vw, vh, cfg, cfg.hud_boost_gauge, cfg.hud_fuel_gauge, cfg.hud_shift_preview,
                    cfg.hud_engine_sensors, cfg.hud_drift_telemetry, cfg.hud_gforce_globe, cfg.hud_drag_timers);
                auto toggle_custom = [&](float& cx, float& cy, const HudRect& cur) {
                    if (cx < 0.0f || cy < 0.0f) {
                        cx = clampf((cur.x / vw) * 100.0f, 0.0f, 100.0f);
                        cy = clampf((cur.y / vh) * 100.0f, 0.0f, 100.0f);
                    } else {
                        cx = -1.0f;
                        cy = -1.0f;
                    }
                    dirty = true;
                };
                switch (row) {
                    case PauseRow::PosSpeedMode: toggle_custom(cfg.hud_speed_x, cfg.hud_speed_y, lay.speed); break;
                    case PauseRow::PosSpeedUnitMode: toggle_custom(cfg.hud_speed_unit_x, cfg.hud_speed_unit_y, lay.speed_unit); break;
                    case PauseRow::PosShiftLightMode: toggle_custom(cfg.hud_shift_light_x, cfg.hud_shift_light_y, lay.shift_light); break;
                    case PauseRow::PosPedalsMode: toggle_custom(cfg.hud_pedals_x, cfg.hud_pedals_y, lay.pedals); break;
                    case PauseRow::PosBoostMode: toggle_custom(cfg.hud_boost_x, cfg.hud_boost_y, lay.boost); break;
                    case PauseRow::PosFuelMode: toggle_custom(cfg.hud_fuel_x, cfg.hud_fuel_y, lay.fuel); break;
                    case PauseRow::PosPreviewMode: toggle_custom(cfg.hud_preview_x, cfg.hud_preview_y, lay.preview); break;
                    case PauseRow::PosSensorsMode: toggle_custom(cfg.hud_sensors_x, cfg.hud_sensors_y, lay.sensors); break;
                    case PauseRow::PosDriftMode: toggle_custom(cfg.hud_drift_x, cfg.hud_drift_y, lay.drift); break;
                    case PauseRow::PosGforceMode: toggle_custom(cfg.hud_gforce_x, cfg.hud_gforce_y, lay.gforce); break;
                    case PauseRow::PosDragMode: toggle_custom(cfg.hud_drag_x, cfg.hud_drag_y, lay.drag); break;
                    default: break;
                }
            }
            break;
        case PauseRow::PosResetAll:
            if (accept) {
                const Config def{};
                cfg.hud_x = def.hud_x;
                cfg.hud_y = def.hud_y;
                cfg.hud_speed_x = cfg.hud_speed_y = -1.0f;
                cfg.hud_speed_unit_x = cfg.hud_speed_unit_y = -1.0f;
                cfg.hud_shift_light_x = cfg.hud_shift_light_y = -1.0f;
                cfg.hud_pedals_x = cfg.hud_pedals_y = -1.0f;
                cfg.hud_boost_x = cfg.hud_boost_y = -1.0f;
                cfg.hud_fuel_x = cfg.hud_fuel_y = -1.0f;
                cfg.hud_preview_x = cfg.hud_preview_y = -1.0f;
                cfg.hud_sensors_x = cfg.hud_sensors_y = -1.0f;
                cfg.hud_drift_x = cfg.hud_drift_y = -1.0f;
                cfg.hud_gforce_x = cfg.hud_gforce_y = -1.0f;
                cfg.hud_drag_x = cfg.hud_drag_y = -1.0f;
                dirty = true;
            }
            break;

        case PauseRow::InputModeRow:
            if (lr || accept) { cfg.input = cycle_enum(cfg.input, dir, 3); dirty = true; }
            break;
        case PauseRow::PadShiftUp:
            if (lr || accept) {
                cfg.shift_up = cycle_pad_button(cfg.shift_up, dir, false, cfg.shift_down | cfg.hands_off);
                dirty = true;
            }
            break;
        case PauseRow::PadShiftDown:
            if (lr || accept) {
                cfg.shift_down = cycle_pad_button(cfg.shift_down, dir, false, cfg.shift_up | cfg.hands_off);
                dirty = true;
            }
            break;
        case PauseRow::PadClutch:
            if (lr || accept) {
                cfg.clutch = cycle_pad_button(cfg.clutch, dir, true, cfg.hands_off);
                dirty = true;
            }
            break;
        case PauseRow::PadHandsOff:
            if (lr || accept) {
                cfg.hands_off = cycle_pad_button(cfg.hands_off, dir, true,
                                                 cfg.shift_up | cfg.shift_down | cfg.clutch | cfg.gauge_toggle);
                dirty = true;
            }
            break;
        case PauseRow::PadGaugeToggle:
            if (lr || accept) {
                cfg.gauge_toggle = cycle_pad_button(cfg.gauge_toggle, dir, true, cfg.hands_off);
                dirty = true;
            }
            break;
        case PauseRow::KeyShiftUp:
            if (lr || accept) {
                cfg.keys.up = cycle_key_binding(cfg.keys.up, dir, false,
                                                {cfg.keys.down, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
                dirty = true;
            }
            break;
        case PauseRow::KeyShiftDown:
            if (lr || accept) {
                cfg.keys.down = cycle_key_binding(cfg.keys.down, dir, false,
                                                  {cfg.keys.up, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
                dirty = true;
            }
            break;
        case PauseRow::KeyClutch:
            if (lr || accept) {
                cfg.keys.clutch = cycle_key_binding(cfg.keys.clutch, dir, true,
                                                    {cfg.keys.up, cfg.keys.down, cfg.keys.toggle, cfg.keys.gauge});
                dirty = true;
            }
            break;
        case PauseRow::KeyToggle:
            if (lr || accept) {
                cfg.keys.toggle = cycle_key_binding(cfg.keys.toggle, dir, true,
                                                    {cfg.keys.up, cfg.keys.down, cfg.keys.clutch, cfg.keys.gauge});
                dirty = true;
            }
            break;
        case PauseRow::KeyGauge:
            if (lr || accept) {
                cfg.keys.gauge = cycle_key_binding(cfg.keys.gauge, dir, true,
                                                   {cfg.keys.up, cfg.keys.down, cfg.keys.clutch, cfg.keys.toggle});
                dirty = true;
            }
            break;

        case PauseRow::PauseMenuEntry: flip(cfg.pause_menu); break;
        case PauseRow::CheckUpdates: flip(cfg.check_updates); break;
        case PauseRow::WarnOutdatedVise: flip(cfg.warn_outdated_vise); break;
        case PauseRow::DiagnosticLog: flip(cfg.log); break;
        case PauseRow::ResetDefaults:
            if (accept) {
                const Config def{};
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
                cfg = def;
                cfg.input = saved_input;
                cfg.keys = saved_keys;
                cfg.shift_up = saved_up;
                cfg.shift_down = saved_down;
                cfg.clutch = saved_clutch;
                cfg.hands_off = saved_hands;
                cfg.gauge_toggle = saved_gtog;
                cfg.hud_x = saved_hx;
                cfg.hud_y = saved_hy;
                dirty = true;
            }
            break;
        default: break;
    }

    // Clamp selection if progressive disclosure collapsed rows below the current selection.
    const auto next_rows = visible_rows();
    if (!next_rows.empty() && selected >= next_rows.size()) {
        selected = next_rows.size() - 1;
    }
}

void PauseMenuState::set_slider_fraction(PauseRow row, float frac) {
    const float f = clampf(frac, 0.0f, 1.0f);
    switch (row) {
        case PauseRow::ClutchBite:
            cfg.clutch_bite = round_step(0.10f + f * 0.80f, 0.05f); dirty = true; break;
        case PauseRow::OverRevLimit:
            cfg.over_rev_limit = slot_to_over_rev(static_cast<int>(std::lround(f * kOverRevSteps))); dirty = true; break;
        case PauseRow::CreepStrength:
            cfg.creep_strength = round_step(0.2f + f * 1.8f, 0.1f); dirty = true; break;
        case PauseRow::ShiftThrottleCutMs:
            cfg.shift_throttle_cut_ms = static_cast<std::uint32_t>(std::lround((20.0f + f * 480.0f) / 10.0f) * 10); dirty = true; break;
        case PauseRow::LaunchRpmPct:
            cfg.launch_rpm_pct = round_step(0.30f + f * 0.60f, 0.05f); dirty = true; break;
        case PauseRow::ExhaustPopMin:
            cfg.exhaust_pop_min = static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(1.0f + f * 5.0f)), 1, 6));
            if (cfg.exhaust_pop_max < cfg.exhaust_pop_min) cfg.exhaust_pop_max = cfg.exhaust_pop_min;
            dirty = true; break;
        case PauseRow::ExhaustPopMax:
            cfg.exhaust_pop_max = static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(1.0f + f * 5.0f)), 1, 6));
            if (cfg.exhaust_pop_min > cfg.exhaust_pop_max) cfg.exhaust_pop_min = cfg.exhaust_pop_max;
            dirty = true; break;
        case PauseRow::ExhaustPopIntervalMs:
            cfg.exhaust_pop_interval_ms = static_cast<std::uint32_t>(std::lround((50.0f + f * 250.0f) / 10.0f) * 10); dirty = true; break;
        case PauseRow::ExhaustPopMinRpm:
            cfg.exhaust_pop_min_rpm_pct = round_step(0.30f + f * 0.65f, 0.05f); dirty = true; break;
        case PauseRow::ExhaustPopChance:
            cfg.exhaust_pop_chance = round_step(0.10f + f * 0.90f, 0.05f); dirty = true; break;
        case PauseRow::BurbleMaxPops:
            cfg.burble_max_pops = static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(1.0f + f * 11.0f)), 1, 12)); dirty = true; break;
        case PauseRow::BurbleIntensity:
            cfg.burble_intensity = round_step(0.10f + f * 0.90f, 0.05f); dirty = true; break;
        case PauseRow::BurbleDurationMs:
            cfg.burble_duration_ms = static_cast<std::uint32_t>(std::lround((200.0f + f * 2800.0f) / 100.0f) * 100); dirty = true; break;
        case PauseRow::BurbleMinRpmPct:
            cfg.burble_min_rpm_pct = round_step(0.20f + f * 0.65f, 0.05f); dirty = true; break;
        case PauseRow::BurbleMinSpeedMph:
            cfg.burble_min_speed_mph = round_step(f * 80.0f, 5.0f); dirty = true; break;
        case PauseRow::ExhaustFlamePopMin:
            cfg.exhaust_flame_pop_min = static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(1.0f + f * 5.0f)), 1, 6));
            if (cfg.exhaust_flame_pop_max < cfg.exhaust_flame_pop_min) cfg.exhaust_flame_pop_max = cfg.exhaust_flame_pop_min;
            dirty = true; break;
        case PauseRow::ExhaustFlamePopMax:
            cfg.exhaust_flame_pop_max = static_cast<std::uint32_t>(std::clamp(static_cast<int>(std::lround(1.0f + f * 5.0f)), 1, 6));
            if (cfg.exhaust_flame_pop_min > cfg.exhaust_flame_pop_max) cfg.exhaust_flame_pop_min = cfg.exhaust_flame_pop_max;
            dirty = true; break;
        case PauseRow::ExhaustFlamePopIntervalMs:
            cfg.exhaust_flame_pop_interval_ms = static_cast<std::uint32_t>(std::lround((50.0f + f * 250.0f) / 10.0f) * 10); dirty = true; break;
        case PauseRow::ExhaustFlameMinRpm:
            cfg.exhaust_flame_min_rpm_pct = round_step(0.30f + f * 0.65f, 0.05f); dirty = true; break;
        case PauseRow::ExhaustFlamePopChance:
            cfg.exhaust_flame_pop_chance = round_step(0.10f + f * 0.90f, 0.05f); dirty = true; break;
        case PauseRow::ExhaustFlameChance:
            cfg.exhaust_flame_chance = round_step(0.05f + f * 0.95f, 0.05f); dirty = true; break;
        case PauseRow::ExhaustFlameScale:
            cfg.exhaust_flame_scale = round_step(0.25f + f * 1.75f, 0.05f); dirty = true; break;
        case PauseRow::ExhaustFlameIntervalMs:
            cfg.exhaust_flame_interval_ms = static_cast<std::uint32_t>(std::lround((100.0f + f * 1100.0f) / 20.0f) * 20); dirty = true; break;
        case PauseRow::EngineDamageScale:
            cfg.engine_damage_scale = round_step(0.1f + f * 4.9f, 0.1f); dirty = true; break;
        case PauseRow::HudSize:
            cfg.hud_size = round_step(75.0f + f * 325.0f, 5.0f); dirty = true; break;
        case PauseRow::HudWidgetScale:
            cfg.hud_widget_scale = round_step(0.75f + f * 1.25f, 0.05f); dirty = true; break;
        case PauseRow::HudFuelWarnPct:
            cfg.hud_fuel_warn_pct = round_step(5.0f + f * 35.0f, 5.0f); dirty = true; break;
        default: break;
    }
}

float PauseMenuState::slider_fraction(PauseRow row) const {
    switch (row) {
        case PauseRow::ClutchBite: return clampf((cfg.clutch_bite - 0.10f) / 0.80f, 0.0f, 1.0f);
        case PauseRow::OverRevLimit: return static_cast<float>(over_rev_to_slot(cfg.over_rev_limit)) / static_cast<float>(kOverRevSteps);
        case PauseRow::CreepStrength: return clampf((cfg.creep_strength - 0.2f) / 1.8f, 0.0f, 1.0f);
        case PauseRow::ShiftThrottleCutMs: return clampf((static_cast<float>(cfg.shift_throttle_cut_ms) - 20.0f) / 480.0f, 0.0f, 1.0f);
        case PauseRow::LaunchRpmPct: return clampf((cfg.launch_rpm_pct - 0.30f) / 0.60f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopMin: return clampf((static_cast<float>(cfg.exhaust_pop_min) - 1.0f) / 5.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopMax: return clampf((static_cast<float>(cfg.exhaust_pop_max) - 1.0f) / 5.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopIntervalMs: return clampf((static_cast<float>(cfg.exhaust_pop_interval_ms) - 50.0f) / 250.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopMinRpm: return clampf((cfg.exhaust_pop_min_rpm_pct - 0.30f) / 0.65f, 0.0f, 1.0f);
        case PauseRow::ExhaustPopChance: return clampf((cfg.exhaust_pop_chance - 0.10f) / 0.90f, 0.0f, 1.0f);
        case PauseRow::BurbleMaxPops: return clampf((static_cast<float>(cfg.burble_max_pops) - 1.0f) / 11.0f, 0.0f, 1.0f);
        case PauseRow::BurbleIntensity: return clampf((cfg.burble_intensity - 0.10f) / 0.90f, 0.0f, 1.0f);
        case PauseRow::BurbleDurationMs: return clampf((static_cast<float>(cfg.burble_duration_ms) - 200.0f) / 2800.0f, 0.0f, 1.0f);
        case PauseRow::BurbleMinRpmPct: return clampf((cfg.burble_min_rpm_pct - 0.20f) / 0.65f, 0.0f, 1.0f);
        case PauseRow::BurbleMinSpeedMph: return clampf(cfg.burble_min_speed_mph / 80.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlamePopMin: return clampf((static_cast<float>(cfg.exhaust_flame_pop_min) - 1.0f) / 5.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlamePopMax: return clampf((static_cast<float>(cfg.exhaust_flame_pop_max) - 1.0f) / 5.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlamePopIntervalMs: return clampf((static_cast<float>(cfg.exhaust_flame_pop_interval_ms) - 50.0f) / 250.0f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlameMinRpm: return clampf((cfg.exhaust_flame_min_rpm_pct - 0.30f) / 0.65f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlamePopChance: return clampf((cfg.exhaust_flame_pop_chance - 0.10f) / 0.90f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlameChance: return clampf((cfg.exhaust_flame_chance - 0.05f) / 0.95f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlameScale: return clampf((cfg.exhaust_flame_scale - 0.25f) / 1.75f, 0.0f, 1.0f);
        case PauseRow::ExhaustFlameIntervalMs: return clampf((static_cast<float>(cfg.exhaust_flame_interval_ms) - 100.0f) / 1100.0f, 0.0f, 1.0f);
        case PauseRow::EngineDamageScale: return clampf((cfg.engine_damage_scale - 0.1f) / 4.9f, 0.0f, 1.0f);
        case PauseRow::HudSize: return clampf((cfg.hud_size - 75.0f) / 325.0f, 0.0f, 1.0f);
        case PauseRow::HudWidgetScale: return clampf((cfg.hud_widget_scale - 0.75f) / 1.25f, 0.0f, 1.0f);
        case PauseRow::HudFuelWarnPct: return clampf((cfg.hud_fuel_warn_pct - 5.0f) / 35.0f, 0.0f, 1.0f);
        default: return 0.0f;
    }
}

bool PauseMenuState::toggle_value(PauseRow row) const {
    switch (row) {
        case PauseRow::StartManual: return cfg.start_manual;
        case PauseRow::RealAutoMode: return cfg.real_auto_mode;
        case PauseRow::RequireClutchToShift: return cfg.require_clutch_to_shift;
        case PauseRow::AutoDownshiftFirst: return cfg.auto_downshift_first;
        case PauseRow::ReverseLockoutMoving: return cfg.reverse_lockout_moving;
        case PauseRow::RevRetention: return cfg.rev_retention;
        case PauseRow::AutoFastShifts: return cfg.auto_fast_shifts;
        case PauseRow::AutoTempManual: return cfg.auto_temp_manual;
        case PauseRow::AutoHoldGear: return cfg.auto_hold_gear;
        case PauseRow::IdleCreep: return cfg.idle_creep;
        case PauseRow::ShiftThrottleCut: return cfg.shift_throttle_cut;
        case PauseRow::AutoBrakeLights: return cfg.auto_brake_lights;
        case PauseRow::LaunchTurboSpool: return cfg.launch_turbo_spool;
        case PauseRow::FreeRevAudio: return cfg.free_rev_audio;
        case PauseRow::ExhaustPops: return cfg.exhaust_pops;
        case PauseRow::OverrunBurble: return cfg.overrun_burble;
        case PauseRow::PowerSlideProtection: return cfg.power_slide_protection;
        case PauseRow::AutoClutchArmed: return cfg.auto_clutch_when_armed;
        case PauseRow::StallEngine: return cfg.stall_engine;
        case PauseRow::EngineDamage: return cfg.engine_damage;
        case PauseRow::JakeBrake: return cfg.jake_brake;
        case PauseRow::HudSpeedometer: return cfg.hud_speedometer;
        case PauseRow::HudPassengerMode: return cfg.hud_passenger_mode;
        case PauseRow::HudBoostGauge: return cfg.hud_boost_gauge;
        case PauseRow::HudFuelGauge: return cfg.hud_fuel_gauge;
        case PauseRow::HudEngineSensors: return cfg.hud_engine_sensors;
        case PauseRow::HudShiftLight: return cfg.hud_shift_light;
        case PauseRow::HudPedalBars: return cfg.hud_pedal_bars;
        case PauseRow::HudGforceGlobe: return cfg.hud_gforce_globe;
        case PauseRow::HudDriftTelemetry: return cfg.hud_drift_telemetry;
        case PauseRow::HudShiftPreview: return cfg.hud_shift_preview;
        case PauseRow::HudDragTimers: return cfg.hud_drag_timers;
        case PauseRow::PauseMenuEntry: return cfg.pause_menu;
        case PauseRow::CheckUpdates: return cfg.check_updates;
        case PauseRow::WarnOutdatedVise: return cfg.warn_outdated_vise;
        case PauseRow::DiagnosticLog: return cfg.log;
        default: return false;
    }
}

std::pair<std::size_t, std::size_t> PauseMenuState::selector_position(PauseRow row) const {
    switch (row) {
        case PauseRow::StartManual: return {static_cast<std::size_t>(cfg.start_mode) + 1, 3};
        case PauseRow::StartGear: return {static_cast<std::size_t>(cfg.start_gear) + 1, 3};
        case PauseRow::EngineBraking: return {static_cast<std::size_t>(cfg.engine_braking) + 1, 3};
        case PauseRow::LaunchControl: return {static_cast<std::size_t>(cfg.launch_control) + 1, 4};
        case PauseRow::BurnoutMode: return {static_cast<std::size_t>(cfg.burnout_mode) + 1, 3};
        case PauseRow::RevLimiter: return {static_cast<std::size_t>(cfg.rev_limiter) + 1, 3};
        case PauseRow::ExhaustFlames: return {static_cast<std::size_t>(cfg.exhaust_flames) + 1, 4};
        case PauseRow::ExhaustSmoke: return {static_cast<std::size_t>(cfg.exhaust_smoke) + 1, 3};
        case PauseRow::TcsMode: return {static_cast<std::size_t>(cfg.tcs_mode) + 1, 3};
        case PauseRow::EscMode: return {static_cast<std::size_t>(cfg.esc_mode) + 1, 3};
        case PauseRow::TruckRangeSplitter: return {static_cast<std::size_t>(cfg.truck_range_splitter) + 1, 3};
        case PauseRow::SpeedUnit: return {cfg.speed_unit == SpeedUnit::Mph ? 1u : 2u, 2};
        case PauseRow::TempUnitRow: return {cfg.temp_unit == TempUnit::Celsius ? 1u : 2u, 2};
        case PauseRow::PosSpeedMode: return {cfg.hud_speed_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosSpeedUnitMode: return {cfg.hud_speed_unit_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosShiftLightMode: return {cfg.hud_shift_light_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosPedalsMode: return {cfg.hud_pedals_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosBoostMode: return {cfg.hud_boost_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosFuelMode: return {cfg.hud_fuel_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosPreviewMode: return {cfg.hud_preview_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosSensorsMode: return {cfg.hud_sensors_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosDriftMode: return {cfg.hud_drift_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosGforceMode: return {cfg.hud_gforce_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::PosDragMode: return {cfg.hud_drag_x < 0.0f ? 1u : 2u, 2};
        case PauseRow::HudStartMode: return {static_cast<std::size_t>(cfg.hud_start_mode) + 1, 3};
        case PauseRow::InputModeRow: return {static_cast<std::size_t>(cfg.input) + 1, 3};
        case PauseRow::PadShiftUp: return pad_button_pos(cfg.shift_up, false, cfg.shift_down | cfg.hands_off);
        case PauseRow::PadShiftDown: return pad_button_pos(cfg.shift_down, false, cfg.shift_up | cfg.hands_off);
        case PauseRow::PadClutch: return pad_button_pos(cfg.clutch, true, cfg.hands_off);
        case PauseRow::PadHandsOff:
            return pad_button_pos(cfg.hands_off, true, cfg.shift_up | cfg.shift_down | cfg.clutch | cfg.gauge_toggle);
        case PauseRow::PadGaugeToggle: return pad_button_pos(cfg.gauge_toggle, true, cfg.hands_off);
        case PauseRow::KeyShiftUp:
            return key_binding_pos(cfg.keys.up, false, {cfg.keys.down, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
        case PauseRow::KeyShiftDown:
            return key_binding_pos(cfg.keys.down, false, {cfg.keys.up, cfg.keys.clutch, cfg.keys.toggle, cfg.keys.gauge});
        case PauseRow::KeyClutch:
            return key_binding_pos(cfg.keys.clutch, true, {cfg.keys.up, cfg.keys.down, cfg.keys.toggle, cfg.keys.gauge});
        case PauseRow::KeyToggle:
            return key_binding_pos(cfg.keys.toggle, true, {cfg.keys.up, cfg.keys.down, cfg.keys.clutch, cfg.keys.gauge});
        case PauseRow::KeyGauge:
            return key_binding_pos(cfg.keys.gauge, true, {cfg.keys.up, cfg.keys.down, cfg.keys.clutch, cfg.keys.toggle});
        default: return {0, 0};
    }
}

bool PauseMenuState::is_pad_binding_row(PauseRow row) const {
    return row == PauseRow::PadShiftUp || row == PauseRow::PadShiftDown || row == PauseRow::PadClutch ||
           row == PauseRow::PadHandsOff || row == PauseRow::PadGaugeToggle;
}

std::uint32_t PauseMenuState::pad_binding_button(PauseRow row) const {
    switch (row) {
        case PauseRow::PadShiftUp: return cfg.shift_up;
        case PauseRow::PadShiftDown: return cfg.shift_down;
        case PauseRow::PadClutch: return cfg.clutch;
        case PauseRow::PadHandsOff: return cfg.hands_off;
        case PauseRow::PadGaugeToggle: return cfg.gauge_toggle;
        default: return 0u;
    }
}

std::string PauseMenuState::value_label(PauseRow row, bool is_gamepad, std::uint8_t gamepad_kind) const {
    const auto meta = pause_row_meta(row);
    if (meta.is_toggle) return toggle_value(row) ? "On" : "Off";

    switch (row) {
        case PauseRow::StartManual:
            return cfg.start_mode == StartMode::NativeAuto ? "Native Auto"
                 : (cfg.start_mode == StartMode::RealAuto ? "Real Auto" : "Manual");
        case PauseRow::StartGear:
            return cfg.start_gear == StartGear::First ? "1st" : (cfg.start_gear == StartGear::Neutral ? "Neutral" : "Park");
        case PauseRow::ClutchBite: return fmt_pct(cfg.clutch_bite);
        case PauseRow::OverRevLimit: return cfg.over_rev_limit <= 0.0f ? "Off" : (fmt_fixed2(cfg.over_rev_limit) + "x");
        case PauseRow::CreepStrength: return fmt_fixed1(cfg.creep_strength) + "x";
        case PauseRow::ShiftThrottleCutMs: return std::to_string(cfg.shift_throttle_cut_ms) + " ms";
        case PauseRow::EngineBraking:
            return cfg.engine_braking == EngineBrakeMode::Off ? "Off" : (cfg.engine_braking == EngineBrakeMode::Normal ? "Normal" : "Strong");
        case PauseRow::LaunchControl:
            switch (cfg.launch_control) {
                case LaunchMode::Off: return "Off";
                case LaunchMode::Classic: return "Classic";
                case LaunchMode::Sport: return "Sport";
                case LaunchMode::Aggressive: return "Aggressive";
            }
            return "Off";
        case PauseRow::LaunchRpmPct: return fmt_pct(cfg.launch_rpm_pct);
        case PauseRow::ExhaustPopMin: return std::to_string(cfg.exhaust_pop_min);
        case PauseRow::ExhaustPopMax: return std::to_string(cfg.exhaust_pop_max);
        case PauseRow::ExhaustPopIntervalMs: return std::to_string(cfg.exhaust_pop_interval_ms) + " ms";
        case PauseRow::ExhaustPopMinRpm: return fmt_pct(cfg.exhaust_pop_min_rpm_pct);
        case PauseRow::ExhaustPopChance: return fmt_pct(cfg.exhaust_pop_chance);
        case PauseRow::BurbleMaxPops: return std::to_string(cfg.burble_max_pops);
        case PauseRow::BurnoutMode:
            return cfg.burnout_mode == BurnoutMode::Off ? "Off" : (cfg.burnout_mode == BurnoutMode::TwoPedal ? "Two-Pedal" : "Line-Lock");
        case PauseRow::RevLimiter:
            return cfg.rev_limiter == RevLimiterMode::Stock ? "Stock" : (cfg.rev_limiter == RevLimiterMode::Soft ? "Soft" : "Hard Cut");
        case PauseRow::BurbleIntensity: return fmt_pct(cfg.burble_intensity);
        case PauseRow::BurbleDurationMs: return std::to_string(cfg.burble_duration_ms) + " ms";
        case PauseRow::BurbleMinRpmPct: return fmt_pct(cfg.burble_min_rpm_pct);
        case PauseRow::BurbleMinSpeedMph: return std::to_string(static_cast<int>(std::lround(cfg.burble_min_speed_mph))) + " mph";
        case PauseRow::ExhaustFlames:
            return cfg.exhaust_flames == ExhaustFlameMode::Off ? "Off"
                 : (cfg.exhaust_flames == ExhaustFlameMode::Native ? "Native"
                 : (cfg.exhaust_flames == ExhaustFlameMode::Quickshift ? "Quickshift" : "Backfire"));
        case PauseRow::ExhaustFlamePopMin: return std::to_string(cfg.exhaust_flame_pop_min);
        case PauseRow::ExhaustFlamePopMax: return std::to_string(cfg.exhaust_flame_pop_max);
        case PauseRow::ExhaustFlamePopIntervalMs: return std::to_string(cfg.exhaust_flame_pop_interval_ms) + " ms";
        case PauseRow::ExhaustFlameMinRpm: return fmt_pct(cfg.exhaust_flame_min_rpm_pct);
        case PauseRow::ExhaustFlamePopChance: return fmt_pct(cfg.exhaust_flame_pop_chance);
        case PauseRow::ExhaustFlameChance: return fmt_pct(cfg.exhaust_flame_chance);
        case PauseRow::ExhaustFlameScale: return fmt_pct(cfg.exhaust_flame_scale);
        case PauseRow::ExhaustFlameIntervalMs: return std::to_string(cfg.exhaust_flame_interval_ms) + " ms";
        case PauseRow::ExhaustSmoke:
            return cfg.exhaust_smoke == ExhaustSmokeMode::Off ? "Off" : (cfg.exhaust_smoke == ExhaustSmokeMode::FreeRev ? "Free Rev" : "Under Load");
        case PauseRow::TcsMode:
            return cfg.tcs_mode == AssistLevel::Off ? "Off" : (cfg.tcs_mode == AssistLevel::Sport ? "Sport" : "Full");
        case PauseRow::EscMode:
            return cfg.esc_mode == AssistLevel::Off ? "Off" : (cfg.esc_mode == AssistLevel::Sport ? "Sport" : "Full");
        case PauseRow::EngineDamageScale: return fmt_fixed1(cfg.engine_damage_scale) + "x";
        case PauseRow::TruckRangeSplitter:
            return cfg.truck_range_splitter == TruckMode::Off ? "Off" : (cfg.truck_range_splitter == TruckMode::Auto ? "Auto" : "Always");
        case PauseRow::SpeedUnit: return cfg.speed_unit == SpeedUnit::Mph ? "MPH" : "KM/H";
        case PauseRow::TempUnitRow: return cfg.temp_unit == TempUnit::Celsius ? "Celsius (\xC2\xB0""C)" : "Fahrenheit (\xC2\xB0""F)";
        case PauseRow::HudStartMode:
            return cfg.hud_start_mode == GaugeMode::Full ? "Verbose" : (cfg.hud_start_mode == GaugeMode::GearOnly ? "Minimal" : "Off");
        case PauseRow::HudSize: return std::to_string(static_cast<int>(std::lround(cfg.hud_size))) + " px";
        case PauseRow::HudWidgetScale: return fmt_fixed2(cfg.hud_widget_scale) + "x";
        case PauseRow::HudFuelWarnPct: return std::to_string(static_cast<int>(std::lround(cfg.hud_fuel_warn_pct))) + "%";
        case PauseRow::HudEditPositions: return is_gamepad ? "Press X / A" : "Enter";
        case PauseRow::PosSpeedMode: return cfg.hud_speed_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosSpeedUnitMode: return cfg.hud_speed_unit_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosShiftLightMode: return cfg.hud_shift_light_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosPedalsMode: return cfg.hud_pedals_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosBoostMode: return cfg.hud_boost_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosFuelMode: return cfg.hud_fuel_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosPreviewMode: return cfg.hud_preview_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosSensorsMode: return cfg.hud_sensors_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosDriftMode: return cfg.hud_drift_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosGforceMode: return cfg.hud_gforce_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosDragMode: return cfg.hud_drag_x < 0.0f ? "Auto" : "Custom";
        case PauseRow::PosCoreX: {
            const float vw = std::max(640.0f, view_w);
            return std::to_string(static_cast<int>(std::lround(cfg.hud_x * 0.01f * vw))) + " px";
        }
        case PauseRow::PosCoreY: {
            const float vh = std::max(360.0f, view_h);
            const float unit = cfg.hud_size * (vh / 1080.0f);
            const int py = std::max(0, static_cast<int>(std::lround(cfg.hud_y * 0.01f * vh - unit)));
            return std::to_string(py) + " px";
        }
        case PauseRow::PosSpeedX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_speed_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosSpeedY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_speed_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosSpeedUnitX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_speed_unit_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosSpeedUnitY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_speed_unit_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosShiftLightX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_shift_light_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosShiftLightY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_shift_light_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosPedalsX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_pedals_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosPedalsY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_pedals_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosBoostX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_boost_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosBoostY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_boost_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosFuelX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_fuel_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosFuelY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_fuel_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosPreviewX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_preview_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosPreviewY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_preview_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosSensorsX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_sensors_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosSensorsY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_sensors_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosDriftX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_drift_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosDriftY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_drift_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosGforceX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_gforce_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosGforceY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_gforce_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosDragX:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_drag_x * 0.01f * std::max(640.0f, view_w)))) + " px";
        case PauseRow::PosDragY:
            return std::to_string(static_cast<int>(std::lround(cfg.hud_drag_y * 0.01f * std::max(360.0f, view_h)))) + " px";
        case PauseRow::PosResetAll: return is_gamepad ? "Press A" : "Enter";
        case PauseRow::InputModeRow:
            return cfg.input == InputMode::Auto ? "Auto" : (cfg.input == InputMode::Gamepad ? "Gamepad" : "Keyboard");
        case PauseRow::PadShiftUp: return format_pad_button_for_kind(cfg.shift_up, gamepad_kind);
        case PauseRow::PadShiftDown: return format_pad_button_for_kind(cfg.shift_down, gamepad_kind);
        case PauseRow::PadClutch: return format_pad_button_for_kind(cfg.clutch, gamepad_kind);
        case PauseRow::PadHandsOff: return format_pad_button_for_kind(cfg.hands_off, gamepad_kind);
        case PauseRow::PadGaugeToggle: return format_pad_button_for_kind(cfg.gauge_toggle, gamepad_kind);
        case PauseRow::KeyShiftUp: return cfg.keys.up ? key_name(cfg.keys.up) : "Off";
        case PauseRow::KeyShiftDown: return cfg.keys.down ? key_name(cfg.keys.down) : "Off";
        case PauseRow::KeyClutch: return cfg.keys.clutch ? key_name(cfg.keys.clutch) : "Off";
        case PauseRow::KeyToggle: return cfg.keys.toggle ? key_name(cfg.keys.toggle) : "Off";
        case PauseRow::KeyGauge: return cfg.keys.gauge ? key_name(cfg.keys.gauge) : "Off";
        case PauseRow::ResetDefaults: return is_gamepad ? "Press A" : "Enter";
        default: return "";
    }
}

std::string update_ini_from_pause_state(std::string_view ini_text, const PauseMenuState& st) {
    const Config& c = st.cfg;
    auto bstr = [](bool b) -> std::string { return b ? "true" : "false"; };
    auto assist_str = [](AssistLevel a) -> std::string {
        return a == AssistLevel::Off ? "off" : (a == AssistLevel::Sport ? "sport" : "full");
    };

    const StartMode eff_start_mode =
        (c.start_manual && c.start_mode == StartMode::NativeAuto) ? StartMode::Manual : c.start_mode;
    const std::vector<std::pair<std::string_view, std::string>> updates = {
        {"start_mode", eff_start_mode == StartMode::NativeAuto ? "native_auto" : (eff_start_mode == StartMode::RealAuto ? "real_auto" : "manual")},
        {"start_manual", bstr(eff_start_mode == StartMode::Manual)},
        {"real_auto_mode", bstr(c.real_auto_mode)},
        {"auto_downshift_first", bstr(c.auto_downshift_first)},
        {"reverse_lockout_moving", bstr(c.reverse_lockout_moving)},
        {"start_gear", c.start_gear == StartGear::First ? "first" : (c.start_gear == StartGear::Neutral ? "neutral" : "park")},
        {"require_clutch_to_shift", bstr(c.require_clutch_to_shift)},
        {"clutch_bite", fmt_fixed2(c.clutch_bite)},
        {"rev_retention", bstr(c.rev_retention)},
        {"rev_limiter", c.rev_limiter == RevLimiterMode::Stock ? "stock" : (c.rev_limiter == RevLimiterMode::Soft ? "soft" : "hard")},
        {"engine_braking", c.engine_braking == EngineBrakeMode::Off ? "off" : (c.engine_braking == EngineBrakeMode::Normal ? "normal" : "strong")},
        {"auto_fast_shifts", bstr(c.auto_fast_shifts)},
        {"auto_temp_manual", bstr(c.auto_temp_manual)},
        {"auto_hold_gear", bstr(c.auto_hold_gear)},
        {"launch_control", c.launch_control == LaunchMode::Off ? "off" : (c.launch_control == LaunchMode::Classic ? "classic" : (c.launch_control == LaunchMode::Sport ? "sport" : "aggressive"))},
        {"launch_rpm_pct", fmt_fixed2(c.launch_rpm_pct)},
        {"launch_turbo_spool", bstr(c.launch_turbo_spool)},
        {"burnout_mode", c.burnout_mode == BurnoutMode::Off ? "off" : (c.burnout_mode == BurnoutMode::TwoPedal ? "two_pedal" : "line_lock")},
        {"free_rev_audio", bstr(c.free_rev_audio)},
        {"exhaust_pops", bstr(c.exhaust_pops)},
        {"exhaust_pop_min", std::to_string(c.exhaust_pop_min)},
        {"exhaust_pop_max", std::to_string(c.exhaust_pop_max)},
        {"exhaust_pop_interval_ms", std::to_string(c.exhaust_pop_interval_ms)},
        {"exhaust_pop_min_rpm_pct", fmt_fixed2(c.exhaust_pop_min_rpm_pct)},
        {"exhaust_pop_chance", fmt_fixed2(c.exhaust_pop_chance)},
        {"overrun_burble", bstr(c.overrun_burble)},
        {"burble_max_pops", std::to_string(c.burble_max_pops)},
        {"burble_intensity", fmt_fixed2(c.burble_intensity)},
        {"burble_duration_ms", std::to_string(c.burble_duration_ms)},
        {"burble_min_rpm_pct", fmt_fixed2(c.burble_min_rpm_pct)},
        {"burble_min_speed_mph", fmt_fixed1(c.burble_min_speed_mph)},
        {"exhaust_flames", c.exhaust_flames == ExhaustFlameMode::Off ? "off"
                         : (c.exhaust_flames == ExhaustFlameMode::Native ? "native"
                         : (c.exhaust_flames == ExhaustFlameMode::Quickshift ? "quickshift" : "backfire"))},
        {"exhaust_flame_pop_min", std::to_string(c.exhaust_flame_pop_min)},
        {"exhaust_flame_pop_max", std::to_string(c.exhaust_flame_pop_max)},
        {"exhaust_flame_pop_interval_ms", std::to_string(c.exhaust_flame_pop_interval_ms)},
        {"exhaust_flame_min_rpm_pct", fmt_fixed2(c.exhaust_flame_min_rpm_pct)},
        {"exhaust_flame_pop_chance", fmt_fixed2(c.exhaust_flame_pop_chance)},
        {"exhaust_flame_chance", fmt_fixed2(c.exhaust_flame_chance)},
        {"exhaust_flame_scale", fmt_fixed2(c.exhaust_flame_scale)},
        {"exhaust_flame_interval_ms", std::to_string(c.exhaust_flame_interval_ms)},
        {"exhaust_smoke", c.exhaust_smoke == ExhaustSmokeMode::Off ? "off" : (c.exhaust_smoke == ExhaustSmokeMode::FreeRev ? "free_rev" : "under_load")},
        {"tcs_mode", assist_str(c.tcs_mode)},
        {"esc_mode", assist_str(c.esc_mode)},
        {"power_slide_protection", bstr(c.power_slide_protection)},
        {"truck_range_splitter", c.truck_range_splitter == TruckMode::Off ? "off" : (c.truck_range_splitter == TruckMode::Auto ? "auto" : "always")},
        {"jake_brake", bstr(c.jake_brake)},
        {"hud_speedometer", bstr(c.hud_speedometer)},
        {"hud_widget_scale", fmt_fixed2(c.hud_widget_scale)},
        {"hud_passenger_mode", bstr(c.hud_passenger_mode)},
        {"hud_boost_gauge", bstr(c.hud_boost_gauge)},
        {"hud_fuel_gauge", bstr(c.hud_fuel_gauge)},
        {"hud_fuel_warn_pct", fmt_fixed1(c.hud_fuel_warn_pct)},
        {"hud_engine_sensors", bstr(c.hud_engine_sensors)},
        {"temp_unit", c.temp_unit == TempUnit::Celsius ? "celsius" : "fahrenheit"},
        {"hud_shift_light", bstr(c.hud_shift_light)},
        {"hud_pedal_bars", bstr(c.hud_pedal_bars)},
        {"hud_gforce_globe", bstr(c.hud_gforce_globe)},
        {"hud_drift_telemetry", bstr(c.hud_drift_telemetry)},
        {"hud_shift_preview", bstr(c.hud_shift_preview)},
        {"hud_drag_timers", bstr(c.hud_drag_timers)},
        {"speed_unit", c.speed_unit == SpeedUnit::Mph ? "mph" : "kmh"},
        {"auto_brake_lights", bstr(c.auto_brake_lights)},
        {"idle_creep", bstr(c.idle_creep)},
        {"creep_strength", fmt_fixed1(c.creep_strength)},
        {"shift_throttle_cut", bstr(c.shift_throttle_cut)},
        {"shift_throttle_cut_ms", std::to_string(c.shift_throttle_cut_ms)},
        {"auto_clutch_when_armed", bstr(c.auto_clutch_when_armed)},
        {"stall_engine", bstr(c.stall_engine)},
        {"engine_damage", bstr(c.engine_damage)},
        {"engine_damage_scale", fmt_fixed1(c.engine_damage_scale)},
        {"over_rev_limit", c.over_rev_limit <= 0.0f ? "off" : fmt_fixed2(c.over_rev_limit)},
        {"hud_start_mode", c.hud_start_mode == GaugeMode::Full ? "verbose" : (c.hud_start_mode == GaugeMode::GearOnly ? "minimal" : "off")},
        {"hud_size", std::to_string(static_cast<int>(std::lround(c.hud_size)))},
        {"hud_x", fmt_fixed1(c.hud_x)},
        {"hud_y", fmt_fixed1(c.hud_y)},
        {"hud_speed_x", c.hud_speed_x < 0.0f ? "auto" : fmt_fixed1(c.hud_speed_x)},
        {"hud_speed_y", c.hud_speed_y < 0.0f ? "auto" : fmt_fixed1(c.hud_speed_y)},
        {"hud_speed_unit_x", c.hud_speed_unit_x < 0.0f ? "auto" : fmt_fixed1(c.hud_speed_unit_x)},
        {"hud_speed_unit_y", c.hud_speed_unit_y < 0.0f ? "auto" : fmt_fixed1(c.hud_speed_unit_y)},
        {"hud_shift_light_x", c.hud_shift_light_x < 0.0f ? "auto" : fmt_fixed1(c.hud_shift_light_x)},
        {"hud_shift_light_y", c.hud_shift_light_y < 0.0f ? "auto" : fmt_fixed1(c.hud_shift_light_y)},
        {"hud_pedals_x", c.hud_pedals_x < 0.0f ? "auto" : fmt_fixed1(c.hud_pedals_x)},
        {"hud_pedals_y", c.hud_pedals_y < 0.0f ? "auto" : fmt_fixed1(c.hud_pedals_y)},
        {"hud_boost_x", c.hud_boost_x < 0.0f ? "auto" : fmt_fixed1(c.hud_boost_x)},
        {"hud_boost_y", c.hud_boost_y < 0.0f ? "auto" : fmt_fixed1(c.hud_boost_y)},
        {"hud_fuel_x", c.hud_fuel_x < 0.0f ? "auto" : fmt_fixed1(c.hud_fuel_x)},
        {"hud_fuel_y", c.hud_fuel_y < 0.0f ? "auto" : fmt_fixed1(c.hud_fuel_y)},
        {"hud_preview_x", c.hud_preview_x < 0.0f ? "auto" : fmt_fixed1(c.hud_preview_x)},
        {"hud_preview_y", c.hud_preview_y < 0.0f ? "auto" : fmt_fixed1(c.hud_preview_y)},
        {"hud_sensors_x", c.hud_sensors_x < 0.0f ? "auto" : fmt_fixed1(c.hud_sensors_x)},
        {"hud_sensors_y", c.hud_sensors_y < 0.0f ? "auto" : fmt_fixed1(c.hud_sensors_y)},
        {"hud_drift_x", c.hud_drift_x < 0.0f ? "auto" : fmt_fixed1(c.hud_drift_x)},
        {"hud_drift_y", c.hud_drift_y < 0.0f ? "auto" : fmt_fixed1(c.hud_drift_y)},
        {"hud_gforce_x", c.hud_gforce_x < 0.0f ? "auto" : fmt_fixed1(c.hud_gforce_x)},
        {"hud_gforce_y", c.hud_gforce_y < 0.0f ? "auto" : fmt_fixed1(c.hud_gforce_y)},
        {"hud_drag_x", c.hud_drag_x < 0.0f ? "auto" : fmt_fixed1(c.hud_drag_x)},
        {"hud_drag_y", c.hud_drag_y < 0.0f ? "auto" : fmt_fixed1(c.hud_drag_y)},
        {"pause_menu", bstr(c.pause_menu)},
        {"input", c.input == InputMode::Auto ? "auto" : (c.input == InputMode::Gamepad ? "gamepad" : "keyboard")},
        {"shift_up", std::string(button_name(c.shift_up))},
        {"shift_down", std::string(button_name(c.shift_down))},
        {"clutch", c.clutch ? std::string(button_name(c.clutch)) : "off"},
        {"hands_off", c.hands_off ? std::string(button_name(c.hands_off)) : "off"},
        {"gauge_toggle", c.gauge_toggle ? std::string(button_name(c.gauge_toggle)) : "off"},
        {"key_up", key_name(c.keys.up)},
        {"key_down", key_name(c.keys.down)},
        {"key_clutch", c.keys.clutch ? key_name(c.keys.clutch) : "off"},
        {"key_toggle", c.keys.toggle ? key_name(c.keys.toggle) : "off"},
        {"key_gauge", c.keys.gauge ? key_name(c.keys.gauge) : "off"},
        {"check_updates", bstr(c.check_updates)},
        {"warn_outdated_vise", bstr(c.warn_outdated_vise)},
        {"log", bstr(c.log)},
    };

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

        std::string_view code = line;
        std::string_view comment;
        if (const std::size_t cpos = line.find_first_of(";#"); cpos != std::string_view::npos) {
            code = line.substr(0, cpos);
            comment = line.substr(cpos);
        }
        const std::size_t eq = code.find('=');
        bool replaced = false;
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
                    replaced = true;
                    break;
                }
            }
        }
        if (!replaced) {
            out.append(bom);
            out.append(line);
        }
        if (line_end != std::string_view::npos) {
            out.append(had_cr ? "\r\n" : "\n");
            pos = line_end + 1;
        } else {
            break;
        }
    }

    bool any_missing = false;
    for (bool w : written) {
        if (!w) { any_missing = true; break; }
    }
    if (any_missing) {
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

}  // namespace mt
