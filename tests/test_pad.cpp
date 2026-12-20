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
