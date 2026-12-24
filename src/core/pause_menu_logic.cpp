#include "core/pause_menu_logic.hpp"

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

// Over-rev slider maps 0.0 -> Off (0.0), and 1..21 steps -> 1.00 .. 2.00 in 0.05 increments.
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

}  // namespace

PauseRowMeta pause_row_meta(PauseRow row) {
    switch (row) {
        case PauseRow::StartManual:
            return {"Start in Manual",
                    "START IN MANUAL",
                    "Start each session in manual mode instead of automatic.",
                    "You can still switch anytime with X + B or = on keyboard.",
                    false,
                    true,
                    false};
        case PauseRow::SpeedUnit:
            return {"Speed Unit",
                    "SPEED UNIT",
                    "Display road speed on the gauge in MPH or KM/H.",
                    "Use Left / Right to choose. Applies live and saves to INI.",
                    false,
                    false,
                    true};
        case PauseRow::HudStartMode:
            return {"Startup Gauge",
                    "STARTUP GAUGE",
                    "Default gauge phase on launch: Verbose (full dial), Minimal (gear only), or Off.",
                    "When Off, hold D-Pad Down + press B (or 0 on keyboard) to show it anytime.",
                    false,
                    false,
                    true};
        case PauseRow::AutoBrakeLights:
            return {"Auto Brake Lights",
                    "AUTO BRAKE LIGHTS",
                    "Keeps brake lights illuminated while fully stopped in automatic mode.",
                    "Turns off automatically as you accelerate, reverse, or shut off the engine.",
                    false,
                    true};
        case PauseRow::IdleCreep:
            return {"Idle Creep",
                    "IDLE CREEP",
                    "Gentle automatic creep in 1st, 2nd, and Reverse when off brakes and clutch.",
                    "Disabled automatically in Park (P) and 3rd+ gears. Applies live.",
                    false,
                    true};
        case PauseRow::CreepStrength:
            return {"Creep Strength",
                    "CREEP STRENGTH",
                    "Scales how strongly the car pulls forward or backward during idle creep.",
                    "Range 0.2x to 2.0x (default 1.0x). Applies live and saves to INI.",
                    true,
                    false};
        case PauseRow::ShiftThrottleCut:
            return {"Shift Throttle Cut",
                    "SHIFT THROTTLE CUT",
                    "Briefly cuts engine throttle during manual upshifts for a crisp rev drop.",
                    "Toggle Off for full flat-foot shifting. Applies live.",
                    false,
                    true};
        case PauseRow::ShiftThrottleCutMs:
            return {"Shift Cut Duration",
                    "SHIFT CUT DURATION",
                    "How long throttle is cut on each manual upshift (20 ms to 500 ms).",
                    "Default 120 ms. Shorter feels snappier; longer drops revs further.",
                    true,
                    false};
        case PauseRow::AutoClutchArmed:
            return {"Auto Clutch While Armed",
                    "AUTO CLUTCH WHILE ARMED",
                    "Returns the clutch shoulder button (LB/L1) to the game when holding a weapon.",
                    "Allows drive-by aiming and shooting without clutching. Applies live.",
                    false,
                    true};
        case PauseRow::StallEngine:
            return {"Stall Engine",
                    "STALL ENGINE",
                    "Stalls the engine if you lug to a stop in 2nd+ gear without holding clutch.",
                    "Press RT with clutch (or shift to P/1st and tap RT) to restart.",
                    false,
                    true};
        case PauseRow::EngineDamage:
            return {"Engine Wear",
                    "ENGINE WEAR",
                    "Light wear from sustained redlining (>2.5s), money-shifts, and slamming Reverse while moving.",
                    "Never explodes the car (10% health floor). Toggle Off to disable.",
                    false,
                    true};
        case PauseRow::EngineDamageScale:
            return {"Engine Wear Scale",
                    "ENGINE WEAR SCALE",
                    "Multiplier for manual-mode redline, bad-downshift, and moving Reverse-slam wear.",
                    "Range 0.1x to 5.0x (default 1.0x = ~0.4%/s at limiter, 5.0x = ~2.0%/s).",
                    true,
                    false};
        case PauseRow::OverRevLimit:
            return {"Downshift Guard",
                    "DOWNSHIFT GUARD",
                    "Refuses downshifts that would rev past this share of redline, or Off.",
                    "Default 1.15x. Set to Off to allow unrestricted money-shifts.",
                    true,
                    false};
        case PauseRow::HudSize:
            return {"Gauge Size",
                    "GAUGE SIZE",
                    "On-screen tachometer dial diameter in pixels on a 1080p screen (75-400).",
                    "Scales automatically with your display resolution. Applies live.",
                    true,
                    false};
        case PauseRow::PauseMenuEntry:
            return {"Pause Menu Entry",
                    "PAUSE MENU ENTRY",
                    "Show Native Transmission in the in-game Pause Menu.",
                    "Warning: Turning Off hides this menu. Set pause_menu = true in INI to restore it.",
                    false,
                    true};
        case PauseRow::ResetDefaults:
            return {"Reset to Defaults",
                    "RESET TO DEFAULTS",
                    "Restores all transmission feel and gauge size settings to their defaults.",
                    "Press A, Enter, or click to reset immediately.",
                    false,
                    false};
    }
    return {};
}

