#include "core/pad.hpp"

#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace mt {
namespace {

struct Named {
    std::string_view name;
    std::uint32_t bit;
};

constexpr std::array<Named, 14> kButtons{{
    {"A", button::kA},
    {"B", button::kB},
    {"X", button::kX},
    {"Y", button::kY},
    {"LB", button::kLB},
    {"RB", button::kRB},
    {"LS", button::kLS},
    {"RS", button::kRS},
    {"UP", button::kUp},
    {"DOWN", button::kDown},
    {"LEFT", button::kLeft},
    {"RIGHT", button::kRight},
    {"VIEW", button::kView},
    {"MENU", button::kMenu},
}};

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        auto up = [](char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; };
        if (up(a[i]) != up(b[i])) return false;
    }
    return true;
}

}  // namespace

std::optional<std::uint32_t> parse_button(std::string_view name) {
    for (const auto& b : kButtons) {
        if (iequals(b.name, name)) return b.bit;
    }
    return std::nullopt;
}

std::string_view button_name(std::uint32_t bit) {
    for (const auto& b : kButtons) {
        if (b.bit == bit) return b.name;
    }
    return "?";
}

std::uint32_t sdl_button_bit(int sdl_button) {
    using namespace button;
    switch (sdl_button) {
        case 0:
            return kA;
        case 1:
            return kB;
        case 2:
            return kX;
        case 3:
            return kY;
        case 4:
            return kView;
        case 6:
            return kMenu;
        case 7:
            return kLS;
        case 8:
            return kRS;
        case 9:
            return kLB;
        case 10:
            return kRB;
        case 11:
            return kUp;
        case 12:
            return kDown;
        case 13:
            return kLeft;
        case 14:
            return kRight;
        case 20:
            return kView;
        default:
            return 0;
    }
}

std::uint32_t gameinput_to_pad_buttons(std::uint32_t gi) {
    namespace gi_b = gameinput_button;
    std::uint32_t out = 0;
    if (gi & gi_b::kMenu) out |= button::kMenu;
    if (gi & gi_b::kView) out |= button::kView;
    if (gi & gi_b::kA) out |= button::kA;
    if (gi & gi_b::kB) out |= button::kB;
    if (gi & gi_b::kX) out |= button::kX;
    if (gi & gi_b::kY) out |= button::kY;
    if (gi & gi_b::kUp) out |= button::kUp;
    if (gi & gi_b::kDown) out |= button::kDown;
    if (gi & gi_b::kLeft) out |= button::kLeft;
    if (gi & gi_b::kRight) out |= button::kRight;
    if (gi & gi_b::kLB) out |= button::kLB;
    if (gi & gi_b::kRB) out |= button::kRB;
    if (gi & gi_b::kLS) out |= button::kLS;
    if (gi & gi_b::kRS) out |= button::kRS;
    return out;
}

std::uint32_t pad_to_gameinput_buttons(std::uint32_t pad) {
    namespace gi_b = gameinput_button;
    std::uint32_t out = 0;
    if (pad & button::kMenu) out |= gi_b::kMenu;
    if (pad & button::kView) out |= gi_b::kView;
    if (pad & button::kA) out |= gi_b::kA;
    if (pad & button::kB) out |= gi_b::kB;
    if (pad & button::kX) out |= gi_b::kX;
    if (pad & button::kY) out |= gi_b::kY;
    if (pad & button::kUp) out |= gi_b::kUp;
    if (pad & button::kDown) out |= gi_b::kDown;
    if (pad & button::kLeft) out |= gi_b::kLeft;
    if (pad & button::kRight) out |= gi_b::kRight;
    if (pad & button::kLB) out |= gi_b::kLB;
    if (pad & button::kRB) out |= gi_b::kRB;
    if (pad & button::kLS) out |= gi_b::kLS;
    if (pad & button::kRS) out |= gi_b::kRS;
    return out;
}

std::uint16_t gameinput_to_pause_mask(std::uint32_t gi_buttons, float lx, float ly) {
    constexpr std::uint32_t kPauseButtons = button::kUp | button::kDown | button::kLeft | button::kRight | button::kLB |
                                            button::kRB | button::kA | button::kB | button::kX | button::kY;
    constexpr float kStickDeadzone = 0.49f;  // matches ~16000 / 32767 used by XInput / SDL3 pause pollers
    std::uint32_t mask = gameinput_to_pad_buttons(gi_buttons) & kPauseButtons;
    if (std::isfinite(ly)) {
        if (ly > kStickDeadzone)
            mask |= button::kUp;
        else if (ly < -kStickDeadzone)
            mask |= button::kDown;
    }
    if (std::isfinite(lx)) {
        if (lx < -kStickDeadzone)
            mask |= button::kLeft;
        else if (lx > kStickDeadzone)
            mask |= button::kRight;
    }
    return static_cast<std::uint16_t>(mask);
}

bool is_windows_system_dll_path(std::string_view path) {
    std::string norm;
    norm.reserve(path.size());
    for (char c : path) {
        if (c == '/')
            norm.push_back('\\');
        else if (c >= 'A' && c <= 'Z')
            norm.push_back(static_cast<char>(c - 'A' + 'a'));
        else
            norm.push_back(c);
    }
    return norm.find(R"(\windows\system32\)") != std::string::npos ||
           norm.find(R"(\windows\syswow64\)") != std::string::npos;
}

bool should_skip_non_iat_gameinput(std::string_view module_path, bool sdl3_loaded) {
    return sdl3_loaded && is_windows_system_dll_path(module_path);
}

}  // namespace mt
