#include <doctest/doctest.h>

#include <array>
#include <cstdint>

#include "core/sony_hid_parse.hpp"

using namespace mt::sony_hid_parse;

TEST_CASE("classify identifies DualShock 4 and DualSense USB/BT product IDs") {
    CHECK(classify(0x054Cu, 0x05C4u) == Kind::DualShock4);
    CHECK(classify(0x054Cu, 0x09CCu) == Kind::DualShock4);
    CHECK(classify(0x054Cu, 0x0BA0u) == Kind::DualShock4);
    CHECK(classify(0x054Cu, 0x0CE6u) == Kind::DualSense);
    CHECK(classify(0x054Cu, 0x0DF2u) == Kind::DualSense);
    CHECK_FALSE(classify(0x045Eu, 0x0CE6u).has_value());
    CHECK_FALSE(classify(0x054Cu, 0x1234u).has_value());
}

TEST_CASE("offsets returns expected stick and button positions for DS4 and DualSense reports") {
    CHECK(offsets(Kind::DualSense, 0x01u, false) == std::pair<std::size_t, std::size_t>{1u, 8u});
    CHECK(offsets(Kind::DualSense, 0x01u, true) == std::pair<std::size_t, std::size_t>{1u, 5u});
    CHECK(offsets(Kind::DualSense, 0x31u, true) == std::pair<std::size_t, std::size_t>{2u, 9u});
    CHECK(offsets(Kind::DualShock4, 0x01u, false) == std::pair<std::size_t, std::size_t>{1u, 5u});
    CHECK(offsets(Kind::DualShock4, 0x11u, true) == std::pair<std::size_t, std::size_t>{3u, 7u});
    CHECK_FALSE(offsets(Kind::DualShock4, 0x99u, false).has_value());
}

TEST_CASE("parse_report decodes D-pad hat, face buttons, L1/R1, and left stick") {
    std::array<std::uint8_t, 64> usb{};
    usb[0] = 0x01u;
    usb[1] = 128u;           // stick center X
    usb[2] = 128u;           // stick center Y
    usb[8] = 0x20u | 0x02u;  // Cross + D-pad Right
    usb[9] = 0x01u | 0x02u;  // L1 + R1
    const auto parsed = parse_report(Kind::DualSense, usb.data(), usb.size(), false);
    REQUIRE(parsed.has_value());
    CHECK(*parsed == (kPadA | kPadRight | kPadLB | kPadRB));

    // Left stick thresholds add directional bits.
    usb[1] = 20u;
    usb[2] = 240u;
    usb[8] = 0x08u;  // neutral hat
    usb[9] = 0x00u;
    CHECK(parse_report(Kind::DualSense, usb.data(), usb.size(), false) == (kPadLeft | kPadDown));

    // Self-heal DualSense 10-byte BT simple report even if bluetooth flag is false.
    std::array<std::uint8_t, 10> bt_simple{};
    bt_simple[0] = 0x01u;
    bt_simple[1] = 128u;
    bt_simple[2] = 128u;
    bt_simple[5] = 0x10u | 0x00u;  // Square + D-pad Up
    CHECK(parse_report(Kind::DualSense, bt_simple.data(), bt_simple.size(), false) == (kPadX | kPadUp));

    // Null / empty / truncated packets return nullopt cleanly.
    CHECK_FALSE(parse_report(Kind::DualSense, nullptr, 0u, false).has_value());
    CHECK_FALSE(parse_report(Kind::DualShock4, usb.data(), 4u, false).has_value());
}
