// The gauge's numbers, as pure functions: a rev counter in the style of
// Manual-6's larp-gauge (ported from extras/larp-gauge by jackonick,
// GPL-3.0-or-later). Drawing itself is in src/plugin/hud.cpp.
#pragma once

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

}  // namespace mt
