#include "core/config.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <optional>

namespace mt {
namespace {

std::string_view trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::optional<bool> parse_bool(std::string_view v) {
    const auto l = lower(v);
    if (l == "1" || l == "true" || l == "on" || l == "yes") return true;
    if (l == "0" || l == "false" || l == "off" || l == "no") return false;
    return std::nullopt;
}

std::optional<float> parse_float(std::string_view v) {
    float out = 0.0f;
    const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), out);
    if (ec != std::errc{} || ptr != v.data() + v.size() || !std::isfinite(out)) return std::nullopt;
    return out;
}

std::optional<std::uint32_t> parse_u32(std::string_view v) {
    std::uint32_t out = 0;
    const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), out);
    if (ec != std::errc{} || ptr != v.data() + v.size()) return std::nullopt;
    return out;
}

std::string make_bad_value_warning(std::string_view where, std::string_view key, std::string_view value) {
    std::string msg;
    msg.reserve(where.size() + key.size() + value.size() + 20);
    msg.append(where);
    msg.append("bad value for ");
    msg.append(key);
    msg.append(": '");
    msg.append(value);
    msg.push_back('\'');
    return msg;
}

std::string make_unknown_key_warning(std::string_view where, std::string_view key) {
    std::string msg;
    msg.reserve(where.size() + key.size() + 16);
    msg.append(where);
    msg.append("unknown key '");
    msg.append(key);
    msg.push_back('\'');
    return msg;
}

enum class KeyMatch : std::uint8_t { NotMatched, Ok, BadValue };

