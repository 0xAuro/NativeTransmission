#include <doctest/doctest.h>

#include "core/pad.hpp"
#include "core/shift_input.hpp"

using namespace mt;
using namespace mt::button;

namespace {

constexpr ShiftKeys kKeys{kB, kX, kLB};
constexpr ShiftContext kManual{true, true, true};
constexpr ShiftContext kAuto{true, true, false};
constexpr ShiftContext kOnFoot{false, false, true};

struct Out {
    std::uint32_t buttons;
    std::int32_t shift;
    bool toggled;
    bool operator==(const Out&) const = default;
};

Out step(ShiftInput& s, std::uint32_t buttons, std::uint64_t ms, const ShiftContext& ctx) {
    const auto o = s.update(buttons, ms, ctx);
    return {o.buttons, o.shift, o.toggled};
}

}  // namespace

// ---- Manual-6: taps_shift_and_holds_pass_through ----------------------------

TEST_CASE("taps shift and holds stay hidden in manual mode") {
    ShiftInput s(kKeys);
    // A tap of B while driving in manual: hidden from the game, one shift up.
    CHECK(step(s, kB | kA, 0, kManual) == Out{kA, 0, false});
    CHECK(step(s, kA, 100, kManual) == Out{kA, 1, false});
    // A slower tap (past the switch window, inside the tap time): still a shift, down.
    CHECK(step(s, kX, 200, kManual) == Out{0, 0, false});
    CHECK(step(s, kX, 380, kManual) == Out{0, 0, false});
    CHECK(step(s, 0, 420, kManual) == Out{0, -1, false});
    // Held past the tap time in manual: stays hidden from the game (no door hit / light cycle), no shift.
    CHECK(step(s, kX, 500, kManual) == Out{0, 0, false});
    CHECK(step(s, kX, 700, kManual) == Out{0, 0, false});
    CHECK(step(s, kX, 800, kManual) == Out{0, 0, false});
    CHECK(step(s, 0, 900, kManual) == Out{0, 0, false});
    // On foot: untouched, at once.
    CHECK(step(s, kB, 1000, kOnFoot) == Out{kB, 0, false});
    CHECK(step(s, 0, 1050, kOnFoot) == Out{0, 0, false});
}

// ---- Manual-6: automatic_gives_the_buttons_back -----------------------------

TEST_CASE("automatic gives the buttons back") {
    ShiftInput s(kKeys);
    // Held: the game gets it after the switch window.
    CHECK(step(s, kB, 0, kAuto) == Out{0, 0, false});
    CHECK(step(s, kB, 200, kAuto) == Out{kB, 0, false});
    CHECK(step(s, 0, 300, kAuto) == Out{0, 0, false});
    // A quick tap: given to the game right after, briefly.
    CHECK(step(s, kX, 400, kAuto) == Out{0, 0, false});
    CHECK(step(s, 0, 450, kAuto) == Out{kX, 0, false});
    CHECK(step(s, 0, 480, kAuto) == Out{kX, 0, false});
    CHECK(step(s, 0, 520, kAuto) == Out{0, 0, false});
}

// ---- Manual-6: both_shift_buttons_together_switch_once_and_are_hidden -------

TEST_CASE("both shift buttons together switch once and are hidden") {
    ShiftInput s(kKeys);
    const auto both = kB | kX;
    CHECK(step(s, kB, 0, kAuto) == Out{0, 0, false});
    CHECK(step(s, both, 60, kAuto) == Out{0, 0, true});
    CHECK(step(s, both, 400, kAuto) == Out{0, 0, false});
    CHECK(step(s, kX, 450, kManual) == Out{0, 0, false});
    CHECK(step(s, 0, 500, kManual) == Out{0, 0, false});
    // Too far apart: not the switch (B passes in automatic, X is decided on its own).
    CHECK(step(s, kB, 600, kAuto) == Out{0, 0, false});
    CHECK(step(s, kB, 800, kAuto) == Out{kB, 0, false});
    CHECK(step(s, both, 900, kAuto) == Out{kB, 0, false});
    // L3 + R3 are the game's (its special ability): never touched.
    ShiftInput fresh(kKeys);
    const auto sticks = kLS | kRS;
    CHECK(step(fresh, sticks, 0, kAuto) == Out{sticks, 0, false});
}

