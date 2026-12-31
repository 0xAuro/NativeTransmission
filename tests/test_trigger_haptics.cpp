#include <doctest/doctest.h>

#include "core/trigger_haptics.hpp"

using namespace mt;

namespace {

WheelSpeeds make_rwd_wheels(float road_mps, float rear_rolling_mps, float front_rolling_mps, bool grounded = true) {
    WheelSpeeds w{};
    w.valid = true;
    w.sample_count = 4;
    w.samples[0] = {front_rolling_mps, road_mps, 0.0f, grounded, false, true};
    w.samples[1] = {front_rolling_mps, road_mps, 0.0f, grounded, false, true};
    w.samples[2] = {rear_rolling_mps, road_mps, 0.0f, grounded, true, true};
    w.samples[3] = {rear_rolling_mps, road_mps, 0.0f, grounded, true, true};
    return w;
}

}  // namespace

TEST_CASE("RightSlipFeedbackState stays silent below onset, hums near peak grip, and steps up on spin") {
    RightSlipFeedbackState rf;
    // Zero slip -> silent.
    CHECK(rf.step(make_rwd_wheels(10.0f, 10.0f, 10.0f), 0.9f, 0.016f) == 0.0f);

    // Off throttle -> always silent (never vibrate a trigger nobody is pulling).
    CHECK(rf.step(make_rwd_wheels(10.0f, 20.0f, 10.0f), 0.05f, 0.016f) == 0.0f);

    // Peak-grip hum (~12% slip: rolling=11.4, road=10.0 -> slip ~ 0.123).
    float hum = 0.0f;
    for (int i = 0; i < 15; ++i) {
        hum = rf.step(make_rwd_wheels(10.0f, 11.4f, 10.0f), 0.9f, 0.016f);
    }
    CHECK(hum > 0.03f);
    CHECK(hum < 0.08f);

    // Heavy wheelspin (~50% slip: rolling=20.0, road=10.0) steps clearly above the hum.
    float spin = 0.0f;
    for (int i = 0; i < 15; ++i) {
        spin = rf.step(make_rwd_wheels(10.0f, 20.0f, 10.0f), 0.9f, 0.016f);
    }
    CHECK(spin > hum * 2.0f);
    CHECK(spin <= 0.25f);
}

TEST_CASE("tcs_intervention_beat pulses smoothly at 7.5 Hz and deepens with stronger throttle cut") {
    const float peak_light = tcs_intervention_beat(0.05f, 0.80f, 0.0);
    const float peak_heavy = tcs_intervention_beat(0.05f, 0.30f, 0.0);
    const float trough_heavy = tcs_intervention_beat(0.05f, 0.30f, 1.0 / 15.0);  // half period of 7.5 Hz
    CHECK(peak_heavy > peak_light);
    CHECK(trough_heavy < peak_heavy * 0.4f);
}

TEST_CASE("LeftBrakeFeedbackState pulses on brake lockup and stays silent off-brake") {
    LeftBrakeFeedbackState lf;
    // Off-brake -> silent.
    CHECK(lf.step(make_rwd_wheels(15.0f, 5.0f, 5.0f), 0.05f, 0.016f) == 0.0f);

    // Firm braking with front/rear lockup (road=15, rolling=8 -> ~47% braking slip).
    float max_pulse = 0.0f;
    float min_pulse = 1.0f;
    for (int i = 0; i < 20; ++i) {
        const float v = lf.step(make_rwd_wheels(15.0f, 8.0f, 8.0f), 0.9f, 0.016f);
        if (i >= 5) {
            max_pulse = std::max(max_pulse, v);
            min_pulse = std::min(min_pulse, v);
        }
    }
    CHECK(max_pulse > 0.01f);
    CHECK(min_pulse < max_pulse);
}

