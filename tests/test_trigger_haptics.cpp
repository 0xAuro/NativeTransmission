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

TEST_CASE("RevLimiterHapticsState keeps approach subtle and snaps sharply into isolated optimal shift point") {
    RevLimiterHapticsState h;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Strong;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.top_rpm = 8000.0f;
    in.next_gear_ratio_step = 0.74f;  // optimal ~ 98.25% = 7860 RPM, shift_start ~ 7740 RPM (slow)
    in.raw_rt = 1.0f;
    in.dt_sec = 0.016f;

    // Below pre-warning onset (7000 RPM = 87.5%) -> completely silent, not exclusive.
    in.rpm = 7000.0f;
    const auto low_rpm = h.step(in);
    CHECK(low_rpm.low == 0.0f);
    CHECK(low_rpm.high == 0.0f);
    CHECK(low_rpm.right_trigger == 0.0f);
    CHECK_FALSE(low_rpm.exclusive_rt);

    // Mid-approach (7600 RPM, inside pre-warning but below shift_start) -> subtle trigger whisper, grips silent.
    in.rpm = 7600.0f;
    GripRumbleOut pre{};
    for (int i = 0; i < 40; ++i) pre = h.step(in);
    CHECK(pre.low == 0.0f);
    CHECK(pre.high == 0.0f);
    CHECK(pre.right_trigger > 0.05f);
    CHECK(pre.right_trigger <= 0.20f);  // Never saturates even on Strong!
    CHECK_FALSE(pre.exclusive_rt);

    // Climbing into optimal shift window (7860 RPM) -> immediate 4x+ snap, exclusive RT preemption, low grip stays 0!
    in.rpm = 7860.0f;
    GripRumbleOut snap{};
    for (int i = 0; i < 15; ++i) {
        snap = h.step(in);
        if (snap.exclusive_rt) break;
    }
    CHECK(snap.right_trigger > 0.85f);
    CHECK(snap.right_trigger > pre.right_trigger * 4.0f);
    CHECK(snap.low == 0.0f);
    CHECK(snap.exclusive_rt);
}

