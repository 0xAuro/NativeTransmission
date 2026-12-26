#include "core/keyboard.hpp"

#include <algorithm>
#include <array>
#include <cmath>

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

struct NamedKey {
    std::string_view canonical;
    std::uint8_t vk;
};

constexpr std::array<NamedKey, 27> kNamedKeys{{
    {"Mouse3", key::kMouse3},
    {"Mouse4", key::kMouse4},
    {"Mouse5", key::kMouse5},
    {"PgUp", key::kPgUp},
    {"PgDn", key::kPgDn},
    {"Num+", key::kNumAdd},
    {"Num-", key::kNumSub},
    {"Up", key::kUp},
    {"Down", 0x28},
    {"Left", 0x25},
    {"Right", 0x27},
    {"Home", 0x24},
    {"End", 0x23},
    {"Ins", 0x2D},
    {"Del", 0x2E},
    {"Shift", 0x10},
    {"Tab", 0x09},
    {"Back", 0x08},
    {"Num0", 0x60},
    {"Num1", 0x61},
    {"Num2", 0x62},
    {"Num3", 0x63},
    {"Num4", 0x64},
    {"Num5", 0x65},
    {"Num6", 0x66},
    {"Num7", 0x67},
    {"Num8", 0x68},
}};

struct KeyAlias {
    std::string_view alias;
    std::uint8_t vk;
};

constexpr std::array<KeyAlias, 18> kKeyAliases{{
    {"MB3", key::kMouse3},
    {"M3", key::kMouse3},
    {"MButton", key::kMouse3},
    {"MB4", key::kMouse4},
    {"M4", key::kMouse4},
    {"XButton1", key::kMouse4},
    {"X1", key::kMouse4},
    {"MB5", key::kMouse5},
    {"M5", key::kMouse5},
    {"XButton2", key::kMouse5},
    {"X2", key::kMouse5},
    {"PageUp", key::kPgUp},
    {"PageDown", key::kPgDn},
    {"NumAdd", key::kNumAdd},
    {"NumSub", key::kNumSub},
    {"Insert", 0x2D},
    {"Delete", 0x2E},
    {"Backspace", 0x08},
}};

char upper(char c) {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

bool iequals_ascii(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (upper(a[i]) != upper(b[i])) return false;
    }
    return true;
}

std::optional<std::uint8_t> parse_function_key(std::string_view name) {
    if ((name.size() != 2 && name.size() != 3) || upper(name[0]) != 'F' || name[1] == '0') return std::nullopt;
    int n = 0;
    for (const char c : name.substr(1)) {
        if (c < '0' || c > '9') return std::nullopt;
        n = n * 10 + (c - '0');
    }
    if (n < 1 || n > 24) return std::nullopt;
    return static_cast<std::uint8_t>(0x70 + n - 1);  // VK_F1..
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
    if (auto fn = parse_function_key(name)) return fn;
    if (iequals_ascii(name, "Num9")) return std::uint8_t{0x69};
    for (const auto& nk : kNamedKeys) {
        if (iequals_ascii(name, nk.canonical)) return nk.vk;
    }
    for (const auto& al : kKeyAliases) {
        if (iequals_ascii(name, al.alias)) return al.vk;
    }
    return std::nullopt;
}

std::string key_name(std::uint8_t vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return {static_cast<char>(vk)};
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x70 + 1);
    if (vk == 0x69) return "Num9";
    for (const auto& p : kPunct) {
        if (p.vk == vk) return {p.c};
    }
    for (const auto& nk : kNamedKeys) {
        if (nk.vk == vk) return std::string(nk.canonical);
    }
    return "?";
}

namespace {

bool poll_park_hold(bool active_cond, std::uint64_t now_ms, bool& hold_active, std::uint64_t& down_since,
                    bool& park_fired) noexcept {
    if (!active_cond || now_ms == 0) {
        hold_active = false;
        park_fired = false;
        return false;
    }
    if (!hold_active) {
        hold_active = true;
        down_since = now_ms;
        park_fired = false;
        return false;
    }
    if (!park_fired && now_ms >= down_since && now_ms - down_since >= shift_timing::kParkHoldMs) {
        park_fired = true;
        return true;
    }
    return false;
}

void apply_plane_hold_step(bool& active, float& target, float preset, std::int32_t step_delta) noexcept {
    if (!active) {
        if (step_delta > 0) {
            active = true;
            target = preset;
        }
        return;
    }
    const float next = std::round((target + static_cast<float>(step_delta) * 0.10f) * 20.0f) / 20.0f;
    if (next < 0.19f) {
        active = false;
    } else {
        target = std::clamp(next, 0.20f, 1.00f);
    }
}

}  // namespace

