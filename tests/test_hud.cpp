#include <doctest/doctest.h>

#include <limits>

#include "core/hud.hpp"
#include "core/hud_layout.hpp"
#include "core/telemetry_export.hpp"
#include "core/telemetry_logic.hpp"

using namespace mt;

TEST_CASE("gear labels: P, R, N, forward gears, ? for nonsense") {
    CHECK(gear_label(kDriverGearPark) == "P");
    CHECK(gear_label(-1) == "R");
    CHECK(gear_label(0) == "N");
    CHECK(gear_label(1) == "1");
    CHECK(gear_label(6) == "6");
    CHECK(gear_label(20) == "20");
    CHECK(gear_label(21) == "?");
    CHECK(gear_label(-3) == "?");
}

TEST_CASE("the dial's top gives 12% (min +500 RPM) headroom up to the next thousand") {
    CHECK(dial_scale(6000.0f).top_k == 7);
    CHECK(dial_scale(7200.0f).top_k == 9);
    CHECK(dial_scale(6500.0f).top_k == 8);
    CHECK(dial_scale(8500.0f).top_k == 10);   // high-revving supercar matches 10k dash
    CHECK(dial_scale(1000.0f).top_k == 3);    // at least 3
    CHECK(dial_scale(20000.0f).top_k == 12);  // at most 12
    CHECK(dial_scale(6000.0f).red_from == doctest::Approx(6000.0f * 0.88f / 7000.0f));
    CHECK(dial_scale(20000.0f).red_from == doctest::Approx(1.0f));
}

TEST_CASE("the dial survives nonsense limiters") {
    const DialScale d{};
    CHECK(dial_scale(0.0f).top_k == d.top_k);
    CHECK(dial_scale(-5.0f).top_k == d.top_k);
    CHECK(dial_scale(std::numeric_limits<float>::quiet_NaN()).top_k == d.top_k);
}

TEST_CASE("dial angles: 255 degrees clockwise from -135, a little past either end") {
    CHECK(dial_angle_deg(0.0f) == doctest::Approx(-135.0f));
    CHECK(dial_angle_deg(1.0f) == doctest::Approx(120.0f));
    CHECK(dial_angle_deg(0.5f) == doctest::Approx(-7.5f));
    CHECK(dial_angle_deg(-1.0f) == doctest::Approx(-135.0f - 255.0f * 0.02f));
    CHECK(dial_angle_deg(5.0f) == doctest::Approx(-135.0f + 255.0f * 1.04f));
    CHECK(dial_angle_deg(std::numeric_limits<float>::quiet_NaN()) == doctest::Approx(-135.0f));
}

TEST_CASE("the gauge box: size scales with height, placed by left and bottom edge") {
    const GaugeBox b = gauge_box(1920.0f, 1080.0f, 150.0f, 18.5f, 96.5f);
    CHECK(b.unit == doctest::Approx(150.0f));
    CHECK(b.left == doctest::Approx(0.185f * 1920.0f));
    CHECK(b.top == doctest::Approx(0.965f * 1080.0f - 1.08f * 150.0f));
    const GaugeBox k = gauge_box(3840.0f, 2160.0f, 150.0f, 18.5f, 96.5f);
    CHECK(k.unit == doctest::Approx(300.0f));
    CHECK(k.left == doctest::Approx(2.0f * b.left));
}

TEST_CASE("the gauge box stays on the screen") {
    const GaugeBox r = gauge_box(1920.0f, 1080.0f, 150.0f, 100.0f, 100.0f);
    CHECK(r.left == doctest::Approx(1920.0f - 1.22f * 150.0f));
    CHECK(r.top == doctest::Approx(1080.0f - 1.08f * 150.0f));
    const GaugeBox t = gauge_box(1920.0f, 1080.0f, 150.0f, 0.0f, 0.0f);
    CHECK(t.left == 0.0f);
    CHECK(t.top == 0.0f);
    CHECK(gauge_box(0.0f, 1080.0f, 150.0f, 10.0f, 90.0f).unit == 0.0f);
}

