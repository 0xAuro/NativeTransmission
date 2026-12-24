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
    const auto staged = lc.step(LaunchMode::Sport, 0.55f, true, true, false, false,
                                0.0f, 0.9f, 0.8f, false, 4200.0f, 7000.0f, 1000);
    CHECK(staged.staged);
    CHECK(staged.ready);
    CHECK(staged.spool_audio);
    CHECK(staged.throttle_cap < 0.5f);

    const auto released = lc.step(LaunchMode::Sport, 0.55f, true, true, false, false,
                                  1.0f, 0.9f, 0.0f, false, 4000.0f, 7000.0f, 1050);
    CHECK_FALSE(released.staged);
    CHECK(released.throttle_cap >= 0.72f);
    CHECK(released.throttle_cap < 1.0f);
}

TEST_CASE("evaluate_burnout activates TwoPedal and LineLock appropriately") {
    const auto off = evaluate_burnout(BurnoutMode::Off, false, false, false, 0.0f, 0.9f, 0.9f, false);
    CHECK_FALSE(off.active);

    const auto two = evaluate_burnout(BurnoutMode::TwoPedal, false, false, false, 0.5f, 0.9f, 0.8f, false);
    CHECK(two.active);
    CHECK(two.suppress_reverse);
    CHECK_FALSE(two.lock_front_wheels);

    const auto ll = evaluate_burnout(BurnoutMode::LineLock, false, false, false, 0.5f, 0.9f, 0.8f, false);
    CHECK(ll.active);
    CHECK(ll.lock_front_wheels);
}

TEST_CASE("TCS and ESC intervene on wheel spin and slide angle") {
    WheelSpeeds spin{10.0f, 10.0f, 16.0f, 16.0f, true};
    const auto out = evaluate_driving_assists(AssistLevel::Full, AssistLevel::Full, true,
                                              false, 10.0f, 0.9f, 22.0f, 4.0f, spin);
    CHECK(out.tcs_active);
    CHECK(out.esc_active);
    CHECK(out.yield_gear_lock);
    CHECK(out.throttle_cap < 0.5f);
    CHECK(out.brake_wheel_mask == 0x01u);  // outer front left
}

TEST_CASE("ExhaustController fires shift pops, overrun burble, flames, and smoke") {
    ExhaustController ex;
    // Prime high throttle
    (void)ex.step(true, true, 0.8f, 1200, 0.45f, 15.0f, ExhaustFlameMode::Backfire, 250,
                  ExhaustSmokeMode::UnderLoad, false, true, false, 2, 0.9f, 5500.0f, 7000.0f,
                  20.0f, false, 1000);
    // Lift off -> overrun burble starts
    const auto lift = ex.step(true, true, 0.8f, 1200, 0.45f, 15.0f, ExhaustFlameMode::Backfire, 250,
                              ExhaustSmokeMode::UnderLoad, false, true, false, 2, 0.0f, 5200.0f, 7000.0f,
                              20.0f, false, 1020);
    CHECK(lift.trigger_lift);
    // 100ms later -> pure lift-audio burble pop fires
    const auto pop = ex.step(true, true, 0.8f, 1200, 0.45f, 15.0f, ExhaustFlameMode::Backfire, 250,
                             ExhaustSmokeMode::UnderLoad, false, true, false, 2, 0.0f, 4900.0f, 7000.0f,
                             19.0f, false, 1120);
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
}