void PauseMenuState::load_from(const Config& c) {
    start_manual = c.start_manual;
    speed_unit = c.speed_unit;
    hud_start_mode = c.hud_start_mode;
    auto_brake_lights = c.auto_brake_lights;
    idle_creep = c.idle_creep;
    creep_strength = clampf(c.creep_strength, 0.2f, 2.0f);
    shift_throttle_cut = c.shift_throttle_cut;
    shift_throttle_cut_ms = std::clamp(c.shift_throttle_cut_ms, 20u, 500u);
    auto_clutch_when_armed = c.auto_clutch_when_armed;
    stall_engine = c.stall_engine;
    engine_damage = c.engine_damage;
    engine_damage_scale = clampf(c.engine_damage_scale, 0.1f, 5.0f);
    over_rev_limit = c.over_rev_limit <= 0.0f ? 0.0f : clampf(c.over_rev_limit, 1.0f, 2.0f);
    hud_size = clampf(c.hud_size, 75.0f, 400.0f);
    pause_menu = c.pause_menu;
}

void PauseMenuState::apply_to(Config& c) const {
    c.start_manual = start_manual;
    c.speed_unit = speed_unit;
    c.hud_start_mode = hud_start_mode;
    c.auto_brake_lights = auto_brake_lights;
    c.idle_creep = idle_creep;
    c.creep_strength = creep_strength;
    c.shift_throttle_cut = shift_throttle_cut;
    c.shift_throttle_cut_ms = shift_throttle_cut_ms;
    c.auto_clutch_when_armed = auto_clutch_when_armed;
    c.stall_engine = stall_engine;
    c.engine_damage = engine_damage;
    c.engine_damage_scale = engine_damage_scale;
    c.over_rev_limit = over_rev_limit;
    c.hud_size = hud_size;
    c.pause_menu = pause_menu;
}

void PauseMenuState::open_with(const Config& c) {
    load_from(c);
    open = true;
    selected = 0;
    dirty = false;
    close_requested = false;
}

void PauseMenuState::close() {
    open = false;
    close_requested = false;
}