TEST_CASE("easing moves toward the reading, jumps after a long gap or from nonsense") {
    const float half = ease_toward(0.0f, 100.0f, 0.016f, 18.0f);
    CHECK(half > 0.0f);
    CHECK(half < 100.0f);
    CHECK(ease_toward(0.0f, 100.0f, 0.5f, 18.0f) == doctest::Approx(100.0f).epsilon(0.001));
    CHECK(ease_toward(0.0f, 100.0f, 2.0f, 18.0f) == 100.0f);
    CHECK(ease_toward(std::numeric_limits<float>::quiet_NaN(), 100.0f, 0.016f, 18.0f) == 100.0f);
    CHECK(ease_toward(40.0f, std::numeric_limits<float>::infinity(), 0.016f, 18.0f) == 40.0f);
    CHECK(ease_toward(40.0f, 100.0f, 0.0f, 18.0f) == 40.0f);
}

TEST_CASE("the gauge prompt sits one row above the game's top row, scaled with the height") {
    const PromptRow r = prompt_row(1920.0f, 1080.0f, 98.0f, 50.0f);
    CHECK(r.px == doctest::Approx(1.0f));
    CHECK(r.right == doctest::Approx(1881.6f));
    CHECK(r.centre == doctest::Approx(540.0f - kPromptPitch));
    const PromptRow k = prompt_row(3840.0f, 2160.0f, 98.0f, 50.0f);
    CHECK(k.px == doctest::Approx(2.0f));
    CHECK(k.centre == doctest::Approx(1080.0f - 2.0f * kPromptPitch));
}

TEST_CASE("the gauge prompt stays on the screen") {
    const PromptRow r = prompt_row(1920.0f, 1080.0f, 0.0f, 0.0f);
    CHECK(r.right == doctest::Approx(kPromptCircle));
    CHECK(r.centre == doctest::Approx(kPromptCircle * 0.5f));
    CHECK(prompt_row(0.0f, 1080.0f, 50.0f, 50.0f).px == 0.0f);
}

TEST_CASE("hud_layout keeps all 11 components inside viewport at large widget scales") {
    Config cfg;
    cfg.hud_widget_scale = 2.0f;
    const HudLayout lay = compute_hud_layout(1920.0f, 1080.0f, cfg, true, true, true, true, true, true);
    const HudRect all[] = {lay.core,  lay.speed, lay.speed_unit, lay.shift_light, lay.pedals, lay.badges,
                           lay.boost, lay.fuel,  lay.sensors,    lay.drift,       lay.gforce, lay.drag};
    for (const HudRect& r : all) {
        CHECK(r.x >= 0.0f);
        CHECK(r.y >= 0.0f);
        CHECK(r.x + r.w <= 1920.0f + 0.01f);
        CHECK(r.y + r.h <= 1080.0f + 0.01f);
    }
}

TEST_CASE("hud_layout honors custom per-component placement and clamps out-of-bounds values") {
    Config cfg;
    cfg.hud_speed_x = 50.0f;
    cfg.hud_speed_y = 20.0f;
    cfg.hud_boost_x = 120.0f;  // intentionally beyond right edge
    cfg.hud_boost_y = 120.0f;  // intentionally beyond bottom edge
    const HudLayout lay = compute_hud_layout(1920.0f, 1080.0f, cfg, true, false, false, false, false, false);
    CHECK(lay.speed.x == doctest::Approx(960.0f));
    CHECK(lay.speed.y == doctest::Approx(216.0f));
    CHECK(lay.boost.x + lay.boost.w <= 1920.0f - 15.9f);
    CHECK(lay.boost.y + lay.boost.h <= 1080.0f - 15.9f);
}

