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
inline constexpr std::uint8_t kMouse3 = 0x04;    // VK_MBUTTON    Middle Mouse
inline constexpr std::uint8_t kMouse4 = 0x05;    // VK_XBUTTON1   Mouse Side Back
inline constexpr std::uint8_t kMouse5 = 0x06;    // VK_XBUTTON2   Mouse Side Forward
inline constexpr std::uint8_t kPgUp = 0x21;      // VK_PRIOR      Page Up
inline constexpr std::uint8_t kPgDn = 0x22;      // VK_NEXT       Page Down
inline constexpr std::uint8_t kUp = 0x26;        // VK_UP         Up Arrow
inline constexpr std::uint8_t kNumAdd = 0x6B;    // VK_ADD        Numpad +
inline constexpr std::uint8_t kNumSub = 0x6D;    // VK_SUBTRACT   Numpad -
inline constexpr std::uint8_t kMinus = 0xBD;     // VK_OEM_MINUS  -
inline constexpr std::uint8_t kEquals = 0xBB;    // VK_OEM_PLUS   =
inline constexpr std::uint8_t kLBracket = 0xDB;  // VK_OEM_4      [
inline constexpr std::uint8_t kRBracket = 0xDD;  // VK_OEM_6      ]
inline constexpr std::uint8_t k0 = '0';          // the 0 key above the letters (not the numpad)
inline constexpr std::uint8_t kP = 'P';          // dedicated Park (P) toggle key
}  // namespace key

// Which device the shift controls are read from.
enum class InputMode : std::uint8_t { Keyboard, Gamepad, Auto };

// A key's ini name -> its virtual-key code: A-Z, 0-9, F1-F24, punctuation
// keys - = [ ] \ ' , . / ` (not ; or #, which start an ini comment), mouse
// buttons (Mouse3/Mouse4/Mouse5 and aliases MB3..5/XButton1..2), and common
// navigation/numpad keys (PgUp, PgDn, Num+, Num-, Num0..9, arrows, etc.).
// Case-insensitive. nullopt for anything else.
std::optional<std::uint8_t> parse_key(std::string_view name);

// The canonical name parse_key takes for a code, or "?".
std::string key_name(std::uint8_t vk);

struct KeyBindings {
    std::uint8_t up = key::kLBracket;
    std::uint8_t down = key::kRBracket;
    std::uint8_t park = key::kP;         // dedicated Park (P) toggle while stopped; 0 = none
    std::uint8_t clutch = key::kMinus;   // 0 = no clutch key
    std::uint8_t toggle = key::kEquals;  // manual/auto switch; 0 = none
    std::uint8_t gauge = key::k0;        // show/hide the gauge; 0 = none
};

// Whether a virtual-key code conflicts with in-game phone navigation (Esc, Backspace, Enter,
// arrow keys, or primary/secondary mouse buttons). Dedicated non-conflicting keys such as
// PgUp/PgDn, Mouse4/Mouse5, or brackets keep shifting smoothly while on a phone call.
[[nodiscard]] inline bool is_phone_conflicting_vk(std::uint8_t vk) noexcept {
    return vk == 0x01 || vk == 0x02 || vk == 0x08 || vk == 0x0D || vk == 0x1B || (vk >= 0x25 && vk <= 0x28);
}

// Which of the bound keys are down right now.
struct KeysDown {
    bool up = false, down = false, clutch = false, toggle = false, gauge = false, park = false;
};

// Opt-in keyboard soft throttle: a normal press of W caps gas to `soft_cap`
// (simulating a light analog trigger squeeze); double-tapping W within
// kThrottleDoubleTapMs or quickly lifting and re-pressing W within
// kThrottleRepressMs unlocks 100% full throttle until released.
inline constexpr std::uint64_t kThrottleDoubleTapMs = 350;
inline constexpr std::uint64_t kThrottleRepressMs = 280;

struct SoftThrottleState {
    bool prev_down = false;
    bool full_throttle = false;
    std::uint64_t last_press_ms = 0;
    std::uint64_t last_release_ms = 0;

    // Returns effective gas cap in [0.20..1.0]. Returns 1.0 when disabled,
    // not pressed, or double-tapped / quickly re-pressed for full throttle.
    float step(bool enabled, bool throttle_down, float soft_cap, std::uint64_t now_ms);

    void reset() {
        prev_down = false;
        full_throttle = false;
        last_press_ms = 0;
        last_release_ms = 0;
    }
};

// Opt-in plane throttle hold (cruise auto-throttle): locks aircraft throttle at
// a target percentage (e.g. 30% or 50%), steps +/-10% with Shift Up/Down, and
// cancels back to manual control on double-tap throttle, brake, or toggle.
struct PlaneThrottleOutput {
    bool active = false;
    float throttle_floor = 0.0f;  // 0..1 minimum throttle held when active
};

struct PlaneThrottleHold {
    bool active = false;
    float target = 0.50f;
    bool prev_throttle = false;
    std::uint64_t last_throttle_press_ms = 0;

    PlaneThrottleOutput step(bool enabled, bool in_plane, bool toggle_pressed, std::int32_t step_delta,
                             float default_preset, bool throttle_pressed, bool brake_pressed, std::uint64_t now_ms);

    void reset() {
        active = false;
        prev_throttle = false;
        last_throttle_press_ms = 0;
    }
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