void PauseMenuState::apply(PauseAction action) {
    if (!open) return;
    switch (action.kind) {
        case PauseActionKind::Up:
            selected = (selected + kPauseRowCount - 1) % kPauseRowCount;
            return;
        case PauseActionKind::Down:
            selected = (selected + 1) % kPauseRowCount;
            return;
        case PauseActionKind::Back:
            close_requested = true;
            return;
        case PauseActionKind::Accept: {
            const auto row = static_cast<PauseRow>(selected);
            if (row == PauseRow::ResetDefaults) {
                Config def;
                load_from(def);
                dirty = true;
                return;
            }
            const auto meta = pause_row_meta(row);
            if (meta.is_toggle || meta.is_selector) {
                apply(PauseAction{PauseActionKind::Right, false});
            }
            return;
        }
        case PauseActionKind::Left:
        case PauseActionKind::Right: {
            const int dir = action.kind == PauseActionKind::Right ? 1 : -1;
            const auto row = static_cast<PauseRow>(selected);
            switch (row) {
                case PauseRow::StartManual:
                    start_manual = !start_manual;
                    dirty = true;
                    break;
                case PauseRow::SpeedUnit:
                    speed_unit = (speed_unit == SpeedUnit::Mph) ? SpeedUnit::Kmh : SpeedUnit::Mph;
                    dirty = true;
                    break;
                case PauseRow::HudStartMode: {
                    const int cur = static_cast<int>(hud_start_mode);
                    const int next = (cur + dir + 3) % 3;
                    hud_start_mode = static_cast<GaugeMode>(next);
                    dirty = true;
                    break;
                }
                case PauseRow::AutoBrakeLights:
                    auto_brake_lights = !auto_brake_lights;
                    dirty = true;
                    break;
                case PauseRow::IdleCreep:
                    idle_creep = !idle_creep;
                    dirty = true;
                    break;
                case PauseRow::CreepStrength: {
                    const float step = action.fast ? 0.25f : 0.05f;
                    const float next = clampf(round_step(creep_strength + dir * step, 0.05f), 0.2f, 2.0f);
                    if (std::fabs(next - creep_strength) > 1e-4f) {
                        creep_strength = next;
                        dirty = true;
                    }
                    break;
                }
                case PauseRow::ShiftThrottleCut:
                    shift_throttle_cut = !shift_throttle_cut;
                    dirty = true;
                    break;
                case PauseRow::ShiftThrottleCutMs: {
                    const int step = action.fast ? 50 : 10;
                    const int next = std::clamp(static_cast<int>(shift_throttle_cut_ms) + dir * step, 20, 500);
                    if (static_cast<std::uint32_t>(next) != shift_throttle_cut_ms) {
                        shift_throttle_cut_ms = static_cast<std::uint32_t>(next);
                        dirty = true;
                    }
                    break;
                }
                case PauseRow::AutoClutchArmed:
                    auto_clutch_when_armed = !auto_clutch_when_armed;
                    dirty = true;
                    break;
                case PauseRow::StallEngine:
                    stall_engine = !stall_engine;
                    dirty = true;
                    break;
                case PauseRow::EngineDamage:
                    engine_damage = !engine_damage;
                    dirty = true;
                    break;
                case PauseRow::EngineDamageScale: {
                    const float step = action.fast ? 0.5f : 0.1f;
                    const float next = clampf(round_step(engine_damage_scale + dir * step, 0.1f), 0.1f, 5.0f);
                    if (std::fabs(next - engine_damage_scale) > 1e-4f) {
                        engine_damage_scale = next;
                        dirty = true;
                    }
                    break;
                }
                case PauseRow::OverRevLimit: {
                    const int step = action.fast ? 4 : 1;
                    const int slot = std::clamp(over_rev_to_slot(over_rev_limit) + dir * step, 0, kOverRevSteps);
                    const float next = slot_to_over_rev(slot);
                    if (std::fabs(next - over_rev_limit) > 1e-4f) {
                        over_rev_limit = next;
                        dirty = true;
                    }
                    break;
                }
                case PauseRow::HudSize: {
                    const float step = action.fast ? 25.0f : 5.0f;
                    const float next = clampf(round_step(hud_size + dir * step, 5.0f), 75.0f, 400.0f);
                    if (std::fabs(next - hud_size) > 1e-4f) {
                        hud_size = next;
                        dirty = true;
                    }
                    break;
                }
                case PauseRow::PauseMenuEntry:
                    pause_menu = !pause_menu;
                    dirty = true;
                    break;
                case PauseRow::ResetDefaults:
                    break;
            }
            return;
        }
    }
}

float PauseMenuState::slider_fraction(std::size_t row_idx) const {
    switch (static_cast<PauseRow>(row_idx)) {
        case PauseRow::CreepStrength:
            return clampf((creep_strength - 0.2f) / (2.0f - 0.2f), 0.0f, 1.0f);
        case PauseRow::ShiftThrottleCutMs:
            return clampf(static_cast<float>(shift_throttle_cut_ms - 20u) / 480.0f, 0.0f, 1.0f);
        case PauseRow::EngineDamageScale:
            return clampf((engine_damage_scale - 0.1f) / (5.0f - 0.1f), 0.0f, 1.0f);
        case PauseRow::OverRevLimit:
            return clampf(static_cast<float>(over_rev_to_slot(over_rev_limit)) / static_cast<float>(kOverRevSteps),
                          0.0f, 1.0f);
        case PauseRow::HudSize:
            return clampf((hud_size - 75.0f) / (400.0f - 75.0f), 0.0f, 1.0f);
        default:
            return 0.0f;
    }
}

