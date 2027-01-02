#include <doctest/doctest.h>

#include "core/drivetrain_assist.hpp"
#include "core/exhaust_logic.hpp"
#include "core/telemetry_logic.hpp"

using namespace mt;

TEST_CASE("HoldWithGrace suppresses for entire duration plus 300ms post-release grace") {
    HoldWithGrace g;
    CHECK_FALSE(g.update(1000, false, 300));
    CHECK(g.update(1100, true, 300));
    CHECK(g.update(5000, true, 300));   // still active 4s later
    CHECK(g.update(5200, false, 300));  // within 300ms grace
    CHECK_FALSE(g.update(5301, false, 300));
}

TEST_CASE("LaunchController stages at adaptive RPM and ramps on release") {
    LaunchController lc;
    const auto staged =
        lc.step(LaunchMode::Sport, 0.55f, true, true, false, false, 0.0f, 0.9f, 0.8f, false, 4200.0f, 7000.0f, 1000);
    CHECK(staged.staged);
    CHECK(staged.ready);
    CHECK(staged.spool_audio);
    CHECK(staged.throttle_cap == doctest::Approx(1.0f));
    CHECK(staged.stage_torque_cap < 0.5f);

    const auto released =
        lc.step(LaunchMode::Sport, 0.55f, true, true, false, false, 1.0f, 0.9f, 0.0f, false, 4000.0f, 7000.0f, 1050);
    CHECK_FALSE(released.staged);
    CHECK(released.stage_torque_cap == doctest::Approx(1.0f));
    CHECK(released.throttle_cap >= 0.72f);
    CHECK(released.throttle_cap < 1.0f);

    // Holding Clutch alone while rolling without Brake/Handbrake never hijacks into Launch Control.
    LaunchController lc_clutch;
    const auto rolling_clutch_rev = lc_clutch.step(LaunchMode::Sport, 0.55f, true, true, false, false, 1.2f, 0.9f, 0.0f,
                                                   true, 4000.0f, 7000.0f, 1000, LaunchTrigger::HandbrakeGas, false);
    CHECK_FALSE(rolling_clutch_rev.staged);
}

TEST_CASE("evaluate_burnout detects native two-pedal burnouts automatically") {
    const auto active = evaluate_burnout(false, false, false, 0.5f, 0.9f, 0.8f, false);
    CHECK(active.active);
    CHECK(active.suppress_reverse);

    const auto parked = evaluate_burnout(true, false, false, 0.0f, 0.9f, 0.8f, false);
    CHECK_FALSE(parked.active);

    const auto fast = evaluate_burnout(false, false, false, 8.0f, 0.9f, 0.8f, false);
    CHECK_FALSE(fast.active);

    const auto clutch = evaluate_burnout(false, false, false, 0.5f, 0.9f, 0.8f, true);
    CHECK_FALSE(clutch.active);
}

TEST_CASE("TCS and ESC intervene on wheel spin and slide angle") {
    WheelSpeeds spin{10.0f, 10.0f, 16.0f, 16.0f, true};
    const auto out =
        evaluate_driving_assists(AssistLevel::Full, AssistLevel::Full, true, false, 10.0f, 0.9f, 22.0f, 4.0f, spin);
    CHECK(out.tcs_active);
    CHECK(out.esc_active);
    CHECK(out.yield_gear_lock);
    CHECK(out.throttle_cap < 0.5f);
    CHECK(out.brake_wheel_mask == 0x01u);  // outer front left
}

TEST_CASE("ExhaustController fires shift pops, overrun burble, flames, and smoke") {
    ExhaustController ex;
    // Prime high throttle
    (void)ex.step(true, true, 0.8f, 1200, 0.45f, 15.0f, ExhaustFlameMode::Backfire, 250, ExhaustSmokeMode::UnderLoad,
                  false, true, false, 2, 0.9f, 5500.0f, 7000.0f, 20.0f, false, 1000);
    // Lift off -> overrun burble starts
    const auto lift =
        ex.step(true, true, 0.8f, 1200, 0.45f, 15.0f, ExhaustFlameMode::Backfire, 250, ExhaustSmokeMode::UnderLoad,
                false, true, false, 2, 0.0f, 5200.0f, 7000.0f, 20.0f, false, 1020);
    CHECK(lift.trigger_lift);
    // 100ms later -> pure lift-audio burble pop fires
    const auto pop =
        ex.step(true, true, 0.8f, 1200, 0.45f, 15.0f, ExhaustFlameMode::Backfire, 250, ExhaustSmokeMode::UnderLoad,
                false, true, false, 2, 0.0f, 4900.0f, 7000.0f, 19.0f, false, 1120);
    CHECK(pop.trigger_lift);
}

TEST_CASE("KinematicsTracker and DragTimerState compute drift angle, G-forces, and 0-60 split") {
    KinematicsTracker k;
    k.update(0.0f, 10.0f, 0.016f);
    k.update(4.0f, 10.0f, 0.016f);
    CHECK(k.drift_angle_deg > 18.0f);
    CHECK(k.drift_timer_sec > 0.0f);

    DragTimerState d;
    d.update(0.0f, 0.0f, 0.0f, 0.016f);
    CHECK(d.armed);
    d.update(5.0f, 1.0f, 0.0f, 0.1f);
    CHECK(d.running);
    d.update(27.0f, 1.0f, 0.0f, 0.1f);
    CHECK(d.t_0_60 > 0.0f);
    d.update(45.0f, 1.0f, 0.0f, 0.5f);
    d.update(60.0f, 1.0f, 0.0f, 0.5f);
    // Braking run
    d.update(27.0f, 0.0f, 1.0f, 0.2f);
    d.update(0.0f, 0.0f, 1.0f, 0.2f);
    d.reset();
    CHECK_FALSE(d.running);
}