// ---- The clutch ---------------------------------------------------------------

TEST_CASE("the clutch is the clutch's alone in manual in a car") {
    ShiftInput s(kKeys);
    auto o = s.update(kLB, 0, kManual);
    CHECK(o.clutch);
    CHECK(o.buttons == 0);
    o = s.update(0, 10, kManual);  // let go: still ours, nothing to hide
    CHECK_FALSE(o.clutch);
}

TEST_CASE("the clutch button is the game's in automatic and on foot") {
    ShiftInput s(kKeys);
    auto o = s.update(kLB, 0, kAuto);
    CHECK_FALSE(o.clutch);
    CHECK(o.buttons == kLB);
    o = s.update(kLB, 10, kOnFoot);
    CHECK_FALSE(o.clutch);
    CHECK(o.buttons == kLB);
}

TEST_CASE("in a car by the game's word but the car not found yet: the clutch still takes the button") {
    ShiftInput s(kKeys);
    const auto o = s.update(kLB, 0, {false, true, true});
    CHECK(o.clutch);
    CHECK(o.buttons == 0);
}

TEST_CASE("clutch off: the button always passes") {
    ShiftInput s({kB, kX, 0});
    const auto o = s.update(kLB, 0, kManual);
    CHECK_FALSE(o.clutch);
    CHECK(o.buttons == kLB);
}

TEST_CASE("other shift buttons work the same") {
    ShiftInput s({kRB, kLB, 0});
    CHECK(step(s, kRB, 0, kManual) == Out{0, 0, false});
    CHECK(step(s, 0, 100, kManual) == Out{0, 1, false});
    CHECK(step(s, kB, 200, kManual) == Out{kB, 0, false});  // B is just B now
}

// ---- Hands-off: the game's hold-DPAD-DOWN view (not in Manual-6) ----------------

TEST_CASE("while hands-off is held, every button is the game's at once") {
    ShiftInput s({kB, kX, kLB, kDown});
    CHECK(step(s, kDown, 0, kManual) == Out{kDown, 0, false});
    // X changes the camera distance in that view: the game gets it, no shift.
    CHECK(step(s, kDown | kX, 10, kManual) == Out{kDown | kX, 0, false});
    CHECK(step(s, kDown, 50, kManual) == Out{kDown, 0, false});
    // Both shift buttons together: no switch.
    CHECK(step(s, kDown | kB | kX, 100, kManual) == Out{kDown | kB | kX, 0, false});
    CHECK(step(s, kDown, 150, kManual) == Out{kDown, 0, false});
    // The clutch button too.
    const auto o = s.update(kDown | kLB, 200, kManual);
    CHECK_FALSE(o.clutch);
    CHECK(o.buttons == (kDown | kLB));
}

TEST_CASE("a button still held when hands-off is let go stays the game's") {
    ShiftInput s({kB, kX, kLB, kDown});
    CHECK(step(s, kDown | kX, 0, kManual) == Out{kDown | kX, 0, false});
    CHECK(step(s, kX, 20, kManual) == Out{kX, 0, false});
    CHECK(step(s, 0, 60, kManual) == Out{0, 0, false});  // no shift on release
    // The next tap shifts as usual.
    CHECK(step(s, kX, 100, kManual) == Out{0, 0, false});
    CHECK(step(s, 0, 150, kManual) == Out{0, -1, false});
}

TEST_CASE("hands-off off: DOWN is just DOWN") {
    ShiftInput s(kKeys);
    CHECK(step(s, kDown | kX, 0, kManual) == Out{kDown, 0, false});
    CHECK(step(s, kDown, 50, kManual) == Out{kDown, -1, false});
}

// ---- The gauge button in the hands-off view (not in Manual-6) -------------------

