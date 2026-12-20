#include <doctest/doctest.h>

#include "core/pause_menu_logic.hpp"

using namespace mt;

TEST_CASE("pause_menu config flag is opt-in (false by default)") {
    CHECK_FALSE(parse_config("").config.pause_menu);
    const auto on = parse_config("pause_menu = true\n");
    CHECK(on.warnings.empty());
    CHECK(on.config.pause_menu);
}

TEST_CASE("PauseMenuState navigates, adjusts sliders/toggles, and resets defaults") {
    PauseMenuState st;
    Config c;
    st.open_with(c);
    CHECK(st.open);
    CHECK(st.selected == 0u);

    // Toggle SpeedUnit (row 0)
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK(st.speed_unit == SpeedUnit::Kmh);
    CHECK(st.dirty);

    // Move to ShiftThrottleCutMs (row 4) and step up fast (+50ms)
    st.selected = static_cast<std::size_t>(PauseRow::ShiftThrottleCutMs);
    st.apply(PauseAction{PauseActionKind::Right, true});
    CHECK(st.shift_throttle_cut_ms == 170u);

    // Drag OverRevLimit (row 9) to 0.0 -> Off
    st.set_slider_fraction(static_cast<std::size_t>(PauseRow::OverRevLimit), 0.0f);
    CHECK(st.over_rev_limit == 0.0f);
    CHECK(st.value_label(static_cast<std::size_t>(PauseRow::OverRevLimit), false) == "Off");

    // Reset to Defaults (row 11)
    st.selected = static_cast<std::size_t>(PauseRow::ResetDefaults);
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK(st.speed_unit == SpeedUnit::Mph);
    CHECK(st.shift_throttle_cut_ms == 120u);
    CHECK(st.over_rev_limit == doctest::Approx(game::kOverRevLimit));
}

TEST_CASE("update_ini_from_pause_state preserves comments and round-trips through parse_config") {
    const std::string_view orig =
        "; top comment\r\n"
        "[NativeTransmission]\r\n"
        "pause_menu = true\r\n"
        "speed_unit = mph ; inline\r\n"
        "shift_throttle_cut_ms = 120\r\n"
        "over_rev_limit = 1.15\r\n";
    PauseMenuState st;
    st.open_with(Config{});
    st.speed_unit = SpeedUnit::Kmh;
    st.shift_throttle_cut_ms = 90;
    st.over_rev_limit = 0.0f;
    st.creep_strength = 1.35f;

    const std::string updated = update_ini_from_pause_state(orig, st);
    CHECK(updated.find("; top comment") != std::string::npos);
    CHECK(updated.find("; inline") != std::string::npos);

    const ConfigResult parsed = parse_config(updated);
    CHECK(parsed.warnings.empty());
    CHECK(parsed.config.pause_menu);
    CHECK(parsed.config.speed_unit == SpeedUnit::Kmh);
    CHECK(parsed.config.shift_throttle_cut_ms == 90u);
    CHECK(parsed.config.over_rev_limit == 0.0f);
    CHECK(parsed.config.creep_strength == doctest::Approx(1.35f));
}
