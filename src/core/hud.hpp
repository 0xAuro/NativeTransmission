// The gauge's numbers, as pure functions: a rev counter in the style of
// Manual-6's larp-gauge (ported from extras/larp-gauge by jackonick,
// GPL-3.0-or-later). Drawing itself is in src/plugin/hud.cpp.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace mt {

// The gearbox update gives engine speeds in rad/s.
inline constexpr float kRadPerSecToRpm = 9.5492966f;

// The dial sweeps 255 degrees clockwise from 135 degrees left of straight up.
inline constexpr float kDialStartDeg = -135.0f;
inline constexpr float kDialSweepDeg = 255.0f;

// The red zone starts at this share of the limiter.
inline constexpr float kRedZoneShare = 0.88f;

struct DialScale {
    std::int32_t top_k = 7;  // the dial's top, thousands of rpm (numerals 0..top_k)
    float red_from = 0.75f;  // the red zone's start, as a share of the dial's top
};

// The dial for a limiter: its top is the limiter plus 500 rpm, up to the next
// thousand (6,000 -> 7, 7,200 -> 8), 3 to 12; the red zone starts at 88% of
// the limiter (0.3 to 1 of the dial).
DialScale dial_scale(float limiter_rpm);

// Where a share of the dial's top points: degrees clockwise from straight up.
// A little under 0 and over 1 still show (-0.02 to 1.04), as larp-gauge.
float dial_angle_deg(float share);

// The gauge's box (larp-gauge's 1.22 x 1.08 dials) on a vw x vh screen, in
// pixels: the dial is `size` px on a 1080p screen, scaled with the height; the
// box's left edge at `x_pct` % of the width, its bottom edge at `y_pct` % of
// the height, moved back onto the screen if it would leave it.
inline constexpr float kGaugeBoxW = 1.22f;
inline constexpr float kGaugeBoxH = 1.08f;
struct GaugeBox {
    float left = 0.0f, top = 0.0f;
    float unit = 0.0f;  // the dial's size, px
};
GaugeBox gauge_box(float vw, float vh, float size, float x_pct, float y_pct);

// The gauge button's prompt in the game's hold-DPAD-DOWN view: one more row
// above the game's right-aligned column (CINEMATIC, MARKERS, CAMERA), in its
// sizes as measured on a 4K capture, in 1080p pixels.
inline constexpr float kPromptPitch = 51.5f;   // row to row
inline constexpr float kPromptCircle = 28.0f;  // a button's circle
inline constexpr float kPromptCaps = 19.0f;    // capital letters
inline constexpr float kPromptGap = 13.0f;     // text to circle
struct PromptRow {
    float right = 0.0f;   // the circle's right edge, px
    float centre = 0.0f;  // the row's centre, px
    float px = 0.0f;      // one 1080p pixel, px (0: nothing to draw)
};
// Our row on a vw x vh screen: the column's right edge at `x_pct` % of the
// width, one row above the game's top row, whose centre is `y_pct` % down;
// kept on the screen.
PromptRow prompt_row(float vw, float vh, float x_pct, float y_pct);

// One step of easing a shown value toward its reading: exponential, `rate`
// per second (larp-gauge: 18 for the needle, 10 for the speed).
float ease_toward(float shown, float target, float dt_seconds, float rate);

// Driver gear code for Park (P) in manual mode.
inline constexpr std::int32_t kDriverGearPark = -2;

// The label for a driver gear (-2 park, -1 reverse, 0 neutral, 1.. forward):
// "P", "R", "N", "1".."20"; "?" for anything else.
std::string_view gear_label(std::int32_t driver_gear);

struct HudRgb {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
};

// Maps a curated HUD color preset index (0=Pink, 1=White, 2=Cyan, 3=Red, 4=Amber,
// 5=Green, 6=Blue, 7=Purple) to normalized sRGB floats.
inline constexpr HudRgb hud_color_rgb(std::uint8_t preset) noexcept {
    switch (preset) {
        case 0u:
            return {0.933f, 0.467f, 0.659f};  // Pink
        case 1u:
            return {0.960f, 0.960f, 0.960f};  // White
        case 2u:
            return {0.250f, 0.840f, 0.960f};  // Cyan
        case 3u:
            return {0.950f, 0.180f, 0.200f};  // Red
        case 4u:
            return {1.000f, 0.620f, 0.140f};  // Amber
        case 5u:
            return {0.160f, 0.860f, 0.500f};  // Green
        case 6u:
            return {0.260f, 0.620f, 1.000f};  // Blue
        case 7u:
            return {0.720f, 0.420f, 0.980f};  // Purple
        default:
            return {0.933f, 0.467f, 0.659f};
    }
}

