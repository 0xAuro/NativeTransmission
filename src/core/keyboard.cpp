#include "core/keyboard.hpp"

#include <array>

namespace mt {
namespace {

struct Punct {
    char c;
    std::uint8_t vk;
};

constexpr std::array<Punct, 10> kPunct{{
    {'-', key::kMinus}, {'=', key::kEquals}, {'[', key::kLBracket}, {']', key::kRBracket},
    {'\\', 0xDC}, {'\'', 0xDE}, {',', 0xBC}, {'.', 0xBE}, {'/', 0xBF}, {'`', 0xC0},
}};

char upper(char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; }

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
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, static_cast<char>(vk));
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x70 + 1);
    for (const auto& p : kPunct) {
        if (p.vk == vk) return std::string(1, p.c);
    }
    return "?";
}

ShiftOutput KeyboardInput::update(const KeysDown& keys, const ShiftContext& ctx) {
    ShiftOutput out;
    const bool up = keys.up && !last_.up;
    const bool down = keys.down && !last_.down;
    const bool toggle = keys.toggle && !last_.toggle;
    const bool gauge = keys.gauge && !last_.gauge;
    last_ = keys;
    out.gauge_toggled = gauge && ctx.in_car && ctx.gauge;

    if (ctx.driving && ctx.manual) {
        if (up) out.shift += 1;
        if (down) out.shift -= 1;
    }
    out.toggled = ctx.driving && toggle;
    out.clutch = keys.clutch && ctx.manual && ctx.in_car;
    return out;
}

}  // namespace mt