TEST_CASE("core_group_bounds encloses all 11 components when all are Auto") {
    Config cfg;
    const HudLayout lay = compute_hud_layout(1920.0f, 1080.0f, cfg, true, true, true, true, true, true);
    const HudRect bounds = core_group_bounds(lay, cfg);
    const HudRect all[] = {lay.core,  lay.speed, lay.speed_unit, lay.shift_light, lay.pedals, lay.badges,
                           lay.boost, lay.fuel,  lay.sensors,    lay.drift,       lay.gforce, lay.drag};
    float expected_min_x = lay.core.x;
    float expected_min_y = lay.core.y;
    float expected_max_x = lay.core.x + lay.core.w;
    float expected_max_y = lay.core.y + lay.core.h;
    for (const HudRect& r : all) {
        expected_min_x = std::min(expected_min_x, r.x);
        expected_min_y = std::min(expected_min_y, r.y);
        expected_max_x = std::max(expected_max_x, r.x + r.w);
        expected_max_y = std::max(expected_max_y, r.y + r.h);
    }
    CHECK(bounds.x == doctest::Approx(expected_min_x));
    CHECK(bounds.y == doctest::Approx(expected_min_y));
    CHECK(bounds.x + bounds.w == doctest::Approx(expected_max_x));
    CHECK(bounds.y + bounds.h == doctest::Approx(expected_max_y));
    CHECK(bounds.w > lay.core.w);
    CHECK(bounds.h > lay.core.h);
}

TEST_CASE("core_group_bounds excludes components pinned to Custom positions") {
    Config cfg;
    // Pin Speedometer (and therefore Auto Speed Unit) and Drag Timer to top-left corner far from Core.
    cfg.hud_speed_x = 1.0f;
    cfg.hud_speed_y = 1.0f;
    cfg.hud_drag_x = 2.0f;
    cfg.hud_drag_y = 2.0f;
    const HudLayout lay = compute_hud_layout(1920.0f, 1080.0f, cfg, true, true, true, true, true, true);
    const HudRect bounds = core_group_bounds(lay, cfg);
    // Core is near bottom-right, so bounds must not stretch to top-left where Speed/Drag are pinned.
    CHECK(bounds.x > lay.speed.x + lay.speed.w);
    CHECK(bounds.y > lay.drag.y + lay.drag.h);
    CHECK(bounds.x <= lay.core.x + 0.01f);
    CHECK(bounds.y <= lay.shift_light.y + 0.01f);
}

TEST_CASE("hud_layout scales each HUD element independently without altering others") {
    Config base_cfg;
    const HudLayout base = compute_hud_layout(1920.0f, 1080.0f, base_cfg, true, true, true, true, true, true);

    Config scaled_cfg;
    scaled_cfg.hud_speed_scale = 2.0f;
    scaled_cfg.hud_core_scale = 0.75f;
    scaled_cfg.hud_drag_scale = 1.5f;
    const HudLayout scaled = compute_hud_layout(1920.0f, 1080.0f, scaled_cfg, true, true, true, true, true, true);

    CHECK(scaled.speed.w == doctest::Approx(base.speed.w * 2.0f));
    CHECK(scaled.speed.h == doctest::Approx(base.speed.h * 2.0f));
    CHECK(scaled.core.w == doctest::Approx(base.core.w * 0.75f));
    CHECK(scaled.core.h == doctest::Approx(base.core.h * 0.75f));
    CHECK(scaled.drag.w == doctest::Approx(base.drag.w * 1.5f));
    CHECK(scaled.drag.h == doctest::Approx(base.drag.h * 1.5f));
    // Unchanged elements keep their exact base dimensions.
    CHECK(scaled.boost.w == doctest::Approx(base.boost.w));
    CHECK(scaled.boost.h == doctest::Approx(base.boost.h));
    CHECK(scaled.pedals.w == doctest::Approx(base.pedals.w));
    CHECK(scaled.pedals.h == doctest::Approx(base.pedals.h));
}