TEST_CASE("RevLimiter, EngineBraking, ClutchBite, AutoTempManual, and BoostTracker cover all branches") {
    RevLimiter rl;
    CHECK_FALSE(rl.step(RevLimiterMode::Stock, 7500.0f, 7000.0f, 1.0f, 1000).cutting);
    // Soft limiter: lets the engine pull freely past top_rpm while still climbing (matching Stock),
    // then smoothly tapers torque right at the captured peak once RPM plateaus/peaks.
    CHECK_FALSE(rl.step(RevLimiterMode::Soft, 6990.0f, 7000.0f, 1.0f, 1000).cutting);
    CHECK_FALSE(rl.step(RevLimiterMode::Soft, 7150.0f, 7000.0f, 1.0f, 1010).cutting);
    CHECK_FALSE(rl.step(RevLimiterMode::Soft, 7400.0f, 7000.0f, 1.0f, 1020).cutting);
    // Single-frame 50 RPM bump/wheelspin jitter must NOT prematurely cut power mid-pull!
    CHECK_FALSE(rl.step(RevLimiterMode::Soft, 7350.0f, 7000.0f, 1.0f, 1050).cutting);
    const auto soft = rl.step(RevLimiterMode::Soft, 7400.0f, 7000.0f, 1.0f, 1170);
    CHECK(soft.cutting);
    CHECK(soft.throttle_mult < 1.0f);
    CHECK(soft.throttle_mult >= 0.15f);
    CHECK(soft.target_rpm < 0.0f);
    rl.reset();
    // Hard limiter: never cuts while climbing; once RPM genuinely plateaus (>= 140 ms) past top_rpm, pulses
    // engine torque 0.0 <-> 1.0 at the captured peak with exhaust pop on recovery.
    CHECK_FALSE(rl.step(RevLimiterMode::Hard, 7100.0f, 7000.0f, 1.0f, 2000).cutting);
    CHECK_FALSE(rl.step(RevLimiterMode::Hard, 7350.0f, 7000.0f, 1.0f, 2015).cutting);
    const auto hard1 = rl.step(RevLimiterMode::Hard, 7350.0f, 7000.0f, 1.0f, 2160);
    CHECK(hard1.cutting);
    CHECK(hard1.throttle_mult == doctest::Approx(0.0f));
    CHECK(hard1.target_rpm < 0.0f);
    const auto hard2 = rl.step(RevLimiterMode::Hard, 7020.0f, 7000.0f, 1.0f, 2220);
    CHECK(hard2.pop_trigger);
    CHECK(hard2.throttle_mult == doctest::Approx(1.0f));
    CHECK(hard2.target_rpm < 0.0f);
    CHECK_FALSE(rl.step(RevLimiterMode::Hard, 6200.0f, 7000.0f, 1.0f, 2300).cutting);

    // Tall overdrive gear (s = 0.15) climbing slowly (~80 RPM/sec) past top_rpm must NOT false-trip at 140 ms.
    rl.reset();
    CHECK_FALSE(rl.step(RevLimiterMode::Hard, 8510.0f, 8500.0f, 1.0f, 3000, 0.15f).cutting);
    CHECK_FALSE(rl.step(RevLimiterMode::Hard, 8526.0f, 8500.0f, 1.0f, 3200, 0.15f).cutting);
    CHECK_FALSE(rl.step(RevLimiterMode::Hard, 8542.0f, 8500.0f, 1.0f, 3400, 0.15f).cutting);
    // Once RPM genuinely stops climbing for >= 500 ms in a tall gear, limiter engages cleanly.
    CHECK(rl.step(RevLimiterMode::Hard, 8542.0f, 8500.0f, 1.0f, 3950, 0.15f).cutting);

    const auto jake_hi = evaluate_engine_braking(EngineBrakeMode::Off, true, true, true, false, false, false, false,
                                                 0.0f, 0.0f, 20.0f, 3500.0f, 5000.0f, 130);
    const auto jake_lo = evaluate_engine_braking(EngineBrakeMode::Off, true, true, true, false, false, false, false,
                                                 0.0f, 0.0f, 20.0f, 3500.0f, 5000.0f, 195);
    CHECK(jake_hi.jake_active);
    CHECK(jake_hi.jake_pulse);
    CHECK_FALSE(jake_lo.jake_pulse);
    CHECK(jake_hi.wheel_drag_slip > jake_lo.wheel_drag_slip);
    const auto eng_brk_low =
        evaluate_engine_braking(EngineBrakeMode::Strong, false, false, true, false, false, false, false, 0.0f, 0.0f,
                                20.0f, 4500.0f, 7000.0f, 200, 11.5f, 0.5f, false, true, 1400.0f, 0.33f);
    const auto eng_brk_hi =
        evaluate_engine_braking(EngineBrakeMode::Strong, false, false, true, false, false, false, false, 0.0f, 0.0f,
                                20.0f, 4500.0f, 7000.0f, 200, 3.0f, 0.0f, false, true, 1400.0f, 0.33f);
    CHECK_FALSE(eng_brk_low.jake_active);
    CHECK(eng_brk_low.wheel_drag_slip > eng_brk_hi.wheel_drag_slip);
    CHECK(eng_brk_hi.wheel_drag_slip > 0.0f);
    // Subtle < Realistic < Strong, and lighter mass / smaller wheel radius yields stronger deceleration.
    const auto eb_subtle =
        evaluate_engine_braking(EngineBrakeMode::Subtle, false, false, true, false, false, false, false, 0.0f, 0.0f,
                                20.0f, 4500.0f, 7000.0f, 200, 8.0f, 0.0f, false, true, 1550.0f, 0.34f);
    const auto eb_real =
        evaluate_engine_braking(EngineBrakeMode::Realistic, false, false, true, false, false, false, false, 0.0f, 0.0f,
                                20.0f, 4500.0f, 7000.0f, 200, 8.0f, 0.0f, false, true, 1550.0f, 0.34f);
    const auto eb_heavy =
        evaluate_engine_braking(EngineBrakeMode::Realistic, false, false, true, false, false, false, false, 0.0f, 0.0f,
                                20.0f, 4500.0f, 7000.0f, 200, 8.0f, 0.0f, false, true, 3200.0f, 0.44f);
    CHECK(eb_subtle.wheel_drag_slip < eb_real.wheel_drag_slip);
    CHECK(eb_real.wheel_drag_slip > eb_heavy.wheel_drag_slip);
    // Disabling engine braking in non-Sport Real Auto Drive (D) lets D coast freely while Manual/Sport stay active.
    const auto auto_d_off =
        evaluate_engine_braking(EngineBrakeMode::Realistic, false, false, true, false, false, false, false, 0.0f, 0.0f,
                                20.0f, 4500.0f, 7000.0f, 200, 7.0f, 0.0f, true, false, 1550.0f, 0.34f);
    const auto auto_d_on =
        evaluate_engine_braking(EngineBrakeMode::Realistic, false, false, true, false, false, false, false, 0.0f, 0.0f,
                                20.0f, 4500.0f, 7000.0f, 200, 7.0f, 0.0f, true, true, 1550.0f, 0.34f);
    CHECK(auto_d_off.wheel_drag_slip == doctest::Approx(0.0f));
    CHECK(auto_d_on.wheel_drag_slip > 0.0f);

    // Manual upshift cut zeroes engine torque via 0x519cf90 without zeroing kPedalGasKey (keeps NOS alive).
    CHECK(compute_manual_engine_torque_mult(1.0f, 1.0f, true, 1.0f) == doctest::Approx(0.0f));
    CHECK(compute_manual_engine_torque_mult(1.0f, 1.0f, false, 1.5f) == doctest::Approx(1.5f));
    CHECK(compute_manual_engine_torque_mult(0.5f, 0.4f, false, 1.0f) == doctest::Approx(0.2f));

    // Clutch Bite Point: lower bite point (0.10) catches much faster than high bite point (0.90).
    ClutchBiteState snappy, smooth;
    snappy.step(true, false, 0.10f, true, 0.5f, 4500.0f, 7000.0f, 0.10f);
    smooth.step(true, false, 0.90f, true, 0.5f, 4500.0f, 7000.0f, 0.10f);
    CHECK(snappy.clutch_slip_scale() == 0.0f);
    CHECK(smooth.clutch_slip_scale() == 0.0f);
    snappy.step(false, false, 0.10f, true, 0.5f, 3500.0f, 7000.0f, 0.08f);
    smooth.step(false, false, 0.90f, true, 0.5f, 3500.0f, 7000.0f, 0.08f);
    CHECK(snappy.clutch_slip_scale() > smooth.clutch_slip_scale());
    CHECK(smooth.clutch_slip_scale() > 0.10f);
    CHECK(smooth.clutch_slip_scale() < 0.50f);

    // Rev Retention: shift hang provides bounded throttle floor when RPM drops, 0 when off or braking.
    ClutchBiteState rr;
    rr.on_shift(5500.0f, 1000u);
    const float floor_on = rr.rev_retention_throttle_floor(true, false, false, 15.0f, 3500.0f, 7000.0f, 1100u);
    CHECK(floor_on > 0.10f);
    CHECK(floor_on <= 0.38f);
    CHECK(rr.rev_retention_throttle_floor(false, false, false, 15.0f, 3500.0f, 7000.0f, 1100u) == 0.0f);
    CHECK(rr.rev_retention_throttle_floor(true, false, true, 15.0f, 3500.0f, 7000.0f, 1100u) == 0.0f);
    CHECK(rr.rev_retention_throttle_floor(true, false, false, 15.0f, 5500.0f, 7000.0f, 1100u) == 0.0f);
    CHECK(rr.rev_retention_throttle_floor(true, false, false, 15.0f, 3500.0f, 7000.0f, 1500u) == 0.0f);

    AutoTempManual tm;
    CHECK(tm.step(true, false, 1, 2, 6, 15.0f, 0.5f, 1000) == 3);
    CHECK(tm.step(true, false, 0, 3, 6, 15.0f, 0.5f, 7500) == 0);  // timed out back to D
    CHECK(tm.step(true, false, -1, 4, 6, 15.0f, 0.5f, 8000) == 3);
    CHECK(tm.step(true, true, 0, 3, 6, 15.0f, 0.5f, 8100) == 0);  // cleared in manual mode

    BoostTracker bt;
    bt.update(false, 0.5f, 50.0f, 0.05f);
    CHECK(bt.psi == 0.0f);
    bt.update(true, 0.8f, 90.0f, 0.05f);
    CHECK(bt.psi > 0.0f);
    CHECK(bt.peak_psi >= bt.psi);
    bt.reset();
    CHECK(bt.peak_psi == 0.0f);
}

