#include "core/config.hpp"

#include <charconv>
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

        if (key == "enabled") set_bool(r.config.enabled);
        else if (key == "input") {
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
        else if (key == "start_manual") set_bool(r.config.start_manual);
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
        else if (key == "hud_x" || key == "hud_y" || key == "prompt_x" || key == "prompt_y") {
            float& field = key == "hud_x"      ? r.config.hud_x
                           : key == "hud_y"    ? r.config.hud_y
                           : key == "prompt_x" ? r.config.prompt_x
                                               : r.config.prompt_y;
            if (auto f = parse_float(value); f && *f >= 0.0f && *f <= 100.0f) field = *f;
            else bad();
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
