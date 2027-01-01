#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "core/config.hpp"

using namespace mt;

TEST_CASE("empty text gives the Manual-6 defaults") {
    const auto r = parse_config("");
    CHECK(r.warnings.empty());
    CHECK_FALSE(r.config.start_manual);
    CHECK(r.config.shift_up == button::kX);
    CHECK(r.config.shift_down == button::kB);
    CHECK(r.config.clutch == button::kLB);
    CHECK(r.config.hands_off == button::kDown);
    CHECK(r.config.over_rev_limit == doctest::Approx(1.15f));
}

TEST_CASE("speed_unit: mph by default, km/h on request") {
    CHECK(parse_config("").config.speed_unit == SpeedUnit::Mph);
    CHECK(parse_config("speed_unit = MPH\n").config.speed_unit == SpeedUnit::Mph);
    CHECK(parse_config("speed_unit = km/h\n").config.speed_unit == SpeedUnit::Kmh);
    const auto r = parse_config("speed_unit = knots\n");
    CHECK(r.warnings.size() == 1);
    CHECK(r.config.speed_unit == SpeedUnit::Mph);
}

TEST_CASE("hud_size: 150 by default, 75 to 400 allowed") {
    CHECK(parse_config("").config.hud_size == doctest::Approx(150.0f));
    CHECK(parse_config("hud_size = 220\n").config.hud_size == doctest::Approx(220.0f));
    const auto r = parse_config("hud_size = 20\n");
    CHECK(r.warnings.size() == 1);
    CHECK(r.config.hud_size == doctest::Approx(150.0f));
}

TEST_CASE("hud_x / hud_y: beside the minimap by default, 0 to 100 %") {
    const auto d = parse_config("").config;
    CHECK(d.hud_x == doctest::Approx(18.5f));
    CHECK(d.hud_y == doctest::Approx(96.5f));
    const auto c = parse_config("hud_x = 84\nhud_y = 50\n").config;
    CHECK(c.hud_x == doctest::Approx(84.0f));
    CHECK(c.hud_y == doctest::Approx(50.0f));
    const auto r = parse_config("hud_x = 120\nhud_y = -1\n");
    CHECK(r.warnings.size() == 2);
    CHECK(r.config.hud_x == doctest::Approx(18.5f));
    CHECK(r.config.hud_y == doctest::Approx(96.5f));
}

TEST_CASE("speed converts from the game's m/s") {
    CHECK(speed_in(SpeedUnit::Kmh, 10.0f) == doctest::Approx(36.0f));
    CHECK(speed_in(SpeedUnit::Mph, 57.22f) == doctest::Approx(128.0f).epsilon(0.001));
    CHECK(speed_unit_name(SpeedUnit::Mph) == "mph");
}

TEST_CASE("hands_off takes a button or off") {
    CHECK(parse_config("hands_off = off\n").config.hands_off == 0u);
    CHECK(parse_config("hands_off = up\n").config.hands_off == button::kUp);
}

TEST_CASE("hands_off on a shift or clutch button turns it off") {
    for (const char* text : {"hands_off = X\n", "hands_off = b\n", "hands_off = LB\n"}) {
        const auto r = parse_config(text);
        CHECK(r.warnings.size() == 1);
        CHECK(r.config.hands_off == 0u);
    }
}

TEST_CASE("the shipped ini format parses") {
    const auto r = parse_config(
        "\xEF\xBB\xBF; comment\r\n"
        "[ManualTransmission]\r\n"
        "start_manual = true   ; inline comment\r\n"
        "shift_up = rb\r\n"
        "shift_down = LB\r\n"
        "clutch = off\r\n"
        "over_rev_limit = 1.2\r\n"
        "hud = 0\n"
        "LOG = yes\n");
    CHECK(r.warnings.empty());
    CHECK(r.config.start_manual);
    CHECK(r.config.shift_up == button::kRB);
    CHECK(r.config.shift_down == button::kLB);
    CHECK(r.config.clutch == 0u);
    CHECK(r.config.over_rev_limit == doctest::Approx(1.2f));
    CHECK_FALSE(r.config.hud);
    CHECK(r.config.log);
}

TEST_CASE("bad values keep defaults and warn") {
    const auto r = parse_config("shift_up = L3\nover_rev_limit = 9\nhud = maybe\nnope = 1\njunk line\n");
    CHECK(r.warnings.size() == 5);
    CHECK(r.config.shift_up == button::kX);
    CHECK(r.config.over_rev_limit == doctest::Approx(1.15f));
    CHECK(r.config.hud);
}