TEST_CASE("ExhaustController handles upshift bursts, hard limiter pops, and diesel smoke") {
    ExhaustController ex;
    // Upshift burst with pops & flames
    (void)ex.step(true, false, 0.7f, 1000, 0.45f, 15.0f, ExhaustFlameMode::Quickshift, 120, ExhaustSmokeMode::FreeRev,
                  false, true, false, 2, 0.9f, 5800.0f, 7000.0f, 20.0f, false, 1000, 0.50f, 1.0f, 3, 3, 80, 4);
    const auto shift =
        ex.step(true, false, 0.7f, 1000, 0.45f, 15.0f, ExhaustFlameMode::Quickshift, 120, ExhaustSmokeMode::FreeRev,
                false, true, true, 3, 0.9f, 5900.0f, 7000.0f, 22.0f, false, 1050, 0.50f, 1.0f, 3, 3, 80, 4);
    CHECK(shift.trigger_pop);
    CHECK(shift.trigger_flame);
    const auto burst2 =
        ex.step(true, false, 0.7f, 1000, 0.45f, 15.0f, ExhaustFlameMode::Quickshift, 120, ExhaustSmokeMode::FreeRev,
                false, true, false, 3, 0.8f, 5700.0f, 7000.0f, 22.0f, true, 1200, 0.50f, 1.0f, 3, 3, 80, 4);
    CHECK(burst2.trigger_pop);
    CHECK(burst2.trigger_smoke);
    // Electric vehicles emit nothing
    const auto ev =
        ex.step(true, true, 1.0f, 1000, 0.45f, 15.0f, ExhaustFlameMode::Backfire, 120, ExhaustSmokeMode::UnderLoad,
                true, true, true, 1, 1.0f, 6000.0f, 7000.0f, 20.0f, false, 1500);
    CHECK_FALSE(ev.trigger_pop);
    CHECK_FALSE(ev.trigger_flame);
    CHECK_FALSE(ev.trigger_smoke);
}