// Maps a status-badge color preset (0=MatchAccent, 1=Pink, 2=White, 3=Cyan, 4=Amber,
// 5=Red, 6=Green) to normalized sRGB floats.
inline constexpr HudRgb hud_badge_rgb(std::uint8_t badge_preset, std::uint8_t accent_preset) noexcept {
    switch (badge_preset) {
        case 0u:
            return hud_color_rgb(accent_preset);
        case 1u:
            return hud_color_rgb(0u);  // Pink
        case 2u:
            return hud_color_rgb(1u);  // White
        case 3u:
            return hud_color_rgb(2u);  // Cyan
        case 4u:
            return hud_color_rgb(4u);  // Amber
        case 5u:
            return hud_color_rgb(3u);  // Red
        case 6u:
            return hud_color_rgb(5u);  // Green
        default:
            return hud_color_rgb(accent_preset);
    }
}

// Relative font file under VISE scripts/ for each HudFontPreset (0=Classic, 1=Modern,
// 2=Digital, 3=Bold, 4=Custom user-supplied gauge.ttf).
inline constexpr std::string_view hud_font_relative_path(std::uint8_t font_preset) noexcept {
    switch (font_preset) {
        case 1u:
            return "NativeTransmission/font_modern.ttf";
        case 2u:
            return "NativeTransmission/font_digital.ttf";
        case 3u:
            return "NativeTransmission/font_bold.ttf";
        case 0u:
        case 4u:
        default:
            return "NativeTransmission/gauge.ttf";
    }
}

struct ShiftLightState {
    int lit_count = 0;      // 0..8 LEDs lit (0..3 green, 4..5 amber, 6..7 red)
    bool flashing = false;  // true at/past optimal shift point or on limiter
    bool flash_on = false;  // strobe phase (~7.7 Hz) for peripheral-vision red flash
};

// Evaluates the 8-LED shift light bar across the full engine RPM range from idle to
// the car/gear-aware optimal shift window (pre_start_rpm -> shift_start_rpm -> optimal_rpm):
//   - Green (LEDs 1..4): LED 1 lights as soon as the engine runs (even at idle) and
//     progressively fills LEDs 2..4 through the lower and mid rev range up to yellow onset
//   - Amber (LEDs 5..6): approaching shift window (yellow_lo .. pre_start_rpm)
//   - Red   (LEDs 7..8): immediate shift prep (pre_start_rpm .. shift_start_rpm)
//   - Flash (all 8 red): strobes at ~7.7 Hz preemptively at rpm >= shift_start_rpm
//     (matching the right-trigger haptic shift-now cue 1:1) or on limiter_cutting.
//     In top gear (no next gear), flashes only on actual rev-limiter bounce.
inline ShiftLightState evaluate_shift_light(float rpm, float top_rpm, float pre_start_rpm, float shift_start_rpm,
                                            float optimal_rpm, bool limiter_cutting, std::uint64_t now_ms,
                                            bool in_top_gear = false) noexcept {
    ShiftLightState out{};
    if (!(top_rpm > 100.0f) || !(rpm > 0.0f)) return out;
    const float ceil_rpm = (optimal_rpm > top_rpm) ? optimal_rpm : top_rpm;
    const bool valid_win = (!in_top_gear && optimal_rpm > 100.0f && shift_start_rpm > 0.0f && pre_start_rpm > 0.0f &&
                            pre_start_rpm <= shift_start_rpm && shift_start_rpm <= optimal_rpm);
    const float pre = valid_win ? pre_start_rpm : (ceil_rpm * 0.86f);
    const float shift = valid_win ? shift_start_rpm : (ceil_rpm * 0.94f);
    const float flash_at = in_top_gear ? (ceil_rpm * 1.005f) : shift;

    if (limiter_cutting || rpm >= flash_at) {
        out.lit_count = 8;
        out.flashing = true;
        out.flash_on = ((now_ms / 65u) % 2u) == 0u;
        return out;
    }

    const float red1 = std::min(pre, shift * 0.985f);
    const float yellow_lo = std::clamp(std::min(red1 * 0.88f, ceil_rpm * 0.76f), ceil_rpm * 0.50f, red1 * 0.95f);
    const float green_lo = 100.0f;
    const float green_span = std::max(1.0f, yellow_lo - green_lo);
    const float thresholds[8] = {
        green_lo,
        green_lo + green_span * 0.28f,
        green_lo + green_span * 0.54f,
        green_lo + green_span * 0.78f,
        yellow_lo,
        yellow_lo + (red1 - yellow_lo) * 0.50f,
        red1,
        red1 + (flash_at - red1) * 0.50f,
    };
    int lit = 0;
    for (int i = 0; i < 8; ++i) {
        if (rpm >= thresholds[i]) lit = i + 1;
    }
    out.lit_count = lit;
    return out;
}

}  // namespace mt