TEST_CASE("TriggerHapticsController respects Off/Subtle/Realistic/Strong scaling and menu suppression") {
    TriggerHapticsController ctrl;
    const auto wheels = make_rwd_wheels(10.0f, 20.0f, 10.0f);

    // Off or not permitted -> zero demand.
    const auto off = ctrl.step(TriggerFeedbackMode::Off, true, wheels, 1.0f, 0.0f, false, 1.0f, 0.016f);
    CHECK(off.right_trigger == 0.0f);
    CHECK(off.left_trigger == 0.0f);

    TriggerHapticsController subtle, realistic, strong;
    TriggerHapticsOut s_out{}, r_out{}, st_out{};
    for (int i = 0; i < 15; ++i) {
        s_out = subtle.step(TriggerFeedbackMode::Subtle, true, wheels, 1.0f, 0.0f, false, 1.0f, 0.016f);
        r_out = realistic.step(TriggerFeedbackMode::Realistic, true, wheels, 1.0f, 0.0f, false, 1.0f, 0.016f);
        st_out = strong.step(TriggerFeedbackMode::Strong, true, wheels, 1.0f, 0.0f, false, 1.0f, 0.016f);
    }
    CHECK(s_out.right_trigger > 0.0f);
    CHECK(r_out.right_trigger > s_out.right_trigger);
    CHECK(st_out.right_trigger > r_out.right_trigger);

    // Menu/unfocused suppression immediately drops demand to 0.
    const auto paused = realistic.step(TriggerFeedbackMode::Realistic, false, wheels, 1.0f, 0.0f, false, 1.0f, 0.016f);
    CHECK(paused.right_trigger == 0.0f);
    CHECK(paused.left_trigger == 0.0f);
}

TEST_CASE("RevLimiterHapticsState ramps progressively near redline and stays silent below 80%") {
    RevLimiterHapticsState h;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Realistic;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.top_rpm = 8000.0f;
    in.raw_rt = 1.0f;
    in.dt_sec = 0.016f;

    // Below 80% (6000 RPM = 75%) -> silent.
    in.rpm = 6000.0f;
    const auto low_rpm = h.step(in);
    CHECK(low_rpm.low == 0.0f);
    CHECK(low_rpm.high == 0.0f);

    // 86% RPM (6880 RPM) -> noticeable progressive hum above motor spin-up floor.
    in.rpm = 6880.0f;
    GripRumbleOut mid{};
    for (int i = 0; i < 15; ++i) mid = h.step(in);
    CHECK(mid.high > 0.14f);
    CHECK(mid.low > 0.08f);

    // 99% RPM (7920 RPM) -> clearly stronger than 86%.
    in.rpm = 7920.0f;
    GripRumbleOut near_red{};
    for (int i = 0; i < 15; ++i) near_red = h.step(in);
    CHECK(near_red.high > mid.high * 1.8f);
    CHECK(near_red.low > mid.low * 1.8f);
}

TEST_CASE("RevLimiterHapticsState pulses on Hard, Soft, and Stock limiters and respects scaling/suppression") {
    // Hard limiter syncs directly to cut_phase (burst vs trough).
    RevLimiterHapticsState hard;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Realistic;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.rpm = 8200.0f;
    in.top_rpm = 8000.0f;
    in.ceiling_rpm = 8200.0f;
    in.raw_rt = 1.0f;
    in.limiter_cutting = true;
    in.dt_sec = 0.016f;

    in.limiter_cut_phase = false;
    GripRumbleOut burst{};
    for (int i = 0; i < 6; ++i) burst = hard.step(in);
    in.limiter_cut_phase = true;
    GripRumbleOut trough{};
    for (int i = 0; i < 6; ++i) trough = hard.step(in);
    CHECK(burst.high > 0.60f);
    CHECK(burst.low > 0.40f);
    CHECK(burst.right_trigger > 0.65f);
    CHECK(trough.high < burst.high * 0.35f);
    CHECK(trough.right_trigger < burst.right_trigger * 0.35f);

    // Soft limiter oscillates periodically at 11 Hz.
    RevLimiterHapticsState soft;
    in.limiter_mode = RevLimiterMode::Soft;
    in.limiter_cut_phase = false;
    float soft_min = 1.0f;
    float soft_max = 0.0f;
    for (int i = 0; i < 20; ++i) {
        const auto o = soft.step(in);
        if (i >= 4) {
            soft_min = std::min(soft_min, o.high);
            soft_max = std::max(soft_max, o.high);
        }
    }
    CHECK(soft_max > 0.50f);
    CHECK(soft_min < soft_max - 0.12f);

    // Stock limiter pulses periodically once redline is reached/held.
    RevLimiterHapticsState stock;
    in.limiter_mode = RevLimiterMode::Stock;
    in.limiter_cutting = false;
    in.ceiling_rpm = 0.0f;
    in.rpm = 8100.0f;
    float stock_min = 1.0f;
    float stock_max = 0.0f;
    for (int i = 0; i < 25; ++i) {
        const auto o = stock.step(in);
        if (i >= 6) {
            stock_min = std::min(stock_min, o.high);
            stock_max = std::max(stock_max, o.high);
        }
    }
    CHECK(stock_max > 0.45f);
    CHECK(stock_min < stock_max - 0.10f);

    // Off, unpermitted, or off-throttle immediately clears rumble to zero.
    in.mode = TriggerFeedbackMode::Off;
    CHECK(hard.step(in).high == 0.0f);
    in.mode = TriggerFeedbackMode::Strong;
    in.permitted = false;
    CHECK(soft.step(in).high == 0.0f);
    in.permitted = true;
    in.raw_rt = 0.05f;
    CHECK(stock.step(in).high == 0.0f);
}