TEST_CASE("the same button for up and down falls back to B / X") {
    const auto r = parse_config("shift_up = A\nshift_down = a\n");
    CHECK(r.warnings.size() == 1);
    CHECK(r.config.shift_up == button::kX);
    CHECK(r.config.shift_down == button::kB);
}

TEST_CASE("clutch off is only allowed for the clutch") {
    const auto r = parse_config("shift_up = off\n");
    CHECK(r.warnings.size() == 1);
    CHECK(r.config.shift_up == button::kX);
}

// ---- Where the ini is ---------------------------------------------------------

TEST_CASE("the ini sits beside the plugin under its fixed name") {
    CHECK(ini_path_for_module_utf8("C:\\runner\\plugins\\NativeTransmission.asi") ==
          "C:\\runner\\plugins\\NativeTransmission.ini");
}

TEST_CASE("a hot-reload shadow copy looks in the real plugins folder") {
    CHECK(ini_path_for_module_utf8("C:\\runner\\plugins\\.vise-hot\\NativeTransmission.1.22620.asi") ==
          "C:\\runner\\plugins\\NativeTransmission.ini");
    CHECK(ini_path_for_module_utf8("C:/runner/plugins/.VISE-HOT/NativeTransmission.7.asi") ==
          "C:/runner/plugins\\NativeTransmission.ini");
}

TEST_CASE("only a folder named exactly .vise-hot is skipped") {
    CHECK(ini_path_for_module_utf8("C:\\mods\\my.vise-hot.backup\\NativeTransmission.asi") ==
          "C:\\mods\\my.vise-hot.backup\\NativeTransmission.ini");
}

TEST_CASE("a bare file name gives a bare ini name") {
    CHECK(ini_path_for_module_utf8("NativeTransmission.asi") == "NativeTransmission.ini");
}

TEST_CASE("update and VISE compat warning flags default on and parse") {
    const auto d = parse_config("");
    CHECK(d.config.check_updates);
    CHECK(d.config.warn_outdated_vise);
    const auto off = parse_config("check_updates = false\nwarn_outdated_vise = false\n");
    CHECK(off.warnings.empty());
    CHECK_FALSE(off.config.check_updates);
    CHECK_FALSE(off.config.warn_outdated_vise);
}

TEST_CASE("gauge_toggle setting") {
    const auto d = parse_config("");
    CHECK(d.config.gauge_toggle == button::kB);
    const auto r = parse_config("gauge_toggle = B\n");
    CHECK(r.warnings.empty());
    CHECK(r.config.gauge_toggle == button::kB);
    const auto on = parse_config("gauge_toggle = true\n");
    CHECK(on.warnings.empty());
    CHECK(on.config.gauge_toggle == button::kB);
    CHECK(parse_config("gauge_toggle = off\n").config.gauge_toggle == 0u);
}

TEST_CASE("gauge_toggle on the hands_off button turns it off") {
    const auto r = parse_config("shift_down = A\nhands_off = B\ngauge_toggle = B\n");
    CHECK(r.warnings.size() == 1);
    CHECK(r.config.gauge_toggle == 0u);
}

TEST_CASE("hands_off_mode_switch defaults to off and supports A, R3, and legacy true migration") {
    CHECK(parse_config("").config.hands_off_mode_switch == 0u);
    const auto legacy_on = parse_config("hands_off_mode_switch = true\n");
    CHECK(legacy_on.warnings.empty());
    CHECK(legacy_on.config.hands_off_mode_switch == button::kA);
    const auto btn_a = parse_config("hands_off_mode_switch = A\n");
    CHECK(btn_a.warnings.empty());
    CHECK(btn_a.config.hands_off_mode_switch == button::kA);
    const auto btn_rs = parse_config("hands_off_mode_switch = RS\n");
    CHECK(btn_rs.warnings.empty());
    CHECK(btn_rs.config.hands_off_mode_switch == button::kRS);
    const auto bad = parse_config("hands_off_mode_switch = LB\n");
    CHECK(bad.bindings_reset);
    CHECK(bad.config.hands_off_mode_switch == 0u);
}