void PauseMenuState::set_slider_fraction(std::size_t row_idx, float frac) {
    const float f = clampf(frac, 0.0f, 1.0f);
    switch (static_cast<PauseRow>(row_idx)) {
        case PauseRow::CreepStrength: {
            const float next = clampf(round_step(0.2f + f * 1.8f, 0.05f), 0.2f, 2.0f);
            if (std::fabs(next - creep_strength) > 1e-4f) {
                creep_strength = next;
                dirty = true;
            }
            break;
        }
        case PauseRow::ShiftThrottleCutMs: {
            const auto next = static_cast<std::uint32_t>(
                std::clamp(static_cast<int>(std::lround((20.0f + f * 480.0f) / 10.0f) * 10), 20, 500));
            if (next != shift_throttle_cut_ms) {
                shift_throttle_cut_ms = next;
                dirty = true;
            }
            break;
        }
        case PauseRow::EngineDamageScale: {
            const float next = clampf(round_step(0.1f + f * 4.9f, 0.1f), 0.1f, 5.0f);
            if (std::fabs(next - engine_damage_scale) > 1e-4f) {
                engine_damage_scale = next;
                dirty = true;
            }
            break;
        }
        case PauseRow::OverRevLimit: {
            const int slot = static_cast<int>(std::lround(f * static_cast<float>(kOverRevSteps)));
            const float next = slot_to_over_rev(slot);
            if (std::fabs(next - over_rev_limit) > 1e-4f) {
                over_rev_limit = next;
                dirty = true;
            }
            break;
        }
        case PauseRow::HudSize: {
            const float next = clampf(round_step(75.0f + f * 325.0f, 5.0f), 75.0f, 400.0f);
            if (std::fabs(next - hud_size) > 1e-4f) {
                hud_size = next;
                dirty = true;
            }
            break;
        }
        default:
            break;
    }
}

bool PauseMenuState::toggle_value(std::size_t row_idx) const {
    switch (static_cast<PauseRow>(row_idx)) {
        case PauseRow::StartManual: return start_manual;
        case PauseRow::SpeedUnit: return speed_unit == SpeedUnit::Mph;
        case PauseRow::HudStartMode: return hud_start_mode != GaugeMode::Off;
        case PauseRow::AutoBrakeLights: return auto_brake_lights;
        case PauseRow::IdleCreep: return idle_creep;
        case PauseRow::ShiftThrottleCut: return shift_throttle_cut;
        case PauseRow::AutoClutchArmed: return auto_clutch_when_armed;
        case PauseRow::StallEngine: return stall_engine;
        case PauseRow::EngineDamage: return engine_damage;
        case PauseRow::PauseMenuEntry: return pause_menu;
        default: return false;
    }
}

std::pair<std::size_t, std::size_t> PauseMenuState::selector_position(std::size_t row_idx) const {
    switch (static_cast<PauseRow>(row_idx)) {
        case PauseRow::SpeedUnit:
            return {speed_unit == SpeedUnit::Mph ? 1u : 2u, 2u};
        case PauseRow::HudStartMode:
            switch (hud_start_mode) {
                case GaugeMode::Full: return {1u, 3u};
                case GaugeMode::GearOnly: return {2u, 3u};
                case GaugeMode::Off: return {3u, 3u};
            }
            return {1u, 3u};
        default:
            return {1u, 1u};
    }
}

std::string PauseMenuState::value_label(std::size_t row_idx, bool is_gamepad) const {
    switch (static_cast<PauseRow>(row_idx)) {
        case PauseRow::StartManual:
            return start_manual ? "On" : "Off";
        case PauseRow::SpeedUnit:
            return speed_unit == SpeedUnit::Mph ? "MPH" : "KM/H";
        case PauseRow::HudStartMode:
            switch (hud_start_mode) {
                case GaugeMode::Full: return "Verbose";
                case GaugeMode::GearOnly: return "Minimal";
                case GaugeMode::Off: return "Off";
            }
            return "Verbose";
        case PauseRow::AutoBrakeLights:
            return auto_brake_lights ? "On" : "Off";
        case PauseRow::IdleCreep:
            return idle_creep ? "On" : "Off";
        case PauseRow::CreepStrength:
            return fmt_fixed2(creep_strength) + "x";
        case PauseRow::ShiftThrottleCut:
            return shift_throttle_cut ? "On" : "Off";
        case PauseRow::ShiftThrottleCutMs:
            return std::to_string(shift_throttle_cut_ms) + " ms";
        case PauseRow::AutoClutchArmed:
            return auto_clutch_when_armed ? "On" : "Off";
        case PauseRow::StallEngine:
            return stall_engine ? "On" : "Off";
        case PauseRow::EngineDamage:
            return engine_damage ? "On" : "Off";
        case PauseRow::EngineDamageScale:
            return fmt_fixed1(engine_damage_scale) + "x";
        case PauseRow::OverRevLimit:
            return over_rev_limit <= 0.0f ? "Off" : (fmt_fixed2(over_rev_limit) + "x");
        case PauseRow::HudSize:
            return std::to_string(static_cast<int>(std::lround(hud_size))) + " px";
        case PauseRow::PauseMenuEntry:
            return pause_menu ? "On" : "Off";
        case PauseRow::ResetDefaults:
            return is_gamepad ? "Press A" : "Enter / Click";
    }
    return {};
}