namespace {
constexpr ShiftKeys kGaugeKeys{kX, kB, kLB, kDown, kB};
constexpr ShiftContext kInCarGauge{true, true, true, true};
constexpr std::uint64_t kOpen = shift_timing::kViewOpenMs;  // the game's view is open from here
}  // namespace

TEST_CASE("the gauge prompt shows once the game's view has opened (its blur), not at once") {
    ShiftInput s(kGaugeKeys);
    CHECK_FALSE(s.update(kDown, 1000, kInCarGauge).gauge_prompt);
    CHECK_FALSE(s.update(kDown, 1000 + kOpen - 1, kInCarGauge).gauge_prompt);
    CHECK(s.update(kDown, 1000 + kOpen, kInCarGauge).gauge_prompt);
    CHECK_FALSE(s.update(0, 1000 + kOpen + 10, kInCarGauge).gauge_prompt);
    // Pressed again: the wait starts over.
    CHECK_FALSE(s.update(kDown, 2000, kInCarGauge).gauge_prompt);
    CHECK(s.update(kDown, 2000 + kOpen, kInCarGauge).gauge_prompt);
}

TEST_CASE("B before the view has opened is the game's") {
    ShiftInput s(kGaugeKeys);
    s.update(kDown, 0, kInCarGauge);
    auto o = s.update(kDown | kB, 100, kInCarGauge);
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == (kDown | kB));
    o = s.update(kDown | kB, kOpen + 50, kInCarGauge);  // still the same press: still the game's
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == (kDown | kB));
}

TEST_CASE("B with hands-off held in a car shows/hides the gauge, and the game never gets that press") {
    ShiftInput s(kGaugeKeys);
    s.update(kDown, 0, kInCarGauge);
    auto o = s.update(kDown, kOpen, kInCarGauge);
    CHECK(o.gauge_prompt);
    CHECK_FALSE(o.gauge_toggled);
    o = s.update(kDown | kB, kOpen + 20, kInCarGauge);
    CHECK(o.gauge_toggled);
    CHECK(o.buttons == kDown);
    o = s.update(kDown | kB, kOpen + 300, kInCarGauge);  // held: once only, still hidden
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == kDown);
    o = s.update(kDown, kOpen + 320, kInCarGauge);
    CHECK_FALSE(o.gauge_toggled);
    o = s.update(kDown | kB, kOpen + 340, kInCarGauge);  // again: back on
    CHECK(o.gauge_toggled);
}

TEST_CASE("the gauge press stays hidden when hands-off is let go first, and never shifts") {
    ShiftInput s(kGaugeKeys);
    s.update(kDown, 0, kInCarGauge);
    CHECK(s.update(kDown | kB, kOpen, kInCarGauge).gauge_toggled);
    auto o = s.update(kB, kOpen + 20, kInCarGauge);
    CHECK(o.buttons == 0u);
    CHECK_FALSE(o.gauge_prompt);
    o = s.update(0, kOpen + 60, kInCarGauge);
    CHECK(o.shift == 0);
    CHECK_FALSE(o.gauge_toggled);
}

TEST_CASE("B already held when hands-off is pressed is the game's") {
    ShiftInput s(kGaugeKeys);
    s.update(kB, 0, kInCarGauge);
    s.update(kB, 300, kInCarGauge);  // a hold: the game's
    s.update(kDown | kB, 320, kInCarGauge);
    const auto o = s.update(kDown | kB, 320 + kOpen, kInCarGauge);
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == (kDown | kB));
}

TEST_CASE("no gauge button job on foot, without a gauge, or without hands-off") {
    ShiftInput s(kGaugeKeys);
    s.update(kDown, 0, ShiftContext{false, false, true, true});
    auto o = s.update(kDown | kB, kOpen, ShiftContext{false, false, true, true});
    CHECK_FALSE(o.gauge_prompt);
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == (kDown | kB));
    s.update(0, 1000, kInCarGauge);
    s.update(kDown, 1100, ShiftContext{true, true, true, false});
    o = s.update(kDown | kB, 1100 + kOpen, ShiftContext{true, true, true, false});
    CHECK_FALSE(o.gauge_prompt);
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == (kDown | kB));
    s.update(0, 2000, kInCarGauge);
    o = s.update(kB, 2100, kInCarGauge);  // B alone is the shift button
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == 0u);
}

