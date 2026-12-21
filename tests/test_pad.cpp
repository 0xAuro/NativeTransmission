#include <doctest/doctest.h>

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

TEST_CASE("SDL3 gamepad buttons map as VODKA maps them") {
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
        {gi::kMenu, kMenu}, {gi::kView, kView}, {gi::kA, kA},       {gi::kB, kB},
        {gi::kX, kX},       {gi::kY, kY},       {gi::kUp, kUp},     {gi::kDown, kDown},
        {gi::kLeft, kLeft}, {gi::kRight, kRight}, {gi::kLB, kLB},   {gi::kRB, kRB},
        {gi::kLS, kLS},     {gi::kRS, kRS},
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