ShiftOutput KeyboardInput::update(const KeysDown& keys, const ShiftContext& ctx, std::uint64_t now_ms) {
    ShiftOutput out;
    const bool up = keys.up && !last_.up;
    const bool down = keys.down && !last_.down;
    const bool toggle = keys.toggle && !last_.toggle;
    const bool gauge = keys.gauge && !last_.gauge;
    const bool park = keys.park && !last_.park;
    last_ = keys;
    if (ctx.phone_open) {
        down_hold_active_ = false;
        down_park_fired_ = false;
        return out;
    }
    out.gauge_toggled = gauge && ctx.in_car && ctx.gauge;

    if (ctx.driving && (ctx.manual || ctx.temp_manual)) {
        if (up) out.shift += 1;
        if (down) out.shift -= 1;
    }
    const bool manual_driving = ctx.driving && ctx.manual;
    if (manual_driving && park) out.park_toggle = true;
    out.park = poll_park_hold(manual_driving && keys.down && !keys.up, now_ms, down_hold_active_, down_since_,
                              down_park_fired_);
    out.toggled = ctx.driving && toggle;
    out.clutch = keys.clutch && ctx.manual && ctx.in_car;
    return out;
}

float SoftThrottleState::step(bool enabled, bool throttle_down, float soft_cap, std::uint64_t now_ms) {
    if (!enabled) {
        reset();
        return 1.0f;
    }
    const bool rising = throttle_down && !prev_down;
    const bool falling = !throttle_down && prev_down;
    prev_down = throttle_down;

    if (rising) {
        const bool from_double_tap =
            last_press_ms != 0 && now_ms >= last_press_ms && (now_ms - last_press_ms) <= kThrottleDoubleTapMs;
        const bool from_quick_repress =
            last_release_ms != 0 && now_ms >= last_release_ms && (now_ms - last_release_ms) <= kThrottleRepressMs;
        if (from_double_tap || from_quick_repress) {
            full_throttle = true;
        } else {
            full_throttle = false;
            last_press_ms = now_ms;
        }
    } else if (falling) {
        if (full_throttle) {
            full_throttle = false;
            last_press_ms = 0;
            last_release_ms = 0;
        } else {
            last_release_ms = now_ms;
        }
    }

    if (!throttle_down || full_throttle) return 1.0f;
    return std::clamp(soft_cap, 0.20f, 0.85f);
}

PlaneThrottleOutput PlaneThrottleHold::step(bool enabled, bool in_plane, bool toggle_pressed, std::int32_t step_delta,
                                            float default_preset, bool throttle_pressed, bool brake_pressed,
                                            std::uint64_t now_ms) {
    if (!enabled || !in_plane) {
        reset();
        return {};
    }
    const float preset = std::clamp(default_preset, 0.20f, 0.90f);
    const bool rising_throttle = throttle_pressed && !prev_throttle;
    prev_throttle = throttle_pressed;

    if (rising_throttle) {
        const bool is_double_tap = last_throttle_press_ms != 0 && now_ms >= last_throttle_press_ms &&
                                   (now_ms - last_throttle_press_ms) <= kThrottleDoubleTapMs;
        if (active && is_double_tap) {
            active = false;
            last_throttle_press_ms = 0;
        } else {
            last_throttle_press_ms = now_ms;
        }
    }

    if (brake_pressed && active) {
        active = false;
        last_throttle_press_ms = 0;
    }

    if (toggle_pressed) {
        active = !active;
        if (active) target = preset;
        last_throttle_press_ms = 0;
    } else if (step_delta != 0) {
        apply_plane_hold_step(active, target, preset, step_delta);
        last_throttle_press_ms = 0;
    }

    return {active, active ? std::clamp(target, 0.20f, 1.00f) : 0.0f};
}

}  // namespace mt