TEST_CASE("shift_throttle_cut_ms defaults to 120 and validates 20..500") {
    CHECK(parse_config("").config.shift_throttle_cut_ms == 120u);
    const auto ok = parse_config("shift_throttle_cut_ms = 85\n");
    CHECK(ok.warnings.empty());
    CHECK(ok.config.shift_throttle_cut_ms == 85u);
    const auto bad = parse_config("shift_throttle_cut_ms = 5\nshift_throttle_cut_ms = 900\n");
    CHECK(bad.warnings.size() == 2);
    CHECK(bad.config.shift_throttle_cut_ms == 120u);
}

TEST_CASE("default_ini_text parses cleanly and is already up to date") {
    const std::string ini = default_ini_text();
    const auto parsed = parse_config(ini);
    CHECK(parsed.warnings.empty());
    CHECK_FALSE(append_missing_ini_keys(ini).has_value());
}

TEST_CASE("append_missing_ini_keys preserves order, values, comments, BOM, and CRLF") {
    const std::string old =
        "\xEF\xBB\xBF"
        "; custom user header\r\n"
        "[NativeTransmission]\r\n"
        "Start_Mode = manual\r\n"
        "Check_Updates = false\r\n"
        "log = true\r\n"
        "\r\n\r\n";
    const auto updated = append_missing_ini_keys(old);
    REQUIRE(updated.has_value());
    CHECK(updated->text.starts_with("\xEF\xBB\xBF; custom user header\r\n"));
    CHECK(updated->text.find("\r\n\r\n\r\n") == std::string::npos);

    // speed_unit belongs between start_mode and check_updates; warn_outdated_vise belongs
    // between check_updates and log.
    const auto pos_start = updated->text.find("Start_Mode = manual");
    const auto pos_speed = updated->text.find("speed_unit = mph");
    const auto pos_check = updated->text.find("Check_Updates = false");
    const auto pos_warn = updated->text.find("warn_outdated_vise = true");
    const auto pos_log = updated->text.find("log = true");
    REQUIRE(pos_start != std::string::npos);
    REQUIRE(pos_speed != std::string::npos);
    REQUIRE(pos_check != std::string::npos);
    REQUIRE(pos_warn != std::string::npos);
    REQUIRE(pos_log != std::string::npos);
    CHECK(pos_start < pos_speed);
    CHECK(pos_speed < pos_check);
    CHECK(pos_check < pos_warn);
    CHECK(pos_warn < pos_log);

    const auto parsed = parse_config(updated->text);
    CHECK(parsed.warnings.empty());
    CHECK(parsed.config.start_manual);
    CHECK_FALSE(parsed.config.check_updates);
    CHECK(parsed.config.log);
    CHECK(parsed.config.warn_outdated_vise);

    // Second pass is a no-op.
    CHECK_FALSE(append_missing_ini_keys(updated->text).has_value());
}

TEST_CASE(
    "append_missing_ini_keys prunes explicitly deprecated keys without touching section headers or custom lines") {
    std::string old = default_ini_text();
    old +=
        "\n; --- Legacy Section ---\n"
        "; Optional: camera-menu button column position\n"
        "prompt_x = 98\n"
        "prompt_y = 86.4\n\n"
        "; Master toggle: false loads without hooks.\n"
        "enabled = true\n\n"
        "; Standing burnout mode: off, two_pedal, or line_lock.\n"
        "burnout_mode = line_lock\n\n"
        "; Legacy boolean mirror of start_mode = manual.\n"
        "start_manual = false\n\n"
        "; Legacy single pop count.\n"
        "exhaust_pop_count = 3\n\n"
        "; Keep custom user notes untouched.\n"
        "my_custom_note = keep_me\n";

    const auto synced = append_missing_ini_keys(old);
    REQUIRE(synced.has_value());
    CHECK(synced->added_keys.empty());
    CHECK(synced->removed_keys.size() == 6u);
    CHECK(synced->text.find("enabled = true") == std::string::npos);
    CHECK(synced->text.find("burnout_mode = line_lock") == std::string::npos);
    CHECK(synced->text.find("Standing burnout mode") == std::string::npos);
    CHECK(synced->text.find("start_manual = false") == std::string::npos);
    CHECK(synced->text.find("exhaust_pop_count = 3") == std::string::npos);
    CHECK(synced->text.find("prompt_x = 98") == std::string::npos);
    CHECK(synced->text.find("prompt_y = 86.4") == std::string::npos);
    CHECK(synced->text.find("Master toggle") == std::string::npos);
    CHECK(synced->text.find("camera-menu button column") == std::string::npos);
    // Section divider, file header, and unknown custom key are preserved.
    CHECK(synced->text.find("; --- Legacy Section ---") != std::string::npos);
    CHECK(synced->text.find("my_custom_note = keep_me") != std::string::npos);
    CHECK(synced->text.find("\n\n\n") == std::string::npos);

    // Second pass is a no-op.
    CHECK_FALSE(append_missing_ini_keys(synced->text).has_value());
}

