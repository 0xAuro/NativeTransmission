#include "core/config.hpp"

#include <algorithm>
#include <charconv>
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
    const auto* end = v.data() + v.size();
    const auto [ptr, ec] = std::from_chars(v.data(), end, out);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return out;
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
        auto bad = [&] { r.warnings.push_back(where + "bad value for " + key + ": '" + std::string(value) + "'"); };

        auto set_bool = [&](bool& field) {
            if (auto b = parse_bool(value)) field = *b; else bad();
        };
        auto set_button = [&](std::uint32_t& field, bool allow_off) {
            if (allow_off && lower(value) == "off") field = 0;
            else if (auto b = parse_button(value)) field = *b;
            else bad();
        };

        auto set_key = [&](std::uint8_t& field, bool allow_off) {
            if (allow_off && lower(value) == "off") field = 0;
            else if (auto k = parse_key(value)) field = *k;
            else bad();
        };

        if (key == "input") {
            const auto v = lower(value);
            if (v == "keyboard") r.config.input = InputMode::Keyboard;
            else if (v == "gamepad") r.config.input = InputMode::Gamepad;
            else if (v == "auto") r.config.input = InputMode::Auto;
            else bad();
        }
        else if (key == "key_up") set_key(r.config.keys.up, false);
        else if (key == "key_down") set_key(r.config.keys.down, false);
        else if (key == "key_clutch") set_key(r.config.keys.clutch, true);
        else if (key == "key_toggle") set_key(r.config.keys.toggle, true);
        else if (key == "key_gauge") set_key(r.config.keys.gauge, true);
        else if (key == "start_manual") {
            set_bool(r.config.start_manual);
            r.config.start_mode = r.config.start_manual ? StartMode::Manual : StartMode::NativeAuto;
        }
        else if (key == "start_mode") {
            const auto v = lower(value);
            if (v == "native_auto" || v == "native" || v == "stock" || v == "auto") {
                r.config.start_mode = StartMode::NativeAuto;
                r.config.start_manual = false;
            } else if (v == "real_auto" || v == "realauto" || v == "prnd") {
                r.config.start_mode = StartMode::RealAuto;
                r.config.start_manual = false;
            } else if (v == "manual") {
                r.config.start_mode = StartMode::Manual;
                r.config.start_manual = true;
            } else {
                bad();
            }
        }
        else if (key == "real_auto_mode") set_bool(r.config.real_auto_mode);
        else if (key == "auto_downshift_first") set_bool(r.config.auto_downshift_first);
        else if (key == "reverse_lockout_moving") set_bool(r.config.reverse_lockout_moving);
        else if (key == "start_gear") {
            const auto v = lower(value);
            if (v == "first" || v == "1" || v == "1st") r.config.start_gear = StartGear::First;
            else if (v == "neutral" || v == "n") r.config.start_gear = StartGear::Neutral;
            else if (v == "park" || v == "p") r.config.start_gear = StartGear::Park;
            else bad();
        }
        else if (key == "require_clutch_to_shift") set_bool(r.config.require_clutch_to_shift);
        else if (key == "clutch_bite") {
            if (auto f = parse_float(value); f && *f >= 0.1f && *f <= 0.9f) r.config.clutch_bite = *f;
            else bad();
        }
        else if (key == "rev_retention") set_bool(r.config.rev_retention);
        else if (key == "rev_limiter") {
            const auto v = lower(value);
            if (v == "stock" || v == "off") r.config.rev_limiter = RevLimiterMode::Stock;
            else if (v == "soft") r.config.rev_limiter = RevLimiterMode::Soft;
            else if (v == "hard") r.config.rev_limiter = RevLimiterMode::Hard;
            else bad();
        }
        else if (key == "engine_braking") {
            const auto v = lower(value);
            if (v == "off") r.config.engine_braking = EngineBrakeMode::Off;
            else if (v == "normal") r.config.engine_braking = EngineBrakeMode::Normal;
            else if (v == "strong") r.config.engine_braking = EngineBrakeMode::Strong;
            else bad();
        }
        else if (key == "auto_fast_shifts") set_bool(r.config.auto_fast_shifts);
        else if (key == "auto_temp_manual") set_bool(r.config.auto_temp_manual);
        else if (key == "auto_hold_gear") set_bool(r.config.auto_hold_gear);
        else if (key == "launch_control") {
            const auto v = lower(value);
            if (v == "off") r.config.launch_control = LaunchMode::Off;
            else if (v == "classic") r.config.launch_control = LaunchMode::Classic;
            else if (v == "sport") r.config.launch_control = LaunchMode::Sport;
            else if (v == "aggressive") r.config.launch_control = LaunchMode::Aggressive;
            else bad();
        }
        else if (key == "launch_rpm_pct") {
            if (auto f = parse_float(value); f && *f >= 0.30f && *f <= 0.90f) r.config.launch_rpm_pct = *f;
            else bad();
        }
        else if (key == "launch_turbo_spool") set_bool(r.config.launch_turbo_spool);
        else if (key == "burnout_mode") {
            const auto v = lower(value);
            if (v == "off") r.config.burnout_mode = BurnoutMode::Off;
            else if (v == "two_pedal" || v == "twopedal") r.config.burnout_mode = BurnoutMode::TwoPedal;
            else if (v == "line_lock" || v == "linelock") r.config.burnout_mode = BurnoutMode::LineLock;
            else bad();
        }
        else if (key == "free_rev_audio") set_bool(r.config.free_rev_audio);
        else if (key == "exhaust_pops") set_bool(r.config.exhaust_pops);
        else if (key == "exhaust_pop_count") {
            std::uint32_t cnt = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, cnt);
            if (ec == std::errc{} && ptr == end && cnt >= 1u && cnt <= 6u) {
                r.config.exhaust_pop_min = cnt;
                r.config.exhaust_pop_max = cnt;
            } else bad();
        }
        else if (key == "exhaust_pop_min") {
            std::uint32_t cnt = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, cnt);
            if (ec == std::errc{} && ptr == end && cnt >= 1u && cnt <= 6u) {
                r.config.exhaust_pop_min = cnt;
                if (r.config.exhaust_pop_max < cnt) r.config.exhaust_pop_max = cnt;
            } else bad();
        }
        else if (key == "exhaust_pop_max") {
            std::uint32_t cnt = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, cnt);
            if (ec == std::errc{} && ptr == end && cnt >= 1u && cnt <= 6u) {
                r.config.exhaust_pop_max = cnt;
                if (r.config.exhaust_pop_min > cnt) r.config.exhaust_pop_min = cnt;
            } else bad();
        }
        else if (key == "exhaust_pop_interval_ms") {
            std::uint32_t ms = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, ms);
            if (ec == std::errc{} && ptr == end && ms >= 50u && ms <= 300u) r.config.exhaust_pop_interval_ms = ms;
            else bad();
        }
        else if (key == "exhaust_pop_min_rpm_pct") {
            if (auto f = parse_float(value); f && *f >= 0.30f && *f <= 0.95f) r.config.exhaust_pop_min_rpm_pct = *f;
            else bad();
        }
        else if (key == "exhaust_pop_chance") {
            if (auto f = parse_float(value); f && *f >= 0.10f && *f <= 1.0f) r.config.exhaust_pop_chance = *f;
            else bad();
        }
        else if (key == "overrun_burble") set_bool(r.config.overrun_burble);
        else if (key == "burble_max_pops") {
            std::uint32_t cnt = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, cnt);
            if (ec == std::errc{} && ptr == end && cnt >= 1u && cnt <= 12u) r.config.burble_max_pops = cnt;
            else bad();
        }
        else if (key == "burble_intensity") {
            if (auto f = parse_float(value); f && *f >= 0.1f && *f <= 1.0f) r.config.burble_intensity = *f;
            else bad();
        }
        else if (key == "burble_duration_ms") {
            std::uint32_t ms = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, ms);
            if (ec == std::errc{} && ptr == end && ms >= 200u && ms <= 3000u) r.config.burble_duration_ms = ms;
            else bad();
        }
        else if (key == "burble_min_rpm_pct") {
            if (auto f = parse_float(value); f && *f >= 0.20f && *f <= 0.85f) r.config.burble_min_rpm_pct = *f;
            else bad();
        }
        else if (key == "burble_min_speed_mph") {
            if (auto f = parse_float(value); f && *f >= 0.0f && *f <= 80.0f) r.config.burble_min_speed_mph = *f;
            else bad();
        }
        else if (key == "exhaust_flames") {
            const auto v = lower(value);
            if (v == "off") r.config.exhaust_flames = ExhaustFlameMode::Off;
            else if (v == "native") r.config.exhaust_flames = ExhaustFlameMode::Native;
            else if (v == "quickshift") r.config.exhaust_flames = ExhaustFlameMode::Quickshift;
            else if (v == "backfire") r.config.exhaust_flames = ExhaustFlameMode::Backfire;
            else bad();
        }
        else if (key == "exhaust_flame_pop_min") {
            std::uint32_t cnt = 0;
            const auto* end = value.data() + value.size();
            auto [ptr, ec] = std::from_chars(value.data(), end, cnt);
            if (ec == std::errc{} && ptr == end && cnt >= 1u && cnt <= 6u) r.config.exhaust_flame_pop_min = cnt;
            else bad();
        }
        else if (key == "exhaust_flame_pop_max") {
            std::uint32_t cnt = 0;
            const auto* end = value.data() + value.size();
            auto [ptr, ec] = std::from_chars(value.data(), end, cnt);
            if (ec == std::errc{} && ptr == end && cnt >= 1u && cnt <= 6u) r.config.exhaust_flame_pop_max = cnt;
            else bad();
        }
        else if (key == "exhaust_flame_pop_interval_ms") {
            std::uint32_t ms = 0;
            const auto* end = value.data() + value.size();
            auto [ptr, ec] = std::from_chars(value.data(), end, ms);
            if (ec == std::errc{} && ptr == end && ms >= 50u && ms <= 300u) r.config.exhaust_flame_pop_interval_ms = ms;
            else bad();
        }
        else if (key == "exhaust_flame_min_rpm_pct") {
            if (auto f = parse_float(value); f && *f >= 0.30f && *f <= 0.95f) r.config.exhaust_flame_min_rpm_pct = *f;
            else bad();
        }
        else if (key == "exhaust_flame_pop_chance") {
            if (auto f = parse_float(value); f && *f >= 0.10f && *f <= 1.0f) r.config.exhaust_flame_pop_chance = *f;
            else bad();
        }
        else if (key == "exhaust_flame_chance") {
            if (auto f = parse_float(value); f && *f >= 0.05f && *f <= 1.0f) r.config.exhaust_flame_chance = *f;
            else bad();
        }
        else if (key == "exhaust_flame_scale") {
            if (auto f = parse_float(value); f && *f >= 0.25f && *f <= 2.0f) r.config.exhaust_flame_scale = *f;
            else bad();
        }
        else if (key == "exhaust_flame_interval_ms") {
            std::uint32_t ms = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, ms);
            if (ec == std::errc{} && ptr == end && ms >= 100u && ms <= 1200u) r.config.exhaust_flame_interval_ms = ms;
            else bad();
        }
        else if (key == "exhaust_smoke") {
            const auto v = lower(value);
            if (v == "off") r.config.exhaust_smoke = ExhaustSmokeMode::Off;
            else if (v == "free_rev" || v == "freerev") r.config.exhaust_smoke = ExhaustSmokeMode::FreeRev;
            else if (v == "under_load" || v == "underload") r.config.exhaust_smoke = ExhaustSmokeMode::UnderLoad;
            else bad();
        }
        else if (key == "tcs_mode") {
            const auto v = lower(value);
            if (v == "off") r.config.tcs_mode = AssistLevel::Off;
            else if (v == "sport") r.config.tcs_mode = AssistLevel::Sport;
            else if (v == "full") r.config.tcs_mode = AssistLevel::Full;
            else bad();
        }
        else if (key == "esc_mode") {
            const auto v = lower(value);
            if (v == "off") r.config.esc_mode = AssistLevel::Off;
            else if (v == "sport") r.config.esc_mode = AssistLevel::Sport;
            else if (v == "full") r.config.esc_mode = AssistLevel::Full;
            else bad();
        }
        else if (key == "power_slide_protection") set_bool(r.config.power_slide_protection);
        else if (key == "truck_range_splitter") {
            const auto v = lower(value);
            if (v == "off") r.config.truck_range_splitter = TruckMode::Off;
            else if (v == "auto") r.config.truck_range_splitter = TruckMode::Auto;
            else if (v == "always") r.config.truck_range_splitter = TruckMode::Always;
            else bad();
        }
        else if (key == "jake_brake") set_bool(r.config.jake_brake);
        else if (key == "hud_speedometer") set_bool(r.config.hud_speedometer);
        else if (key == "hud_widget_scale") {
            if (auto f = parse_float(value); f && *f >= 0.75f && *f <= 2.0f) r.config.hud_widget_scale = *f;
            else bad();
        }
        else if (key == "hud_passenger_mode") set_bool(r.config.hud_passenger_mode);
        else if (key == "hud_boost_gauge") set_bool(r.config.hud_boost_gauge);
        else if (key == "hud_fuel_gauge") set_bool(r.config.hud_fuel_gauge);
        else if (key == "hud_fuel_warn_pct") {
            if (auto f = parse_float(value); f && *f >= 5.0f && *f <= 40.0f) r.config.hud_fuel_warn_pct = *f;
            else bad();
        }
        else if (key == "hud_engine_sensors") set_bool(r.config.hud_engine_sensors);
        else if (key == "temp_unit") {
            const auto v = lower(value);
            if (v == "c" || v == "celsius") r.config.temp_unit = TempUnit::Celsius;
            else if (v == "f" || v == "fahrenheit") r.config.temp_unit = TempUnit::Fahrenheit;
            else bad();
        }
        else if (key == "hud_shift_light") set_bool(r.config.hud_shift_light);
        else if (key == "hud_pedal_bars") set_bool(r.config.hud_pedal_bars);
        else if (key == "hud_gforce_globe") set_bool(r.config.hud_gforce_globe);
        else if (key == "hud_drift_telemetry") set_bool(r.config.hud_drift_telemetry);
        else if (key == "hud_shift_preview") set_bool(r.config.hud_shift_preview);
        else if (key == "hud_drag_timers") set_bool(r.config.hud_drag_timers);
        else if (key == "shift_up") set_button(r.config.shift_up, false);
        else if (key == "shift_down") set_button(r.config.shift_down, false);
        else if (key == "clutch") set_button(r.config.clutch, true);
        else if (key == "hands_off") set_button(r.config.hands_off, true);
        else if (key == "hud") set_bool(r.config.hud);
        else if (key == "hud_start_mode") {
            const auto v = lower(value);
            if (v == "verbose" || v == "full") r.config.hud_start_mode = GaugeMode::Full;
            else if (v == "minimal" || v == "gear" || v == "gear_only" || v == "gearonly")
                r.config.hud_start_mode = GaugeMode::GearOnly;
            else if (v == "off" || v == "hidden" || v == "none") r.config.hud_start_mode = GaugeMode::Off;
            else bad();
        }
        else if (key == "pause_menu") set_bool(r.config.pause_menu);
        else if (key == "speed_unit") {
            const auto v = lower(value);
            if (v == "kmh" || v == "km/h") r.config.speed_unit = SpeedUnit::Kmh;
            else if (v == "mph") r.config.speed_unit = SpeedUnit::Mph;
            else bad();
        }
        else if (key == "auto_brake_lights") set_bool(r.config.auto_brake_lights);
        else if (key == "idle_creep") set_bool(r.config.idle_creep);
        else if (key == "creep_strength") {
            if (auto f = parse_float(value); f && *f >= 0.2f && *f <= 2.0f) r.config.creep_strength = *f;
            else bad();
        }
        else if (key == "shift_throttle_cut") set_bool(r.config.shift_throttle_cut);
        else if (key == "shift_throttle_cut_ms") {
            std::uint32_t ms = 0;
            const auto* end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, ms);
            if (ec == std::errc{} && ptr == end && ms >= 20u && ms <= 500u) r.config.shift_throttle_cut_ms = ms;
            else bad();
        }
        else if (key == "auto_clutch_when_armed") set_bool(r.config.auto_clutch_when_armed);
        else if (key == "stall_engine") set_bool(r.config.stall_engine);
        else if (key == "engine_damage") set_bool(r.config.engine_damage);
        else if (key == "engine_damage_scale") {
            if (auto f = parse_float(value); f && *f >= 0.1f && *f <= 5.0f) r.config.engine_damage_scale = *f;
            else bad();
        }
        else if (key == "check_updates") set_bool(r.config.check_updates);
        else if (key == "warn_outdated_vise") set_bool(r.config.warn_outdated_vise);
        else if (key == "log") set_bool(r.config.log);
        else if (key == "hud_size") {
            if (auto f = parse_float(value); f && *f >= 75.0f && *f <= 400.0f) r.config.hud_size = *f;
            else bad();
        }
        else if (key == "hud_x" || key == "hud_y") {
            float& field = key == "hud_x" ? r.config.hud_x : r.config.hud_y;
            if (auto f = parse_float(value); f && *f >= 0.0f && *f <= 100.0f) field = *f;
            else bad();
        }
        else if (key == "hud_speed_x" || key == "hud_speed_y" ||
                 key == "hud_speed_unit_x" || key == "hud_speed_unit_y" ||
                 key == "hud_shift_light_x" || key == "hud_shift_light_y" ||
                 key == "hud_pedals_x" || key == "hud_pedals_y" ||
                 key == "hud_boost_x" || key == "hud_boost_y" ||
                 key == "hud_fuel_x" || key == "hud_fuel_y" ||
                 key == "hud_preview_x" || key == "hud_preview_y" ||
                 key == "hud_sensors_x" || key == "hud_sensors_y" ||
                 key == "hud_drift_x" || key == "hud_drift_y" ||
                 key == "hud_gforce_x" || key == "hud_gforce_y" ||
                 key == "hud_drag_x" || key == "hud_drag_y") {
            float* field = nullptr;
            if (key == "hud_speed_x") field = &r.config.hud_speed_x;
            else if (key == "hud_speed_y") field = &r.config.hud_speed_y;
            else if (key == "hud_speed_unit_x") field = &r.config.hud_speed_unit_x;
            else if (key == "hud_speed_unit_y") field = &r.config.hud_speed_unit_y;
            else if (key == "hud_shift_light_x") field = &r.config.hud_shift_light_x;
            else if (key == "hud_shift_light_y") field = &r.config.hud_shift_light_y;
            else if (key == "hud_pedals_x") field = &r.config.hud_pedals_x;
            else if (key == "hud_pedals_y") field = &r.config.hud_pedals_y;
            else if (key == "hud_boost_x") field = &r.config.hud_boost_x;
            else if (key == "hud_boost_y") field = &r.config.hud_boost_y;
            else if (key == "hud_fuel_x") field = &r.config.hud_fuel_x;
            else if (key == "hud_fuel_y") field = &r.config.hud_fuel_y;
            else if (key == "hud_preview_x") field = &r.config.hud_preview_x;
            else if (key == "hud_preview_y") field = &r.config.hud_preview_y;
            else if (key == "hud_sensors_x") field = &r.config.hud_sensors_x;
            else if (key == "hud_sensors_y") field = &r.config.hud_sensors_y;
            else if (key == "hud_drift_x") field = &r.config.hud_drift_x;
            else if (key == "hud_drift_y") field = &r.config.hud_drift_y;
            else if (key == "hud_gforce_x") field = &r.config.hud_gforce_x;
            else if (key == "hud_gforce_y") field = &r.config.hud_gforce_y;
            else if (key == "hud_drag_x") field = &r.config.hud_drag_x;
            else if (key == "hud_drag_y") field = &r.config.hud_drag_y;
            if (lower(value) == "auto") *field = -1.0f;
            else if (auto f = parse_float(value); f && *f >= -1.0f && *f <= 100.0f) *field = *f;
            else bad();
        }
        else if (key == "hud_widgets_x" || key == "hud_widgets_y" ||
                 key == "hud_perf_x" || key == "hud_perf_y") {
            // Deprecated group keys replaced by per-widget coordinates; ignore silently.
        }
        else if (key == "gauge_toggle") set_button(r.config.gauge_toggle, true);
        else if (key == "over_rev_limit") {
            if (lower(value) == "off" || value == "0") r.config.over_rev_limit = 0.0f;
            else if (auto f = parse_float(value); f && *f >= 1.0f && *f <= 2.0f) r.config.over_rev_limit = *f;
            else bad();
        } else {
            r.warnings.push_back(where + "unknown key '" + key + "'");
        }
    }

    if (r.config.shift_up == r.config.shift_down) {
        r.warnings.push_back("shift_up and shift_down are the same button; using X up and B down");
        r.config.shift_up = button::kX;
        r.config.shift_down = button::kB;
    }
    {
        const auto& k = r.config.keys;
        const std::uint8_t all[] = {k.up, k.down, k.clutch, k.toggle, k.gauge};
        bool clash = false;
        for (std::size_t i = 0; i < std::size(all); ++i)
            for (std::size_t j = i + 1; j < std::size(all); ++j) clash |= all[i] != 0 && all[i] == all[j];
        if (clash) {
            r.warnings.push_back("key_up, key_down, key_clutch, key_toggle and key_gauge share a key; using [ ] - = 0");
            r.config.keys = KeyBindings{};
        }
    }
    const auto& c = r.config;
    if (c.hands_off != 0 && (c.hands_off == c.shift_up || c.hands_off == c.shift_down || c.hands_off == c.clutch)) {
        r.warnings.push_back("hands_off is also a shift or clutch button; hands_off is off");
        r.config.hands_off = 0;
    }
    if (c.gauge_toggle != 0 && c.gauge_toggle == c.hands_off) {
        r.warnings.push_back("gauge_toggle is the hands_off button; gauge_toggle is off");
        r.config.gauge_toggle = 0;
    }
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
    {"start_manual",
     "; Legacy boolean mirror of start_mode = manual.\n"
     "start_manual = false"},
    {"real_auto_mode",
     "; 3-step transmission toggle: Native Auto -> Real Auto (PRND) -> Manual.\n"
     "real_auto_mode = true"},
    {"auto_downshift_first",
     "; Automatically downshift back to 1st gear when braking to a sudden stop in manual.\n"
     "auto_downshift_first = true"},
    {"reverse_lockout_moving",
     "; Prevent accidental downshifting from 1st into Reverse while still moving forward.\n"
     "reverse_lockout_moving = true"},
    {"start_gear",
     "; Gear selected when entering manual mode: first, neutral, or park.\n"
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
     "; Off-throttle engine braking strength: off, normal, or strong.\n"
     "engine_braking = off"},
    {"auto_fast_shifts",
     "; Snappier shift timing in automatic mode.\n"
     "auto_fast_shifts = false"},
    {"auto_temp_manual",
     "; Temporary manual paddle override in Native Auto (stock) only; does not apply to Real Auto (PRND).\n"
     "auto_temp_manual = false"},
    {"auto_hold_gear",
     "; Hold current gear while coasting in automatic mode.\n"
     "auto_hold_gear = false"},
    {"launch_control",
     "; Launch control mode: off, classic, sport, or aggressive.\n"
     "launch_control = off"},
    {"launch_rpm_pct",
     "; Adaptive launch control target as a share of redline (0.30 to 0.90).\n"
     "launch_rpm_pct = 0.55"},
    {"launch_turbo_spool",
     "; Build turbo spool audio while staging on Launch Control.\n"
     "launch_turbo_spool = true"},
    {"burnout_mode",
     "; Standing burnout mode: off, two_pedal, or line_lock.\n"
     "burnout_mode = off"},
    {"free_rev_audio",
     "; Smooth free-rev engine audio pitch in Neutral or with clutch held.\n"
     "free_rev_audio = false"},
    {"exhaust_pops",
     "; Native exhaust pop/bang audio event on high-RPM shifts and redline.\n"
     "exhaust_pops = false"},
    {"exhaust_pop_min",
     "; Minimum pops per qualifying shift burst (1 to 6).\n"
     "exhaust_pop_min = 1"},
    {"exhaust_pop_max",
     "; Maximum pops per qualifying shift burst (1 to 6; set equal to min for an exact count).\n"
     "exhaust_pop_max = 2"},
    {"exhaust_pop_interval_ms",
     "; Milliseconds between pops inside a multi-pop shift burst (50 to 300).\n"
     "exhaust_pop_interval_ms = 110"},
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
    {"exhaust_flames",
     "; Standalone exhaust flames + pop tune: off, native (uses car's own/mod-shop flame), quickshift, or backfire.\n"
     "exhaust_flames = off"},
    {"exhaust_flame_pop_min",
     "; Minimum pops per standalone flame-tune burst (1 to 6).\n"
     "exhaust_flame_pop_min = 1"},
    {"exhaust_flame_pop_max",
     "; Maximum pops per standalone flame-tune burst (1 to 6; picks a random count in [min..max]).\n"
     "exhaust_flame_pop_max = 3"},
    {"exhaust_flame_pop_interval_ms",
     "; Milliseconds between pops inside a flame-tune burst (50 to 300).\n"
     "exhaust_flame_pop_interval_ms = 110"},
    {"exhaust_flame_min_rpm_pct",
     "; Minimum redline share for standalone flame-tune pops (0.30 to 0.95).\n"
     "exhaust_flame_min_rpm_pct = 0.50"},
    {"exhaust_flame_pop_chance",
     "; Probability that a qualifying lift-off or shift fires a flame-tune pop burst (0.10 to 1.00).\n"
     "exhaust_flame_pop_chance = 0.80"},
    {"exhaust_flame_chance",
     "; Out of each pop that fires, probability it also emits a visible tailpipe flame (0.05 to 1.00).\n"
     "exhaust_flame_chance = 0.20"},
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
    {"hud_preview_x",
     "; Custom X position (% of screen width, 0..100) for Next-Gear RPM & Latency card, or auto.\n"
     "hud_preview_x = auto"},
    {"hud_preview_y",
     "; Custom Y position (% of screen height, 0..100) for Next-Gear RPM & Latency card, or auto.\n"
     "hud_preview_y = auto"},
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
    {"hud_passenger_mode",
     "; Show the HUD gauge when riding as a passenger (false hides it).\n"
     "hud_passenger_mode = false"},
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
     "; Show under-the-hood engine & climate sensors (coolant, engine load, battery volts, outside temp).\n"
     "hud_engine_sensors = false"},
    {"temp_unit",
     "; Temperature unit for Engine & Climate Sensors: celsius or fahrenheit.\n"
     "temp_unit = celsius"},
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
    {"hud_shift_preview",
     "; Show next-gear projected RPM preview and shift latency feedback.\n"
     "hud_shift_preview = false"},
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
    {"auto_clutch_when_armed",
     "; Automatically return the clutch button (LB) to the game when armed in a vehicle.\n"
     "auto_clutch_when_armed = true"},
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
     "; Gamepad gauge cycle button (hold hands_off + press this to cycle HUD, or \"off\").\n"
     "gauge_toggle = B"},
    {"key_up",
     "; Keyboard shift-up key.\n"
     "key_up = ["},
    {"key_down",
     "; Keyboard shift-down key (hold ~1.2s while stopped for Park).\n"
     "key_down = ]"},
    {"key_clutch",
     "; Keyboard clutch key, or \"off\".\n"
     "key_clutch = -"},
    {"key_toggle",
     "; Keyboard manual/auto toggle key, or \"off\".\n"
     "key_toggle = ="},
    {"key_gauge",
     "; Keyboard HUD cycle key, or \"off\".\n"
     "key_gauge = 0"},
    {"check_updates",
     "; One-shot startup check for newer NativeTransmission releases on GitHub.\n"
     "check_updates = true"},
    {"warn_outdated_vise",
     "; Startup warning when the installed VISE version is below the recommended/minimum pin.\n"
     "warn_outdated_vise = true"},
    {"log",
     "; Write gearbox details to vise.log twice a second (for bug reports).\n"
     "log = false"},
};

