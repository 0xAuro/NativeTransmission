#include <doctest/doctest.h>

#include "core/pause_menu_logic.hpp"

using namespace mt;

TEST_CASE("pause_menu config flag is enabled by default and can be turned off") {
    CHECK(parse_config("").config.pause_menu);
    const auto off = parse_config("pause_menu = false\n");
    CHECK(off.warnings.empty());
    CHECK_FALSE(off.config.pause_menu);
}

TEST_CASE("PauseMenuState navigates, adjusts sliders/selectors/toggles, and resets defaults") {
    PauseMenuState st;
    Config c;
    st.open_with(c);
    CHECK(st.open);
    CHECK(st.selected == 0u);

    // Toggle StartManual (row 0)
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK(st.start_manual);
    CHECK(st.dirty);

    // Toggle AutoBrakeLights
    st.selected = static_cast<std::size_t>(PauseRow::AutoBrakeLights);
    CHECK(st.auto_brake_lights);
    CHECK(st.value_label(st.selected, false) == "On");
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK_FALSE(st.auto_brake_lights);
    CHECK(st.value_label(st.selected, false) == "Off");

    // Select SpeedUnit (chevron selector) with Left/Right
    st.selected = static_cast<std::size_t>(PauseRow::SpeedUnit);
    st.apply(PauseAction{PauseActionKind::Right, false});
    CHECK(st.speed_unit == SpeedUnit::Kmh);
    CHECK(st.value_label(st.selected, false) == "KM/H");

    // Select HudStartMode (chevron selector): Verbose -> Minimal -> Off -> Verbose
    st.selected = static_cast<std::size_t>(PauseRow::HudStartMode);
    CHECK(st.value_label(st.selected, false) == "Verbose");
    st.apply(PauseAction{PauseActionKind::Right, false});
    CHECK(st.hud_start_mode == GaugeMode::GearOnly);
    CHECK(st.value_label(st.selected, false) == "Minimal");
    st.apply(PauseAction{PauseActionKind::Right, false});
    CHECK(st.hud_start_mode == GaugeMode::Off);
    CHECK(st.value_label(st.selected, false) == "Off");
    st.apply(PauseAction{PauseActionKind::Left, false});
    CHECK(st.hud_start_mode == GaugeMode::GearOnly);

    // Move to ShiftThrottleCutMs and step up fast (+50ms)
    st.selected = static_cast<std::size_t>(PauseRow::ShiftThrottleCutMs);
    st.apply(PauseAction{PauseActionKind::Right, true});
    CHECK(st.shift_throttle_cut_ms == 170u);

    // Drag OverRevLimit to 0.0 -> Off
    st.set_slider_fraction(static_cast<std::size_t>(PauseRow::OverRevLimit), 0.0f);
    CHECK(st.over_rev_limit == 0.0f);
    CHECK(st.value_label(static_cast<std::size_t>(PauseRow::OverRevLimit), false) == "Off");

    // Reset to Defaults
    st.selected = static_cast<std::size_t>(PauseRow::ResetDefaults);
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK_FALSE(st.start_manual);
    CHECK(st.auto_brake_lights);
    CHECK(st.speed_unit == SpeedUnit::Mph);
    CHECK(st.hud_start_mode == GaugeMode::Full);
    CHECK(st.shift_throttle_cut_ms == 120u);
    CHECK(st.over_rev_limit == doctest::Approx(game::kOverRevLimit));
}

TEST_CASE("update_ini_from_pause_state preserves comments and round-trips through parse_config") {
    const std::string_view orig =
        "; top comment\r\n"
        "[NativeTransmission]\r\n"
        "pause_menu = true\r\n"
        "speed_unit = mph ; inline\r\n"
        "hud_start_mode = verbose\r\n"
        "shift_throttle_cut_ms = 120\r\n"
        "over_rev_limit = 1.15\r\n";
    PauseMenuState st;
    st.open_with(Config{});
    st.start_manual = true;
    st.auto_brake_lights = false;
    st.speed_unit = SpeedUnit::Kmh;
    st.hud_start_mode = GaugeMode::Off;
    st.shift_throttle_cut_ms = 90;
    st.over_rev_limit = 0.0f;
    st.creep_strength = 1.35f;

    const std::string updated = update_ini_from_pause_state(orig, st);
    CHECK(updated.find("; top comment") != std::string::npos);
    CHECK(updated.find("; inline") != std::string::npos);

    const ConfigResult parsed = parse_config(updated);
    CHECK(parsed.warnings.empty());
    CHECK(parsed.config.pause_menu);
    CHECK(parsed.config.start_manual);
    CHECK_FALSE(parsed.config.auto_brake_lights);
    CHECK(parsed.config.speed_unit == SpeedUnit::Kmh);
    CHECK(parsed.config.hud_start_mode == GaugeMode::Off);
    CHECK(parsed.config.shift_throttle_cut_ms == 90u);
    CHECK(parsed.config.over_rev_limit == 0.0f);
    CHECK(parsed.config.creep_strength == doctest::Approx(1.35f));
}

TEST_CASE("update_ini_from_pause_state preserves leading UTF-8 BOM without duplicating line-1 keys") {
    const std::string_view bom_ini =
        "\xEF\xBB\xBF"
        "start_manual = false\r\n"
        "speed_unit = mph\r\n";
    PauseMenuState st;
    st.open_with(Config{});
    st.start_manual = true;
    st.speed_unit = SpeedUnit::Kmh;

    const std::string updated = update_ini_from_pause_state(bom_ini, st);
    CHECK(updated.starts_with("\xEF\xBB\xBFstart_manual = true\r\n"));
    CHECK(updated.find("start_manual = false") == std::string::npos);

    const ConfigResult parsed = parse_config(updated);
    CHECK(parsed.warnings.empty());
    CHECK(parsed.config.start_manual);
    CHECK(parsed.config.speed_unit == SpeedUnit::Kmh);
}