TEST_CASE("append_missing_ini_keys keeps section divider comments above inserted section keys") {
    const std::string sectioned =
        "[NativeTransmission]\n"
        "start_mode = native_auto\n"
        "\n"
        "; --- HUD & Gauge ---\n"
        "; Initial gauge phase\n"
        "hud_start_mode = verbose\n";

    const auto synced = append_missing_ini_keys(sectioned);
    REQUIRE(synced.has_value());
    const auto pos_divider = synced->text.find("; --- HUD & Gauge ---");
    const auto pos_hud = synced->text.find("hud = true");
    const auto pos_start_mode = synced->text.find("hud_start_mode = verbose");
    REQUIRE(pos_divider != std::string::npos);
    REQUIRE(pos_hud != std::string::npos);
    REQUIRE(pos_start_mode != std::string::npos);
    // `hud = true` belongs inside the HUD & Gauge section (after the divider, before hud_start_mode).
    CHECK(pos_divider < pos_hud);
    CHECK(pos_hud < pos_start_mode);
}

TEST_CASE("auto_brake_lights defaults on, parses, and auto-appends into older INIs") {
    CHECK(parse_config("").config.auto_brake_lights);
    const auto off = parse_config("auto_brake_lights = false\n");
    CHECK(off.warnings.empty());
    CHECK_FALSE(off.config.auto_brake_lights);
    const auto synced = append_missing_ini_keys("[NativeTransmission]\nspeed_unit = mph\nidle_creep = true\n");
    REQUIRE(synced.has_value());
    CHECK(synced->text.find("auto_brake_lights = true") != std::string::npos);
}

TEST_CASE("parse_float rejects nan and inf in config values") {
    const auto r = parse_config("hud_size = nan\nover_rev_limit = inf\nclutch_bite = -inf\nhud_x = NaN\n");
    CHECK(r.warnings.size() == 4u);
    const Config def{};
    CHECK(r.config.hud_size == doctest::Approx(def.hud_size));
    CHECK(r.config.over_rev_limit == doctest::Approx(def.over_rev_limit));
    CHECK(r.config.clutch_bite == doctest::Approx(def.clutch_bite));
    CHECK(r.config.hud_x == doctest::Approx(def.hud_x));
}

TEST_CASE("NativeTransmission.ini.example parses with zero warnings and zero missing keys") {
    const std::filesystem::path p = std::filesystem::path(MT_SOURCE_DIR) / "NativeTransmission.ini.example";
    std::ifstream f(p, std::ios::binary);
    REQUIRE(f.is_open());
    std::ostringstream ss;
    ss << f.rdbuf();
    const std::string text = ss.str();
    REQUIRE_FALSE(text.empty());

    const auto parsed = parse_config(text);
    CHECK(parsed.warnings.empty());
    const auto synced = append_missing_ini_keys(text);
    CHECK_FALSE(synced.has_value());
}

TEST_CASE("exhaust pop interval random range parses and clamps min <= max") {
    const auto def = parse_config("");
    CHECK_FALSE(def.config.exhaust_pop_interval_random);
    CHECK(def.config.exhaust_pop_interval_min_ms == 60u);
    CHECK(def.config.exhaust_pop_interval_max_ms == 160u);

    const auto r = parse_config(
        "exhaust_pop_interval_random = true\n"
        "exhaust_pop_interval_min_ms = 180\n"
        "exhaust_pop_interval_max_ms = 90\n");
    CHECK(r.warnings.empty());
    CHECK(r.config.exhaust_pop_interval_random);
    CHECK(r.config.exhaust_pop_interval_max_ms == 90u);
    CHECK(r.config.exhaust_pop_interval_min_ms == 90u);

    const auto r2 = parse_config("exhaust_pop_interval_max_ms = 80\nexhaust_pop_interval_min_ms = 220\n");
    CHECK(r2.warnings.empty());
    CHECK(r2.config.exhaust_pop_interval_min_ms == 220u);
    CHECK(r2.config.exhaust_pop_interval_max_ms == 220u);

    const auto bad = parse_config("exhaust_pop_interval_min_ms = 10\nexhaust_pop_interval_max_ms = 999\n");
    CHECK(bad.warnings.size() == 2u);
}