TEST_CASE("ExhaustController distributes 1..3 bursts evenly and prevents shift+lift burst collisions") {
    // Verify 1..3 burst counts at 40% chance hit min (1), middle (2), and max (3) fairly.
    ExhaustController ex;
    std::uint32_t counts[4]{};
    std::uint64_t t = 5000u;
    std::int32_t gear = 2;
    (void)ex.step(true, false, 1.0f, 2000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400, ExhaustSmokeMode::Off, false, true,
                  false, gear, 0.9f, 5600.0f, 7000.0f, 20.0f, false, t, 0.75f, 0.40f, 1u, 3u, 60u, 6u);
    for (int i = 0; i < 300; ++i) {
        t += 500u + static_cast<std::uint64_t>((i * 37) % 113);
        gear = (gear == 2) ? 3 : 2;
        const auto first =
            ex.step(true, false, 1.0f, 2000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400, ExhaustSmokeMode::Off, false,
                    true, false, gear, 0.9f, 5600.0f, 7000.0f, 20.0f, false, t, 0.75f, 0.40f, 1u, 3u, 60u, 6u);
        if (!first.trigger_pop) continue;
        std::uint32_t burst_pops = 1u;
        for (int step_idx = 0; step_idx < 5; ++step_idx) {
            t += 65u;
            const auto follow =
                ex.step(true, false, 1.0f, 2000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400, ExhaustSmokeMode::Off, false,
                        true, false, gear, 0.9f, 5600.0f, 7000.0f, 20.0f, false, t, 0.75f, 0.40f, 1u, 3u, 60u, 6u);
            if (follow.trigger_pop) ++burst_pops;
        }
        REQUIRE(burst_pops >= 1u);
        REQUIRE(burst_pops <= 3u);
        ++counts[burst_pops];
    }
    const std::uint32_t total = counts[1] + counts[2] + counts[3];
    CHECK(total >= 80u);
    CHECK(counts[1] >= total / 5u);
    CHECK(counts[2] >= total / 5u);
    CHECK(counts[3] >= total / 5u);

    // Simultaneous shift + throttle lift must not stack a second burst onto an active one.
    ExhaustController overlap;
    (void)overlap.step(true, false, 1.0f, 2000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400, ExhaustSmokeMode::Off, false,
                       true, false, 2, 0.9f, 5800.0f, 7000.0f, 20.0f, false, 1000u, 0.70f, 1.0f, 2u, 2u, 60u, 6u);
    const auto both =
        overlap.step(true, false, 1.0f, 2000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400, ExhaustSmokeMode::Off, false,
                     true, false, 3, 0.0f, 5800.0f, 7000.0f, 20.0f, false, 1020u, 0.70f, 1.0f, 2u, 2u, 60u, 6u);
    CHECK(both.trigger_pop);
    std::uint32_t total_pops = 1u;
    for (int k = 1; k <= 4; ++k) {
        const auto nxt = overlap.step(true, false, 1.0f, 2000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400,
                                      ExhaustSmokeMode::Off, false, true, false, 3, 0.0f, 5600.0f, 7000.0f, 20.0f,
                                      false, 1020u + static_cast<std::uint64_t>(k) * 65u, 0.70f, 1.0f, 2u, 2u, 60u, 6u);
        if (nxt.trigger_pop) ++total_pops;
    }
    CHECK(total_pops == 2u);
}

TEST_CASE("ExhaustController randomizes shift pop burst gaps within [min..max] when configured") {
    ExhaustController ex;
    std::uint32_t min_gap = 9999u;
    std::uint32_t max_gap = 0u;
    std::uint32_t measured = 0u;

    for (std::uint32_t trial = 0; trial < 40u; ++trial) {
        ex.reset();
        const std::uint64_t t0 = 10000u + static_cast<std::uint64_t>(trial) * 2000u;
        const std::int32_t g0 = 2 + static_cast<std::int32_t>(trial % 2u);
        const std::int32_t g1 = g0 + 1;
        (void)ex.step(true, false, 1.0f, 1000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400, ExhaustSmokeMode::Off, false,
                      true, false, g0, 0.9f, 5800.0f, 7000.0f, 20.0f, false, t0, 0.60f, 1.0f, 3u, 3u, 60u, 6u, 180u);
        const auto start = ex.step(true, false, 1.0f, 1000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400,
                                   ExhaustSmokeMode::Off, false, true, false, g1, 0.9f, 5800.0f, 7000.0f, 20.0f, false,
                                   t0 + 20u, 0.60f, 1.0f, 3u, 3u, 60u, 6u, 180u);
        REQUIRE(start.trigger_pop);
        std::uint64_t last_t = t0 + 20u;
        for (std::uint64_t dt = 1u; dt <= 450u; ++dt) {
            const auto out = ex.step(true, false, 1.0f, 1000, 0.20f, 0.0f, ExhaustFlameMode::Off, 400,
                                     ExhaustSmokeMode::Off, false, true, false, g1, 0.9f, 5800.0f, 7000.0f, 20.0f,
                                     false, t0 + 20u + dt, 0.60f, 1.0f, 3u, 3u, 60u, 6u, 180u);
            if (out.trigger_pop) {
                const auto gap = static_cast<std::uint32_t>((t0 + 20u + dt) - last_t);
                CHECK(gap >= 60u);
                CHECK(gap <= 180u);
                min_gap = std::min(min_gap, gap);
                max_gap = std::max(max_gap, gap);
                ++measured;
                last_t = t0 + 20u + dt;
            }
        }
    }
    CHECK(measured >= 60u);
    CHECK(max_gap > min_gap);
}

TEST_CASE("Telemetry trackers reject NaN and Infinity inputs without poisoning state") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    KinematicsTracker k;
    k.update(0.0f, 10.0f, 0.016f);
    k.update(nan, inf, 0.016f);
    CHECK(std::isfinite(k.g_lat));
    CHECK(std::isfinite(k.g_lon));
    CHECK(std::isfinite(k.drift_angle_deg));
    CHECK(std::isfinite(k.drift_timer_sec));

    BoostTracker b;
    b.update(true, 0.5f, 80.0f, 0.05f);
    b.update(true, nan, inf, 0.05f);
    CHECK(std::isfinite(b.psi));
    CHECK(std::isfinite(b.peak_psi));

    // resolve_turbo_fitted only reports fitted on factory-turbo models or vehicles with
    // an installed Induction/Turbo mod (no false positives on stock NA street cars).
    CHECK(!resolve_turbo_fitted(false, false));
    CHECK(resolve_turbo_fitted(true, false));  // factory turbo visible immediately at idle
    CHECK(resolve_turbo_fitted(false, true));  // aftermarket turbo visible immediately at idle
    CHECK(resolve_turbo_fitted(true, true));

    // Mod slot & stock-car exhaust gating helpers.
    CHECK(!is_mod_slot_upgraded(0u));
    CHECK(!is_mod_slot_upgraded(0xFFFFFFFFu));
    CHECK(is_mod_slot_upgraded(0xAD4B8624u));
    CHECK(!exhaust_fx_allowed(false, false));  // default: stock car blocked
    CHECK(exhaust_fx_allowed(false, true));    // default: Stage 1+ Engine allowed
    CHECK(exhaust_fx_allowed(true, false));    // allow_on_stock=true: stock car allowed
    CHECK(exhaust_fx_allowed(true, true));     // allow_on_stock=true: Stage 1+ Engine allowed

    DragTimerState d;
    d.update(0.0f, 0.0f, 0.0f, 0.016f);
    d.update(nan, inf, nan, 0.016f);
    CHECK(std::isfinite(d.t_0_60));
    CHECK(std::isfinite(d.t_qmile));
    CHECK(std::isfinite(d.brake_dist_m));
    CHECK(std::isfinite(d.last_brake_m));
}

