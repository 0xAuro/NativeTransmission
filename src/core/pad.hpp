// Controller state in one normalized layout (XInput button bits), whatever the
// input path (SDL3 hook, game-side hook) reads it from.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mt {

namespace button {
inline constexpr std::uint32_t kUp = 0x0001;
inline constexpr std::uint32_t kDown = 0x0002;
inline constexpr std::uint32_t kLeft = 0x0004;
inline constexpr std::uint32_t kRight = 0x0008;
inline constexpr std::uint32_t kMenu = 0x0010;
inline constexpr std::uint32_t kView = 0x0020;
inline constexpr std::uint32_t kLS = 0x0040;
inline constexpr std::uint32_t kRS = 0x0080;
inline constexpr std::uint32_t kLB = 0x0100;
inline constexpr std::uint32_t kRB = 0x0200;
inline constexpr std::uint32_t kA = 0x1000;
inline constexpr std::uint32_t kB = 0x2000;
inline constexpr std::uint32_t kX = 0x4000;
inline constexpr std::uint32_t kY = 0x8000;
}  // namespace button

struct PadSnapshot {
    std::uint32_t buttons = 0;  // button:: bits
    float lt = 0.0f;            // 0..1
    float rt = 0.0f;            // 0..1
};

// Button names as Manual-6 accepts them (A B X Y LB RB LS RS UP DOWN LEFT RIGHT VIEW),
// plus MENU. Case-insensitive. Returns nullopt for an unknown name.
std::optional<std::uint32_t> parse_button(std::string_view name);

// The canonical name of a single button bit, or "?" for anything else.
std::string_view button_name(std::uint32_t bit);

// SDL3's SDL_GamepadButton (by position: 0 south = Xbox A) as our bit, as VODKA maps
// it (larp-hle gameinput/sdl.rs); touchpad click (20) is VIEW like Back (4). 0 for
// buttons the game never gets (guide, paddles, misc) and anything out of range.
std::uint32_t sdl_button_bit(int sdl_button);

// SDL3's SDL_GamepadAxis for the triggers (0..32767).
inline constexpr int kSdlAxisLeftTrigger = 4;
inline constexpr int kSdlAxisRightTrigger = 5;

// GameInputGamepadButtons (GameInput.h / VODKA gameinput.rs) bit layout.
namespace gameinput_button {
inline constexpr std::uint32_t kMenu = 0x0001;
inline constexpr std::uint32_t kView = 0x0002;
inline constexpr std::uint32_t kA = 0x0004;
inline constexpr std::uint32_t kB = 0x0008;
inline constexpr std::uint32_t kX = 0x0010;
inline constexpr std::uint32_t kY = 0x0020;
inline constexpr std::uint32_t kUp = 0x0040;
inline constexpr std::uint32_t kDown = 0x0080;
inline constexpr std::uint32_t kLeft = 0x0100;
inline constexpr std::uint32_t kRight = 0x0200;
inline constexpr std::uint32_t kLB = 0x0400;
inline constexpr std::uint32_t kRB = 0x0800;
inline constexpr std::uint32_t kLS = 0x1000;
inline constexpr std::uint32_t kRS = 0x2000;
}  // namespace gameinput_button

// Converts between GameInputGamepadButtons and normalized mt::button bits.
std::uint32_t gameinput_to_pad_buttons(std::uint32_t gi_buttons);
std::uint32_t pad_to_gameinput_buttons(std::uint32_t pad_buttons);

// NaN/Inf-safe normalization for GameInput [0..1] analog triggers.
inline float normalize_unit_trigger(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

// Clamps SDL3 Sint16 triggers (some virtual/DirectInput pads report negative rest values) to [0..32767].
inline std::int16_t clamp_sdl_trigger(std::int16_t v) {
    return v > 0 ? v : std::int16_t{0};
}

// Converts GameInput button bits + normalized left thumbstick [-1..1] into the 16-bit
// XInput-compatible navigation mask used by the Pause Menu (Up/Down/Left/Right/LB/RB/A/B/X/Y).
std::uint16_t gameinput_to_pause_mask(std::uint32_t gi_buttons, float lx, float ly);

// True if `path` points inside Windows' system DLL directories (\Windows\System32\ or \Windows\SysWOW64\).
bool is_windows_system_dll_path(std::string_view path);

// When gameinput.dll is NOT imported by the game image IAT, skip Windows' system gameinput.dll
// whenever SDL3.dll is present (e.g. Steam Overlay / Game Bar on Windows 11 inside an SDL3 runner).
bool should_skip_non_iat_gameinput(std::string_view module_path, bool sdl3_loaded);

}  // namespace mt