TEST_CASE("input = keyboard: the view shows the prompt, and every pad button stays the game's") {
    ShiftInput s(ShiftKeys{0, 0, 0, kDown, 0, true});
    CHECK(s.update(kDown | kX, 0, kInCarGauge).buttons == (kDown | kX));
    auto o = s.update(kDown, kOpen, kInCarGauge);
    CHECK(o.gauge_prompt);
    o = s.update(kDown | kB, kOpen + 20, kInCarGauge);
    CHECK_FALSE(o.gauge_toggled);
    CHECK(o.buttons == (kDown | kB));
    CHECK(s.update(kLB | kB | kX, kOpen + 40, kInCarGauge).buttons == (kLB | kB | kX));
    CHECK_FALSE(s.update(kDown, 5000 + kOpen, ShiftContext{true, false, true, true}).gauge_prompt);  // on foot
}

TEST_CASE("holding shift-down in manual mode engages Park once per hold") {
    ShiftInput s(kKeys);
    CHECK_FALSE(s.update(kX, 1000, kManual).park);
    CHECK_FALSE(s.update(kX, 1000 + shift_timing::kParkHoldMs - 1, kManual).park);
    CHECK(s.update(kX, 1000 + shift_timing::kParkHoldMs, kManual).park);
    CHECK_FALSE(s.update(kX, 1000 + shift_timing::kParkHoldMs + 200, kManual).park);
    CHECK_FALSE(s.update(0, 3000, kManual).park);
    // Automatic mode does not engage Park.
    CHECK_FALSE(s.update(kX, 4000, kAuto).park);
    CHECK_FALSE(s.update(kX, 4000 + shift_timing::kParkHoldMs + 100, kAuto).park);
}

TEST_CASE("clutch_bypass returns LB and shift buttons to the game when driver is armed") {
    ShiftInput s(kKeys);
    const ShiftContext armed{true, true, true, false, true};
    const auto o = s.update(kLB, 100, armed);
    CHECK_FALSE(o.clutch);
    CHECK(o.buttons == kLB);
    // Quick tap of B while armed replays to the game (no shift).
    CHECK(step(s, kB, 200, armed) == Out{0, 0, false});
    CHECK(step(s, 0, 250, armed) == Out{kB, 0, false});
    CHECK(step(s, 0, 320, armed) == Out{0, 0, false});
    // Holding X while armed passes X to the game after the switch window.
    CHECK(step(s, kX, 400, armed) == Out{0, 0, false});
    CHECK(step(s, kX, 600, armed) == Out{kX, 0, false});
    CHECK(step(s, 0, 700, armed) == Out{0, 0, false});
}

TEST_CASE("phone_open returns X, B, and LB immediately and resumes manual shifting after closing") {
    ShiftInput s(kKeys);
    const ShiftContext phone{true, true, true, false, false, true};
    // While phone is open in manual mode: B, X, and LB pass straight to the game with zero delay.
    CHECK(step(s, kX, 100, phone) == Out{kX, 0, false});
    CHECK(step(s, 0, 140, phone) == Out{0, 0, false});
    CHECK(step(s, kB | kX, 200, phone) == Out{kB | kX, 0, false});
    CHECK(step(s, 0, 240, phone) == Out{0, 0, false});
    const auto lb = s.update(kLB, 260, phone);
    CHECK_FALSE(lb.clutch);
    CHECK(lb.buttons == kLB);
    // Backing out of the phone with B: if B is still held when phone_open clears, it stays the game's
    // without shifting or triggering Park until released.
    CHECK(step(s, kB, 300, phone) == Out{kB, 0, false});
    CHECK(step(s, kB, 340, kManual) == Out{kB, 0, false});
    CHECK_FALSE(s.update(kB, 340 + shift_timing::kParkHoldMs + 100, kManual).park);
    CHECK(step(s, 0, 2000, kManual) == Out{0, 0, false});
    // Next tap after closing the phone shifts manually as usual.
    CHECK(step(s, kB, 2100, kManual) == Out{0, 0, false});
    CHECK(step(s, 0, 2160, kManual) == Out{0, 1, false});
    CHECK(step(s, kX, 2200, kManual) == Out{0, 0, false});
    CHECK(step(s, 0, 2260, kManual) == Out{0, -1, false});
}