TEST_CASE("hud_layout scales and places status badge strip independently") {
    Config base_cfg;
    const HudLayout base = compute_hud_layout(1920.0f, 1080.0f, base_cfg, true, true, true, true, true, true);
    CHECK(base.badges.w > 0.0f);
    CHECK(base.badges.h > 0.0f);

    Config custom_cfg;
    custom_cfg.hud_badges_x = 50.0f;
    custom_cfg.hud_badges_y = 20.0f;
    custom_cfg.hud_badges_scale = 2.4f;  // 2x default 1.20
    const HudLayout custom = compute_hud_layout(1920.0f, 1080.0f, custom_cfg, true, true, true, true, true, true);
    CHECK(custom.badges.w == doctest::Approx(base.badges.w * 2.0f));
    CHECK(custom.badges.h == doctest::Approx(base.badges.h * 2.0f));
    CHECK(custom.badges.x == doctest::Approx(960.0f));
    CHECK(custom.badges.y == doctest::Approx(216.0f));

    // Smart auto-flow: moving Speedometer right pushes both telemetry columns evenly to the right.
    Config shifted_spd;
    shifted_spd.hud_speed_x = 32.0f;
    shifted_spd.hud_speed_y = 92.2f;
    const HudLayout pushed = compute_hud_layout(1920.0f, 1080.0f, shifted_spd, true, true, true, true, true, true);
    CHECK(pushed.boost.x > pushed.speed.x + pushed.speed.w);
    CHECK(pushed.gforce.x > pushed.boost.x + pushed.boost.w);
    CHECK(pushed.boost.x > base.boost.x);
    CHECK(pushed.gforce.x - pushed.boost.x == doctest::Approx(base.gforce.x - base.boost.x));

    // Collective Telemetry Stack custom X/Y moves all Auto telemetry widgets together without breaking stacking.
    Config tel_cfg;
    tel_cfg.hud_telemetry_x = 55.0f;
    tel_cfg.hud_telemetry_y = 40.0f;
    const HudLayout tel = compute_hud_layout(1920.0f, 1080.0f, tel_cfg, true, true, true, true, true, true);
    CHECK(tel.boost.x == doctest::Approx(1920.0f * 0.55f));
    CHECK(tel.telemetry_stack.y == doctest::Approx(1080.0f * 0.40f));
    CHECK(std::min(tel.boost.y, tel.gforce.y) == doctest::Approx(1080.0f * 0.40f));
    CHECK(tel.fuel.x == doctest::Approx(tel.boost.x));
    CHECK(tel.fuel.y > tel.boost.y + tel.boost.h);
    CHECK(tel.gforce.x > tel.boost.x + tel.boost.w);
    // Column 2 (G-Force + Drag) is vertically centered parallel to Column 1, and G-Force centers horizontally over
    // Drag.
    const float col1_mid = (tel.boost.y + (tel.drift.y + tel.drift.h)) * 0.5f;
    const float col2_mid = (tel.gforce.y + (tel.drag.y + tel.drag.h)) * 0.5f;
    CHECK(col2_mid == doctest::Approx(col1_mid));
    CHECK(tel.gforce.x + tel.gforce.w * 0.5f == doctest::Approx(tel.drag.x + tel.drag.w * 0.5f));

    // Auto-hidden Boost (NA car): Column 1 shrinks cleanly while Column 2 stays vertically balanced
    // and bottom-anchored flush with the core dial baseline (Drag never droops below the dial).
    const HudLayout na_lay = compute_hud_layout(1920.0f, 1080.0f, base_cfg, false, true, true, true, true, true);
    const float na_col1_mid = (na_lay.fuel.y + (na_lay.drift.y + na_lay.drift.h)) * 0.5f;
    const float na_col2_mid = (na_lay.gforce.y + (na_lay.drag.y + na_lay.drag.h)) * 0.5f;
    CHECK(na_col1_mid == doctest::Approx(na_col2_mid));
    CHECK(na_lay.gforce.x + na_lay.gforce.w * 0.5f == doctest::Approx(na_lay.drag.x + na_lay.drag.w * 0.5f));
    CHECK(na_lay.drag.y + na_lay.drag.h <= na_lay.core.y + na_lay.core.h + 0.03f * na_lay.unit);

    // Wide themes (Retro, Sport, Rally) expand core bounds and push Pedals, Speed, and Telemetry with zero overlap,
    // while Status Badges remain mathematically centered on the active gauge.
    Config retro_cfg;
    retro_cfg.hud_theme = HudTheme::Retro;
    const HudLayout retro = compute_hud_layout(1920.0f, 1080.0f, retro_cfg, true, true, true, true, true, true);
    CHECK(retro.core.w > base.core.w);
    CHECK(retro.pedals.x > retro.core.x + retro.core.w);
    CHECK(retro.speed.x > retro.core.x + retro.core.w);
    CHECK(retro.boost.x > retro.speed.x + retro.speed.w);
    CHECK(retro.badges.x + retro.badges.w * 0.5f == doctest::Approx(retro.core.x + retro.core.w * 0.5f));
    CHECK(retro.badges.y > retro.core.y + retro.core.h);

    // Short themes (Minimal, Rally, Sport, Retro) place Pedals cleanly to the right of 3-digit Speedometer
    // whenever Pedals would collide vertically with Speed Unit; hiding Pedals/Speed compacts Telemetry inward.
    Config min_cfg;
    min_cfg.hud_theme = HudTheme::Minimal;
    const HudLayout minimal = compute_hud_layout(1920.0f, 1080.0f, min_cfg, true, true, true, true, true, true);
    CHECK(minimal.speed.x > minimal.core.x + minimal.core.w);
    CHECK(minimal.pedals.x > minimal.speed.x + minimal.speed.w);
    CHECK(minimal.boost.x > minimal.pedals.x + minimal.pedals.w);

    const HudLayout compact_no_pedals =
        compute_hud_layout(1920.0f, 1080.0f, min_cfg, true, true, true, true, true, true, true, false);
    CHECK(compact_no_pedals.boost.x < minimal.boost.x);
    CHECK(compact_no_pedals.boost.x > compact_no_pedals.speed.x + compact_no_pedals.speed.w);

    const HudLayout compact_core_only =
        compute_hud_layout(1920.0f, 1080.0f, min_cfg, true, true, true, true, true, true, false, false);
    CHECK(compact_core_only.boost.x < compact_no_pedals.boost.x);
    CHECK(compact_core_only.boost.x > compact_core_only.core.x + compact_core_only.core.w);

    // Default Pedal Bars scale is 1.30x (crisp C/B/G font rendering) and never overlaps Core, Speed,
    // Speed Unit, Shift Light, Status Badges, or Telemetry Stack across all 10 HUD designs.
    CHECK(base_cfg.hud_pedals_scale == doctest::Approx(1.30f));
    const auto rects_overlap = [](const HudRect& a, const HudRect& b) {
        return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
    };
    const HudTheme all_themes[] = {HudTheme::Classic, HudTheme::Modern, HudTheme::Minimal, HudTheme::Sport,
                                   HudTheme::Retro,   HudTheme::Tach,   HudTheme::Cyber,   HudTheme::Horizon,
                                   HudTheme::Rally,   HudTheme::Ring};
    for (HudTheme theme : all_themes) {
        Config tc;
        tc.hud_theme = theme;
        const HudLayout tl = compute_hud_layout(1920.0f, 1080.0f, tc, true, true, true, true, true, true);
        CHECK_FALSE(rects_overlap(tl.pedals, tl.core));
        CHECK_FALSE(rects_overlap(tl.pedals, tl.speed));
        CHECK_FALSE(rects_overlap(tl.pedals, tl.speed_unit));
        CHECK_FALSE(rects_overlap(tl.pedals, tl.shift_light));
        CHECK_FALSE(rects_overlap(tl.pedals, tl.badges));
        CHECK_FALSE(rects_overlap(tl.pedals, tl.telemetry_stack));

        const WidgetThemeSpec spec = widget_theme_spec(theme);
        CHECK(spec.bg_a > 0.1f);
        CHECK(spec.bg_a <= 1.0f);
        CHECK(spec.radius >= 1.0f);
    }

    // Distinct per-design telemetry visual identities (not just opacity/border tweaks).
    CHECK(widget_theme_spec(HudTheme::Tach).chrome == CardChrome::Instrument);
    CHECK(widget_theme_spec(HudTheme::Tach).bar == BarStyle::SmoothTicked);
    CHECK(widget_theme_spec(HudTheme::Minimal).chrome == CardChrome::Frameless);
    CHECK(widget_theme_spec(HudTheme::Minimal).led == LedStyle::FramelessPip);
    CHECK(widget_theme_spec(HudTheme::Retro).chrome == CardChrome::CrtBezel);
    CHECK(widget_theme_spec(HudTheme::Retro).gforce == GForceStyle::SquareOscilloscope);
    CHECK(widget_theme_spec(HudTheme::Sport).chrome == CardChrome::TopStripe);
    CHECK(widget_theme_spec(HudTheme::Sport).segmented_pedals);
    CHECK(widget_theme_spec(HudTheme::Cyber).chrome == CardChrome::TechRails);
    CHECK(widget_theme_spec(HudTheme::Rally).chrome == CardChrome::HeaderBand);
    CHECK(widget_theme_spec(HudTheme::Ring).bar == BarStyle::BeadSlider);
    CHECK(widget_theme_spec(HudTheme::Ring).led == LedStyle::RoundBulb);

    // Color & font helpers
    const HudRgb match_cyan = hud_badge_rgb(0u, 2u);
    const HudRgb direct_cyan = hud_color_rgb(2u);
    CHECK(match_cyan.r == doctest::Approx(direct_cyan.r));
    CHECK(match_cyan.g == doctest::Approx(direct_cyan.g));
    CHECK(match_cyan.b == doctest::Approx(direct_cyan.b));
    CHECK(hud_font_relative_path(1u) == "NativeTransmission/font_modern.ttf");
    CHECK(hud_font_relative_path(4u) == "NativeTransmission/gauge.ttf");

    // Live engine torque (Nm), mechanical HP, and normalized engine health % helpers
    const EngineOutput idle_out = compute_live_engine_output(540.0f, 0.0f, 850.0f);
    CHECK(idle_out.torque_nm == doctest::Approx(0.0f));
    CHECK(idle_out.horsepower == doctest::Approx(0.0f));
    const EngineOutput wot_out = compute_live_engine_output(540.0f, 100.0f, 6000.0f);
    CHECK(wot_out.torque_nm == doctest::Approx(540.0f));
    CHECK(wot_out.horsepower == doctest::Approx(540.0f * 6000.0f / 7120.89f));
    const EngineOutput half_out = compute_live_engine_output(540.0f, 50.0f, 6000.0f);
    CHECK(half_out.torque_nm == doctest::Approx(270.0f));
    CHECK(half_out.horsepower == doctest::Approx(wot_out.horsepower * 0.5f));
    CHECK(normalize_engine_health_pct(1.0f) == doctest::Approx(100.0f));
    CHECK(normalize_engine_health_pct(0.35f) == doctest::Approx(35.0f));
    CHECK(normalize_engine_health_pct(-0.2f) == doctest::Approx(0.0f));
    CHECK(normalize_engine_health_pct(std::numeric_limits<float>::quiet_NaN()) < 0.0f);
    CHECK(torque_nm_to_lbft(540.0f) == doctest::Approx(398.2836f));

    // Combined tire slip % detects wheelspin, handbrake/brake lockup, and lateral drift scrub.
    CHECK(compute_wheel_slip_pct(true, 15.0f, 0.0f, 15.0f) == doctest::Approx(0.0f));
    CHECK(compute_wheel_slip_pct(true, 10.0f, 0.0f, 20.0f) == doctest::Approx(50.0f));      // accel wheelspin
    CHECK(compute_wheel_slip_pct(true, 20.0f, 0.0f, 0.0f) == doctest::Approx(100.0f));      // handbrake lockup
    CHECK(compute_wheel_slip_pct(true, 10.0f, 10.0f, 10.0f) == doctest::Approx(70.7107f));  // 45-deg drift slide
}