KeyMatch apply_bool_key(Config& cfg, std::string_view key, std::string_view value) {
    struct BoolField {
        std::string_view name;
        bool Config::* member;
    };
    static constexpr BoolField kBoolFields[] = {
        {"real_auto_mode", &Config::real_auto_mode},
        {"auto_downshift_first", &Config::auto_downshift_first},
        {"reverse_lockout_moving", &Config::reverse_lockout_moving},
        {"auto_park_service_menu", &Config::auto_park_service_menu},
        {"require_clutch_to_shift", &Config::require_clutch_to_shift},
        {"rev_retention", &Config::rev_retention},
        {"engine_braking_in_auto_d", &Config::engine_braking_in_auto_d},
        {"auto_fast_shifts", &Config::auto_fast_shifts},
        {"auto_temp_manual", &Config::auto_temp_manual},
        {"auto_sport_mode", &Config::auto_sport_mode},
        {"tyre_heat", &Config::tyre_heat},
        {"rear_wheel_steering", &Config::rear_wheel_steering},
        {"launch_turbo_spool", &Config::launch_turbo_spool},
        {"free_rev_audio", &Config::free_rev_audio},
        {"exhaust_open_valves_manual", &Config::exhaust_open_valves_manual},
        {"exhaust_on_stock", &Config::exhaust_on_stock},
        {"exhaust_pops", &Config::exhaust_pops},
        {"exhaust_pop_interval_random", &Config::exhaust_pop_interval_random},
        {"overrun_burble", &Config::overrun_burble},
        {"power_slide_protection", &Config::power_slide_protection},
        {"jake_brake", &Config::jake_brake},
        {"hud_speedometer", &Config::hud_speedometer},
        {"hud_status_badges", &Config::hud_status_badges},
        {"hud_passenger_mode", &Config::hud_passenger_mode},
        {"hud_boost_gauge", &Config::hud_boost_gauge},
        {"hud_fuel_gauge", &Config::hud_fuel_gauge},
        {"hud_engine_sensors", &Config::hud_engine_sensors},
        {"hud_shift_light", &Config::hud_shift_light},
        {"hud_pedal_bars", &Config::hud_pedal_bars},
        {"hud_gforce_globe", &Config::hud_gforce_globe},
        {"hud_drift_telemetry", &Config::hud_drift_telemetry},
        {"hud_drag_timers", &Config::hud_drag_timers},
        {"hud", &Config::hud},
        {"pause_menu", &Config::pause_menu},
        {"auto_brake_lights", &Config::auto_brake_lights},
        {"idle_creep", &Config::idle_creep},
        {"shift_throttle_cut", &Config::shift_throttle_cut},
        {"fast_manual_shifts", &Config::fast_manual_shifts},
        {"auto_clutch_when_armed", &Config::auto_clutch_when_armed},
        {"auto_switch_weapon_manual", &Config::auto_switch_weapon_manual},
        {"auto_switch_phone_manual", &Config::auto_switch_phone_manual},
        {"stall_engine", &Config::stall_engine},
        {"engine_damage", &Config::engine_damage},
        {"kb_soft_throttle", &Config::kb_soft_throttle},
        {"plane_throttle_hold", &Config::plane_throttle_hold},
        {"check_updates", &Config::check_updates},
        {"warn_outdated_vise", &Config::warn_outdated_vise},
        {"log", &Config::log},
    };
    for (const auto& f : kBoolFields) {
        if (key != f.name) continue;
        if (const auto b = parse_bool(value)) {
            cfg.*(f.member) = *b;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    if (key == "start_manual") {
        if (const auto b = parse_bool(value)) {
            cfg.start_manual = *b;
            cfg.start_mode = *b ? StartMode::Manual : StartMode::NativeAuto;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    return KeyMatch::NotMatched;
}

KeyMatch apply_float_key(Config& cfg, std::string_view key, std::string_view value) {
    struct FloatField {
        std::string_view name;
        float Config::* member;
        float lo;
        float hi;
    };
    static constexpr FloatField kFloatFields[] = {
        {"clutch_bite", &Config::clutch_bite, 0.1f, 0.9f},
        {"launch_rpm_pct", &Config::launch_rpm_pct, 0.30f, 0.90f},
        {"exhaust_pop_min_rpm_pct", &Config::exhaust_pop_min_rpm_pct, 0.30f, 0.95f},
        {"exhaust_pop_chance", &Config::exhaust_pop_chance, 0.10f, 1.0f},
        {"burble_intensity", &Config::burble_intensity, 0.1f, 1.0f},
        {"burble_min_rpm_pct", &Config::burble_min_rpm_pct, 0.20f, 0.85f},
        {"burble_min_speed_mph", &Config::burble_min_speed_mph, 0.0f, 80.0f},
        {"exhaust_flame_scale", &Config::exhaust_flame_scale, 0.25f, 2.0f},
        {"hud_widget_scale", &Config::hud_widget_scale, 0.75f, 2.0f},
        {"hud_fuel_warn_pct", &Config::hud_fuel_warn_pct, 5.0f, 40.0f},
        {"creep_strength", &Config::creep_strength, 0.2f, 2.0f},
        {"engine_damage_scale", &Config::engine_damage_scale, 0.1f, 5.0f},
        {"kb_soft_throttle_cap", &Config::kb_soft_throttle_cap, 0.20f, 0.85f},
        {"exhaust_volume_boost", &Config::exhaust_volume_boost, 0.0f, 8.0f},
        {"plane_throttle_preset", &Config::plane_throttle_preset, 0.20f, 0.90f},
        {"hud_size", &Config::hud_size, 75.0f, 400.0f},
        {"hud_x", &Config::hud_x, 0.0f, 100.0f},
        {"hud_y", &Config::hud_y, 0.0f, 100.0f},
    };
    for (const auto& f : kFloatFields) {
        if (key != f.name) continue;
        if (const auto parsed = parse_float(value); parsed && *parsed >= f.lo && *parsed <= f.hi) {
            cfg.*(f.member) = *parsed;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    if (key == "over_rev_limit") {
        if (lower(value) == "off" || value == "0") {
            cfg.over_rev_limit = 0.0f;
            return KeyMatch::Ok;
        }
        if (const auto f = parse_float(value); f && *f >= 1.0f && *f <= 2.0f) {
            cfg.over_rev_limit = *f;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    return KeyMatch::NotMatched;
}

KeyMatch apply_widget_pos_key(Config& cfg, std::string_view key, std::string_view value) {
    struct PosField {
        std::string_view name;
        float Config::* member;
    };
    static constexpr PosField kPosFields[] = {
        {"hud_speed_x", &Config::hud_speed_x},
        {"hud_speed_y", &Config::hud_speed_y},
        {"hud_speed_unit_x", &Config::hud_speed_unit_x},
        {"hud_speed_unit_y", &Config::hud_speed_unit_y},
        {"hud_shift_light_x", &Config::hud_shift_light_x},
        {"hud_shift_light_y", &Config::hud_shift_light_y},
        {"hud_pedals_x", &Config::hud_pedals_x},
        {"hud_pedals_y", &Config::hud_pedals_y},
        {"hud_badges_x", &Config::hud_badges_x},
        {"hud_badges_y", &Config::hud_badges_y},
        {"hud_boost_x", &Config::hud_boost_x},
        {"hud_boost_y", &Config::hud_boost_y},
        {"hud_fuel_x", &Config::hud_fuel_x},
        {"hud_fuel_y", &Config::hud_fuel_y},
        {"hud_sensors_x", &Config::hud_sensors_x},
        {"hud_sensors_y", &Config::hud_sensors_y},
        {"hud_drift_x", &Config::hud_drift_x},
        {"hud_drift_y", &Config::hud_drift_y},
        {"hud_gforce_x", &Config::hud_gforce_x},
        {"hud_gforce_y", &Config::hud_gforce_y},
        {"hud_drag_x", &Config::hud_drag_x},
        {"hud_drag_y", &Config::hud_drag_y},
        {"hud_gear_only_x", &Config::hud_gear_only_x},
        {"hud_gear_only_y", &Config::hud_gear_only_y},
        {"hud_telemetry_x", &Config::hud_telemetry_x},
        {"hud_telemetry_y", &Config::hud_telemetry_y},
    };
    for (const auto& f : kPosFields) {
        if (key != f.name) continue;
        if (lower(value) == "auto") {
            cfg.*(f.member) = -1.0f;
            return KeyMatch::Ok;
        }
        if (const auto parsed = parse_float(value); parsed && *parsed >= -1.0f && *parsed <= 100.0f) {
            cfg.*(f.member) = *parsed;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    static constexpr PosField kScaleFields[] = {
        {"hud_core_scale", &Config::hud_core_scale},
        {"hud_speed_scale", &Config::hud_speed_scale},
        {"hud_speed_unit_scale", &Config::hud_speed_unit_scale},
        {"hud_shift_light_scale", &Config::hud_shift_light_scale},
        {"hud_pedals_scale", &Config::hud_pedals_scale},
        {"hud_badges_scale", &Config::hud_badges_scale},
        {"hud_boost_scale", &Config::hud_boost_scale},
        {"hud_fuel_scale", &Config::hud_fuel_scale},
        {"hud_sensors_scale", &Config::hud_sensors_scale},
        {"hud_drift_scale", &Config::hud_drift_scale},
        {"hud_gforce_scale", &Config::hud_gforce_scale},
        {"hud_drag_scale", &Config::hud_drag_scale},
        {"hud_gear_only_scale", &Config::hud_gear_only_scale},
    };
    for (const auto& f : kScaleFields) {
        if (key != f.name) continue;
        if (const auto parsed = parse_float(value); parsed && *parsed >= 0.50f && *parsed <= 2.50f) {
            cfg.*(f.member) = *parsed;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    if (key == "hud_widgets_x" || key == "hud_widgets_y" || key == "hud_perf_x" || key == "hud_perf_y") {
        // Deprecated group keys replaced by per-widget coordinates; ignore silently.
        return KeyMatch::Ok;
    }
    return KeyMatch::NotMatched;
}

KeyMatch apply_u32_bound_key(std::uint32_t& target, std::uint32_t& peer, bool is_min, std::string_view value,
                             std::uint32_t lo, std::uint32_t hi) {
    const auto parsed = parse_u32(value);
    if (!parsed || *parsed < lo || *parsed > hi) return KeyMatch::BadValue;
    target = *parsed;
    peer = is_min ? std::max(peer, *parsed) : std::min(peer, *parsed);
    return KeyMatch::Ok;
}

KeyMatch apply_u32_key(Config& cfg, std::string_view key, std::string_view value) {
    struct U32Field {
        std::string_view name;
        std::uint32_t Config::* member;
        std::uint32_t lo;
        std::uint32_t hi;
    };
    static constexpr U32Field kU32Fields[] = {
        {"exhaust_pop_interval_ms", &Config::exhaust_pop_interval_ms, 50u, 300u},
        {"burble_max_pops", &Config::burble_max_pops, 1u, 12u},
        {"burble_duration_ms", &Config::burble_duration_ms, 200u, 3000u},
        {"exhaust_flame_interval_ms", &Config::exhaust_flame_interval_ms, 100u, 1200u},
        {"shift_throttle_cut_ms", &Config::shift_throttle_cut_ms, 20u, 500u},
    };
    for (const auto& f : kU32Fields) {
        if (key != f.name) continue;
        if (const auto parsed = parse_u32(value); parsed && *parsed >= f.lo && *parsed <= f.hi) {
            cfg.*(f.member) = *parsed;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    if (key == "exhaust_pop_count") {
        if (const auto cnt = parse_u32(value); cnt && *cnt >= 1u && *cnt <= 6u) {
            cfg.exhaust_pop_min = *cnt;
            cfg.exhaust_pop_max = *cnt;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    if (key == "exhaust_pop_min") {
        return apply_u32_bound_key(cfg.exhaust_pop_min, cfg.exhaust_pop_max, true, value, 0u, 6u);
    }
    if (key == "exhaust_pop_max") {
        return apply_u32_bound_key(cfg.exhaust_pop_max, cfg.exhaust_pop_min, false, value, 1u, 6u);
    }
    if (key == "exhaust_pop_interval_min_ms") {
        return apply_u32_bound_key(cfg.exhaust_pop_interval_min_ms, cfg.exhaust_pop_interval_max_ms, true, value, 50u,
                                   300u);
    }
    if (key == "exhaust_pop_interval_max_ms") {
        return apply_u32_bound_key(cfg.exhaust_pop_interval_max_ms, cfg.exhaust_pop_interval_min_ms, false, value, 50u,
                                   300u);
    }
    return KeyMatch::NotMatched;
}

KeyMatch apply_binding_key(Config& cfg, std::string_view key, std::string_view value) {
    struct KeyBindField {
        std::string_view name;
        std::uint8_t KeyBindings::* member;
        bool allow_off;
    };
    static constexpr KeyBindField kKeyFields[] = {
        {"key_up", &KeyBindings::up, false},        {"key_down", &KeyBindings::down, false},
        {"key_park", &KeyBindings::park, true},     {"key_clutch", &KeyBindings::clutch, true},
        {"key_toggle", &KeyBindings::toggle, true}, {"key_gauge", &KeyBindings::gauge, true},
    };
    for (const auto& f : kKeyFields) {
        if (key != f.name) continue;
        if (f.allow_off && lower(value) == "off") {
            cfg.keys.*(f.member) = 0;
            return KeyMatch::Ok;
        }
        if (const auto k = parse_key(value)) {
            cfg.keys.*(f.member) = *k;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    struct PadField {
        std::string_view name;
        std::uint32_t Config::* member;
        bool allow_off;
    };
    static constexpr PadField kPadFields[] = {
        {"shift_up", &Config::shift_up, false},
        {"shift_down", &Config::shift_down, false},
        {"clutch", &Config::clutch, true},
        {"hands_off", &Config::hands_off, true},
        {"gauge_toggle", &Config::gauge_toggle, true},
        {"hands_off_mode_switch", &Config::hands_off_mode_switch, true},
    };
    for (const auto& f : kPadFields) {
        if (key != f.name) continue;
        const auto lo = lower(value);
        if (f.allow_off && (lo == "off" || lo == "false" || lo == "0" || lo == "no" || lo == "none")) {
            cfg.*(f.member) = 0;
            return KeyMatch::Ok;
        }
        if (key == "gauge_toggle" && (lo == "on" || lo == "true" || lo == "1" || lo == "yes")) {
            cfg.gauge_toggle = button::kB;
            return KeyMatch::Ok;
        }
        if (key == "hands_off_mode_switch" && (lo == "on" || lo == "true" || lo == "1" || lo == "yes")) {
            cfg.hands_off_mode_switch = button::kA;
            return KeyMatch::Ok;
        }
        if (const auto b = parse_button(value)) {
            cfg.*(f.member) = *b;
            return KeyMatch::Ok;
        }
        return KeyMatch::BadValue;
    }
    return KeyMatch::NotMatched;
}

template <typename EnumT, std::size_t N>
KeyMatch parse_enum_table(EnumT& field, std::string_view v, const std::pair<std::string_view, EnumT> (&table)[N]) {
    for (const auto& [name, val] : table) {
        if (v == name) {
            field = val;
            return KeyMatch::Ok;
        }
    }
    return KeyMatch::BadValue;
}

KeyMatch apply_drivetrain_enum_key(Config& cfg, std::string_view key, std::string_view v) {
    if (key == "start_mode") {
        static constexpr std::pair<std::string_view, StartMode> kMap[] = {
            {"native_auto", StartMode::NativeAuto}, {"native", StartMode::NativeAuto},
            {"stock", StartMode::NativeAuto},       {"auto", StartMode::NativeAuto},
            {"real_auto", StartMode::RealAuto},     {"realauto", StartMode::RealAuto},
            {"prnd", StartMode::RealAuto},          {"manual", StartMode::Manual},
        };
        const auto m = parse_enum_table(cfg.start_mode, v, kMap);
        if (m == KeyMatch::Ok) cfg.start_manual = (cfg.start_mode == StartMode::Manual);
        return m;
    }
    if (key == "start_gear") {
        static constexpr std::pair<std::string_view, StartGear> kMap[] = {
            {"first", StartGear::First},     {"1", StartGear::First},     {"1st", StartGear::First},
            {"neutral", StartGear::Neutral}, {"n", StartGear::Neutral},   {"park", StartGear::Park},
            {"p", StartGear::Park},          {"sport", StartGear::Sport}, {"s", StartGear::Sport},
        };
        return parse_enum_table(cfg.start_gear, v, kMap);
    }
    if (key == "rev_limiter") {
        static constexpr std::pair<std::string_view, RevLimiterMode> kMap[] = {
            {"stock", RevLimiterMode::Stock},
            {"off", RevLimiterMode::Stock},
            {"soft", RevLimiterMode::Soft},
            {"hard", RevLimiterMode::Hard},
        };
        return parse_enum_table(cfg.rev_limiter, v, kMap);
    }
    if (key == "engine_braking") {
        static constexpr std::pair<std::string_view, EngineBrakeMode> kMap[] = {
            {"off", EngineBrakeMode::Off},
            {"subtle", EngineBrakeMode::Subtle},
            {"realistic", EngineBrakeMode::Realistic},
            {"normal", EngineBrakeMode::Realistic},
            {"strong", EngineBrakeMode::Strong},
        };
        return parse_enum_table(cfg.engine_braking, v, kMap);
    }
    if (key == "brake_heat_fade") {
        static constexpr std::pair<std::string_view, BrakeFadeMode> kMap[] = {
            {"off", BrakeFadeMode::Off},
            {"carbon_ceramic", BrakeFadeMode::Subtle},
            {"subtle", BrakeFadeMode::Subtle},
            {"cast_iron", BrakeFadeMode::Realistic},
            {"street", BrakeFadeMode::Realistic},
            {"realistic", BrakeFadeMode::Realistic},
            {"heavy_heat_soak", BrakeFadeMode::Strong},
            {"strong", BrakeFadeMode::Strong},
        };
        return parse_enum_table(cfg.brake_heat_fade, v, kMap);
    }
    if (key == "brake_fade_feedback") {
        static constexpr std::pair<std::string_view, BrakeFadeFeedbackMode> kMap[] = {
            {"off", BrakeFadeFeedbackMode::Off},
            {"false", BrakeFadeFeedbackMode::Off},
            {"0", BrakeFadeFeedbackMode::Off},
            {"three_burst", BrakeFadeFeedbackMode::ThreeBurst},
            {"3_burst", BrakeFadeFeedbackMode::ThreeBurst},
            {"burst", BrakeFadeFeedbackMode::ThreeBurst},
            {"slow_pulse", BrakeFadeFeedbackMode::SlowPulse},
            {"true", BrakeFadeFeedbackMode::SlowPulse},
            {"1", BrakeFadeFeedbackMode::SlowPulse},
            {"timed_pulse", BrakeFadeFeedbackMode::TimedPulse},
            {"timed", BrakeFadeFeedbackMode::TimedPulse},
        };
        return parse_enum_table(cfg.brake_fade_feedback, v, kMap);
    }
    if (key == "auto_hold_gear") {
        static constexpr std::pair<std::string_view, bool> kMap[] = {
            {"off", false},      {"false", false}, {"0", false},        {"no", false},        {"on", true},
            {"true", true},      {"1", true},      {"yes", true},       {"no_upshift", true}, {"upshift", true},
            {"lock_gear", true}, {"lock", true},   {"full_hold", true}, {"full", true},       {"2", true},
        };
        return parse_enum_table(cfg.auto_hold_gear, v, kMap);
    }
    if (key == "launch_control") {
        static constexpr std::pair<std::string_view, LaunchMode> kMap[] = {
            {"off", LaunchMode::Off},
            {"classic", LaunchMode::Classic},
            {"sport", LaunchMode::Sport},
            {"aggressive", LaunchMode::Aggressive},
        };
        return parse_enum_table(cfg.launch_control, v, kMap);
    }
    if (key == "launch_trigger") {
        static constexpr std::pair<std::string_view, LaunchTrigger> kMap[] = {
            {"brake_gas", LaunchTrigger::BrakeGas},
            {"lt_rt", LaunchTrigger::BrakeGas},
            {"handbrake_gas", LaunchTrigger::HandbrakeGas},
            {"a_rt", LaunchTrigger::HandbrakeGas},
        };
        return parse_enum_table(cfg.launch_trigger, v, kMap);
    }
    if (key == "burnout_mode") {
        // Legacy INI key retained as a silent no-op; native two-pedal burnouts always work automatically.
        return KeyMatch::Ok;
    }
    return KeyMatch::NotMatched;
}

KeyMatch apply_misc_enum_key(Config& cfg, std::string_view key, std::string_view v) {
    if (key == "input") {
        static constexpr std::pair<std::string_view, InputMode> kMap[] = {
            {"keyboard", InputMode::Keyboard},
            {"gamepad", InputMode::Gamepad},
            {"auto", InputMode::Auto},
        };
        return parse_enum_table(cfg.input, v, kMap);
    }
    if (key == "exhaust_dynamics") {
        static constexpr std::pair<std::string_view, ExhaustReverbMode> kMap[] = {
            {"off", ExhaustReverbMode::Off},
            {"subtle", ExhaustReverbMode::Subtle},
            {"realistic", ExhaustReverbMode::Realistic},
            {"loud", ExhaustReverbMode::Loud},
        };
        return parse_enum_table(cfg.exhaust_dynamics, v, kMap);
    }
    if (key == "exhaust_flames") {
        static constexpr std::pair<std::string_view, ExhaustFlameMode> kMap[] = {
            {"off", ExhaustFlameMode::Off},
            {"quickshift", ExhaustFlameMode::Quickshift},
            {"backfire", ExhaustFlameMode::Backfire},
        };
        return parse_enum_table(cfg.exhaust_flames, v, kMap);
    }
    if (key == "exhaust_smoke") {
        static constexpr std::pair<std::string_view, ExhaustSmokeMode> kMap[] = {
            {"off", ExhaustSmokeMode::Off},
            {"free_rev", ExhaustSmokeMode::FreeRev},
            {"freerev", ExhaustSmokeMode::FreeRev},
            {"under_load", ExhaustSmokeMode::UnderLoad},
            {"underload", ExhaustSmokeMode::UnderLoad},
        };
        return parse_enum_table(cfg.exhaust_smoke, v, kMap);
    }
    if (key == "tcs_mode" || key == "esc_mode" || key == "abs_mode") {
        static constexpr std::pair<std::string_view, AssistLevel> kMap[] = {
            {"off", AssistLevel::Off},
            {"sport", AssistLevel::Sport},
            {"full", AssistLevel::Full},
        };
        AssistLevel& dst = (key == "tcs_mode") ? cfg.tcs_mode : ((key == "esc_mode") ? cfg.esc_mode : cfg.abs_mode);
        return parse_enum_table(dst, v, kMap);
    }
    if (key == "drift_assist") {
        static constexpr std::pair<std::string_view, DriftAssistLevel> kMap[] = {
            {"off", DriftAssistLevel::Off},
            {"light", DriftAssistLevel::Light},
            {"balanced", DriftAssistLevel::Balanced},
            {"strong", DriftAssistLevel::Strong},
        };
        return parse_enum_table(cfg.drift_assist, v, kMap);
    }
    if (key == "trigger_grip_feedback" || key == "rev_limiter_vibration") {
        static constexpr std::pair<std::string_view, TriggerFeedbackMode> kMap[] = {
            {"off", TriggerFeedbackMode::Off},
            {"subtle", TriggerFeedbackMode::Subtle},
            {"realistic", TriggerFeedbackMode::Realistic},
            {"normal", TriggerFeedbackMode::Realistic},
            {"strong", TriggerFeedbackMode::Strong},
        };
        auto& dst = (key == "trigger_grip_feedback") ? cfg.trigger_grip_feedback : cfg.rev_limiter_vibration;
        return parse_enum_table(dst, v, kMap);
    }
    if (key == "truck_range_splitter") {
        static constexpr std::pair<std::string_view, TruckMode> kMap[] = {
            {"off", TruckMode::Off},
            {"auto", TruckMode::Auto},
            {"always", TruckMode::Always},
        };
        return parse_enum_table(cfg.truck_range_splitter, v, kMap);
    }
    if (key == "language") {
        if (!is_valid_lang_setting(v)) return KeyMatch::BadValue;
        cfg.language = parse_lang(v);
        return KeyMatch::Ok;
    }
    return KeyMatch::NotMatched;
}

KeyMatch apply_hud_enum_key(Config& cfg, std::string_view key, std::string_view v) {
    if (key == "temp_unit") {
        static constexpr std::pair<std::string_view, TempUnit> kMap[] = {
            {"c", TempUnit::Celsius},
            {"celsius", TempUnit::Celsius},
            {"f", TempUnit::Fahrenheit},
            {"fahrenheit", TempUnit::Fahrenheit},
        };
        return parse_enum_table(cfg.temp_unit, v, kMap);
    }
    if (key == "power_unit") {
        static constexpr std::pair<std::string_view, PowerUnit> kMap[] = {
            {"imperial", PowerUnit::Imperial}, {"us", PowerUnit::Imperial},   {"hp", PowerUnit::Imperial},
            {"lb-ft", PowerUnit::Imperial},    {"lbft", PowerUnit::Imperial}, {"both", PowerUnit::Imperial},
            {"metric", PowerUnit::Metric},     {"eu", PowerUnit::Metric},     {"bhp", PowerUnit::Metric},
            {"nm", PowerUnit::Metric},         {"torque", PowerUnit::Metric},
        };
        return parse_enum_table(cfg.power_unit, v, kMap);
    }
    if (key == "hud_start_mode") {
        static constexpr std::pair<std::string_view, GaugeMode> kMap[] = {
            {"verbose", GaugeMode::Full},  {"full", GaugeMode::Full},          {"minimal", GaugeMode::GearOnly},
            {"gear", GaugeMode::GearOnly}, {"gear_only", GaugeMode::GearOnly}, {"gearonly", GaugeMode::GearOnly},
            {"off", GaugeMode::Off},       {"hidden", GaugeMode::Off},         {"none", GaugeMode::Off},
        };
        return parse_enum_table(cfg.hud_start_mode, v, kMap);
    }
    if (key == "speed_unit") {
        static constexpr std::pair<std::string_view, SpeedUnit> kMap[] = {
            {"kmh", SpeedUnit::Kmh},
            {"km/h", SpeedUnit::Kmh},
            {"mph", SpeedUnit::Mph},
        };
        return parse_enum_table(cfg.speed_unit, v, kMap);
    }
    if (key == "hud_theme") {
        static constexpr std::pair<std::string_view, HudTheme> kMap[] = {
            {"classic", HudTheme::Classic}, {"modern", HudTheme::Modern},   {"minimal", HudTheme::Minimal},
            {"sport", HudTheme::Sport},     {"retro", HudTheme::Retro},     {"tach", HudTheme::Tach},
            {"cyber", HudTheme::Cyber},     {"horizon", HudTheme::Horizon}, {"rally", HudTheme::Rally},
            {"ring", HudTheme::Ring},
        };
        return parse_enum_table(cfg.hud_theme, v, kMap);
    }
    if (key == "hud_accent_color" || key == "hud_needle_color" || key == "hud_text_color") {
        static constexpr std::pair<std::string_view, HudColorPreset> kMap[] = {
            {"pink", HudColorPreset::Pink},   {"white", HudColorPreset::White}, {"cyan", HudColorPreset::Cyan},
            {"red", HudColorPreset::Red},     {"amber", HudColorPreset::Amber}, {"orange", HudColorPreset::Amber},
            {"green", HudColorPreset::Green}, {"blue", HudColorPreset::Blue},   {"purple", HudColorPreset::Purple},
        };
        auto& dst = (key == "hud_accent_color")
                        ? cfg.hud_accent_color
                        : ((key == "hud_needle_color") ? cfg.hud_needle_color : cfg.hud_text_color);
        return parse_enum_table(dst, v, kMap);
    }
    if (key == "hud_badge_color") {
        static constexpr std::pair<std::string_view, HudBadgeColorPreset> kMap[] = {
            {"match_accent", HudBadgeColorPreset::MatchAccent},
            {"accent", HudBadgeColorPreset::MatchAccent},
            {"pink", HudBadgeColorPreset::Pink},
            {"white", HudBadgeColorPreset::White},
            {"cyan", HudBadgeColorPreset::Cyan},
            {"amber", HudBadgeColorPreset::Amber},
            {"orange", HudBadgeColorPreset::Amber},
            {"red", HudBadgeColorPreset::Red},
            {"green", HudBadgeColorPreset::Green},
        };
        return parse_enum_table(cfg.hud_badge_color, v, kMap);
    }
    if (key == "hud_badge_style") {
        static constexpr std::pair<std::string_view, HudBadgeStyle> kMap[] = {
            {"text", HudBadgeStyle::Text},
            {"pills", HudBadgeStyle::Pills},
        };
        return parse_enum_table(cfg.hud_badge_style, v, kMap);
    }
    if (key == "hud_font") {
        static constexpr std::pair<std::string_view, HudFontPreset> kMap[] = {
            {"classic", HudFontPreset::Classic}, {"modern", HudFontPreset::Modern}, {"digital", HudFontPreset::Digital},
            {"bold", HudFontPreset::Bold},       {"custom", HudFontPreset::Custom},
        };
        return parse_enum_table(cfg.hud_font, v, kMap);
    }
    return KeyMatch::NotMatched;
}

KeyMatch apply_config_key(Config& cfg, std::string_view key, std::string_view value) {
    if (const auto m = apply_bool_key(cfg, key, value); m != KeyMatch::NotMatched) return m;
    if (const auto m = apply_float_key(cfg, key, value); m != KeyMatch::NotMatched) return m;
    if (const auto m = apply_widget_pos_key(cfg, key, value); m != KeyMatch::NotMatched) return m;
    if (const auto m = apply_u32_key(cfg, key, value); m != KeyMatch::NotMatched) return m;
    if (const auto m = apply_binding_key(cfg, key, value); m != KeyMatch::NotMatched) return m;
    const auto v = lower(value);
    if (const auto m = apply_drivetrain_enum_key(cfg, key, v); m != KeyMatch::NotMatched) return m;
    if (const auto m = apply_hud_enum_key(cfg, key, v); m != KeyMatch::NotMatched) return m;
    return apply_misc_enum_key(cfg, key, v);
}

void validate_config_bindings(ConfigResult& r) {
    constexpr std::uint32_t kAllowedPadMask = button::kA | button::kB | button::kX | button::kY | button::kLB |
                                              button::kRB | button::kUp | button::kDown | button::kLeft |
                                              button::kRight | button::kLS | button::kRS;
    constexpr std::uint32_t kAllowedGaugeMask = button::kB;
    constexpr std::uint32_t kAllowedModeSwitchMask = button::kA | button::kRS;

    auto enforce_pad = [&](std::uint32_t& field, std::uint32_t allowed, std::uint32_t fallback, bool allow_off,
                           std::string_view key_name, std::string_view desc) {
        const bool ok = (allow_off && field == 0u) || ((field & allowed) != 0u && (field & ~allowed) == 0u);
        if (!ok) {
            r.warnings.push_back(std::string(key_name) + " is not an allowed controller button (" + std::string(desc) +
                                 "); resetting to default");
            field = fallback;
            r.bindings_reset = true;
        }
    };

    enforce_pad(r.config.shift_up, kAllowedPadMask, button::kX, false, "shift_up", "disallowed button");
    enforce_pad(r.config.shift_down, kAllowedPadMask, button::kB, false, "shift_down", "disallowed button");
    enforce_pad(r.config.clutch, kAllowedPadMask, button::kLB, true, "clutch", "disallowed button");
    enforce_pad(r.config.hands_off, kAllowedPadMask, button::kDown, true, "hands_off", "disallowed button");
    enforce_pad(r.config.gauge_toggle, kAllowedGaugeMask, button::kB, true, "gauge_toggle", "fixed to B or off");
    enforce_pad(r.config.hands_off_mode_switch, kAllowedModeSwitchMask, 0u, true, "hands_off_mode_switch",
                "only off, A, or R3 are allowed");

    if (r.config.shift_up == r.config.shift_down) {
        r.warnings.emplace_back("shift_up and shift_down are the same button; using X up and B down");
        r.config.shift_up = button::kX;
        r.config.shift_down = button::kB;
        r.bindings_reset = true;
    }
    {
        const auto& k = r.config.keys;
        const std::uint8_t all[] = {k.up, k.down, k.park, k.clutch, k.toggle, k.gauge};
        bool clash = false;
        for (std::size_t i = 0; i < std::size(all); ++i)
            for (std::size_t j = i + 1; j < std::size(all); ++j) clash |= all[i] != 0 && all[i] == all[j];
        if (clash) {
            r.warnings.emplace_back(
                "key_up, key_down, key_park, key_clutch, key_toggle and key_gauge share a key; using [ ] P - = 0");
            r.config.keys = KeyBindings{};
        }
    }
    const auto& c = r.config;
    if (c.hands_off != 0 && (c.hands_off == c.shift_up || c.hands_off == c.shift_down || c.hands_off == c.clutch)) {
        r.warnings.emplace_back("hands_off is also a shift or clutch button; hands_off is off");
        r.config.hands_off = 0;
        r.bindings_reset = true;
    }
    if (c.gauge_toggle != 0 && c.gauge_toggle == c.hands_off) {
        r.warnings.emplace_back("gauge_toggle is the hands_off button; gauge_toggle is off");
        r.config.gauge_toggle = 0;
        r.bindings_reset = true;
    }
    if (c.hands_off_mode_switch != 0 && c.hands_off_mode_switch == c.hands_off) {
        r.warnings.emplace_back("hands_off_mode_switch is the hands_off button; hands_off_mode_switch is off");
        r.config.hands_off_mode_switch = 0;
        r.bindings_reset = true;
    }
}

}  // namespace

ConfigResult parse_config(std::string_view text) {
    ConfigResult r;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);  // UTF-8 BOM

    int line_no = 0;
    while (!text.empty()) {
        const auto nl = text.find('\n');
        auto line = text.substr(0, nl);
        text = (nl == std::string_view::npos) ? std::string_view{} : text.substr(nl + 1);
        ++line_no;

        if (const auto c = line.find_first_of(";#"); c != std::string_view::npos) line = line.substr(0, c);
        line = trim(line);
        if (line.empty() || line.front() == '[') continue;

        const auto eq = line.find('=');
        const auto where = "line " + std::to_string(line_no) + ": ";
        if (eq == std::string_view::npos) {
            r.warnings.push_back(where + "expected key = value");
            continue;
        }
        const auto key = lower(trim(line.substr(0, eq)));
        const auto value = trim(line.substr(eq + 1));
        switch (apply_config_key(r.config, key, value)) {
            case KeyMatch::Ok:
                break;
            case KeyMatch::BadValue:
                r.warnings.push_back(make_bad_value_warning(where, key, value));
                break;
            case KeyMatch::NotMatched:
                r.warnings.push_back(make_unknown_key_warning(where, key));
                break;
        }
    }

    validate_config_bindings(r);
    return r;
}

namespace {

struct IniTemplateEntry {
    std::string_view key;
    std::string_view block;
};

constexpr std::string_view kIniHeader =
    "; NativeTransmission settings. Keep this file next to NativeTransmission.asi\n"
    "\n"
    "[NativeTransmission]\n";

constexpr IniTemplateEntry kIniTemplate[] = {
    {"start_mode",
     "; Startup transmission mode: native_auto, real_auto (PRND), or manual.\n"
     "start_mode = native_auto"},
    {"real_auto_mode",
     "; 3-step transmission toggle: Native Auto, Real Auto (PRND), and Manual.\n"
     "real_auto_mode = true"},
    {"auto_downshift_first",
     "; Automatically downshift back to 1st gear when braking to a sudden stop in manual.\n"
     "auto_downshift_first = true"},
    {"reverse_lockout_moving",
     "; Prevent accidental downshifting from 1st into Reverse while still moving forward.\n"
     "reverse_lockout_moving = true"},
    {"auto_park_service_menu",
     "; Automatically shift into Park when opening a gas station or service menu while stopped (Real Auto / Manual).\n"
     "auto_park_service_menu = false"},
    {"start_gear",
     "; Gear selected when entering Manual or Real Auto: first, neutral, park, or sport (falls back to 1st/Drive if "
     "Sport mode is off).\n"
     "start_gear = first"},
    {"require_clutch_to_shift",
     "; Refuse manual gear shifts unless the clutch is held.\n"
     "require_clutch_to_shift = false"},
    {"clutch_bite",
     "; Progressive clutch engagement bite point (0.10 to 0.90).\n"
     "clutch_bite = 0.35"},
    {"rev_retention",
     "; Retain engine RPM momentum across shifts and launches.\n"
     "rev_retention = true"},
    {"rev_limiter",
     "; Rev limiter feel: stock, soft, or hard.\n"
     "rev_limiter = stock"},
    {"engine_braking",
     "; Off-throttle physics-based engine braking strength: off, subtle, realistic, or strong.\n"
     "engine_braking = off"},
    {"engine_braking_in_auto_d",
     "; Apply engine braking in non-Sport Real Auto Drive (D); false restricts it to Manual and Sport (S).\n"
     "engine_braking_in_auto_d = true"},
    {"auto_fast_shifts",
     "; Snappier shift timing in automatic mode.\n"
     "auto_fast_shifts = false"},
    {"auto_temp_manual",
     "; Temporary manual paddle override in Native Auto (stock) only; does not apply to Real Auto (PRND).\n"
     "auto_temp_manual = false"},
    {"auto_hold_gear",
     "; Hold gear in powerband in Real Auto (prevents early upshifts until near redline).\n"
     "auto_hold_gear = false"},
    {"auto_sport_mode",
     "; Append Sport (S) mode after Drive in Real Auto (P R N D S).\n"
     "; S enables fast shifts, powerband hold on coast, and open exhaust valves.\n"
     "auto_sport_mode = false"},
    {"tyre_heat",
     "; Tyre heat simulation: sustained wheelspin & hard sliding warms tyres and reduces grip up to 15% (MIT "
     "DriveLab).\n"
     "tyre_heat = false"},
    {"brake_heat_fade",
     "; Brake rotor heat & fade simulation in Manual and Real Auto: off, carbon_ceramic, cast_iron, or "
     "heavy_heat_soak.\n"
     "; Drives the native glowing disc rotors from mass, speed, and airflow cooling; Native Auto stays vanilla.\n"
     "brake_heat_fade = off"},
    {"brake_fade_feedback",
     "; Left-trigger brake-fade vibration pattern: off, three_burst, slow_pulse, or timed_pulse.\n"
     "brake_fade_feedback = slow_pulse"},
    {"rear_wheel_steering",
     "; Speed-sensitive rear-wheel steering (4WS) on 10 supported performance vehicles (MIT DriveLab).\n"
     "; Counter-steers at low speed for tight turns and steers in-phase at highway speed for stability.\n"
     "rear_wheel_steering = false"},
    {"launch_control",
     "; Launch control mode: off, classic, sport, or aggressive.\n"
     "launch_control = off"},
    {"launch_trigger",
     "; Launch control staging trigger: brake_gas (LT+RT) or handbrake_gas (A+RT, frees LT+RT for burnouts).\n"
     "launch_trigger = brake_gas"},
    {"launch_rpm_pct",
     "; Adaptive launch control target as a share of redline (0.30 to 0.90).\n"
     "launch_rpm_pct = 0.55"},
    {"launch_turbo_spool",
     "; Build turbo spool audio while staging on Launch Control.\n"
     "launch_turbo_spool = true"},
    {"free_rev_audio",
     "; Smooth free-rev engine audio pitch in Neutral or with clutch held.\n"
     "free_rev_audio = false"},
    {"exhaust_volume_boost",
     "; Boost the car's native continuous exhaust & engine volume in dB (0.0 to 8.0).\n"
     "exhaust_volume_boost = 0.0"},
    {"exhaust_open_valves_manual",
     "; Open exhaust valves (+3.5 dB, matching Sport mode) while driving in Manual mode.\n"
     "; Combines with exhaust_volume_boost up to a hard 8.0 dB ceiling.\n"
     "exhaust_open_valves_manual = false"},
    {"exhaust_on_stock",
     "; Allow exhaust pops, overrun burbles, and exhaust flames on stock cars.\n"
     "; When false (default), cars need at least a Stage 1 Engine upgrade to trigger them.\n"
     "exhaust_on_stock = false"},
    {"exhaust_pops",
     "; Native exhaust pop/bang audio event on high-RPM shifts and redline.\n"
     "exhaust_pops = false"},
    {"exhaust_pop_min",
     "; Minimum pops per qualifying shift or lift burst (0 to 6).\n"
     "exhaust_pop_min = 1"},
    {"exhaust_pop_max",
     "; Maximum pops per qualifying shift burst (1 to 6; set equal to min for an exact count).\n"
     "exhaust_pop_max = 2"},
    {"exhaust_pop_interval_ms",
     "; Milliseconds between pops inside a multi-pop shift burst (50 to 300).\n"
     "exhaust_pop_interval_ms = 110"},
    {"exhaust_pop_interval_random",
     "; Randomize burst pop spacing between exhaust_pop_interval_min_ms and max_ms.\n"
     "exhaust_pop_interval_random = false"},
    {"exhaust_pop_interval_min_ms",
     "; Minimum milliseconds between pops when exhaust_pop_interval_random = true (50 to 300).\n"
     "exhaust_pop_interval_min_ms = 60"},
    {"exhaust_pop_interval_max_ms",
     "; Maximum milliseconds between pops when exhaust_pop_interval_random = true (50 to 300).\n"
     "exhaust_pop_interval_max_ms = 160"},
    {"exhaust_pop_min_rpm_pct",
     "; Minimum redline share required for high-RPM shift pops (0.30 to 0.95).\n"
     "exhaust_pop_min_rpm_pct = 0.62"},
    {"exhaust_pop_chance",
     "; Probability of firing an exhaust pop on qualifying shifts (0.10 to 1.00).\n"
     "exhaust_pop_chance = 0.80"},
    {"overrun_burble",
     "; Overrun exhaust burble crackles on throttle lift.\n"
     "overrun_burble = false"},
    {"burble_max_pops",
     "; Maximum number of burble pops per throttle lift-off (1 to 12).\n"
     "burble_max_pops = 6"},
    {"burble_intensity",
     "; Overrun burble cadence and density (0.10 to 1.00).\n"
     "burble_intensity = 0.65"},
    {"burble_duration_ms",
     "; Overrun burble duration window in milliseconds (200 to 3000).\n"
     "burble_duration_ms = 1200"},
    {"burble_min_rpm_pct",
     "; Minimum redline share required to trigger overrun burble (0.20 to 0.85).\n"
     "burble_min_rpm_pct = 0.45"},
    {"burble_min_speed_mph",
     "; Minimum road speed (mph) required for overrun burble (0 to 80).\n"
     "burble_min_speed_mph = 15.0"},
    {"exhaust_dynamics",
     "; Exhaust acoustic dynamics (tunnel, underpass, and wall echo/bass on pops & bangs): off, subtle, realistic, or "
     "loud.\n"
     "exhaust_dynamics = realistic"},
    {"exhaust_flames",
     "; Supplemental stock tailpipe flames (for cars without native flames): off, quickshift, or backfire.\n"
     "exhaust_flames = off"},
    {"exhaust_flame_scale",
     "; Exhaust flame particle scale (0.25 to 2.00).\n"
     "exhaust_flame_scale = 1.0"},
    {"exhaust_flame_interval_ms",
     "; Minimum milliseconds between exhaust flame pulses (100 to 1200).\n"
     "exhaust_flame_interval_ms = 320"},
    {"exhaust_smoke",
     "; Exhaust smoke mode: off, free_rev, or under_load.\n"
     "exhaust_smoke = off"},
    {"tcs_mode",
     "; Traction control (TCS): off, sport, or full.\n"
     "tcs_mode = off"},
    {"esc_mode",
     "; Electronic stability control (ESC): off, sport, or full.\n"
     "esc_mode = off"},
    {"abs_mode",
     "; Anti-lock brakes (ABS) for cars and motorbikes: off, sport, or full.\n"
     "abs_mode = off"},
    {"drift_assist",
     "; Look-Ahead Drift Assist: off, light, balanced, or strong.\n"
     "drift_assist = off"},
    {"trigger_grip_feedback",
     "; Controller trigger grip feedback (tire slip, TCS beat, ABS pulse): off, subtle, realistic, or strong.\n"
     "trigger_grip_feedback = off"},
    {"rev_limiter_vibration",
     "; Controller grip vibration when approaching and hitting the rev limiter: off, subtle, realistic, or strong.\n"
     "rev_limiter_vibration = off"},
    {"power_slide_protection",
     "; Yield gear lock and trim torque during uncontrolled power slides.\n"
     "power_slide_protection = false"},
    {"truck_range_splitter",
     "; Heavy truck range & splitter: off, auto, or always.\n"
     "truck_range_splitter = off"},
    {"jake_brake",
     "; Heavy truck engine retarder (Jake brake) when off throttle at speed.\n"
     "jake_brake = false"},
    {"hud_speedometer",
     "; Show road speed and unit on the dial (set false to hide speed when using another speedometer).\n"
     "hud_speedometer = true"},
    {"hud_widget_scale",
     "; Independent scale multiplier (0.75 to 2.00) for telemetry & instrument HUD widgets.\n"
     "hud_widget_scale = 1.35"},
    {"hud_speed_x",
     "; Custom X position (% of screen width, 0..100) for Speedometer digits, or auto.\n"
     "hud_speed_x = auto"},
    {"hud_speed_y",
     "; Custom Y position (% of screen height, 0..100) for Speedometer digits, or auto.\n"
     "hud_speed_y = auto"},
    {"hud_speed_unit_x",
     "; Custom X position (% of screen width, 0..100) for Speed Unit label (MPH/KM/H), or auto.\n"
     "hud_speed_unit_x = auto"},
    {"hud_speed_unit_y",
     "; Custom Y position (% of screen height, 0..100) for Speed Unit label (MPH/KM/H), or auto.\n"
     "hud_speed_unit_y = auto"},
    {"hud_shift_light_x",
     "; Custom X position (% of screen width, 0..100) for Shift Light LED bar, or auto.\n"
     "hud_shift_light_x = auto"},
    {"hud_shift_light_y",
     "; Custom Y position (% of screen height, 0..100) for Shift Light LED bar, or auto.\n"
     "hud_shift_light_y = auto"},
    {"hud_pedals_x",
     "; Custom X position (% of screen width, 0..100) for Pedal Bars, or auto.\n"
     "hud_pedals_x = auto"},
    {"hud_pedals_y",
     "; Custom Y position (% of screen height, 0..100) for Pedal Bars, or auto.\n"
     "hud_pedals_y = auto"},
    {"hud_badges_x",
     "; Custom X position (% of screen width, 0..100) for Status Badge Strip, or auto.\n"
     "hud_badges_x = auto"},
    {"hud_badges_y",
     "; Custom Y position (% of screen height, 0..100) for Status Badge Strip, or auto.\n"
     "hud_badges_y = auto"},
    {"hud_telemetry_x",
     "; Custom X position (% of screen width, 0..100) for the collective Telemetry Stack, or auto.\n"
     "hud_telemetry_x = auto"},
    {"hud_telemetry_y",
     "; Custom Y position (% of screen height, 0..100) for the collective Telemetry Stack, or auto.\n"
     "hud_telemetry_y = auto"},
    {"hud_boost_x",
     "; Custom X position (% of screen width, 0..100) for Boost Gauge, or auto.\n"
     "hud_boost_x = auto"},
    {"hud_boost_y",
     "; Custom Y position (% of screen height, 0..100) for Boost Gauge, or auto.\n"
     "hud_boost_y = auto"},
    {"hud_fuel_x",
     "; Custom X position (% of screen width, 0..100) for Fuel Gauge, or auto.\n"
     "hud_fuel_x = auto"},
    {"hud_fuel_y",
     "; Custom Y position (% of screen height, 0..100) for Fuel Gauge, or auto.\n"
     "hud_fuel_y = auto"},
    {"hud_sensors_x",
     "; Custom X position (% of screen width, 0..100) for Engine & Climate Sensors card, or auto.\n"
     "hud_sensors_x = auto"},
    {"hud_sensors_y",
     "; Custom Y position (% of screen height, 0..100) for Engine & Climate Sensors card, or auto.\n"
     "hud_sensors_y = auto"},
    {"hud_drift_x",
     "; Custom X position (% of screen width, 0..100) for Drift Angle & Timer card, or auto.\n"
     "hud_drift_x = auto"},
    {"hud_drift_y",
     "; Custom Y position (% of screen height, 0..100) for Drift Angle & Timer card, or auto.\n"
     "hud_drift_y = auto"},
    {"hud_gforce_x",
     "; Custom X position (% of screen width, 0..100) for G-Force Globe, or auto.\n"
     "hud_gforce_x = auto"},
    {"hud_gforce_y",
     "; Custom Y position (% of screen height, 0..100) for G-Force Globe, or auto.\n"
     "hud_gforce_y = auto"},
    {"hud_drag_x",
     "; Custom X position (% of screen width, 0..100) for Drag & Accel Timers card, or auto.\n"
     "hud_drag_x = auto"},
    {"hud_drag_y",
     "; Custom Y position (% of screen height, 0..100) for Drag & Accel Timers card, or auto.\n"
     "hud_drag_y = auto"},
    {"hud_gear_only_x",
     "; Custom X position (% of screen width, 0..100) for Minimal (Gear-Only) gauge, or auto.\n"
     "hud_gear_only_x = auto"},
    {"hud_gear_only_y",
     "; Custom Y position (% of screen height, 0..100) for Minimal (Gear-Only) gauge, or auto.\n"
     "hud_gear_only_y = auto"},
    {"hud_core_scale",
     "; Individual scale multiplier (0.50..2.50) for Core RPM & Gear dial.\n"
     "hud_core_scale = 1.00"},
    {"hud_speed_scale",
     "; Individual scale multiplier (0.50..2.50) for Speedometer digits.\n"
     "hud_speed_scale = 1.00"},
    {"hud_speed_unit_scale",
     "; Individual scale multiplier (0.50..2.50) for Speed Unit label (MPH / KM/H).\n"
     "hud_speed_unit_scale = 1.45"},
    {"hud_shift_light_scale",
     "; Individual scale multiplier (0.50..2.50) for Shift Light LED bar.\n"
     "hud_shift_light_scale = 1.10"},
    {"hud_pedals_scale",
     "; Individual scale multiplier (0.50..2.50) for Live Pedal Bars.\n"
     "hud_pedals_scale = 1.30"},
    {"hud_badges_scale",
     "; Individual scale multiplier (0.50..2.50) for Status Badge Strip.\n"
     "hud_badges_scale = 1.20"},
    {"hud_boost_scale",
     "; Individual scale multiplier (0.50..2.50) for Boost Gauge.\n"
     "hud_boost_scale = 1.00"},
    {"hud_fuel_scale",
     "; Individual scale multiplier (0.50..2.50) for Fuel Gauge.\n"
     "hud_fuel_scale = 1.00"},
    {"hud_sensors_scale",
     "; Individual scale multiplier (0.50..2.50) for Engine & Climate Sensors.\n"
     "hud_sensors_scale = 1.00"},
    {"hud_drift_scale",
     "; Individual scale multiplier (0.50..2.50) for Drift Telemetry.\n"
     "hud_drift_scale = 1.00"},
    {"hud_gforce_scale",
     "; Individual scale multiplier (0.50..2.50) for G-Force Globe.\n"
     "hud_gforce_scale = 1.10"},
    {"hud_drag_scale",
     "; Individual scale multiplier (0.50..2.50) for Drag & Accel Timers.\n"
     "hud_drag_scale = 1.00"},
    {"hud_gear_only_scale",
     "; Individual scale multiplier (0.50..2.50) for Minimal (Gear-Only) gauge.\n"
     "hud_gear_only_scale = 1.00"},
    {"hud_passenger_mode",
     "; Show the HUD gauge when riding as a passenger (false hides it).\n"
     "hud_passenger_mode = false"},
    {"hud_theme",
     "; HUD visual theme: classic, modern, minimal, sport, retro, tach, cyber, horizon, rally, or ring.\n"
     "hud_theme = tach"},
    {"hud_accent_color",
     "; HUD accent color: pink, white, cyan, red, amber, green, blue, or purple.\n"
     "hud_accent_color = cyan"},
    {"hud_needle_color",
     "; Tachometer needle / RPM bar color: pink, white, cyan, red, amber, green, blue, or purple.\n"
     "hud_needle_color = cyan"},
    {"hud_text_color",
     "; Primary speedometer & dial text color: pink, white, cyan, red, amber, green, blue, or purple.\n"
     "hud_text_color = white"},
    {"hud_font",
     "; HUD font style: classic (Segoe UI Italic), modern (Bahnschrift), digital (Consolas), bold (Arial Black), or "
     "custom.\n"
     "hud_font = modern"},
    {"hud_status_badges",
     "; Show active assist, Launch Control, Burnout, and Brake Fade status badge strip.\n"
     "hud_status_badges = true"},
    {"hud_badge_style",
     "; Status badge strip presentation: text or pills.\n"
     "hud_badge_style = pills"},
    {"hud_badge_color",
     "; Status badge color: match_accent, pink, white, cyan, amber, red, or green.\n"
     "hud_badge_color = amber"},
    {"hud_boost_gauge",
     "; Show turbo boost gauge widget.\n"
     "hud_boost_gauge = false"},
    {"hud_fuel_gauge",
     "; Show vehicle fuel gauge widget.\n"
     "hud_fuel_gauge = false"},
    {"hud_fuel_warn_pct",
     "; Low-fuel warning threshold percentage (5 to 40).\n"
     "hud_fuel_warn_pct = 15.0"},
    {"hud_engine_sensors",
     "; Show under-the-hood engine & climate sensors (HP/Nm, coolant, brake temp, engine health, wheel slip, volts, "
     "outside temp).\n"
     "hud_engine_sensors = false"},
    {"temp_unit",
     "; Temperature unit for Engine & Climate Sensors: celsius or fahrenheit.\n"
     "temp_unit = celsius"},
    {"power_unit",
     "; Engine output units for Engine & Climate Sensors: imperial (HP & lb-ft) or metric (BHP & Nm).\n"
     "power_unit = imperial"},
    {"hud_shift_light",
     "; Show RPM shift light strip and launch-ready indicator.\n"
     "hud_shift_light = false"},
    {"hud_pedal_bars",
     "; Show live throttle, brake, and clutch pedal bars.\n"
     "hud_pedal_bars = false"},
    {"hud_gforce_globe",
     "; Show 2D lateral/longitudinal G-force globe.\n"
     "hud_gforce_globe = false"},
    {"hud_drift_telemetry",
     "; Show drift slide angle and active drift timer.\n"
     "hud_drift_telemetry = false"},
    {"hud_drag_timers",
     "; Show acceleration, sprint, quarter-mile, and braking timers.\n"
     "hud_drag_timers = false"},
    {"speed_unit",
     "; Road speed unit: mph or kmh (hot-reloads live).\n"
     "speed_unit = mph"},
    {"auto_brake_lights",
     "; Keep brake lights lit while fully stopped in automatic mode (hot-reloads live).\n"
     "auto_brake_lights = true"},
    {"idle_creep",
     "; Gentle idle creep in 1st, 2nd (weaker), and Reverse when off brakes/clutch.\n"
     "idle_creep = true"},
    {"creep_strength",
     "; Multiplier (0.2 to 2.0) for idle creep pull.\n"
     "creep_strength = 1.0"},
    {"shift_throttle_cut",
     "; Brief throttle cut on upshifts for a crisp rev drop and shift sound.\n"
     "shift_throttle_cut = true"},
    {"shift_throttle_cut_ms",
     "; Upshift throttle cut duration in milliseconds (20 to 500; hot-reloads live).\n"
     "shift_throttle_cut_ms = 120"},
    {"fast_manual_shifts",
     "; Instant sequential/DCT gear snap on manual shifts (skips the default shift delay).\n"
     "fast_manual_shifts = false"},
    {"auto_clutch_when_armed",
     "; Automatically return the clutch button (LB) to the game when armed in a vehicle.\n"
     "auto_clutch_when_armed = true"},
    {"auto_switch_weapon_manual",
     "; Automatically switch from Manual to Native Auto while a weapon is equipped in a vehicle,\n"
     "; and restore Manual when holstered (frees RB/LB for drive-by shooting).\n"
     "auto_switch_weapon_manual = false"},
    {"auto_switch_phone_manual",
     "; Automatically switch from Manual to Native Auto while using the phone or on a call,\n"
     "; and restore Manual when the phone closes.\n"
     "auto_switch_phone_manual = true"},
    {"stall_engine",
     "; Opt-in: stall the engine when lugging to a stop in 2nd+ gear without clutch.\n"
     "stall_engine = false"},
    {"engine_damage",
     "; Light engine wear in manual mode from sustained redlining and bad downshifts.\n"
     "engine_damage = true"},
    {"engine_damage_scale",
     "; Engine wear multiplier (0.1 to 5.0; 1.0 is light/realistic wear).\n"
     "engine_damage_scale = 1.0"},
    {"over_rev_limit",
     "; Refuse a downshift that would rev past this share of redline (1.0 to 2.0, or \"off\").\n"
     "over_rev_limit = 1.15"},
    {"hud",
     "; On-screen gauge beside the minimap while driving.\n"
     "hud = true"},
    {"hud_start_mode",
     "; Initial gauge phase on startup: verbose (full dial), minimal (gear only), or off.\n"
     "hud_start_mode = verbose"},
    {"pause_menu",
     "; Add a \"Native Transmission\" settings page to the Pause Menu (hot-reloads live).\n"
     "pause_menu = true"},
    {"hud_size",
     "; Gauge size in pixels on a 1080p screen (75 to 400); scales with screen height.\n"
     "hud_size = 150"},
    {"hud_x",
     "; Gauge left edge in % of screen width (0 to 100).\n"
     "hud_x = 18.5"},
    {"hud_y",
     "; Gauge bottom edge in % of screen height (0 to 100).\n"
     "hud_y = 96.5"},
    {"input",
     "; Input mode: auto (gamepad + keyboard), gamepad, or keyboard.\n"
     "input = auto"},
    {"shift_up",
     "; Gamepad shift-up button (tap to shift; press with shift_down to toggle manual/auto).\n"
     "shift_up = X"},
    {"shift_down",
     "; Gamepad shift-down button (hold ~1.2s while stopped for Park).\n"
     "shift_down = B"},
    {"clutch",
     "; Gamepad clutch button in manual mode, or \"off\".\n"
     "clutch = LB"},
    {"hands_off",
     "; Gamepad hands-off button: while held, buttons perform normal game actions (or \"off\").\n"
     "hands_off = DOWN"},
    {"gauge_toggle",
     "; Gamepad gauge cycle (hold hands_off + press B to cycle HUD): B (on) or off.\n"
     "gauge_toggle = B"},
    {"hands_off_mode_switch",
     "; Opt-in: hold hands_off + press A or R3 (RS) in a car to cycle transmission modes: off, A, or RS.\n"
     "hands_off_mode_switch = off"},
    {"key_up",
     "; Keyboard or mouse shift-up binding (supports Mouse3/Mouse4/Mouse5, PgUp/PgDn, Num+/-).\n"
     "key_up = ["},
    {"key_down",
     "; Keyboard or mouse shift-down binding (hold ~1.2s while stopped for Park).\n"
     "key_down = ]"},
    {"key_park",
     "; Keyboard dedicated Park (P) toggle key while stopped in Manual or Real Auto, or \"off\".\n"
     "key_park = P"},
    {"key_clutch",
     "; Keyboard clutch key, or \"off\".\n"
     "key_clutch = -"},
    {"key_toggle",
     "; Keyboard manual/auto toggle key, or \"off\".\n"
     "key_toggle = ="},
    {"key_gauge",
     "; Keyboard HUD cycle key, or \"off\".\n"
     "key_gauge = 0"},
    {"kb_soft_throttle",
     "; Opt-in: single W press cruises at partial throttle; double-tap W for 100% full throttle.\n"
     "kb_soft_throttle = false"},
    {"kb_soft_throttle_cap",
     "; Partial throttle ceiling (0.20 to 0.85) for single W hold when kb_soft_throttle is true.\n"
     "kb_soft_throttle_cap = 0.45"},
    {"plane_throttle_hold",
     "; Opt-in: cruise throttle hold in planes (toggle = / X+B, step +/-10%, double-tap gas or brake to cancel).\n"
     "plane_throttle_hold = false"},
    {"plane_throttle_preset",
     "; Default plane throttle hold level (0.20 to 0.90) when engaged.\n"
     "plane_throttle_preset = 0.50"},
    {"check_updates",
     "; One-shot startup check for newer NativeTransmission releases on GitHub.\n"
     "check_updates = true"},
    {"warn_outdated_vise",
     "; Startup warning when the installed VISE version is below the recommended/minimum pin.\n"
     "warn_outdated_vise = true"},
    {"log",
     "; Write gearbox details to vise.log twice a second (for bug reports).\n"
     "log = false"},
    {"language",
     "; Language for the in-game VISE Settings page (auto = follow game language, or en, fr, de, it, es, pt, pl, ru, "
     "ko, ja, zh, zh-tw, tr).\n"
     "language = auto"},
};

// Explicitly retired keys pruned automatically from outdated NativeTransmission.ini files.
// Unknown/custom user keys not listed here are never removed.
constexpr std::string_view kDeprecatedIniKeys[] = {
    "enabled",           "prompt_x",      "prompt_y",      "hud_widgets_x",     "hud_widgets_y",
    "hud_perf_x",        "hud_perf_y",    "burnout_mode",  "start_manual",      "exhaust_pop_count",
    "hud_shift_preview", "hud_preview_x", "hud_preview_y", "hud_preview_scale",
};

bool is_section_divider_comment(std::string_view trimmed) {
    return trimmed.starts_with("; ---") || trimmed.starts_with("# ---");
}

void collapse_duplicate_blank_lines(std::vector<std::string>& lines) {
    std::vector<std::string> out;
    out.reserve(lines.size());
    bool prev_blank = false;
    for (auto& line : lines) {
        const bool blank = trim(line).empty();
        if (blank && prev_blank) continue;
        out.push_back(std::move(line));
        prev_blank = blank;
    }
    lines = std::move(out);
}

std::optional<std::string> key_on_line(std::string_view raw) {
    if (const auto c = raw.find_first_of(";#"); c != std::string_view::npos) raw = raw.substr(0, c);
    raw = trim(raw);
    if (raw.empty() || raw.front() == '[') return std::nullopt;
    const auto eq = raw.find('=');
    if (eq == std::string_view::npos) return std::nullopt;
    const auto k = trim(raw.substr(0, eq));
    if (k.empty()) return std::nullopt;
    return lower(k);
}

std::vector<std::string> split_lines(std::string_view text) {
    std::vector<std::string> lines;
    while (!text.empty()) {
        const auto nl = text.find('\n');
        auto line = text.substr(0, nl);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        lines.emplace_back(line);
        if (nl == std::string_view::npos) break;
        text.remove_prefix(nl + 1);
    }
    return lines;
}

std::optional<std::size_t> find_ini_key(const std::vector<std::string>& lines, std::string_view key) {
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (auto k = key_on_line(lines[i]); k && *k == key) return i;
    }
    return std::nullopt;
}

std::size_t rewind_attached_comments(const std::vector<std::string>& lines, std::size_t pos) {
    std::size_t start = pos;
    while (start > 0) {
        const auto prev = trim(lines[start - 1]);
        if (!prev.empty() && (prev.front() == ';' || prev.front() == '#') && !is_section_divider_comment(prev)) {
            --start;
        } else {
            break;
        }
    }
    return start;
}

void strip_deprecated_ini_keys(std::vector<std::string>& lines, IniAppendResult& res) {
    for (const auto dep : kDeprecatedIniKeys) {
        bool removed_this = false;
        while (auto pos = find_ini_key(lines, dep)) {
            std::size_t start = rewind_attached_comments(lines, *pos);
            // Never strip a file-header comment block anchored at line 0.
            if (start == 0 && start < *pos) start = *pos;
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(start),
                        lines.begin() + static_cast<std::ptrdiff_t>(*pos + 1));
            removed_this = true;
        }
        if (removed_this) res.removed_keys.push_back(dep);
    }
    if (!res.removed_keys.empty()) collapse_duplicate_blank_lines(lines);
}

void insert_missing_ini_key(std::vector<std::string>& lines, std::size_t idx, IniAppendResult& res) {
    constexpr std::size_t kCount = std::size(kIniTemplate);
    const auto& entry = kIniTemplate[idx];
    if (find_ini_key(lines, entry.key)) return;

    std::optional<std::size_t> anchor;
    for (std::size_t j = idx + 1; j < kCount; ++j) {
        if (auto pos = find_ini_key(lines, kIniTemplate[j].key)) {
            anchor = pos;
            break;
        }
    }

    std::vector<std::string> block_lines = split_lines(entry.block);
    if (anchor) {
        std::size_t insert_at = rewind_attached_comments(lines, *anchor);
        while (insert_at > 0 && trim(lines[insert_at - 1]).empty()) {
            --insert_at;
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(insert_at));
        }
        std::vector<std::string> to_insert;
        to_insert.reserve(block_lines.size() + 2);
        if (insert_at > 0) to_insert.emplace_back();
        for (auto& bl : block_lines) to_insert.push_back(std::move(bl));
        to_insert.emplace_back();
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insert_at), std::make_move_iterator(to_insert.begin()),
                     std::make_move_iterator(to_insert.end()));
    } else {
        while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();
        if (!lines.empty()) lines.emplace_back();
        for (auto& bl : block_lines) lines.push_back(std::move(bl));
    }
    res.added_keys.push_back(entry.key);
}

}  // namespace

std::string default_ini_text() {
    std::string out(kIniHeader);
    for (const auto& entry : kIniTemplate) {
        out.push_back('\n');
        out.append(entry.block);
        out.push_back('\n');
    }
    return out;
}

std::optional<IniAppendResult> append_missing_ini_keys(std::string_view existing) {
    const bool has_bom = existing.starts_with("\xEF\xBB\xBF");
    const std::string_view body = has_bom ? existing.substr(3) : existing;
    const std::string_view eol = (body.find("\r\n") != std::string_view::npos) ? "\r\n" : "\n";

    std::vector<std::string> lines = split_lines(body);

    const bool any_missing = std::ranges::any_of(
        kIniTemplate, [&](const IniTemplateEntry& entry) { return !find_ini_key(lines, entry.key); });
    const bool any_deprecated = std::ranges::any_of(
        kDeprecatedIniKeys, [&](std::string_view dep) { return find_ini_key(lines, dep).has_value(); });
    if (!any_missing && !any_deprecated) return std::nullopt;

    IniAppendResult res;
    strip_deprecated_ini_keys(lines, res);
    for (std::size_t idx = 0; idx < std::size(kIniTemplate); ++idx) {
        insert_missing_ini_key(lines, idx, res);
    }

    while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();

    std::string out;
    if (has_bom) out.append("\xEF\xBB\xBF");
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) out.append(eol);
        out.append(lines[i]);
    }
    out.append(eol);
    res.text = std::move(out);
    return res;
}

std::string ini_path_for_module_utf8(std::string_view module_path) {
    auto is_sep = [](char c) { return c == '\\' || c == '/'; };
    auto parent = [&](std::string_view p) {
        auto end = p.size();
        while (end > 0 && !is_sep(p[end - 1])) --end;  // drop the last name
        while (end > 0 && is_sep(p[end - 1])) --end;   // and the separator(s) before it
        return p.substr(0, end);
    };
    auto last_name = [&](std::string_view p) {
        auto start = p.size();
        while (start > 0 && !is_sep(p[start - 1])) --start;
        return p.substr(start);
    };
    auto iequals = [](std::string_view a, std::string_view b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            auto lo = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
            if (lo(a[i]) != lo(b[i])) return false;
        }
        return true;
    };

    std::string_view dir = parent(module_path);
    if (iequals(last_name(dir), ".vise-hot")) dir = parent(dir);
    std::string out(dir);
    if (!out.empty()) out += '\\';
    out += kIniFileNameUtf8;
    return out;
}

}  // namespace mt