// Explicitly retired keys pruned automatically from outdated NativeTransmission.ini files.
// Unknown/custom user keys not listed here are never removed.
constexpr std::string_view kDeprecatedIniKeys[] = {
    "enabled",
    "prompt_x",
    "prompt_y",
    "hud_widgets_x",
    "hud_widgets_y",
    "hud_perf_x",
    "hud_perf_y",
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
    std::string_view body = has_bom ? existing.substr(3) : existing;
    const std::string_view eol = (body.find("\r\n") != std::string_view::npos) ? "\r\n" : "\n";

    std::vector<std::string> lines = split_lines(body);

    auto find_key = [&](std::string_view key) -> std::optional<std::size_t> {
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (auto k = key_on_line(lines[i]); k && *k == key) return i;
        }
        return std::nullopt;
    };

    bool any_missing = false;
    for (const auto& entry : kIniTemplate) {
        if (!find_key(entry.key)) {
            any_missing = true;
            break;
        }
    }
    bool any_deprecated = false;
    for (const auto dep : kDeprecatedIniKeys) {
        if (find_key(dep)) {
            any_deprecated = true;
            break;
        }
    }
    if (!any_missing && !any_deprecated) return std::nullopt;

    IniAppendResult res;
    for (const auto dep : kDeprecatedIniKeys) {
        bool removed_this = false;
        while (auto pos = find_key(dep)) {
            std::size_t start = *pos;
            while (start > 0) {
                const auto prev = trim(lines[start - 1]);
                if (!prev.empty() && (prev.front() == ';' || prev.front() == '#') &&
                    !is_section_divider_comment(prev)) {
                    --start;
                } else {
                    break;
                }
            }
            // Never strip a file-header comment block anchored at line 0.
            if (start == 0 && start < *pos) {
                start = *pos;
            }
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(start),
                        lines.begin() + static_cast<std::ptrdiff_t>(*pos + 1));
            removed_this = true;
        }
        if (removed_this) res.removed_keys.push_back(dep);
    }
    if (!res.removed_keys.empty()) {
        collapse_duplicate_blank_lines(lines);
    }

    constexpr std::size_t kCount = std::size(kIniTemplate);
    for (std::size_t idx = 0; idx < kCount; ++idx) {
        const auto& entry = kIniTemplate[idx];
        if (find_key(entry.key)) continue;

        std::optional<std::size_t> anchor;
        for (std::size_t j = idx + 1; j < kCount; ++j) {
            if (auto pos = find_key(kIniTemplate[j].key)) {
                anchor = pos;
                break;
            }
        }

        std::vector<std::string> block_lines = split_lines(entry.block);

        if (anchor) {
            std::size_t insert_at = *anchor;
            while (insert_at > 0) {
                const auto prev = trim(lines[insert_at - 1]);
                if (!prev.empty() && (prev.front() == ';' || prev.front() == '#') &&
                    !is_section_divider_comment(prev)) {
                    --insert_at;
                } else {
                    break;
                }
            }
            while (insert_at > 0 && trim(lines[insert_at - 1]).empty()) {
                --insert_at;
                lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(insert_at));
            }
            std::vector<std::string> to_insert;
            to_insert.reserve(block_lines.size() + 2);
            if (insert_at > 0) to_insert.emplace_back();
            for (auto& bl : block_lines) to_insert.push_back(std::move(bl));
            to_insert.emplace_back();
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insert_at),
                         std::make_move_iterator(to_insert.begin()),
                         std::make_move_iterator(to_insert.end()));
        } else {
            while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();
            if (!lines.empty()) lines.emplace_back();
            for (auto& bl : block_lines) lines.push_back(std::move(bl));
        }
        res.added_keys.push_back(entry.key);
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

std::wstring ini_path_for_module(std::wstring_view module_path) {
    auto is_sep = [](wchar_t c) { return c == L'\\' || c == L'/'; };
    auto parent = [&](std::wstring_view p) {
        auto end = p.size();
        while (end > 0 && !is_sep(p[end - 1])) --end;   // drop the last name
        while (end > 0 && is_sep(p[end - 1])) --end;    // and the separator(s) before it
        return p.substr(0, end);
    };
    auto last_name = [&](std::wstring_view p) {
        auto start = p.size();
        while (start > 0 && !is_sep(p[start - 1])) --start;
        return p.substr(start);
    };
    auto iequals = [](std::wstring_view a, std::wstring_view b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            auto lo = [](wchar_t c) { return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c; };
            if (lo(a[i]) != lo(b[i])) return false;
        }
        return true;
    };

    std::wstring_view dir = parent(module_path);
    if (iequals(last_name(dir), L".vise-hot")) dir = parent(dir);
    std::wstring out(dir);
    if (!out.empty()) out += L'\\';
    out += kIniFileName;
    return out;
}

}  // namespace mt
