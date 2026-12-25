#include "core/keyboard.hpp"

#include <array>

namespace mt {
namespace {

struct Punct {
    char c;
    std::uint8_t vk;
};

constexpr std::array<Punct, 10> kPunct{{
    {'-', key::kMinus},
    {'=', key::kEquals},
    {'[', key::kLBracket},
    {']', key::kRBracket},
    {'\\', 0xDC},
    {'\'', 0xDE},
    {',', 0xBC},
    {'.', 0xBE},
    {'/', 0xBF},
    {'`', 0xC0},
}};

char upper(char c) {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

}  // namespace

std::optional<std::uint8_t> parse_key(std::string_view name) {
    if (name.size() == 1) {
        const char c = upper(name[0]);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return static_cast<std::uint8_t>(c);
        for (const auto& p : kPunct) {
            if (p.c == c) return p.vk;
        }
        return std::nullopt;
    }
    if ((name.size() == 2 || name.size() == 3) && upper(name[0]) == 'F') {
        int n = 0;
        for (const char c : name.substr(1)) {
            if (c < '0' || c > '9') return std::nullopt;
            n = n * 10 + (c - '0');
        }
        if (n >= 1 && n <= 24 && name[1] != '0') return static_cast<std::uint8_t>(0x70 + n - 1);  // VK_F1..
    }
    return std::nullopt;
}

std::string key_name(std::uint8_t vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return {static_cast<char>(vk)};
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x70 + 1);
    for (const auto& p : kPunct) {
        if (p.vk == vk) return {p.c};
    }
    return "?";
}

ShiftOutput KeyboardInput::update(const KeysDown& keys, const ShiftContext& ctx, std::uint64_t now_ms) {
    ShiftOutput out;
    const bool up = keys.up && !last_.up;
    const bool down = keys.down && !last_.down;
    const bool toggle = keys.toggle && !last_.toggle;
    const bool gauge = keys.gauge && !last_.gauge;
    last_ = keys;
    if (ctx.phone_open) {
        down_hold_active_ = false;
        down_park_fired_ = false;
        return out;
    }
    out.gauge_toggled = gauge && ctx.in_car && ctx.gauge;

    if (ctx.driving && ctx.manual) {
        if (up) out.shift += 1;
        if (down) out.shift -= 1;
        if (keys.down && !keys.up && now_ms > 0) {
            if (!down_hold_active_) {
                down_hold_active_ = true;
                down_since_ = now_ms;
                down_park_fired_ = false;
            } else if (!down_park_fired_ && now_ms >= down_since_ &&
                       now_ms - down_since_ >= shift_timing::kParkHoldMs) {
                down_park_fired_ = true;
                out.park = true;
            }
        } else {
            down_hold_active_ = false;
            down_park_fired_ = false;
        }
    } else {
        down_hold_active_ = false;
        down_park_fired_ = false;
    }
    out.toggled = ctx.driving && toggle;
    out.clutch = keys.clutch && ctx.manual && ctx.in_car;
    return out;
}

}  // namespace mt