TEST_CASE("suppressed menu/shop state never eats B as gauge toggle while holding D-pad Down") {
    ShiftInput s(kKeys);
    const ShiftContext shop{true, true, true, true, false, true};  // gauge ready + suppressed (service/shop menu)
    const std::uint64_t t0 = 1000;
    const auto held_down = s.update(kDown, t0, shop);
    CHECK_FALSE(held_down.gauge_prompt);
    const auto after_view = s.update(kDown, t0 + shift_timing::kViewOpenMs + 50, shop);
    CHECK_FALSE(after_view.gauge_prompt);
    const auto back_in_menu = s.update(kDown | kB, t0 + shift_timing::kViewOpenMs + 80, shop);
    CHECK_FALSE(back_in_menu.gauge_toggled);
    CHECK(back_in_menu.buttons == (kDown | kB));
}

TEST_CASE("ShiftInput::reset clears held shift, park timer, and gauge state on controller switch") {
    ShiftInput s(kGaugeKeys);
    // Start a shift-down hold and gauge view open.
    CHECK(s.update(kB, 100, kInCarGauge).buttons == 0u);
    CHECK(s.update(kB, 500, kInCarGauge).park == false);
    // Controller disconnects / switches: reset clears all latched state cleanly.
    s.reset();
    // Releasing everything produces no stray shift or park request.
    const auto after_reset = s.update(0, 600, kInCarGauge);
    CHECK(after_reset.shift == 0);
    CHECK_FALSE(after_reset.park);
    CHECK_FALSE(after_reset.clutch);
    CHECK_FALSE(after_reset.gauge_prompt);
    // Fresh tap on the new controller shifts normally.
    CHECK(s.update(kX, 700, kInCarGauge).buttons == 0u);
    CHECK(s.update(0, 760, kInCarGauge).shift == 1);
}

TEST_CASE("ShiftInput temp_manual allows Stock-mode shift taps without capturing clutch or Park-hold") {
    ShiftInput s(kKeys);
    const ShiftContext stock_tm{true, true, false, false, false, false, true};
    // Tap shift-up -> emits +1 shift and suppresses shift_up during tap.
    CHECK(s.update(kKeys.up, 1000, stock_tm).buttons == 0u);
    CHECK(s.update(0, 1060, stock_tm).shift == 1);
    // Tap shift-down -> emits -1 shift.
    CHECK(s.update(kKeys.down, 1200, stock_tm).buttons == 0u);
    CHECK(s.update(0, 1260, stock_tm).shift == -1);
    // Clutch button still passes through to the game in Stock mode.
    const auto lb = s.update(kKeys.clutch, 1400, stock_tm);
    CHECK_FALSE(lb.clutch);
    CHECK(lb.buttons == kKeys.clutch);
    // Holding shift-down never triggers Park in Stock temp_manual mode.
    (void)s.update(kKeys.down, 2000, stock_tm);
    CHECK_FALSE(s.update(kKeys.down, 2000 + shift_timing::kParkHoldMs + 100, stock_tm).park);
}

