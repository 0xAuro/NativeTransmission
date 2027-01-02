// Shared pixel-accurate layout & viewport clamping for all 12 independent HUD components.
// Used identically by hud.cpp (live rendering), pause_menu.cpp (preview boxes),
// and pause_menu_logic.cpp (pixel steppers & Auto -> Custom initialization).
#pragma once

#include <algorithm>

#include "core/config.hpp"
#include "core/hud.hpp"

namespace mt {

struct HudRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

struct HudLayout {
    float unit = 0.0f;
    float ws = 1.35f;
    float s_core = 1.0f;
    float s_speed = 1.0f;
    float s_speed_unit = 1.0f;
    float s_shift_light = 1.0f;
    float s_pedals = 1.0f;
    float s_badges = 1.0f;
    float s_boost = 1.0f;
    float s_fuel = 1.0f;
    float s_sensors = 1.0f;
    float s_drift = 1.0f;
    float s_gforce = 1.0f;
    float s_drag = 1.0f;
    float s_gear_only = 1.0f;
    HudRect core{};
    HudRect speed{};
    HudRect speed_unit{};
    HudRect shift_light{};
    HudRect pedals{};
    HudRect badges{};
    HudRect telemetry_stack{};
    HudRect boost{};
    HudRect fuel{};
    HudRect sensors{};
    HudRect drift{};
    HudRect gforce{};
    HudRect drag{};
    HudRect gear_only{};
};

// Approximate in-game minimap safe-zone rectangle (normalized bottom-left radar bounds
// measured on 16:9 gameplay frames) drawn as a subtle wireframe guide during HUD previews
// so players can position elements cleanly without overlapping the radar.
inline HudRect compute_minimap_guide_rect(float vw, float vh) noexcept {
    const float safe_vw = std::max(640.0f, vw);
    const float safe_vh = std::max(360.0f, vh);
    return {0.016f * safe_vw, 0.818f * safe_vh, 0.157f * safe_vw, 0.155f * safe_vh};
}

inline float clamp_elem_scale(float v) {
    return v > 0.0f ? std::clamp(v, 0.50f, 2.50f) : 1.0f;
}

inline HudRect place_hud_rect(float vw, float vh, float custom_x_pct, float custom_y_pct, float auto_x, float auto_y,
                              float w, float h, float pad) {
    const bool custom = custom_x_pct >= 0.0f && custom_y_pct >= 0.0f;
    float x = custom ? (custom_x_pct * 0.01f * vw) : auto_x;
    float y = custom ? (custom_y_pct * 0.01f * vh) : auto_y;
    x = std::clamp(x, pad, std::max(pad, vw - w - pad));
    y = std::clamp(y, pad, std::max(pad, vh - h - pad));
    return {x, y, w, h};
}

struct ThemeCoreAspect {
    float w_mult = 1.0f;
    float h_mult = 1.0f;
};

// Exact rendered width/height multiplier of each HUD theme's core cluster so Auto pedals,
// speedometer, status badges, and telemetry stacks never clip into wide or compact designs.
inline constexpr ThemeCoreAspect hud_theme_core_aspect(HudTheme theme) noexcept {
    switch (theme) {
        case HudTheme::Minimal:
            return {0.92f, 0.44f};
        case HudTheme::Sport:
            return {1.10f, 0.78f};
        case HudTheme::Retro:
            return {1.16f, 0.76f};
        case HudTheme::Rally:
            return {1.12f, 0.68f};
        case HudTheme::Classic:
        case HudTheme::Modern:
        case HudTheme::Tach:
        case HudTheme::Cyber:
        case HudTheme::Horizon:
        case HudTheme::Ring:
        default:
            return {1.00f, 1.00f};
    }
}

inline HudLayout compute_hud_layout(float vw, float vh, const Config& cfg, bool vis_boost, bool vis_fuel,
                                    bool vis_sensors, bool vis_drift, bool vis_gforce, bool vis_drag,
                                    bool vis_speed = true, bool vis_pedals = true) {
    HudLayout out{};
    const float safe_vw = std::max(640.0f, vw);
    const float safe_vh = std::max(360.0f, vh);
    const GaugeBox box = gauge_box(safe_vw, safe_vh, cfg.hud_size, cfg.hud_x, cfg.hud_y);
    const float unit = std::max(1.0f, box.unit);
    const float ws = std::clamp(cfg.hud_widget_scale, 0.75f, 2.0f);
    out.unit = unit;
    out.ws = ws;
    out.s_core = clamp_elem_scale(cfg.hud_core_scale);
    out.s_speed = clamp_elem_scale(cfg.hud_speed_scale);
    out.s_speed_unit = clamp_elem_scale(cfg.hud_speed_unit_scale);
    out.s_shift_light = clamp_elem_scale(cfg.hud_shift_light_scale);
    out.s_pedals = clamp_elem_scale(cfg.hud_pedals_scale);
    out.s_badges = clamp_elem_scale(cfg.hud_badges_scale);
    out.s_boost = clamp_elem_scale(cfg.hud_boost_scale);
    out.s_fuel = clamp_elem_scale(cfg.hud_fuel_scale);
    out.s_sensors = clamp_elem_scale(cfg.hud_sensors_scale);
    out.s_drift = clamp_elem_scale(cfg.hud_drift_scale);
    out.s_gforce = clamp_elem_scale(cfg.hud_gforce_scale);
    out.s_drag = clamp_elem_scale(cfg.hud_drag_scale);
    out.s_gear_only = clamp_elem_scale(cfg.hud_gear_only_scale);

    // 1. Core RPM & Gear cluster (left edge = hud_x%, bottom edge = hud_y%, theme-aware aspect)
    const ThemeCoreAspect aspect = hud_theme_core_aspect(cfg.hud_theme);
    const float core_size = unit * out.s_core;
    const float core_w = core_size * aspect.w_mult;
    const float core_h = core_size * aspect.h_mult;
    const float core_x = std::clamp(box.left, 10.0f, std::max(10.0f, safe_vw - core_w - 10.0f));
    const float core_y = std::clamp(box.top + (unit - core_h), 10.0f, std::max(10.0f, safe_vh - core_h - 10.0f));
    out.core = {core_x, core_y, core_w, core_h};

    // 2. Speedometer digits (Auto: snug beside core; 0.50x width fits 3 digits like 288 cleanly
    //    without leaving a wide empty gap before the telemetry stack)
    const float spd_w = 0.50f * out.s_speed * unit;
    const float spd_h = 0.28f * out.s_speed * unit;
    const float spd_auto_x = core_x + core_w + 0.06f * unit;
    const float spd_auto_y = core_y + core_h - spd_h + 0.03f * unit;
    out.speed =
        place_hud_rect(safe_vw, safe_vh, cfg.hud_speed_x, cfg.hud_speed_y, spd_auto_x, spd_auto_y, spd_w, spd_h, 10.0f);

    // 3. Speed Unit label (Auto: left-aligned directly above Speedometer digits)
    const float su_w = 0.22f * out.s_speed_unit * unit;
    const float su_h = 0.07f * out.s_speed_unit * unit;
    out.speed_unit = place_hud_rect(safe_vw, safe_vh, cfg.hud_speed_unit_x, cfg.hud_speed_unit_y, out.speed.x,
                                    out.speed.y - su_h - 0.01f * unit, su_w, su_h, 10.0f);

    // 4. Shift Light & Launch LED bar (Auto: centered directly above core cluster)
    const float sl_w = 0.72f * out.s_shift_light * unit;
    const float sl_h = 0.048f * out.s_shift_light * unit;
    out.shift_light = place_hud_rect(safe_vw, safe_vh, cfg.hud_shift_light_x, cfg.hud_shift_light_y,
                                     core_x + (core_w - sl_w) * 0.5f, core_y - sl_h - 0.068f * unit, sl_w, sl_h, 10.0f);

    // 5. Live Pedal Bars (Auto: stacked above Speed Unit whenever vertical clearance exists;
    //    otherwise automatically moves cleanly to the right of Speedometer so 3-digit speeds
    //    and pedals never clip on Minimal, Rally, Sport, Retro, or large custom scales)
    const float ped_w = 0.21f * out.s_pedals * unit;
    const float ped_h = 0.36f * out.s_pedals * unit;
    const float spd_top_clearance = out.speed_unit.y - 0.03f * unit;
    const bool pedals_fits_above_speed = !vis_speed || ((core_y + 0.02f * unit + ped_h) <= spd_top_clearance);
    const float ped_auto_x =
        pedals_fits_above_speed ? (core_x + core_w + 0.06f * unit) : (out.speed.x + out.speed.w + 0.05f * unit);
    const float ped_auto_y = pedals_fits_above_speed ? (core_y + 0.02f * unit) : (core_y + core_h - ped_h);
    out.pedals = place_hud_rect(safe_vw, safe_vh, cfg.hud_pedals_x, cfg.hud_pedals_y, ped_auto_x, ped_auto_y, ped_w,
                                ped_h, 12.0f);

    // 5b. Status Badge Strip (Auto: mathematically centered directly underneath the active core cluster)
    const float bdg_w = 0.92f * out.s_badges * unit;
    const float bdg_h = 0.092f * out.s_badges * unit;
    out.badges = place_hud_rect(safe_vw, safe_vh, cfg.hud_badges_x, cfg.hud_badges_y, core_x + (core_w - bdg_w) * 0.5f,
                                core_y + core_h + 0.045f * unit, bdg_w, bdg_h, 8.0f);

    // Column 1 & Column 2 Telemetry Stack Auto-flow (smartly clears dial, pedals, and speedometer)
    const float gap_v = 0.044f * ws * unit;
    const float col_gap = 0.07f * ws * unit;
    const float stack_margin = 0.08f * unit;
    const float w_boost = 0.84f * ws * out.s_boost * unit;
    const float h_boost = 0.165f * ws * out.s_boost * unit;
    const float w_fuel = 0.84f * ws * out.s_fuel * unit;
    const float h_fuel = 0.165f * ws * out.s_fuel * unit;
    const float w_sensors = 0.84f * ws * out.s_sensors * unit;
    const float h_sensors = 0.42f * ws * out.s_sensors * unit;
    const float w_drift = 0.84f * ws * out.s_drift * unit;
    const float h_drift = 0.14f * ws * out.s_drift * unit;
    const float gr = 0.17f * ws * out.s_gforce * unit;
    const float gf_w = 2.0f * gr + 0.08f * ws * out.s_gforce * unit;
    const float gf_h = 2.0f * gr + 0.12f * ws * out.s_gforce * unit;
    const float drag_w = 0.90f * ws * out.s_drag * unit;
    const float drag_h = 0.36f * ws * out.s_drag * unit;

    const bool auto_boost = vis_boost && (cfg.hud_boost_x < 0.0f || cfg.hud_boost_y < 0.0f);
    const bool auto_fuel = vis_fuel && (cfg.hud_fuel_x < 0.0f || cfg.hud_fuel_y < 0.0f);
    const bool auto_sensors = vis_sensors && (cfg.hud_sensors_x < 0.0f || cfg.hud_sensors_y < 0.0f);
    const bool auto_drift = vis_drift && (cfg.hud_drift_x < 0.0f || cfg.hud_drift_y < 0.0f);
    const bool auto_gforce = vis_gforce && (cfg.hud_gforce_x < 0.0f || cfg.hud_gforce_y < 0.0f);
    const bool auto_drag = vis_drag && (cfg.hud_drag_x < 0.0f || cfg.hud_drag_y < 0.0f);

    float col1_h = 0.0f;
    float col1_w = 0.0f;
    auto add1 = [&](float w, float h) {
        col1_h += (col1_h > 0.0f ? gap_v : 0.0f) + h;
        col1_w = std::max(col1_w, w);
    };
    if (auto_boost) add1(w_boost, h_boost);
    if (auto_fuel) add1(w_fuel, h_fuel);
    if (auto_sensors) add1(w_sensors, h_sensors);
    if (auto_drift) add1(w_drift, h_drift);

    float col2_h = 0.0f;
    float col2_w = 0.0f;
    if (auto_gforce) {
        col2_h += gf_h;
        col2_w = std::max(col2_w, gf_w);
    }
    if (auto_drag) {
        col2_h += (col2_h > 0.0f ? gap_v : 0.0f) + drag_h;
        col2_w = std::max(col2_w, drag_w);
    }

    float cluster_left = core_x;
    float cluster_right = core_x + core_w;
    const float near_band = std::max(core_w, core_size) * 2.5f;
    const auto expand_cluster = [&](const HudRect& r) {
        if (r.w <= 0.0f || r.h <= 0.0f) return;
        if (r.x + r.w >= core_x - near_band && r.x <= core_x + core_w + near_band) {
            cluster_left = std::min(cluster_left, r.x);
            cluster_right = std::max(cluster_right, r.x + r.w);
        }
    };
    if (vis_pedals) expand_cluster(out.pedals);
    if (vis_speed) {
        expand_cluster(out.speed);
        expand_cluster(out.speed_unit);
    }

    const float pad = 16.0f;
    const float base_col1_w = std::max(col1_w, 0.84f * ws * unit);
    const float base_col2_w = std::max(col2_w, gf_w);
    const float total_stack_w =
        (col1_h > 0.0f && col2_h > 0.0f) ? (col1_w + col_gap + col2_w) : (col1_h > 0.0f ? base_col1_w : base_col2_w);
    const float total_stack_h = std::max({col1_h, col2_h, h_boost});

    const bool custom_tel = cfg.hud_telemetry_x >= 0.0f && cfg.hud_telemetry_y >= 0.0f;
    float stack_x = 0.0f;
    float stack_y = 0.0f;
    if (custom_tel) {
        stack_x = std::clamp(cfg.hud_telemetry_x * 0.01f * safe_vw, pad, std::max(pad, safe_vw - total_stack_w - pad));
        stack_y = std::clamp(cfg.hud_telemetry_y * 0.01f * safe_vh, pad, std::max(pad, safe_vh - total_stack_h - pad));
    } else {
        const float right_x = cluster_right + stack_margin;
        if (right_x + total_stack_w + pad <= safe_vw) {
            stack_x = std::clamp(right_x, pad, std::max(pad, safe_vw - total_stack_w - pad));
        } else {
            stack_x = std::clamp(cluster_left - stack_margin - total_stack_w, pad,
                                 std::max(pad, safe_vw - total_stack_w - pad));
        }
        // Bottom-anchor the telemetry stack cleanly to the core gauge baseline so toggling or
        // auto-hiding widgets (e.g. Boost on NA/EV cars) keeps Drag and the lower edge flush
        // with the dial and minimap instead of drooping below them.
        const float anchor_bottom = std::min(core_y + core_h + 0.02f * unit, safe_vh - pad);
        stack_y = std::clamp(anchor_bottom - total_stack_h, pad, std::max(pad, safe_vh - total_stack_h - pad));
    }
    out.telemetry_stack = {stack_x, stack_y, total_stack_w, total_stack_h};

    // Vertically center the shorter column parallel to the taller column so Column 1 and
    // Column 2 stay visually balanced regardless of which widgets are visible or auto-hidden.
    const float col1_x = std::clamp(stack_x, pad, std::max(pad, safe_vw - base_col1_w - pad));
    const float col1_offset_y = (col1_h > 0.0f && total_stack_h > col1_h) ? (total_stack_h - col1_h) * 0.5f : 0.0f;
    float cur_y = std::clamp(stack_y + col1_offset_y, pad, std::max(pad, safe_vh - std::max(col1_h, h_boost) - pad));

    out.boost =
        place_hud_rect(safe_vw, safe_vh, cfg.hud_boost_x, cfg.hud_boost_y, col1_x, cur_y, w_boost, h_boost, pad);
    if (auto_boost) cur_y += h_boost + gap_v;

    out.fuel = place_hud_rect(safe_vw, safe_vh, cfg.hud_fuel_x, cfg.hud_fuel_y, col1_x, cur_y, w_fuel, h_fuel, pad);
    if (auto_fuel) cur_y += h_fuel + gap_v;

    out.sensors = place_hud_rect(safe_vw, safe_vh, cfg.hud_sensors_x, cfg.hud_sensors_y, col1_x, cur_y, w_sensors,
                                 h_sensors, pad);
    if (auto_sensors) cur_y += h_sensors + gap_v;

    out.drift =
        place_hud_rect(safe_vw, safe_vh, cfg.hud_drift_x, cfg.hud_drift_y, col1_x, cur_y, w_drift, h_drift, pad);

    const float col2_auto_x = (col1_h > 0.0f) ? (col1_x + col1_w + col_gap) : col1_x;
    const float col2_x = std::clamp(col2_auto_x, pad, std::max(pad, safe_vw - base_col2_w - pad));
    const float col2_offset_y = (col2_h > 0.0f && total_stack_h > col2_h) ? (total_stack_h - col2_h) * 0.5f : 0.0f;
    float col2_y = std::clamp(stack_y + col2_offset_y, pad, std::max(pad, safe_vh - std::max(col2_h, gf_h) - pad));

    // Horizontally center G-Force and Drag within Column 2 so the circular globe sits
    // directly centered above the wider Drag Timer card instead of hugging its left edge.
    const float gf_auto_x = col2_x + std::max(0.0f, col2_w - gf_w) * 0.5f;
    const float drag_auto_x = col2_x + std::max(0.0f, col2_w - drag_w) * 0.5f;

    out.gforce =
        place_hud_rect(safe_vw, safe_vh, cfg.hud_gforce_x, cfg.hud_gforce_y, gf_auto_x, col2_y, gf_w, gf_h, pad);
    if (auto_gforce) col2_y += gf_h + gap_v;

    out.drag =
        place_hud_rect(safe_vw, safe_vh, cfg.hud_drag_x, cfg.hud_drag_y, drag_auto_x, col2_y, drag_w, drag_h, pad);

    // Minimal (Gear-Only) standalone gear ring (Auto: centered inside the core dial footprint).
    const float go_d = 0.22f * out.s_gear_only * unit;
    const float go_auto_x = core_x + (core_w - go_d) * 0.5f;
    const float go_auto_y = core_y + (core_h - go_d) * 0.5f;
    out.gear_only = place_hud_rect(safe_vw, safe_vh, cfg.hud_gear_only_x, cfg.hud_gear_only_y, go_auto_x, go_auto_y,
                                   go_d, go_d, 10.0f);

    return out;
}

// Combined bounding rectangle of the Core Gauge plus every HUD component that currently moves
// with it (i.e. remains in Auto mode rather than pinned to a Custom screen position).
inline HudRect core_group_bounds(const HudLayout& lay, const Config& cfg) {
    float min_x = lay.core.x;
    float min_y = lay.core.y;
    float max_x = lay.core.x + lay.core.w;
    float max_y = lay.core.y + lay.core.h;

    const auto include = [&](const HudRect& r) {
        if (r.w > 0.0f && r.h > 0.0f) {
            min_x = std::min(min_x, r.x);
            min_y = std::min(min_y, r.y);
            max_x = std::max(max_x, r.x + r.w);
            max_y = std::max(max_y, r.y + r.h);
        }
    };
    const auto is_auto = [](float x_pct, float y_pct) { return x_pct < 0.0f || y_pct < 0.0f; };

    const bool speed_auto = is_auto(cfg.hud_speed_x, cfg.hud_speed_y);
    if (speed_auto) include(lay.speed);
    // Speed Unit in Auto mode anchors to Speedometer, so it only moves with Core if Speedometer is also Auto.
    if (speed_auto && is_auto(cfg.hud_speed_unit_x, cfg.hud_speed_unit_y)) include(lay.speed_unit);
    if (is_auto(cfg.hud_shift_light_x, cfg.hud_shift_light_y)) include(lay.shift_light);
    if (is_auto(cfg.hud_pedals_x, cfg.hud_pedals_y)) include(lay.pedals);
    if (is_auto(cfg.hud_badges_x, cfg.hud_badges_y)) include(lay.badges);
    const bool tel_auto = is_auto(cfg.hud_telemetry_x, cfg.hud_telemetry_y);
    if (tel_auto && is_auto(cfg.hud_boost_x, cfg.hud_boost_y)) include(lay.boost);
    if (tel_auto && is_auto(cfg.hud_fuel_x, cfg.hud_fuel_y)) include(lay.fuel);
    if (tel_auto && is_auto(cfg.hud_sensors_x, cfg.hud_sensors_y)) include(lay.sensors);
    if (tel_auto && is_auto(cfg.hud_drift_x, cfg.hud_drift_y)) include(lay.drift);
    if (tel_auto && is_auto(cfg.hud_gforce_x, cfg.hud_gforce_y)) include(lay.gforce);
    if (tel_auto && is_auto(cfg.hud_drag_x, cfg.hud_drag_y)) include(lay.drag);

    return {min_x, min_y, std::max(0.0f, max_x - min_x), std::max(0.0f, max_y - min_y)};
}

// Per-theme telemetry widget styling tokens (shared across all 10 HUD designs so switching
// HUD Design transforms card chrome, bar geometry, shift LEDs, pedals, and G-force styling
// cohesively while each telemetry card keeps its own semantic accent color).
enum class CardChrome : std::uint8_t {
    Instrument = 0,  // Tach: dark housing + subtle top gloss rim + full border
    Classic = 1,     // Classic: warm translucent charcoal + subtle hairline divider
    Glass = 2,       // Modern / Horizon: hardware linear gradient glass + soft rim
    Frameless = 3,   // Minimal: ultra-light tint, no box border, bottom accent hairline
    TopStripe = 4,   // Sport: high-contrast carbon box + full-width top 2.5px semantic strip
    CrtBezel = 5,    // Retro: sharp CRT bezel + double inner outline + subtle scanlines
    TechRails = 6,   // Cyber: dark neon-navy + bright top & bottom horizontal rail hairlines
    HeaderBand = 7,  // Rally: matte dark co-driver box + tinted upper header band
    PillGlass = 8,   // Ring: rounded pill-glass capsule + razor-thin 1px rim
};

enum class BarStyle : std::uint8_t {
    SmoothTicked = 0,  // Tach: rounded pill bar with bright tip cap + 25/50/75% micro-ticks
    Solid = 1,         // Classic: clean flat-end solid bar
    Capsule = 2,       // Modern / Horizon: full-pill smooth capsule
    Hairline = 3,      // Minimal: ultra-thin 2.5px razor hairline bar
    Seg14 = 4,         // Sport: 14 high-density motorsport segments
    Seg10Block = 5,    // Retro: 10 chunky 80s VFD digital blocks
    Seg16Eq = 6,       // Cyber: 16 fine technical equalizer bars
    Seg8Rally = 7,     // Rally: 8 bold chunky rally stage blocks
    BeadSlider = 8,    // Ring: sleek thin track + glowing circular bead knob at fill tip
};

enum class LedStyle : std::uint8_t {
    RoundedRect = 0,    // Tach / Modern / Horizon: crisp rounded LEDs
    RoundBulb = 1,      // Classic / Ring: circular shift bulbs
    FramelessPip = 2,   // Minimal: floating LED pips without outer housing box
    MotorsportBar = 3,  // Sport / Cyber: sharp tight-gap lightbar
    SquareLamp = 4,     // Retro / Rally: chunky square shift lamps
};

enum class GForceStyle : std::uint8_t {
    PrecisionDial = 0,       // Tach / Modern / Horizon: concentric 1G/2G rings + vector trace
    AnalogRing = 1,          // Classic: clean analog circle + crosshair + origin ring
    FloatingRing = 2,        // Minimal / Ring: ultra-light frameless ring + vector trace
    MotorsportScope = 3,     // Sport / Cyber: outer circle + 45-deg compass ticks + vector trace
    SquareOscilloscope = 4,  // Retro: square CRT oscilloscope box + 3x3 phosphor grid + square pip
    RallyCompass = 5,        // Rally: rugged matte dial + bold N/S/E/W cardinal ticks + vector trace
};

struct WidgetThemeSpec {
    float bg_r = 0.03f;
    float bg_g = 0.035f;
    float bg_b = 0.055f;
    float bg_a = 0.72f;
    float border_alpha = 0.28f;
    float border_w = 1.2f;
    float radius = 5.0f;
    CardChrome chrome = CardChrome::Classic;
    BarStyle bar = BarStyle::Solid;
    LedStyle led = LedStyle::RoundedRect;
    GForceStyle gforce = GForceStyle::PrecisionDial;
    bool segmented_pedals = false;
    bool gradient_horizontal = false;
};

inline constexpr WidgetThemeSpec widget_theme_spec(HudTheme theme) noexcept {
    switch (theme) {
        case HudTheme::Tach:
            return {0.020f,
                    0.025f,
                    0.038f,
                    0.85f,
                    0.38f,
                    1.30f,
                    6.0f,
                    CardChrome::Instrument,
                    BarStyle::SmoothTicked,
                    LedStyle::RoundedRect,
                    GForceStyle::PrecisionDial,
                    false,
                    false};
        case HudTheme::Modern:
            return {0.030f,
                    0.042f,
                    0.068f,
                    0.76f,
                    0.30f,
                    1.15f,
                    8.0f,
                    CardChrome::Glass,
                    BarStyle::Capsule,
                    LedStyle::RoundedRect,
                    GForceStyle::PrecisionDial,
                    false,
                    false};
        case HudTheme::Minimal:
            return {0.015f,
                    0.020f,
                    0.030f,
                    0.22f,
                    0.00f,
                    0.00f,
                    3.0f,
                    CardChrome::Frameless,
                    BarStyle::Hairline,
                    LedStyle::FramelessPip,
                    GForceStyle::FloatingRing,
                    false,
                    false};
        case HudTheme::Sport:
            return {0.028f,
                    0.032f,
                    0.046f,
                    0.88f,
                    0.36f,
                    1.25f,
                    4.0f,
                    CardChrome::TopStripe,
                    BarStyle::Seg14,
                    LedStyle::MotorsportBar,
                    GForceStyle::MotorsportScope,
                    true,
                    false};
        case HudTheme::Retro:
            return {0.024f,
                    0.018f,
                    0.046f,
                    0.88f,
                    0.56f,
                    1.40f,
                    2.0f,
                    CardChrome::CrtBezel,
                    BarStyle::Seg10Block,
                    LedStyle::SquareLamp,
                    GForceStyle::SquareOscilloscope,
                    true,
                    false};
        case HudTheme::Cyber:
            return {0.012f,
                    0.026f,
                    0.048f,
                    0.78f,
                    0.34f,
                    1.15f,
                    2.5f,
                    CardChrome::TechRails,
                    BarStyle::Seg16Eq,
                    LedStyle::MotorsportBar,
                    GForceStyle::MotorsportScope,
                    true,
                    false};
        case HudTheme::Horizon:
            return {0.022f,
                    0.028f,
                    0.046f,
                    0.62f,
                    0.28f,
                    1.10f,
                    7.0f,
                    CardChrome::Glass,
                    BarStyle::Capsule,
                    LedStyle::RoundedRect,
                    GForceStyle::PrecisionDial,
                    false,
                    true};
        case HudTheme::Rally:
            return {0.026f,
                    0.030f,
                    0.040f,
                    0.90f,
                    0.42f,
                    1.35f,
                    3.0f,
                    CardChrome::HeaderBand,
                    BarStyle::Seg8Rally,
                    LedStyle::SquareLamp,
                    GForceStyle::RallyCompass,
                    true,
                    false};
        case HudTheme::Ring:
            return {0.012f,
                    0.018f,
                    0.028f,
                    0.50f,
                    0.30f,
                    1.00f,
                    10.0f,
                    CardChrome::PillGlass,
                    BarStyle::BeadSlider,
                    LedStyle::RoundBulb,
                    GForceStyle::FloatingRing,
                    false,
                    false};
        case HudTheme::Classic:
        default:
            return {0.035f,
                    0.035f,
                    0.050f,
                    0.68f,
                    0.26f,
                    1.15f,
                    5.0f,
                    CardChrome::Classic,
                    BarStyle::Solid,
                    LedStyle::RoundBulb,
                    GForceStyle::AnalogRing,
                    false,
                    false};
    }
}

}  // namespace mt
