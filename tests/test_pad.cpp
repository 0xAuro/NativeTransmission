#include <doctest/doctest.h>

#include <limits>

#include "core/pad.hpp"

using namespace mt;

TEST_CASE("button names parse case-insensitively") {
    CHECK(parse_button("B") == button::kB);
    CHECK(parse_button("lb") == button::kLB);
    CHECK(parse_button("Right") == button::kRight);
    CHECK(parse_button("VIEW") == button::kView);
    CHECK_FALSE(parse_button("L3").has_value());
    CHECK_FALSE(parse_button("").has_value());
}

TEST_CASE("button names round-trip") {
    for (auto name : {"A", "B", "X", "Y", "LB", "RB", "LS", "RS", "UP", "DOWN", "LEFT", "RIGHT", "VIEW", "MENU"}) {
        const auto bit = parse_button(name);
        REQUIRE(bit.has_value());
        CHECK(button_name(*bit) == name);
    }
    CHECK(button_name(button::kA | button::kB) == "?");
}

TEST_CASE("SDL3 gamepad buttons map to normalized pad bits") {
    CHECK(sdl_button_bit(0) == button::kA);
    CHECK(sdl_button_bit(1) == button::kB);
    CHECK(sdl_button_bit(2) == button::kX);
    CHECK(sdl_button_bit(3) == button::kY);
    CHECK(sdl_button_bit(9) == button::kLB);
    CHECK(sdl_button_bit(10) == button::kRB);
    CHECK(sdl_button_bit(4) == button::kView);
    CHECK(sdl_button_bit(20) == button::kView);  // touchpad click
    CHECK(sdl_button_bit(6) == button::kMenu);
    CHECK(sdl_button_bit(14) == button::kRight);
}

TEST_CASE("SDL3 buttons the game never gets map to nothing") {
    for (int b : {5, 15, 16, 17, 18, 19, 21, 25, -1, 26, 1000}) CHECK(sdl_button_bit(b) == 0u);
}

TEST_CASE("GameInput buttons round-trip to normalized pad bits") {
    using namespace button;
    namespace gi = gameinput_button;
    const std::pair<std::uint32_t, std::uint32_t> pairs[] = {
        {gi::kMenu, kMenu}, {gi::kView, kView}, {gi::kA, kA},       {gi::kB, kB},       {gi::kX, kX},
        {gi::kY, kY},       {gi::kUp, kUp},     {gi::kDown, kDown}, {gi::kLeft, kLeft}, {gi::kRight, kRight},
        {gi::kLB, kLB},     {gi::kRB, kRB},     {gi::kLS, kLS},     {gi::kRS, kRS},
    };
    std::uint32_t all_gi = 0;
    std::uint32_t all_pad = 0;
    for (const auto& [g, p] : pairs) {
        CHECK(gameinput_to_pad_buttons(g) == p);
        CHECK(pad_to_gameinput_buttons(p) == g);
        all_gi |= g;
        all_pad |= p;
    }
    CHECK(gameinput_to_pad_buttons(all_gi) == all_pad);
    CHECK(pad_to_gameinput_buttons(all_pad) == all_gi);
    // Unknown high bits are ignored cleanly.
    CHECK(gameinput_to_pad_buttons(0xFFFF0000u) == 0u);
    CHECK(pad_to_gameinput_buttons(0xFFFF0000u) == 0u);
}

TEST_CASE("trigger normalization rejects NaN, Inf, and negative values") {
    CHECK(normalize_unit_trigger(0.5f) == doctest::Approx(0.5f));
    CHECK(normalize_unit_trigger(-0.25f) == doctest::Approx(0.0f));
    CHECK(normalize_unit_trigger(1.75f) == doctest::Approx(1.0f));
    CHECK(normalize_unit_trigger(std::numeric_limits<float>::quiet_NaN()) == doctest::Approx(0.0f));
    CHECK(normalize_unit_trigger(std::numeric_limits<float>::infinity()) == doctest::Approx(0.0f));
    CHECK(normalize_unit_trigger(-std::numeric_limits<float>::infinity()) == doctest::Approx(0.0f));
    CHECK(clamp_sdl_trigger(0) == 0);
    CHECK(clamp_sdl_trigger(-1) == 0);
    CHECK(clamp_sdl_trigger(-32768) == 0);
    CHECK(clamp_sdl_trigger(12345) == 12345);
}

TEST_CASE("GameInput pause mask maps buttons, thumbstick deadzone, and ignores NaN") {
    using namespace button;
    namespace gi = gameinput_button;
    CHECK(gameinput_to_pause_mask(0u, 0.0f, 0.0f) == 0u);
    CHECK(gameinput_to_pause_mask(gi::kA | gi::kLB | gi::kMenu, 0.0f, 0.0f) == (kA | kLB));
    CHECK(gameinput_to_pause_mask(0u, 0.0f, 0.75f) == kUp);
    CHECK(gameinput_to_pause_mask(0u, 0.0f, -0.75f) == kDown);
    CHECK(gameinput_to_pause_mask(0u, -0.75f, 0.0f) == kLeft);
    CHECK(gameinput_to_pause_mask(0u, 0.75f, 0.0f) == kRight);
    // Inside deadzone and NaN sticks produce no spurious directions.
    CHECK(gameinput_to_pause_mask(0u, 0.40f, -0.40f) == 0u);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(gameinput_to_pause_mask(gi::kB, nan, nan) == kB);
}

TEST_CASE("non-IAT System32 gameinput.dll is skipped when SDL3.dll is present") {
    CHECK(is_windows_system_dll_path(R"(C:\Windows\System32\gameinput.dll)"));
    CHECK(is_windows_system_dll_path("c:/WINDOWS/SysWOW64/GameInput.dll"));
    CHECK_FALSE(is_windows_system_dll_path(R"(D:\Games\Runner\gameinput.dll)"));
    CHECK(should_skip_non_iat_gameinput(R"(C:\Windows\System32\gameinput.dll)", true));
    CHECK_FALSE(should_skip_non_iat_gameinput(R"(C:\Windows\System32\gameinput.dll)", false));
    CHECK_FALSE(should_skip_non_iat_gameinput(R"(D:\Games\Runner\gameinput.dll)", true));
}