TEST_CASE("hands_off + R3 mode switch toggles transmission mode and suppresses R3 while held") {
    ShiftKeys keys = kGaugeKeys;
    keys.mode_switch = button::kRS;
    ShiftInput s(keys);

    // R3 alone passes through to the game without toggling mode.
    const auto rs_alone = s.update(button::kRS, 100, kManual);
    CHECK_FALSE(rs_alone.toggled);
    CHECK(rs_alone.buttons == button::kRS);
    (void)s.update(0, 150, kManual);

    // Holding hands_off + pressing R3 in a car fires toggled once and hides R3 until released.
    const auto early = s.update(kDown, 200, kManual);
    CHECK_FALSE(early.toggled);
    CHECK_FALSE(early.mode_switch_prompt);
    const auto press = s.update(kDown | button::kRS, 220, kManual);
    CHECK(press.toggled);
    CHECK((press.buttons & button::kRS) == 0u);
    const auto held = s.update(kDown | button::kRS, 260, kManual);
    CHECK_FALSE(held.toggled);
    CHECK((held.buttons & button::kRS) == 0u);
    (void)s.update(kDown, 300, kManual);
    // Once the hands-off view opens, mode_switch_prompt shows even if gauge is off.
    CHECK(s.update(kDown, 200 + kOpen, kManual).mode_switch_prompt);

    // Pressing R3 while on foot or with phone open does not toggle and passes through.
    const ShiftContext phone{true, true, true, false, false, true};
    const auto in_phone = s.update(kDown | button::kRS, 350 + kOpen, phone);
    CHECK_FALSE(in_phone.toggled);
    CHECK_FALSE(in_phone.mode_switch_prompt);
    CHECK((in_phone.buttons & button::kRS) == button::kRS);

    // Without mode_switch configured, mode_switch_prompt never shows.
    ShiftInput disabled(kGaugeKeys);
    (void)disabled.update(kDown, 1000, kInCarGauge);
    const auto disabled_open = disabled.update(kDown, 1000 + kOpen, kInCarGauge);
    CHECK(disabled_open.gauge_prompt);
    CHECK_FALSE(disabled_open.mode_switch_prompt);
}

TEST_CASE("holding D-pad Up to talk to NPCs/passengers prioritizes dialogue face buttons over shifting") {
    ShiftInput s(kGaugeKeys);
    // Holding D-pad Up + pressing B or X passes both straight through with zero shift/park/gauge prompt.
    const auto talk_b = s.update(button::kUp | kB, 1000, kInCarGauge);
    CHECK(talk_b.buttons == (button::kUp | kB));
    CHECK(talk_b.shift == 0);
    CHECK_FALSE(talk_b.park);
    CHECK_FALSE(talk_b.gauge_prompt);
    CHECK_FALSE(talk_b.gauge_toggled);

    const auto talk_x = s.update(button::kUp | kX, 1100, kInCarGauge);
    CHECK(talk_x.buttons == (button::kUp | kX));
    CHECK(talk_x.shift == 0);

    // Quick tap of X within the 250 ms post-release grace after letting go of D-pad Up still yields to dialogue.
    CHECK(s.update(0, 1150, kInCarGauge).shift == 0);
    const auto grace_x = s.update(kX, 1200, kInCarGauge);
    CHECK(grace_x.buttons == kX);
    CHECK(grace_x.shift == 0);
    CHECK(s.update(0, 1240, kInCarGauge).shift == 0);

    // After the 250 ms post-release grace expires, normal shifting resumes immediately.
    const std::uint64_t after_grace = 1100 + shift_timing::kTalkGraceMs + 50;
    CHECK(s.update(kX, after_grace, kInCarGauge).buttons == 0u);
    CHECK(s.update(0, after_grace + 60, kInCarGauge).shift == 1);

    // Non-conflicting shoulder paddles (e.g. RB shift-up, X shift-down): X yields to dialogue while RB still shifts.
    ShiftInput mixed(ShiftKeys{button::kRB, kX, kLB, kDown, 0, false, 0});
    const auto mix_x = mixed.update(button::kUp | kX, 2000, kManual);
    CHECK(mix_x.buttons == (button::kUp | kX));
    CHECK(mix_x.shift == 0);
    CHECK(mixed.update(button::kUp, 2050, kManual).shift == 0);
    CHECK(mixed.update(button::kUp | button::kRB, 2100, kManual).buttons == button::kUp);
    CHECK(mixed.update(button::kUp, 2160, kManual).shift == 1);
}