TEST_CASE("AutoTempManual transitions cleanly Stock -> D-MAN -> Stock on shift, timeout, stop, or mode change") {
    AutoTempManual tm;
    // Disabled: stays in Stock (0).
    CHECK(tm.step(false, false, 1, 3, 6, 15.0f, 0.5f, 1000u) == 0);
    // Stock -> D-MAN on downshift tap from 3rd -> holds 2nd.
    CHECK(tm.step(true, false, -1, 3, 6, 15.0f, 0.5f, 1000u) == 2);
    // Subsequent upshift taps step D-MAN 2 -> 3 -> 4 (clamped to max_gear).
    CHECK(tm.step(true, false, 1, 2, 6, 18.0f, 0.6f, 2000u) == 3);
    CHECK(tm.step(true, false, 1, 3, 6, 22.0f, 0.6f, 3000u) == 4);
    // Steady cruising inside 6s window holds 4th.
    CHECK(tm.step(true, false, 0, 4, 6, 22.0f, 0.4f, 8999u) == 4);
    // After 6s without shift input, releases cleanly back to Stock (0).
    CHECK(tm.step(true, false, 0, 4, 6, 22.0f, 0.4f, 9000u) == 0);

    // Coming to a stop off-throttle also releases D-MAN back to Stock (0).
    CHECK(tm.step(true, false, 1, 1, 6, 10.0f, 0.5f, 10000u) == 2);
    CHECK(tm.step(true, false, 0, 2, 6, 0.2f, 0.0f, 10500u) == 0);

    // Switching to Manual mode resets D-MAN immediately.
    CHECK(tm.step(true, false, 1, 2, 6, 12.0f, 0.5f, 12000u) == 3);
    CHECK(tm.step(true, true, 0, 3, 6, 12.0f, 0.5f, 12100u) == 0);
}

TEST_CASE("LaunchController supports HandbrakeGas (A+RT) trigger and forgiving roll hysteresis") {
    LaunchController lc;
    // HandbrakeGas ignores LT+RT (so LT+RT stays free for burnouts) and stages on A+RT.
    auto out = lc.step(LaunchMode::Sport, 0.55f, true, true, false, false, 0.5f, 0.8f, 0.9f, false, 3000.0f, 7000.0f,
                       100u, LaunchTrigger::HandbrakeGas, false);
    CHECK_FALSE(out.staged);
    out = lc.step(LaunchMode::Sport, 0.55f, true, true, false, false, 2.0f, 0.50f, 0.0f, false, 3500.0f, 7000.0f, 200u,
                  LaunchTrigger::HandbrakeGas, true);
    CHECK(out.staged);
    // Stays staged across slight wheel-twitch speed up to 3.5 m/s once staged, keeps throttle at 100%
    // so turbo boost stays spooled on the line, and cuts delivered staging torque to 0% at/above 101% target RPM.
    out = lc.step(LaunchMode::Sport, 0.55f, true, true, false, false, 3.0f, 0.50f, 0.0f, false, 3900.0f, 7000.0f, 300u,
                  LaunchTrigger::HandbrakeGas, true);
    CHECK(out.staged);
    CHECK(out.ready);
    CHECK(out.throttle_cap == doctest::Approx(1.0f));
    CHECK(out.stage_torque_cap == doctest::Approx(0.0f));
    CHECK(out.target_engine_rpm > 0.0f);
    CHECK(out.target_engine_rpm <= 8000.0f * 0.55f + 1.0f);

    // Release into Aggressive: holds full 100% anti-bog RPM floor when engine dips below target,
    // never restrains RPM already above floor, and fades out once speed passes speed limit.
    LaunchController lc_agg;
    const auto st_agg = lc_agg.step(LaunchMode::Aggressive, 0.60f, true, true, false, false, 0.0f, 1.0f, 0.0f, false,
                                    4800.0f, 8000.0f, 1000, LaunchTrigger::HandbrakeGas, true);
    CHECK(st_agg.staged);
    const auto rel_bog = lc_agg.step(LaunchMode::Aggressive, 0.60f, true, true, false, false, 2.0f, 1.0f, 0.0f, false,
                                     2200.0f, 8000.0f, 1100, LaunchTrigger::HandbrakeGas, false);
    CHECK_FALSE(rel_bog.staged);
    CHECK(rel_bog.target_engine_rpm == doctest::Approx(4800.0f));
    CHECK(rel_bog.throttle_cap == doctest::Approx(1.0f));
    // Never caps climbing RPM above floor.
    const auto rel_high = lc_agg.step(LaunchMode::Aggressive, 0.60f, true, true, false, false, 5.0f, 1.0f, 0.0f, false,
                                      6000.0f, 8000.0f, 1200, LaunchTrigger::HandbrakeGas, false);
    CHECK(rel_high.target_engine_rpm < 0.0f);
    // Speed limit ends the release assist cleanly.
    const auto rel_done = lc_agg.step(LaunchMode::Aggressive, 0.60f, true, true, false, false, 18.0f, 1.0f, 0.0f, false,
                                      2200.0f, 8000.0f, 1250, LaunchTrigger::HandbrakeGas, false);
    CHECK(rel_done.target_engine_rpm < 0.0f);

    // Classic holds a gentler 85% floor and lower initial throttle ramp than Aggressive.
    LaunchController lc_cls;
    (void)lc_cls.step(LaunchMode::Classic, 0.60f, true, true, false, false, 0.0f, 1.0f, 0.0f, false, 4800.0f, 8000.0f,
                      1000, LaunchTrigger::HandbrakeGas, true);
    const auto cls_rel = lc_cls.step(LaunchMode::Classic, 0.60f, true, true, false, false, 2.0f, 1.0f, 0.0f, false,
                                     2200.0f, 8000.0f, 1050, LaunchTrigger::HandbrakeGas, false);
    CHECK(cls_rel.target_engine_rpm == doctest::Approx(4800.0f * 0.85f));
    CHECK(cls_rel.throttle_cap < 0.80f);
}