TEST_CASE("build_telemetry_v1 exports gear, assist flags, and drivetrain state cleanly") {
    // Out of vehicle -> INT32_MIN gear and zero flags.
    TelemetrySnapshotInput empty{};
    const NtTelemetryV1 off = build_telemetry_v1(empty);
    CHECK(off.size == sizeof(NtTelemetryV1));
    CHECK(off.abi_version == 1u);
    CHECK(off.gear == (-2147483647 - 1));
    CHECK(off.assist_flags == 0u);
    CHECK(off.state_flags == 0u);

    // Active Manual driving with ABS-CBC, TCS, Launch Ready, and Brake Fade.
    TelemetrySnapshotInput in{};
    in.in_vehicle = true;
    in.is_driver = true;
    in.probe_fresh = true;
    in.driving = true;
    in.drive_mode = DriveMode::Manual;
    in.raw_gear = 2;
    in.abs_active = true;
    in.abs_cbc_active = true;
    in.tcs_active = true;
    in.launch_staged = true;
    in.launch_ready = true;
    in.brake_hot_active = true;
    in.brake_fade_active = true;
    in.power_slide_active = true;
    in.rpm = 5400.0f;
    in.top_rpm = 8000.0f;
    in.brake_peak_temp_c = 680.0f;
    in.driven_wheel_slip = 0.24f;

    const NtTelemetryV1 out = build_telemetry_v1(in);
    CHECK(out.gear == 2);
    CHECK(out.drive_mode == static_cast<std::uint32_t>(DriveMode::Manual));
    CHECK((out.assist_flags & NT_ASSIST_ABS) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_ABS_CBC) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_TCS) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_LAUNCH_STAGED) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_LAUNCH_READY) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_BRAKE_HOT) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_BRAKE_FADE) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_POWER_SLIDE) != 0u);
    CHECK((out.assist_flags & NT_ASSIST_ESC) == 0u);
    CHECK((out.state_flags & NT_STATE_DRIVING) != 0u);
    CHECK((out.state_flags & NT_STATE_MANUAL) != 0u);
    CHECK(out.rpm == doctest::Approx(5400.0f));
    CHECK(out.brake_peak_temp_c == doctest::Approx(680.0f));
}

