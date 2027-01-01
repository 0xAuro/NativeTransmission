// Pad readings → shift events, and the buttons the game may still see.
// Ported from Manual-6's mod.rs (step, filter_pad) by jackonick, GPL-3.0-or-later.
//
// While the player drives: a tap of a shift button shifts (manual) or is given
// to the game a moment later (automatic); a hold gives the game its button;
// both shift buttons pressed together switch manual/auto and stay hidden. The
// clutch button belongs to the clutch in manual while in a car. On foot, and
// while the hands-off button is held (the game's hold-DPAD-DOWN map and camera
// view, where X and B have jobs of their own), everything passes untouched; a
// button still held when hands-off is let go stays the game's until released.
// The exception there: in a car, once hands-off has been held long enough for
// the game's view to open (its blur, kViewOpenMs), the gauge button's prompt
// shows and pressing that button shows/hides the gauge; the game doesn't get
// that press.
// One instance, one thread (the input thread).
#pragma once

#include <array>
#include <cstdint>

namespace mt {

namespace shift_timing {
inline constexpr std::uint64_t kTapMs = 250;        // shorter is a shift, longer the game gets the button
inline constexpr std::uint64_t kTogetherMs = 150;   // both shift buttons this close: the switch
inline constexpr std::uint64_t kPulseMs = 60;       // how long a held-back tap is given to the game in automatic
inline constexpr std::uint64_t kViewOpenMs = 300;   // hands-off held this long: the game's blur is full and its
                                                    // buttons show (timed in game), so ours does too
inline constexpr std::uint64_t kParkHoldMs = 1200;  // shift-down held this long in manual: engage Park (P)
inline constexpr std::uint64_t kTalkGraceMs = 250;  // post-release grace after holding D-Pad Up for NPC dialogue
}  // namespace shift_timing

struct ShiftKeys {
    std::uint32_t up = 0;
    std::uint32_t down = 0;
    std::uint32_t clutch = 0;       // 0 = no clutch button
    std::uint32_t hands_off = 0;    // while held, every button is the game's (0 = none)
    std::uint32_t gauge = 0;        // with hands-off held, in a car: show/hide the gauge (0 = none)
    bool gauge_elsewhere = false;   // a key shows/hides the gauge (input = keyboard): the view still shows
                                    // the prompt, but no pad button is taken for it
    std::uint32_t mode_switch = 0;  // with hands-off held, in a car: cycle transmission mode (0 = none)
};

struct ShiftContext {
    bool driving = false;        // the player drives a car with a gearbox (found and recent)
    bool in_car = false;         // the player sits in a vehicle (the game's word if known, else `driving`)
    bool manual = false;         // manual mode on, before this reading's switch is applied
    bool gauge = false;          // there is a gauge to show/hide
    bool clutch_bypass = false;  // return clutch button to game (e.g. driver is armed for drive-by)
    bool phone_open = false;     // return shift/clutch buttons to game while the in-game phone is open
    bool temp_manual = false;    // Stock auto mode with temporary manual paddle override enabled
    bool clutch_active = true;   // true only in Manual mode (Real Auto has no clutch, so never intercept LB)
};

struct ShiftOutput {
    std::uint32_t buttons = 0;        // what the game gets
    std::int32_t shift = 0;           // shifts asked for: + up, - down
    bool park = false;                // shift-down held long enough in manual: engage Park (P)
    bool park_toggle = false;         // dedicated Park key tapped: toggle Park (P) while stopped
    bool toggled = false;             // the switch was pressed: flip manual
    bool clutch = false;              // the clutch is held
    bool gauge_prompt = false;        // hands-off is held in a car with a gauge: show the gauge button's prompt
    bool gauge_toggled = false;       // the gauge button was pressed there: show/hide the gauge
    bool mode_switch_prompt = false;  // hands-off is held in a car with mode switch opted in: show RB prompt
};

class ShiftInput {
public:
    explicit ShiftInput(ShiftKeys keys) : keys_(keys) {}

    // One pad reading. `now_ms` is any monotonic millisecond clock.
    ShiftOutput update(std::uint32_t buttons, std::uint64_t now_ms, const ShiftContext& ctx);

    // Resets all latched button/hold/gauge states (e.g., when a controller disconnects or switches).
    void reset();

private:
    enum class Key : std::uint8_t {
        Up,
        Deciding,  // just pressed: held back while it may still become the switch
        Shift,     // manual: held back; a tap shifts, a hold gives the game its button
        Passed,    // the game has it
        Switch,    // part of the switch: held back until let go
    };
    struct KeyState {
        Key key = Key::Up;
        std::uint64_t since = 0;        // press time, for Deciding and Shift
        std::uint64_t pulse_until = 0;  // automatic: give the game the tap until then (0 = none)
    };

    void update_shift_buttons(std::uint32_t buttons, std::uint64_t now, const ShiftContext& ctx,
                              std::uint32_t yield_mask, ShiftOutput& out);
    static void step_single_shift_button(KeyState& s, std::uint32_t mask, std::int32_t dir, bool down,
                                         bool suppress_shift, std::uint64_t now, ShiftOutput& out);
    void update_park_hold(std::uint32_t buttons, std::uint64_t now, const ShiftContext& ctx, ShiftOutput& out);
    void update_gauge_prompt(std::uint32_t buttons, std::uint64_t now, bool hands_off, const ShiftContext& ctx,
                             ShiftOutput& out);

    ShiftKeys keys_;
    std::array<KeyState, 2> state_{};    // [0] up, [1] down
    std::uint64_t hands_off_since_ = 0;  // when hands-off was pressed
    bool hands_off_was_down_ = false;
    std::uint64_t talk_grace_until_ = 0;  // D-Pad Up NPC dialogue post-release grace deadline
    bool gauge_was_down_ = false;         // the gauge button, last reading
    bool gauge_ours_ = false;             // its press showed/hid the gauge: hidden from the game until let go
    bool mode_switch_was_down_ = false;
    bool mode_switch_ours_ = false;
    std::uint64_t down_hold_since_ = 0;
    bool down_hold_active_ = false;
    bool down_park_fired_ = false;
};

}  // namespace mt