TEST_CASE("RevLimiterHapticsState pulses on Hard, Soft, and Stock limiters and respects scaling/suppression") {
    // Hard limiter syncs directly to cut_phase (burst vs trough) and holds exclusive_rt even in cut trough.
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
    for (int i = 0; i < 4; ++i) burst = hard.step(in);
    in.limiter_cut_phase = true;
    GripRumbleOut trough{};
    for (int i = 0; i < 4; ++i) trough = hard.step(in);
    CHECK(burst.high > 0.65f);
    CHECK(burst.low > 0.50f);
    CHECK(burst.right_trigger > 0.80f);
    CHECK(burst.exclusive_rt);
    CHECK(trough.high < 0.05f);
    CHECK(trough.right_trigger < 0.05f);
    CHECK(trough.exclusive_rt);

    // Soft limiter oscillates with deep ERM-friendly trough at 7.5 Hz.
    RevLimiterHapticsState soft;
    in.limiter_mode = RevLimiterMode::Soft;
    in.limiter_cut_phase = false;
    float soft_min = 1.0f;
    float soft_max = 0.0f;
    for (int i = 0; i < 20; ++i) {
        const auto o = soft.step(in);
        soft_min = std::min(soft_min, o.high);
        soft_max = std::max(soft_max, o.high);
    }
    CHECK(soft_max > 0.65f);
    CHECK(soft_min < 0.15f);

    // Stock limiter pulses with deep trough at 6.5 Hz once redline is reached/held.
    RevLimiterHapticsState stock;
    in.limiter_mode = RevLimiterMode::Stock;
    in.limiter_cutting = false;
    in.ceiling_rpm = 0.0f;
    in.rpm = 8100.0f;
    float stock_min = 1.0f;
    float stock_max = 0.0f;
    for (int i = 0; i < 25; ++i) {
        const auto o = stock.step(in);
        if (i >= 3) {
            stock_min = std::min(stock_min, o.high);
            stock_max = std::max(stock_max, o.high);
        }
    }
    CHECK(stock_max > 0.65f);
    CHECK(stock_min < 0.15f);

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

TEST_CASE("compute_shift_point_window adapts to gear ratio step, acceleration rate, and top gear") {
    constexpr float kRedline = 8000.0f;

    // Wide gear step (1->2, step=0.58) targets 99.5% redline; tight step (6->7, step=0.88) targets 98.5%.
    const auto wide = compute_shift_point_window(kRedline, 0.58f, false, 0.0f);
    const auto mid = compute_shift_point_window(kRedline, 0.74f, false, 0.0f);
    const auto tight = compute_shift_point_window(kRedline, 0.88f, false, 0.0f);
    CHECK(wide.optimal_rpm > mid.optimal_rpm);
    CHECK(mid.optimal_rpm > tight.optimal_rpm);
    CHECK(wide.optimal_rpm == doctest::Approx(kRedline * 0.995f));
    CHECK(tight.optimal_rpm == doctest::Approx(kRedline * 0.985f));

    // Slow pull keeps shift-now zone razor-tight (1.2% = 96 RPM below optimal).
    CHECK(wide.optimal_rpm - wide.shift_start_rpm == doctest::Approx(kRedline * 0.012f));

    // Fast pull (4500 RPM/s) scales lead dynamically with transmission-agnostic gear_shortness:
    // tall gear (shortness=0.0) uses 110 ms lead; short 1st gear (shortness=1.0) uses 380 ms lead.
    const auto fast_tall = compute_shift_point_window(kRedline, 0.58f, false, 4500.0f, 0.0f);
    const auto fast_short = compute_shift_point_window(kRedline, 0.58f, false, 4500.0f, 1.0f);
    CHECK(fast_tall.optimal_rpm - fast_tall.shift_start_rpm == doctest::Approx(4500.0f * 0.11f));
    CHECK(fast_short.optimal_rpm - fast_short.shift_start_rpm == doctest::Approx(4500.0f * 0.38f));
    CHECK(fast_short.shift_start_rpm < fast_tall.shift_start_rpm - 1000.0f);

    // Log-normalized gear shortness is 1.0 in 1st gear, 0.0 in top gear, and invariant to final-drive scaling.
    CHECK(compute_gear_shortness(3.40f, 3.40f, 0.72f) == doctest::Approx(1.0f));
    CHECK(compute_gear_shortness(0.72f, 3.40f, 0.72f) == doctest::Approx(0.0f));
    const float g3 = compute_gear_shortness(1.73f, 3.40f, 0.72f);
    const float g3_scaled = compute_gear_shortness(1.73f * 1.5f, 3.40f * 1.5f, 0.72f * 1.5f);
    CHECK(g3 > 0.45f);
    CHECK(g3 < 0.65f);
    CHECK(g3 == doctest::Approx(g3_scaled));

    // Top gear (no next gear) never cues an upshift or pre-warning (only limiter bounce fires).
    const auto top = compute_shift_point_window(kRedline, 0.88f, true, 4000.0f);
    CHECK(top.pre_start_rpm == doctest::Approx(kRedline));
    CHECK(top.shift_start_rpm == doctest::Approx(kRedline));
}

TEST_CASE("RevLimiterHapticsState pulses crisp deep-trough 7.5 Hz shift cue and skips it in top gear") {
    RevLimiterHapticsState h;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Strong;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.top_rpm = 8000.0f;
    in.raw_rt = 1.0f;
    in.dt_sec = 0.016f;
    in.next_gear_ratio_step = 0.88f;  // tight ratio -> optimal 7880, shift_start 7784
    in.in_top_gear = false;
    in.rpm = 7820.0f;  // inside focused optimal shift zone, below 8000 limiter

    float rt_min = 1.0f;
    float rt_max = 0.0f;
    for (int i = 0; i < 20; ++i) {
        const auto o = h.step(in);
        rt_min = std::min(rt_min, o.right_trigger);
        rt_max = std::max(rt_max, o.right_trigger);
        CHECK(o.exclusive_rt);
    }
    CHECK(rt_max > 0.95f);
    CHECK(rt_min < 0.15f);  // Deep trough so Xbox ERM trigger motor physically pulses!

    // Same RPM in top gear (below limiter cut): completely silent (no upshift vibration in top gear!).
    RevLimiterHapticsState top_h;
    in.in_top_gear = true;
    for (int i = 0; i < 20; ++i) {
        const auto o = top_h.step(in);
        CHECK_FALSE(o.exclusive_rt);
        CHECK(o.right_trigger == 0.0f);
        CHECK(o.high == 0.0f);
    }
}

TEST_CASE("RevLimiterHapticsState rejects RPM jitter and self-calibrates true rev ceiling above nominal top_rpm") {
    RevLimiterHapticsState h;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Strong;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.top_rpm = 8500.0f;
    in.raw_rt = 1.0f;
    in.dt_sec = 0.016f;
    in.next_gear_ratio_step = 0.857f;  // 6th -> 7th on an 8-speed supercar

    // 1. Pull in a lower gear past nominal 8500 up to 10150 RPM (like a boosted/tuned supercar).
    for (int i = 0; i < 60; ++i) {
        in.rpm = 7500.0f + static_cast<float>(i) * 45.0f;  // smoothly climbs to ~10155 RPM
        (void)h.step(in);
    }
    CHECK(h.learned_ceiling_rpm > 9950.0f);
    CHECK(h.learned_ceiling_rpm <= 8500.0f * 1.25f);

    // 2. Lift off throttle briefly during shift (reset preserves learned_ceiling_rpm for the same car).
    in.raw_rt = 0.0f;
    (void)h.step(in);
    CHECK(h.learned_ceiling_rpm > 9950.0f);

    // 3. Land in 6th gear at 8800 RPM with +/-500 RPM driveline jitter (mean climb ~ 0):
    //    - Jitter must NOT rectify into a bogus 5000+ RPM/s climb rate
    //    - 8800 RPM is well below learned ~10100 ceiling, so 6th gear stays silent instead of screaming!
    in.raw_rt = 1.0f;
    GripRumbleOut sixth{};
    for (int i = 0; i < 40; ++i) {
        in.rpm = 8800.0f + ((i % 2 == 0) ? 500.0f : -500.0f);
        sixth = h.step(in);
    }
    CHECK(h.rpm_rate_smooth < 500.0f);
    CHECK_FALSE(sixth.exclusive_rt);
    CHECK(sixth.right_trigger == 0.0f);

    // 4. Switching to a different car (different top_rpm) resets the learned ceiling cleanly
    //    and immediately honors the new vehicle's Frame-1 ceiling_seed_scale.
    in.top_rpm = 6500.0f;
    in.ceiling_seed_scale = 1.18f;
    in.rpm = 5000.0f;
    (void)h.step(in);
    CHECK(h.learned_ceiling_rpm == doctest::Approx(6500.0f * 1.18f));
}

TEST_CASE("RevLimiterHapticsState phase-lead compensation cues fast 1st-4th gear pulls before redline") {
    RevLimiterHapticsState h;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Strong;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.top_rpm = 8500.0f;
    in.ceiling_seed_scale = 1.18f;  // 10,030 RPM seeded ceiling (modded/turbo supercar)
    in.next_gear_ratio_step = 0.72f;
    in.gear_shortness = 0.75f;  // 2nd gear leverage
    in.raw_rt = 1.0f;
    in.dt_sec = 0.016f;

    // Fast 4500 RPM/s pull from 6000 RPM up to 10,000 RPM (~0.89s).
    float first_cue_rpm = 0.0f;
    for (int i = 0; i < 60; ++i) {
        in.rpm = 6000.0f + static_cast<float>(i) * (4500.0f * in.dt_sec);
        const auto out = h.step(in);
        if (out.exclusive_rt && first_cue_rpm == 0.0f) {
            first_cue_rpm = in.rpm;
            CHECK(out.right_trigger > 0.85f);
            break;
        }
    }
    // Must trigger well before hitting the 10,030 RPM redline (at least 400 RPM of lead)
    // instead of lagging past redline behind the low-pass filter.
    CHECK(first_cue_rpm > 8500.0f);
    CHECK(first_cue_rpm < 9500.0f);
}

TEST_CASE("RevLimiterHapticsState latches shift cue across brief dips/rate tapers and clears on flat-shift") {
    RevLimiterHapticsState h;
    RevLimiterHapticsInput in{};
    in.mode = TriggerFeedbackMode::Strong;
    in.limiter_mode = RevLimiterMode::Hard;
    in.permitted = true;
    in.top_rpm = 8500.0f;
    in.ceiling_seed_scale = 1.18f;
    in.next_gear_ratio_step = 0.772f;
    in.raw_rt = 1.0f;
    in.dt_sec = 0.016f;
    in.gear = 4;

    // Pull in 4th gear until shift cue latches.
    bool latched = false;
    for (int i = 0; i < 60; ++i) {
        in.rpm = 7500.0f + static_cast<float>(i) * 55.0f;
        const auto out = h.step(in);
        if (out.exclusive_rt) {
            latched = true;
            break;
        }
    }
    CHECK(latched);

    // Rate tapers to 0 near top of gear AND a 1-frame 7700 RPM physics glitch occurs:
    // shift cue MUST stay latched (no disappearing blip!).
    in.rpm = 7700.0f;
    CHECK(h.step(in).exclusive_rt);
    in.rpm = 9900.0f;
    for (int i = 0; i < 10; ++i) {
        CHECK(h.step(in).exclusive_rt);
    }

    // Flat-shift into 5th gear (RT still pinned at 1.0, RPM drops to 7800): must immediately unlatch.
    in.gear = 5;
    in.rpm = 7800.0f;
    const auto after_shift = h.step(in);
    CHECK_FALSE(after_shift.exclusive_rt);
    CHECK(after_shift.right_trigger < 0.05f);
}

TEST_CASE("TriggerHapticsController layers distinct heartbeat brake-fade pulse on left trigger while braking") {
    TriggerHapticsController ctrl;
    WheelSpeeds ws{};
    ws.valid = true;
    ws.sample_count = 4;
    for (int i = 0; i < 4; ++i) {
        ws.samples[static_cast<std::size_t>(i)] = {25.0f, 25.0f, 0.0f, true, i >= 2, true, 0.34f, 700.0f};
    }

    // Off the brake: hot rotors alone must not vibrate the left trigger.
    const auto coast = ctrl.step(TriggerFeedbackMode::Strong, true, ws, 0.0f, 0.0f, false, 1.0f, 0.016f, 0.9f);
    CHECK(coast.left_trigger == doctest::Approx(0.0f));

    // Hard braking in Strong mode with overheated rotors: distinct strong peak and clean silent trough.
    float peak = 0.0f;
    float trough = 1.0f;
    for (int i = 0; i < 30; ++i) {
        const auto out = ctrl.step(TriggerFeedbackMode::Strong, true, ws, 0.0f, 1.0f, false, 1.0f, 0.02f, 1.0f);
        peak = std::max(peak, out.left_trigger);
        trough = std::min(trough, out.left_trigger);
    }
    CHECK(peak >= 0.90f);
    CHECK(trough == doctest::Approx(0.0f));

    // 3-Burst Alert fires strong pulses in the first 0.66 s, then stops cleanly until brake release.
    ctrl.reset();
    float burst_peak = 0.0f;
    for (int i = 0; i < 33; ++i) {
        burst_peak = std::max(burst_peak, ctrl.step(TriggerFeedbackMode::Strong, true, ws, 0.0f, 1.0f, false, 1.0f,
                                                    0.02f, 1.0f, BrakeFadeFeedbackMode::ThreeBurst)
                                              .left_trigger);
    }
    CHECK(burst_peak >= 0.90f);
    const auto after_burst = ctrl.step(TriggerFeedbackMode::Strong, true, ws, 0.0f, 1.0f, false, 1.0f, 0.02f, 1.0f,
                                       BrakeFadeFeedbackMode::ThreeBurst);
    CHECK(after_burst.left_trigger == doctest::Approx(0.0f));

    // Timed Pulse fires during the first 2.5 s and stops cleanly afterward.
    ctrl.reset();
    for (int i = 0; i < 130; ++i) {
        (void)ctrl.step(TriggerFeedbackMode::Strong, true, ws, 0.0f, 1.0f, false, 1.0f, 0.02f, 1.0f,
                        BrakeFadeFeedbackMode::TimedPulse);
    }
    const auto after_timed = ctrl.step(TriggerFeedbackMode::Strong, true, ws, 0.0f, 1.0f, false, 1.0f, 0.02f, 1.0f,
                                       BrakeFadeFeedbackMode::TimedPulse);
    CHECK(after_timed.left_trigger == doctest::Approx(0.0f));
}

TEST_CASE("TriggerHapticsController brake_fade_only defers tire-slip rumble while keeping brake fade feedback") {
    TriggerHapticsController ctrl;
    WheelSpeeds slip_ws = make_rwd_wheels(12.0f, 20.0f, 4.0f);  // heavy rear wheelspin + front braking slip

    // Without brake fade: brake_fade_only outputs zero on both triggers even under heavy slip + TCS.
    for (int i = 0; i < 15; ++i) {
        const auto o = ctrl.step(TriggerFeedbackMode::Strong, true, slip_ws, 1.0f, 0.8f, true, 0.5f, 0.02f, 0.0f,
                                 BrakeFadeFeedbackMode::SlowPulse, true);
        CHECK(o.right_trigger == doctest::Approx(0.0f));
        CHECK(o.left_trigger == doctest::Approx(0.0f));
    }

    // With brake fade active: left trigger delivers the full unique brake-fade pulse while right stays silent.
    float fade_peak = 0.0f;
    for (int i = 0; i < 25; ++i) {
        const auto o = ctrl.step(TriggerFeedbackMode::Strong, true, slip_ws, 1.0f, 1.0f, true, 0.5f, 0.02f, 1.0f,
                                 BrakeFadeFeedbackMode::SlowPulse, true);
        CHECK(o.right_trigger == doctest::Approx(0.0f));
        fade_peak = std::max(fade_peak, o.left_trigger);
    }
    CHECK(fade_peak >= 0.90f);
}