TEST_CASE("G-force dot moves opposite vehicle acceleration and tracks steady-state cornering G") {
    // Accelerating forward (+g_lon) pushes inertial dot DOWN (+dy); braking (-g_lon) throws dot UP (-dy).
    const GForceDotOffset accel = compute_gforce_dot_offset(0.0f, 0.8f, 100.0f);
    CHECK(accel.dx == doctest::Approx(0.0f));
    CHECK(accel.dy > 0.0f);

    const GForceDotOffset brake = compute_gforce_dot_offset(0.0f, -0.9f, 100.0f);
    CHECK(brake.dx == doctest::Approx(0.0f));
    CHECK(brake.dy < 0.0f);

    // Turning right (+g_lat) throws dot LEFT (-dx); turning left (-g_lat) throws dot RIGHT (+dx).
    const GForceDotOffset right_turn = compute_gforce_dot_offset(0.7f, 0.0f, 100.0f);
    CHECK(right_turn.dx < 0.0f);
    const GForceDotOffset left_turn = compute_gforce_dot_offset(-0.7f, 0.0f, 100.0f);
    CHECK(left_turn.dx > 0.0f);

    // Steady-state grip right turn (local_vx = 0, local_vy = 20 m/s, heading rotating clockwise)
    // must produce positive lateral G via centripetal term (omega * v_y), uncapped past 2.0 G.
    KinematicsTracker kt{};
    kt.update(0.0f, 20.0f, 0.05f, true, 0.0f, 1.0f);
    kt.update(0.0f, 20.0f, 0.05f, true, std::sin(0.04f), std::cos(0.04f));
    CHECK(kt.g_lat > 0.5f);

    // Extreme > 2.0 G pull keeps dot clamped cleanly to bezel rim while raw G stays uncapped.
    const GForceDotOffset extreme = compute_gforce_dot_offset(0.0f, 3.2f, 100.0f);
    CHECK(extreme.dy == doctest::Approx(100.0f));
}