TEST_CASE("compute_optimal_shift_cue_rpm scales by gear ratio step, climb rate, and top gear") {
    constexpr float kRedline = 8000.0f;

    // Wide gear step (1->2, step=0.58) revs closer to redline than tight step (5->6, step=0.88).
    const float wide_cue = compute_optimal_shift_cue_rpm(kRedline, 0.58f, false, 0.0f);
    const float mid_cue = compute_optimal_shift_cue_rpm(kRedline, 0.74f, false, 0.0f);
    const float tight_cue = compute_optimal_shift_cue_rpm(kRedline, 0.88f, false, 0.0f);
    CHECK(wide_cue > mid_cue);
    CHECK(mid_cue > tight_cue);
    CHECK(wide_cue == doctest::Approx(kRedline * 0.985f));
    CHECK(tight_cue == doctest::Approx(kRedline * 0.925f));

    // Fast RPM climb rate pulls the shift cue earlier for reaction lead-time (capped at 8% of redline).
    const float fast_cue = compute_optimal_shift_cue_rpm(kRedline, 0.58f, false, 4500.0f);
    CHECK(fast_cue < wide_cue - 350.0f);
    CHECK(fast_cue >= kRedline * 0.84f);

    // Top gear (no next gear) never cues an early shift; returns ref_rpm.
    CHECK(compute_optimal_shift_cue_rpm(kRedline, 0.88f, true, 4000.0f) == doctest::Approx(kRedline));

    // Unknown ratio step falls back cleanly to 96% redline.
    CHECK(compute_optimal_shift_cue_rpm(kRedline, 0.0f, false, 0.0f) == doctest::Approx(kRedline * 0.96f));
}

TEST_CASE("RevLimiterHapticsState pulses crisp shift-now trigger cue in optimal window and skips it in top gear") {
    RevLimiterHapticsState h;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Realistic;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.top_rpm = 8000.0f;
    in.raw_rt = 1.0f;
    in.dt_sec = 0.016f;
    in.next_gear_ratio_step = 0.88f;  // close ratio -> cue at 92.5% = 7400 RPM
    in.in_top_gear = false;
    in.rpm = 7550.0f;  // above 7400 cue, well below 8000 limiter

    float rt_min = 1.0f;
    float rt_max = 0.0f;
    for (int i = 0; i < 20; ++i) {
        const auto o = h.step(in);
        if (i >= 4) {
            rt_min = std::min(rt_min, o.right_trigger);
            rt_max = std::max(rt_max, o.right_trigger);
        }
    }
    CHECK(rt_max > 0.70f);
    CHECK(rt_min < rt_max - 0.15f);

    // Same RPM in top gear: no shift-now pulse (smooth approach ramp instead).
    RevLimiterHapticsState top_h;
    in.in_top_gear = true;
    float top_min = 1.0f;
    float top_max = 0.0f;
    for (int i = 0; i < 20; ++i) {
        const auto o = top_h.step(in);
        if (i >= 8) {
            top_min = std::min(top_min, o.right_trigger);
            top_max = std::max(top_max, o.right_trigger);
        }
    }
    CHECK(top_max - top_min < 0.05f);
    CHECK(top_max < rt_max);
}
