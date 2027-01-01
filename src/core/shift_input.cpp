#include "core/shift_input.hpp"

#include "core/pad.hpp"

namespace mt {

using namespace shift_timing;

void ShiftInput::update_shift_buttons(std::uint32_t buttons, std::uint64_t now, const ShiftContext& ctx,
                                      std::uint32_t yield_mask, ShiftOutput& out) {
    const std::array<std::uint32_t, 2> masks = {keys_.up, keys_.down};
    const std::array<bool, 2> yielded = {(masks[0] & yield_mask) != 0u, (masks[1] & yield_mask) != 0u};
    // Any shift button yielded to an active NPC dialogue prompt passes straight through to the
    // game without shifting, toggling mode, or triggering Park hold.
    for (std::size_t i = 0; i < 2; ++i) {
        if (yielded[i]) {
            state_[i] = {(buttons & masks[i]) ? Key::Passed : Key::Up, 0, 0};
        }
    }
    // Newly pressed: deciding.
    for (std::size_t i = 0; i < 2; ++i) {
        if (!yielded[i] && (buttons & masks[i]) && state_[i].key == Key::Up) {
            state_[i] = {Key::Deciding, now, state_[i].pulse_until};
        }
    }
    // Both deciding, close together: the switch.
    if (!yielded[0] && !yielded[1] && state_[0].key == Key::Deciding && state_[1].key == Key::Deciding) {
        const auto a = state_[0].since;
        const auto b = state_[1].since;
        if ((a > b ? a - b : b - a) <= kTogetherMs) {
            state_[0].key = state_[1].key = Key::Switch;
            out.toggled = true;
        }
    }
    // In manual mode or temporary manual override (unless bypassed while armed), shift buttons
    // belong exclusively to the gearbox so X/B never leak to the game (door hit, headlight modes, etc.).
    const bool suppress_shift = (ctx.manual || ctx.temp_manual) && !ctx.clutch_bypass;
    for (std::size_t i = 0; i < 2; ++i) {
        if (yielded[i]) continue;
        const std::int32_t dir = i == 0 ? 1 : -1;
        const bool down = (buttons & masks[i]) != 0;
        step_single_shift_button(state_[i], masks[i], dir, down, suppress_shift, now, out);
    }
}

void ShiftInput::step_single_shift_button(KeyState& s, std::uint32_t mask, std::int32_t dir, bool down,
                                          bool suppress_shift, std::uint64_t now, ShiftOutput& out) {
    if (down) {
        if (s.key == Key::Deciding && now - s.since >= kTogetherMs) {
            s.key = suppress_shift ? Key::Shift : Key::Passed;
        } else if (s.key == Key::Shift && !suppress_shift) {
            s.key = Key::Passed;
        }
    } else {
        if (s.key == Key::Deciding) {
            if (suppress_shift)
                out.shift += dir;
            else
                s.pulse_until = now + kPulseMs;
        } else if (s.key == Key::Shift && suppress_shift && now - s.since < kTapMs) {
            out.shift += dir;
        }
        s.key = Key::Up;
    }
    if (down && s.key != Key::Passed) out.buttons &= ~mask;
    if (s.pulse_until != 0) {
        if (now < s.pulse_until)
            out.buttons |= mask;
        else
            s.pulse_until = 0;
    }
}

void ShiftInput::reset() {
    state_ = {};
    hands_off_since_ = 0;
    hands_off_was_down_ = false;
    talk_grace_until_ = 0;
    gauge_was_down_ = false;
    gauge_ours_ = false;
    mode_switch_was_down_ = false;
    mode_switch_ours_ = false;
    down_hold_since_ = 0;
    down_hold_active_ = false;
    down_park_fired_ = false;
}

void ShiftInput::update_park_hold(std::uint32_t buttons, std::uint64_t now, const ShiftContext& ctx, ShiftOutput& out) {
    // Holding shift-down alone in manual mode for kParkHoldMs engages Park (P).
    const bool down_only = keys_.down != 0 && (buttons & keys_.down) != 0 &&
                           (keys_.up == 0 || (buttons & keys_.up) == 0) && state_[1].key != Key::Switch &&
                           state_[1].key != Key::Passed && ctx.manual && !ctx.clutch_bypass && !out.toggled;
    if (!down_only) {
        down_hold_active_ = false;
        down_park_fired_ = false;
        return;
    }
    if (!down_hold_active_) {
        down_hold_active_ = true;
        down_hold_since_ = now;
        down_park_fired_ = false;
    } else if (!down_park_fired_ && now >= down_hold_since_ && now - down_hold_since_ >= kParkHoldMs) {
        down_park_fired_ = true;
        out.park = true;
    }
}

void ShiftInput::update_gauge_prompt(std::uint32_t buttons, std::uint64_t now, bool hands_off, const ShiftContext& ctx,
                                     ShiftOutput& out) {
    // Hands-off in a car, once the game's view has opened: the gauge button
    // shows/hides the gauge (pressed there, not one already held), and that
    // press is never the game's.
    if (hands_off && !hands_off_was_down_) hands_off_since_ = now;
    hands_off_was_down_ = hands_off;
    const bool view_open = hands_off && now - hands_off_since_ >= kViewOpenMs;
    const bool gauge_down = keys_.gauge != 0 && (buttons & keys_.gauge) != 0;
    out.gauge_prompt =
        (keys_.gauge != 0 || keys_.gauge_elsewhere) && view_open && ctx.in_car && ctx.gauge && !ctx.phone_open;
    if (gauge_ours_) {
        gauge_ours_ = gauge_down;
    } else if (gauge_down && !gauge_was_down_ && out.gauge_prompt) {
        gauge_ours_ = true;
        out.gauge_toggled = true;
    }
    gauge_was_down_ = gauge_down;
    if (gauge_ours_) out.buttons &= ~keys_.gauge;

    const bool mode_down = keys_.mode_switch != 0 && (buttons & keys_.mode_switch) != 0;
    const bool mode_ready = keys_.mode_switch != 0 && hands_off && ctx.in_car && !ctx.phone_open;
    out.mode_switch_prompt = keys_.mode_switch != 0 && view_open && ctx.in_car && !ctx.phone_open;
    if (mode_switch_ours_) {
        mode_switch_ours_ = mode_down;
    } else if (mode_down && !mode_switch_was_down_ && mode_ready) {
        mode_switch_ours_ = true;
        out.toggled = true;
    }
    mode_switch_was_down_ = mode_down;
    if (mode_switch_ours_) out.buttons &= ~keys_.mode_switch;
}

ShiftOutput ShiftInput::update(std::uint32_t buttons, std::uint64_t now, const ShiftContext& ctx) {
    ShiftOutput out;
    out.buttons = buttons;
    const std::array<std::uint32_t, 2> masks = {keys_.up, keys_.down};
    const bool hands_off = keys_.hands_off != 0 && (buttons & keys_.hands_off) != 0;
    // Holding D-Pad Up in a vehicle opens NPC/passenger dialogue prompts (Greet A / Provoke X / etc.):
    // yield conflicting face buttons (A/B/X/Y) to the game with a short post-release grace so players
    // never accidentally shift gears when responding, while non-conflicting paddles (e.g. RB/LB) keep working.
    const bool dpad_up_free =
        (keys_.up & button::kUp) == 0u && (keys_.down & button::kUp) == 0u && (keys_.clutch & button::kUp) == 0u;
    const bool talk_raw = dpad_up_free && (buttons & button::kUp) != 0u;
    if (talk_raw) {
        talk_grace_until_ = now + kTalkGraceMs;
    }
    const bool talk_active = talk_raw || (talk_grace_until_ != 0u && now < talk_grace_until_);
    if (!talk_active) talk_grace_until_ = 0u;
    constexpr std::uint32_t kDialogueButtons = button::kA | button::kB | button::kX | button::kY;
    const std::uint32_t dialogue_yield = talk_active ? kDialogueButtons : 0u;

    if (!ctx.driving || hands_off || ctx.phone_open) {
        for (std::size_t i = 0; i < 2; ++i) {
            state_[i] = {(buttons & masks[i]) ? Key::Passed : Key::Up, 0, 0};
        }
        down_hold_active_ = false;
        down_park_fired_ = false;
    } else {
        update_shift_buttons(buttons, now, ctx, dialogue_yield, out);
        update_park_hold(buttons, now, ctx, out);
    }

    // In manual, in a car, the clutch button is the clutch's alone, held or not
    // (never intercepted in Real Auto, and bypassed while armed, holding hands-off, or phone open).
    const bool clutch_yielded = (keys_.clutch & dialogue_yield) != 0u;
    const bool ours = keys_.clutch != 0 && ctx.manual && ctx.clutch_active && ctx.in_car && !hands_off &&
                      !clutch_yielded && !ctx.clutch_bypass && !ctx.phone_open;
    out.clutch = ours && (buttons & keys_.clutch) != 0;
    if (ours) out.buttons &= ~keys_.clutch;

    update_gauge_prompt(buttons, now, hands_off, ctx, out);
    return out;
}

}  // namespace mt