TEST_CASE("evaluate_shift_light ramps green from idle through full RPM range, yellow near redline, and flashes red") {
    // Engine off -> 0 LEDs.
    const ShiftLightState off = evaluate_shift_light(0.0f, 9500.0f, 8600.0f, 8950.0f, 9300.0f, false, 0u);
    CHECK(off.lit_count == 0);
    CHECK_FALSE(off.flashing);

    // Idle (~850 RPM on a 9500 RPM Tempesta) -> first green LED lit immediately.
    const ShiftLightState idle = evaluate_shift_light(850.0f, 9500.0f, 8600.0f, 8950.0f, 9300.0f, false, 0u);
    CHECK(idle.lit_count == 1);
    CHECK_FALSE(idle.flashing);

    // Mid-range (~4500 RPM) -> progressive green fill well before 8000 RPM.
    const ShiftLightState mid = evaluate_shift_light(4500.0f, 9500.0f, 8600.0f, 8950.0f, 9300.0f, false, 0u);
    CHECK(mid.lit_count >= 3);
    CHECK(mid.lit_count <= 4);
    CHECK_FALSE(mid.flashing);

    // Approaching pre_start_rpm (~7600 RPM) -> yellow zone (LED 5..6).
    const ShiftLightState yellow = evaluate_shift_light(7600.0f, 9500.0f, 8600.0f, 8950.0f, 9300.0f, false, 0u);
    CHECK(yellow.lit_count >= 5);
    CHECK(yellow.lit_count <= 6);
    CHECK_FALSE(yellow.flashing);

    // Entering pre_start_rpm -> solid red shift prep (LED 7..8), not yet flashing.
    const ShiftLightState warn = evaluate_shift_light(8700.0f, 9500.0f, 8600.0f, 8950.0f, 9300.0f, false, 0u);
    CHECK(warn.lit_count >= 7);
    CHECK_FALSE(warn.flashing);

    // At shift_start_rpm -> preemptive red strobe matching right-trigger haptic shift-now cue 1:1.
    const ShiftLightState flash_a = evaluate_shift_light(8960.0f, 9500.0f, 8600.0f, 8950.0f, 9300.0f, false, 0u);
    const ShiftLightState flash_b = evaluate_shift_light(8960.0f, 9500.0f, 8600.0f, 8950.0f, 9300.0f, false, 70u);
    CHECK(flash_a.flashing);
    CHECK(flash_a.flash_on);
    CHECK(flash_b.flashing);
    CHECK_FALSE(flash_b.flash_on);

    // Top gear (in_top_gear == true): never flashes early for an upshift; only flashes on limiter.
    const ShiftLightState top_gear = evaluate_shift_light(9000.0f, 8500.0f, 9800.0f, 9800.0f, 9800.0f, false, 0u, true);
    CHECK_FALSE(top_gear.flashing);
    const ShiftLightState top_lim = evaluate_shift_light(9000.0f, 8500.0f, 9800.0f, 9800.0f, 9800.0f, true, 0u, true);
    CHECK(top_lim.flashing);
}