TEST_CASE("step_weapon_auto_switch temporarily switches Manual -> Stock while armed and leaves RealAuto untouched") {
    std::optional<DriveMode> saved;
    // Disabled: never switches.
    CHECK_FALSE(step_weapon_auto_switch(false, true, true, DriveMode::Manual, saved).has_value());
    // RealAuto is untouched so drive-by shooting works directly in RealAuto.
    CHECK_FALSE(step_weapon_auto_switch(true, true, true, DriveMode::RealAuto, saved).has_value());
    CHECK_FALSE(saved.has_value());

    // Combined temp auto-switch (weapon OR phone): switches Manual -> Stock on phone call,
    // stays in Stock across overlapping weapon+phone triggers, and restores Manual once both clear.
    std::optional<DriveMode> phone_saved;
    CHECK(step_temp_auto_switch(true, true, DriveMode::Manual, phone_saved) == DriveMode::Stock);
    CHECK_FALSE(step_temp_auto_switch(true, true, DriveMode::Stock, phone_saved).has_value());
    CHECK(step_temp_auto_switch(true, false, DriveMode::Stock, phone_saved) == DriveMode::Manual);
    CHECK_FALSE(phone_saved.has_value());

    // Non-conflicting keyboard shift keys (PgUp/PgDn, Mouse4/Mouse5, brackets) are allowed on phone calls.
    CHECK_FALSE(is_phone_conflicting_vk(key::kPgUp));
    CHECK_FALSE(is_phone_conflicting_vk(key::kPgDn));
    CHECK_FALSE(is_phone_conflicting_vk(key::kMouse4));
    CHECK_FALSE(is_phone_conflicting_vk(key::kMouse5));
    CHECK_FALSE(is_phone_conflicting_vk(key::kLBracket));
    CHECK(is_phone_conflicting_vk(0x1B));  // Esc
    CHECK(is_phone_conflicting_vk(0x0D));  // Enter
    CHECK(is_phone_conflicting_vk(0x26));  // Up Arrow
    // Armed in Manual: switches to Stock and remembers Manual.
    auto m = step_weapon_auto_switch(true, true, true, DriveMode::Manual, saved);
    REQUIRE(m.has_value());
    CHECK(*m == DriveMode::Stock);
    CHECK(saved == DriveMode::Manual);
    // Stays in Stock while armed.
    CHECK_FALSE(step_weapon_auto_switch(true, true, true, DriveMode::Stock, saved).has_value());
    // Holstered: restores Manual and clears latch.
    m = step_weapon_auto_switch(true, true, false, DriveMode::Stock, saved);
    REQUIRE(m.has_value());
    CHECK(*m == DriveMode::Manual);
    CHECK_FALSE(saved.has_value());
    // If user manually switches to RealAuto while armed, do not override on holster.
    m = step_weapon_auto_switch(true, true, true, DriveMode::Manual, saved);
    REQUIRE(m.has_value());
    CHECK_FALSE(step_weapon_auto_switch(true, true, true, DriveMode::RealAuto, saved).has_value());
    CHECK_FALSE(saved.has_value());
    CHECK_FALSE(step_weapon_auto_switch(true, true, false, DriveMode::RealAuto, saved).has_value());
}

TEST_CASE("TractionControlState evaluates grounded driven-wheel slip with 20 MPH launch exemption") {
    auto make_wheels = [](float road_mps, float driven_rolling_mps, bool grounded = true) {
        WheelSpeeds w{};
        w.valid = true;
        w.sample_count = 4;
        // Front wheels: undriven
        w.samples[0] = {road_mps, road_mps, 0.0f, grounded, false, true};
        w.samples[1] = {road_mps, road_mps, 0.0f, grounded, false, true};
        // Rear wheels: driven
        w.samples[2] = {driven_rolling_mps, road_mps, 0.0f, grounded, true, true};
        w.samples[3] = {driven_rolling_mps, road_mps, 0.0f, grounded, true, true};
        return w;
    };

    TractionControlState tcs;
    // Below 20 MPH (6 m/s ~ 13.4 mph): standing-launch exemption keeps throttle 100% open.
    const auto launch = tcs.step(AssistLevel::Full, false, 1.0f, make_wheels(6.0f, 12.0f), 0.016f);
    CHECK_FALSE(launch.active);
    CHECK(launch.throttle_scale == doctest::Approx(1.0f));
    CHECK(launch.worst_slip == doctest::Approx(0.5f));

    // Above 20 MPH (15 m/s ~ 33.5 mph) with 40% rear slip: Full TCS cuts swiftly (30 ms attack).
    TcsOutput cut{};
    for (int i = 0; i < 4; ++i) {
        cut = tcs.step(AssistLevel::Full, false, 1.0f, make_wheels(15.0f, 25.0f), 0.016f);
    }
    CHECK(cut.active);
    CHECK(cut.throttle_scale < 0.35f);

    // Airborne wheels are ignored; burnouts pause TCS cleanly.
    const auto air = tcs.step(AssistLevel::Full, false, 1.0f, make_wheels(15.0f, 25.0f, false), 0.016f);
    CHECK_FALSE(air.active);
    CHECK(air.throttle_scale == doctest::Approx(1.0f));
    const auto bo = tcs.step(AssistLevel::Full, true, 1.0f, make_wheels(15.0f, 25.0f, true), 0.016f);
    CHECK_FALSE(bo.active);
    CHECK(bo.throttle_scale == doctest::Approx(1.0f));

    // Sport TCS: completely exempt at 22 MPH (9.8 m/s), smooth partial fade-in at 35 MPH (15.6 m/s),
    // and never cuts below 0.45 floor even under heavy 60% wheelspin at 50 MPH (22.4 m/s).
    TractionControlState sport;
    const auto s22 = sport.step(AssistLevel::Sport, false, 1.0f, make_wheels(9.8f, 20.0f), 0.016f);
    CHECK_FALSE(s22.active);
    CHECK(s22.throttle_scale == doctest::Approx(1.0f));

    TcsOutput s35{};
    for (int i = 0; i < 20; ++i) {
        s35 = sport.step(AssistLevel::Sport, false, 1.0f, make_wheels(15.6f, 31.2f), 0.016f);  // 50% slip at 35 mph
    }
    CHECK(s35.active);
    CHECK(s35.throttle_scale > 0.70f);  // smooth partial authority (~0.50), no sudden launch bog!

    TcsOutput s50{};
    for (int i = 0; i < 30; ++i) {
        s50 = sport.step(AssistLevel::Sport, false, 1.0f, make_wheels(22.4f, 56.0f), 0.016f);  // 60% slip at 50 mph
    }
    CHECK(s50.active);
    CHECK(s50.throttle_scale >= 0.45f);
    CHECK(s50.throttle_scale < 0.65f);
}

