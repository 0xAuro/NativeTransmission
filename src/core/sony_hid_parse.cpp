#include "core/sony_hid_parse.hpp"

namespace mt::sony_hid_parse {

std::optional<Kind> classify(std::uint16_t vendor, std::uint16_t product) noexcept {
    if (vendor != 0x054Cu) return std::nullopt;
    switch (product) {
        case 0x05C4u:
        case 0x09CCu:
        case 0x0BA0u:
            return Kind::DualShock4;
        case 0x0CE6u:
        case 0x0DF2u:
            return Kind::DualSense;
        default:
            return std::nullopt;
    }
}

std::optional<std::pair<std::size_t, std::size_t>> offsets(Kind pad, std::uint8_t report_id, bool bluetooth) noexcept {
    if (pad == Kind::DualSense && report_id == 0x01u && !bluetooth) return std::pair{1u, 8u};
    if (pad == Kind::DualSense && report_id == 0x31u) return std::pair{2u, 9u};
    if (pad == Kind::DualSense && report_id == 0x01u && bluetooth) return std::pair{1u, 5u};
    if (pad == Kind::DualShock4 && report_id == 0x01u) return std::pair{1u, 5u};
    if (pad == Kind::DualShock4 && report_id == 0x11u) return std::pair{3u, 7u};
    return std::nullopt;
}

std::optional<std::uint16_t> parse_report(Kind pad, const std::uint8_t* data, std::size_t len,
                                          bool bluetooth) noexcept {
    if (!data || len == 0) return std::nullopt;
    // Self-heal DualSense report 0x01 layout from packet length on newer Bluetooth stacks:
    // USB report 0x01 is 64 bytes (buttons at offset 8), BT simple report 0x01 is 10 bytes (offset 5).
    bool effective_bt = bluetooth;
    if (pad == Kind::DualSense && data[0] == 0x01u) {
        if (!bluetooth && len >= 10u && len <= 16u)
            effective_bt = true;
        else if (bluetooth && len >= 64u)
            effective_bt = false;
    }
    const auto off = offsets(pad, data[0], effective_bt);
    if (!off) return std::nullopt;
    const auto [stick, at] = *off;
    if (len < stick + 2 || len < at + 3) return std::nullopt;

    const std::uint8_t b0 = data[at];
    const std::uint8_t b1 = data[at + 1];
    std::uint16_t out = 0;
    switch (b0 & 0x0Fu) {
        case 0:
            out = kPadUp;
            break;
        case 1:
            out = kPadUp | kPadRight;
            break;
        case 2:
            out = kPadRight;
            break;
        case 3:
            out = kPadRight | kPadDown;
            break;
        case 4:
            out = kPadDown;
            break;
        case 5:
            out = kPadDown | kPadLeft;
            break;
        case 6:
            out = kPadLeft;
            break;
        case 7:
            out = kPadLeft | kPadUp;
            break;
        default:
            break;
    }
    if (b0 & 0x10u) out |= kPadX;   // Square
    if (b0 & 0x20u) out |= kPadA;   // Cross
    if (b0 & 0x40u) out |= kPadB;   // Circle
    if (b0 & 0x80u) out |= kPadY;   // Triangle
    if (b1 & 0x01u) out |= kPadLB;  // L1
    if (b1 & 0x02u) out |= kPadRB;  // R1

    const std::uint8_t lx = data[stick];
    const std::uint8_t ly = data[stick + 1];
    if (lx < 64u) out |= kPadLeft;
    if (lx > 192u) out |= kPadRight;
    if (ly < 64u) out |= kPadUp;
    if (ly > 192u) out |= kPadDown;
    return out;
}

}  // namespace mt::sony_hid_parse