std::string update_ini_from_pause_state(std::string_view ini_text, const PauseMenuState& st) {
    struct Entry {
        std::string_view key;
        std::string val;
        bool seen = false;
    };
    auto hud_mode_str = [](GaugeMode m) -> std::string {
        switch (m) {
            case GaugeMode::Full: return "verbose";
            case GaugeMode::GearOnly: return "minimal";
            case GaugeMode::Off: return "off";
        }
        return "verbose";
    };
    std::array<Entry, 15> entries{{
        {"start_manual", st.start_manual ? "true" : "false"},
        {"speed_unit", st.speed_unit == SpeedUnit::Mph ? "mph" : "kmh"},
        {"hud_start_mode", hud_mode_str(st.hud_start_mode)},
        {"auto_brake_lights", st.auto_brake_lights ? "true" : "false"},
        {"idle_creep", st.idle_creep ? "true" : "false"},
        {"creep_strength", fmt_fixed2(st.creep_strength)},
        {"shift_throttle_cut", st.shift_throttle_cut ? "true" : "false"},
        {"shift_throttle_cut_ms", std::to_string(st.shift_throttle_cut_ms)},
        {"auto_clutch_when_armed", st.auto_clutch_when_armed ? "true" : "false"},
        {"stall_engine", st.stall_engine ? "true" : "false"},
        {"engine_damage", st.engine_damage ? "true" : "false"},
        {"engine_damage_scale", fmt_fixed1(st.engine_damage_scale)},
        {"over_rev_limit", st.over_rev_limit <= 0.0f ? "off" : fmt_fixed2(st.over_rev_limit)},
        {"hud_size", std::to_string(static_cast<int>(std::lround(st.hud_size)))},
        {"pause_menu", st.pause_menu ? "true" : "false"},
    }};

    const bool has_bom = ini_text.starts_with("\xEF\xBB\xBF");
    if (has_bom) ini_text.remove_prefix(3);

    const bool has_crlf = ini_text.find("\r\n") != std::string_view::npos;
    const std::string_view eol = has_crlf ? "\r\n" : "\n";

    std::string out;
    out.reserve(ini_text.size() + 259);
    if (has_bom) out.append("\xEF\xBB\xBF");

    std::size_t pos = 0;
    while (pos < ini_text.size()) {
        const std::size_t nl = ini_text.find('\n', pos);
        const bool had_nl = nl != std::string_view::npos;
        const std::size_t line_end = had_nl ? nl : ini_text.size();
        std::string_view raw_line = ini_text.substr(pos, line_end - pos);
        if (!raw_line.empty() && raw_line.back() == '\r') raw_line.remove_suffix(1);
        pos = had_nl ? nl + 1 : ini_text.size();

        std::string_view code = raw_line;
        std::string_view comment;
        if (const auto c = raw_line.find_first_of(";#"); c != std::string_view::npos) {
            code = raw_line.substr(0, c);
            comment = raw_line.substr(c);
        }
        const std::string_view trimmed = trim_view(code);
        bool replaced = false;
        if (!trimmed.empty() && trimmed.front() != '[') {
            if (const auto eq = code.find('='); eq != std::string_view::npos) {
                const std::string key = lower_ascii(trim_view(code.substr(0, eq)));
                for (auto& e : entries) {
                    if (key == e.key) {
                        out.append(e.key);
                        out.append(" = ");
                        out.append(e.val);
                        if (!comment.empty()) {
                            out.append(" ");
                            out.append(comment);
                        }
                        e.seen = true;
                        replaced = true;
                        break;
                    }
                }
            }
        }
        if (!replaced) out.append(raw_line);
        if (had_nl) out.append(eol);
    }

    bool any_missing = false;
    for (const auto& e : entries) {
        if (!e.seen) any_missing = true;
    }
    if (any_missing) {
        if (!out.empty() && out.back() != '\n') out.append(eol);
        if (out.empty()) {
            out.append("[NativeTransmission]");
            out.append(eol);
        }
        for (const auto& e : entries) {
            if (!e.seen) {
                out.append(e.key);
                out.append(" = ");
                out.append(e.val);
                out.append(eol);
            }
        }
    }
    return out;
}

}  // namespace mt