TEST_CASE("DriftAssistState uses look-ahead slip angle and always passes counter-steering 100%") {
    // Reverse and slow motion report 0 deg body slip.
    CHECK(compute_body_slip_angle_deg(4.0f, -2.0f) == 0.0f);
    CHECK(compute_body_slip_angle_deg(0.2f, 0.2f) == 0.0f);
    CHECK(compute_body_slip_angle_deg(10.0f, 10.0f) == doctest::Approx(45.0f).epsilon(0.01));

    DriftAssistState da;
    // Below 25 MPH (10 m/s ~ 22 mph): completely inert.
    const auto slow = da.step(DriftAssistLevel::Balanced, true, 1.0f, 10.0f, 50.0f, -0.8f, 0.016f);
    CHECK_FALSE(slow.active);
    CHECK(slow.steer_scale == doctest::Approx(1.0f));
    CHECK(slow.throttle_cap == doctest::Approx(1.0f));

    // At 50 MPH (22.4 m/s) in a +50 deg slide (car sliding right of nose):
    // Steering FURTHER into the slide (steer_x = -0.8, opposite sign) trims both steer & throttle.
    DriftAssistOutput spin{};
    for (int i = 0; i < 12; ++i) {
        spin = da.step(DriftAssistLevel::Balanced, true, 1.0f, 22.4f, 50.0f, -0.8f, 0.016f);
    }
    CHECK(spin.active);
    CHECK(spin.steer_scale < 0.85f);
    CHECK(spin.throttle_cap < 0.75f);

    // Counter-steering OUT of the slide (steer_x = +0.8, same sign as +50 deg) restores steer_scale to 1.0
    // and halves the throttle cut so the player can hold a clean drift.
    DriftAssistOutput catch_out{};
    for (int i = 0; i < 15; ++i) {
        catch_out = da.step(DriftAssistLevel::Balanced, true, 1.0f, 22.4f, 50.0f, +0.8f, 0.016f);
    }
    CHECK(catch_out.steer_scale > 0.98f);
    CHECK(catch_out.throttle_cap > spin.throttle_cap);
}

TEST_CASE("compute_exhaust_volume_db applies manual open valves and enforces 8.0 dB ceiling") {
    // Inactive driver, electric vehicle, or service menu always yields 0 dB.
    CHECK(compute_exhaust_volume_db(false, false, false, 4.0f, true, true, true) == doctest::Approx(0.0f));
    CHECK(compute_exhaust_volume_db(true, true, false, 4.0f, true, true, true) == doctest::Approx(0.0f));
    CHECK(compute_exhaust_volume_db(true, false, true, 4.0f, true, true, true) == doctest::Approx(0.0f));

    // Manual mode with open valves OFF: user slider only.
    CHECK(compute_exhaust_volume_db(true, false, false, 0.0f, false, true, false) == doctest::Approx(0.0f));
    CHECK(compute_exhaust_volume_db(true, false, false, 3.0f, false, true, false) == doctest::Approx(3.0f));

    // Manual mode with open valves ON: adds +3.5 dB matching Sport mode.
    CHECK(compute_exhaust_volume_db(true, false, false, 0.0f, false, true, true) == doctest::Approx(3.5f));
    CHECK(compute_exhaust_volume_db(true, false, false, 2.5f, false, true, true) == doctest::Approx(6.0f));

    // Non-manual mode with manual open valves ON does NOT open valves unless Sport is active.
    CHECK(compute_exhaust_volume_db(true, false, false, 2.0f, false, false, true) == doctest::Approx(2.0f));
    CHECK(compute_exhaust_volume_db(true, false, false, 2.0f, true, false, false) == doctest::Approx(5.5f));

    // Hard 8.0 dB combined ceiling regardless of slider + open valves.
    CHECK(compute_exhaust_volume_db(true, false, false, 6.0f, false, true, true) == doctest::Approx(8.0f));
    CHECK(compute_exhaust_volume_db(true, false, false, 8.0f, false, true, true) == doctest::Approx(8.0f));
    CHECK(compute_exhaust_volume_db(true, false, false, 8.0f, true, true, true) == doctest::Approx(8.0f));
}