TEST_CASE("Gear-Only layout supports Auto centering, Custom positioning, and independent scaling") {
    Config cfg{};
    const HudLayout auto_lay = compute_hud_layout(1920.0f, 1080.0f, cfg, false, false, false, false, false, false);
    CHECK(auto_lay.gear_only.w == doctest::Approx(auto_lay.gear_only.h));
    CHECK(auto_lay.gear_only.x + auto_lay.gear_only.w * 0.5f ==
          doctest::Approx(auto_lay.core.x + auto_lay.core.w * 0.5f));
    CHECK(auto_lay.gear_only.y + auto_lay.gear_only.h * 0.5f ==
          doctest::Approx(auto_lay.core.y + auto_lay.core.h * 0.5f));

    cfg.hud_gear_only_x = 80.0f;
    cfg.hud_gear_only_y = 75.0f;
    cfg.hud_gear_only_scale = 1.50f;
    const HudLayout custom_lay = compute_hud_layout(1920.0f, 1080.0f, cfg, false, false, false, false, false, false);
    CHECK(custom_lay.gear_only.x == doctest::Approx(0.80f * 1920.0f));
    CHECK(custom_lay.gear_only.y == doctest::Approx(0.75f * 1080.0f));
    CHECK(custom_lay.gear_only.w == doctest::Approx(auto_lay.gear_only.w * 1.50f));
}

TEST_CASE("compute_minimap_guide_rect stays strictly to the left of the default HUD gauge") {
    Config cfg{};
    const HudRect map = compute_minimap_guide_rect(1920.0f, 1080.0f);
    const HudLayout lay = compute_hud_layout(1920.0f, 1080.0f, cfg, false, false, false, false, false, false);
    CHECK(map.x > 0.0f);
    CHECK(map.w > 100.0f);
    CHECK(map.h > 80.0f);
    CHECK(map.x + map.w < lay.core.x);
}
