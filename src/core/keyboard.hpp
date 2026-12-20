// The PC-key input mode (input = keyboard): shift up, shift down, the clutch,
// the manual/auto switch and the gauge's show/hide each on a key of their own, so a controller's extra
// buttons (Steam Input) can be mapped to them while the pad stays the game's.
// Keys are Windows virtual-key codes (US layout names); the plugin reads them,
// this decides what they do. One instance, one thread (the script tick).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "core/shift_input.hpp"

namespace mt {

namespace key {
inline constexpr std::uint8_t kMinus = 0xBD;     // VK_OEM_MINUS  -
inline constexpr std::uint8_t kEquals = 0xBB;    // VK_OEM_PLUS   =
inline constexpr std::uint8_t kLBracket = 0xDB;  // VK_OEM_4      [
inline constexpr std::uint8_t kRBracket = 0xDD;  // VK_OEM_6      ]
inline constexpr std::uint8_t k0 = '0';          // the 0 key above the letters (not the numpad)
}  // namespace key

// Which device the shift controls are read from.
enum class InputMode : std::uint8_t { Keyboard, Gamepad, Auto };

// A key's ini name → its virtual-key code: A-Z, 0-9, F1-F24 and the punctuation
// keys - = [ ] \ ' , . / ` (not ; or #, which start an ini comment).
// Case-insensitive. nullopt for anything else.
std::optional<std::uint8_t> parse_key(std::string_view name);

// The name parse_key takes for a code, or "?".
std::string key_name(std::uint8_t vk);

struct KeyBindings {
    std::uint8_t up = key::kLBracket;
    std::uint8_t down = key::kRBracket;
    std::uint8_t clutch = key::kMinus;   // 0 = no clutch key
    std::uint8_t toggle = key::kEquals;  // manual/auto switch; 0 = none
    std::uint8_t gauge = key::k0;        // show/hide the gauge; 0 = none
};

// Which of the bound keys are down right now.
struct KeysDown {
    bool up = false, down = false, clutch = false, toggle = false, gauge = false;
};

class KeyboardInput {
public:
    // One reading of the keys. A press shifts (manual, driving), switches
    // manual/auto (driving) or shows/hides the gauge (in a car, a gauge there);
    // the clutch is in while its key is held (manual, in a car). Holding down
    // for kParkHoldMs in manual engages Park (P). A key held when it couldn't
    // act does nothing until pressed again.
    ShiftOutput update(const KeysDown& keys, const ShiftContext& ctx, std::uint64_t now_ms = 0);

private:
    KeysDown last_{};
    std::uint64_t down_since_ = 0;
    bool down_hold_active_ = false;
    bool down_park_fired_ = false;
};

}  // namespace mt