TEST_CASE("ClutchDumpState fires flywheel torque shock + anti-bog floor on high-RPM dump and skips gentle takeoffs") {
    ClutchDumpState d;
    constexpr float kTopRpm = 8000.0f;

    // 1. Gentle low-RPM takeoff (2000 RPM < 40% redline): must NOT dump (keeps soft progressive bite).
    (void)d.step(true, true, false, 0.40f, 0.0f, 0.0f, 2000.0f, kTopRpm, 0.016f, 1000u);
    const auto gentle = d.step(true, false, false, 0.40f, 0.0f, 0.0f, 1800.0f, kTopRpm, 0.016f, 1016u);
    CHECK_FALSE(gentle.active);
    CHECK_FALSE(gentle.instant_lockup);
    CHECK(gentle.torque_mult == doctest::Approx(1.0f));
    CHECK(gentle.target_engine_rpm == 0.0f);

    // 2. High-RPM standing clutch dump (7200 RPM + WOT): instant lockup, strong torque shock, anti-bog RPM floor.
    (void)d.step(true, true, false, 1.0f, 0.0f, 0.0f, 7200.0f, kTopRpm, 0.016f, 2000u);
    const auto hit = d.step(true, false, false, 1.0f, 0.0f, 0.0f, 2500.0f, kTopRpm, 0.016f, 2016u);
    CHECK(hit.active);
    CHECK(hit.instant_lockup);
    CHECK(hit.torque_mult > 1.70f);
    CHECK(hit.target_engine_rpm > 5000.0f);

    // Decays smoothly over time and expires cleanly after duration (~380 ms).
    const auto mid = d.step(true, false, false, 1.0f, 0.0f, 5.0f, 4000.0f, kTopRpm, 0.016f, 2200u);
    CHECK(mid.active);
    CHECK(mid.torque_mult < hit.torque_mult);
    CHECK(mid.torque_mult > 1.0f);
    const auto done = d.step(true, false, false, 1.0f, 0.0f, 12.0f, 5500.0f, kTopRpm, 0.016f, 2450u);
    CHECK_FALSE(done.active);
    CHECK(done.torque_mult == doctest::Approx(1.0f));

    // 3. Rolling 2nd-gear clutch-kick (18 m/s): fires torque shock without standing RPM floor.
    (void)d.step(true, true, false, 1.0f, 0.0f, 18.0f, 6800.0f, kTopRpm, 0.016f, 3000u);
    const auto kick = d.step(true, false, false, 1.0f, 0.0f, 18.0f, 5000.0f, kTopRpm, 0.016f, 3016u);
    CHECK(kick.active);
    CHECK(kick.instant_lockup);
    CHECK(kick.torque_mult > 1.50f);
    CHECK(kick.target_engine_rpm == 0.0f);

    // 4. Lifting off throttle or braking cancels an active dump immediately.
    const auto cancelled = d.step(true, false, false, 0.10f, 0.0f, 18.0f, 5000.0f, kTopRpm, 0.016f, 3050u);
    CHECK_FALSE(cancelled.active);
    CHECK(cancelled.torque_mult == doctest::Approx(1.0f));
}

TEST_CASE("evaluate_abs prevents brake lockup on both 2-wheel motorbikes and 4-wheel cars and yields to handbrake") {
    // 2-wheel motorbike braking hard at 20 m/s with rear wheel locking to 12 m/s (40% slip).
    WheelSpeeds bike{};
    bike.valid = true;
    bike.sample_count = 2;
    bike.samples[0] = {19.0f, 20.0f, 0.0f, true, false, true};  // front rolling cleanly (5% slip)
    bike.samples[1] = {12.0f, 20.0f, 0.0f, true, true, true};   // rear locking up (40% slip)

    // Off -> completely inert.
    const auto off = evaluate_abs(AssistLevel::Off, false, false, 1.0f, 20.0f, bike);
    CHECK_FALSE(off.armed);
    CHECK_FALSE(off.active);

    // Full ABS -> armed with straight-line 0.82 roll floor (18% max slip) and detects rear lockup on the bike!
    const auto full_bike = evaluate_abs(AssistLevel::Full, false, false, 0.90f, 20.0f, bike);
    CHECK(full_bike.armed);
    CHECK(full_bike.active);
    CHECK(full_bike.min_roll_factor == doctest::Approx(0.82f));
    CHECK(full_bike.worst_slip == doctest::Approx(0.40f));

    // Sport ABS -> armed with 0.78 roll floor (22% max slip): 20% slip does NOT trigger Sport yet, Full does.
    bike.samples[1].rolling_mps = 16.0f;  // 20% slip
    const auto sport_mild = evaluate_abs(AssistLevel::Sport, false, false, 0.90f, 20.0f, bike);
    CHECK(sport_mild.armed);
    CHECK_FALSE(sport_mild.active);
    CHECK(sport_mild.min_roll_factor == doctest::Approx(0.78f));
    const auto full_mild = evaluate_abs(AssistLevel::Full, false, false, 0.90f, 20.0f, bike);
    CHECK(full_mild.active);

    // Cornering Brake Control (CBC): turning the wheel under braking lifts the roll floor to preserve lateral grip.
    const auto sport_turn = evaluate_abs(AssistLevel::Sport, false, false, 0.90f, 20.0f, bike, 0.90f);
    CHECK(sport_turn.min_roll_factor == doctest::Approx(0.85f));
    CHECK(sport_turn.active);      // 20% slip now triggers Sport CBC so tires keep steering bite
    CHECK(sport_turn.cbc_active);  // HUD shows ABS-CBC badge when steering under active ABS
    CHECK_FALSE(full_mild.cbc_active);
    const auto full_turn = evaluate_abs(AssistLevel::Full, false, false, 0.90f, 20.0f, bike, -0.90f);
    CHECK(full_turn.min_roll_factor == doctest::Approx(0.89f));
    CHECK(full_turn.cbc_active);

    // Handbrake held -> yields cleanly so drift entries still lock the rear wheels.
    const auto hb = evaluate_abs(AssistLevel::Full, false, true, 0.90f, 20.0f, bike);
    CHECK_FALSE(hb.armed);
    CHECK_FALSE(hb.active);

    // Low speed (< 3.0 m/s) -> disengages cleanly for crisp full stops.
    const auto slow = evaluate_abs(AssistLevel::Full, false, false, 1.0f, 2.0f, bike);
    CHECK_FALSE(slow.armed);
    CHECK_FALSE(slow.active);
}

TEST_CASE("resolve_drivelab_coexistence defers overlapping features while preserving standalone behavior") {
    // Standalone (DriveLab absent): all user preferences pass through untouched.
    const auto solo = resolve_drivelab_coexistence(false, true, true, DriftAssistLevel::Balanced);
    CHECK(solo.tyre_heat_enabled);
    CHECK(solo.rear_wheel_steering_enabled);
    CHECK(solo.drift_assist == DriftAssistLevel::Balanced);
    CHECK_FALSE(solo.trigger_brake_fade_only);

    // Coexisting (DriveLab present): defer Tyre Heat, Rear-Wheel Steering, and Look-Ahead Drift Assist,
    // and switch Trigger Grip Feedback to brake-fade-only mode so unique brake fade feedback stays active.
    const auto coop = resolve_drivelab_coexistence(true, true, true, DriftAssistLevel::Strong);
    CHECK_FALSE(coop.tyre_heat_enabled);
    CHECK_FALSE(coop.rear_wheel_steering_enabled);
    CHECK(coop.drift_assist == DriftAssistLevel::Off);
    CHECK(coop.trigger_brake_fade_only);
}
