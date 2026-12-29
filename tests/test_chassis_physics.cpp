#include <doctest/doctest.h>

#include "core/chassis_physics.hpp"

using namespace mt;

TEST_CASE("TyreHeatModel keeps stock grip below threshold, degrades on heavy scrub, and cools back down") {
    TyreHeatModel th;
    CHECK(th.grip() == doctest::Approx(1.0f));

    // Normal light driving (0.5 m/s scrub) stays at 0 heat and 1.0 stock grip.
    for (int i = 0; i < 60; ++i) {
        CHECK(th.step({0.5f, 20.0f, true}, 0.05f) == doctest::Approx(1.0f));
    }
    CHECK(th.heat() == doctest::Approx(0.0f));

    // Sustained burnout/drift scrub heats tyre past 0.35 and reduces grip toward 0.85 (-15%).
    float grip = 1.0f;
    for (int i = 0; i < 120; ++i) {
        grip = th.step({10.0f, 10.0f, true}, 0.05f);
    }
    CHECK(th.heat() > 0.85f);
    CHECK(grip < 0.87f);
    CHECK(grip >= 0.85f);

    // Airborne or clean rolling cools the tyre back toward 1.0 grip.
    for (int i = 0; i < 600; ++i) {
        grip = th.step({0.0f, 20.0f, true}, 0.05f);
    }
    CHECK(th.heat() < 0.35f);
    CHECK(grip == doctest::Approx(1.0f));
}

TEST_CASE("RearSteerModel locates supported cars and steers opposite-phase low / same-phase high") {
    // JOAAT("tempesta") = 0x1044926F (272929391).
    const RearSteerCar* tempesta = find_rear_steer_car(0x1044926Fu);
    REQUIRE(tempesta != nullptr);
    CHECK(tempesta->low_deg == doctest::Approx(3.0f));
    CHECK(tempesta->high_deg == doctest::Approx(1.5f));
    CHECK(find_rear_steer_car(0xDEADBEEFu) == nullptr);

    // Low speed (10 mph): rear steers opposite to front (< 0 when front > 0).
    const float low_t = rear_steer_target(*tempesta, {0.4f, 10.0f, 0.0f, true, true});
    CHECK(low_t < -0.02f);

    // High speed (70 mph): rear steers same-phase with front (> 0 when front > 0).
    const float high_t = rear_steer_target(*tempesta, {0.2f, 70.0f, 0.0f, true, true});
    CHECK(high_t > 0.01f);

    // Deep slide at speed fades rear steer out cleanly so it never fights drifting.
    const float slide_t = rear_steer_target(*tempesta, {0.2f, 70.0f, 18.0f, true, true});
    CHECK(slide_t == doctest::Approx(0.0f));

    // Slew-rate limited straightening when turned off.
    RearSteerModel rs;
    float a = 0.0f;
    for (int i = 0; i < 30; ++i) {
        a = rs.step(*tempesta, {0.4f, 10.0f, 0.0f, true, true}, 0.02f);
    }
    CHECK(a < -0.04f);
    const float a_off_1 = rs.step(*tempesta, {0.4f, 10.0f, 0.0f, true, false}, 0.02f);
    CHECK(a_off_1 > a);
    CHECK(a_off_1 < 0.0f);
    for (int i = 0; i < 30; ++i) {
        a = rs.step(*tempesta, {0.4f, 10.0f, 0.0f, true, false}, 0.02f);
    }
    CHECK(a == doctest::Approx(0.0f));
}