TEST_CASE("auto_sport_mode and exhaust_volume_boost parse and validate cleanly") {
    const auto def = parse_config("");
    CHECK_FALSE(def.config.auto_sport_mode);
    CHECK(def.config.exhaust_volume_boost == doctest::Approx(0.0f));
    CHECK_FALSE(def.config.exhaust_open_valves_manual);

    const auto r =
        parse_config("auto_sport_mode = true\nexhaust_volume_boost = 4.5\nexhaust_open_valves_manual = true\n");
    CHECK(r.warnings.empty());
    CHECK(r.config.auto_sport_mode);
    CHECK(r.config.exhaust_volume_boost == doctest::Approx(4.5f));
    CHECK(r.config.exhaust_open_valves_manual);

    const auto bad = parse_config("exhaust_volume_boost = 12.0\n");
    CHECK(bad.warnings.size() == 1u);

    const auto eb_def = parse_config("");
    CHECK(eb_def.config.engine_braking_in_auto_d);
    const auto eb_off = parse_config("engine_braking = strong\nengine_braking_in_auto_d = false\n");
    CHECK(eb_off.warnings.empty());
    CHECK(eb_off.config.engine_braking == EngineBrakeMode::Strong);
    CHECK_FALSE(eb_off.config.engine_braking_in_auto_d);
    const auto eb_sub = parse_config("engine_braking = subtle\n");
    CHECK(eb_sub.warnings.empty());
    CHECK(eb_sub.config.engine_braking == EngineBrakeMode::Subtle);
    const auto eb_real = parse_config("engine_braking = realistic\n");
    CHECK(eb_real.warnings.empty());
    CHECK(eb_real.config.engine_braking == EngineBrakeMode::Realistic);
    const auto eb_legacy = parse_config("engine_braking = normal\n");
    CHECK(eb_legacy.warnings.empty());
    CHECK(eb_legacy.config.engine_braking == EngineBrakeMode::Realistic);

    const auto ph_def = parse_config("");
    CHECK(ph_def.config.auto_switch_phone_manual);
    const auto ph_off = parse_config("auto_switch_phone_manual = false\n");
    CHECK(ph_off.warnings.empty());
    CHECK_FALSE(ph_off.config.auto_switch_phone_manual);
}

TEST_CASE("disallowed controller bindings automatically reset to defaults") {
    const auto dpad_gauge = parse_config("gauge_toggle = up\n");
    CHECK(dpad_gauge.bindings_reset);
    CHECK(dpad_gauge.config.gauge_toggle == button::kB);
    CHECK_FALSE(dpad_gauge.warnings.empty());

    const auto lb_gauge = parse_config("gauge_toggle = lb\n");
    CHECK(lb_gauge.bindings_reset);
    CHECK(lb_gauge.config.gauge_toggle == button::kB);

    const auto old_y = parse_config("gauge_toggle = y\n");
    CHECK(old_y.bindings_reset);
    CHECK(old_y.config.gauge_toggle == button::kB);
    CHECK_FALSE(old_y.warnings.empty());

    const auto old_a = parse_config("gauge_toggle = a\n");
    CHECK(old_a.bindings_reset);
    CHECK(old_a.config.gauge_toggle == button::kB);

    const auto ok_off = parse_config("gauge_toggle = off\n");
    CHECK_FALSE(ok_off.bindings_reset);
    CHECK(ok_off.config.gauge_toggle == 0u);

    const auto menu_shift = parse_config("shift_up = menu\n");
    CHECK(menu_shift.bindings_reset);
    CHECK(menu_shift.config.shift_up == button::kX);
}

TEST_CASE("start_gear parses sport and s aliases") {
    const auto r1 = parse_config("start_gear = sport\n");
    CHECK(r1.warnings.empty());
    CHECK(r1.config.start_gear == StartGear::Sport);

    const auto r2 = parse_config("start_gear = s\n");
    CHECK(r2.warnings.empty());
    CHECK(r2.config.start_gear == StartGear::Sport);
}

TEST_CASE("abs_mode parses off, sport, and full") {
    const auto r1 = parse_config("abs_mode = sport\n");
    CHECK(r1.warnings.empty());
    CHECK(r1.config.abs_mode == AssistLevel::Sport);

    const auto r2 = parse_config("abs_mode = full\n");
    CHECK(r2.warnings.empty());
    CHECK(r2.config.abs_mode == AssistLevel::Full);
}
