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

TEST_CASE("BrakeHeatModel heats from kinetic energy, scales with mass, and cools faster with airflow") {
    BrakeHeatModel m;
    BrakeHeatInput in{};
    in.mode = BrakeFadeMode::Realistic;  // Cast Iron
    in.brake_input = 1.0f;
    in.speed_mps = 45.0f;
    in.vehicle_mass_kg = 1600.0f;
    in.wheel_count = 4;
    in.grounded = {true, true, true, true, false, false, false, false};

    // Stationary or exempt (Launch Control / Burnout) must stay at ambient 25 C with zero glow.
    BrakeHeatInput stopped = in;
    stopped.speed_mps = 0.0f;
    CHECK(m.step(stopped, 0.1f).peak_temp_c == doctest::Approx(25.0f));
    BrakeHeatInput exempt = in;
    exempt.exempt = true;
    CHECK(m.step(exempt, 0.1f).peak_temp_c == doctest::Approx(25.0f));

    // Single moderate braking burst stays below Draper glow onset (no arcady instant glow).
    BrakeHeatOutput short_out{};
    for (int i = 0; i < 30; ++i) {
        short_out = m.step(in, 0.05f);
    }
    CHECK(short_out.wheel_temp_c[0] > short_out.wheel_temp_c[2]);
    CHECK(short_out.wheel_glow_c[0] == doctest::Approx(0.0f));

    // Sustained hard high-speed braking heats Cast Iron past 620 C into visible glow and fade.
    BrakeHeatOutput out{};
    for (int i = 0; i < 140; ++i) {
        out = m.step(in, 0.05f);
    }
    CHECK(out.peak_temp_c >= 620.0f);
    CHECK(out.wheel_glow_c[0] >= 550.0f);
    CHECK(out.hot);
    CHECK(out.fading);
    CHECK(out.brake_mult < 0.80f);
    CHECK(out.brake_mult >= 0.49f);
    CHECK(out.judder > 0.30f);

    // Live drivetrain brake-bias: AWD shares more rear braking energy than FWD.
    BrakeHeatModel awd_m;
    BrakeHeatModel fwd_m;
    BrakeHeatInput awd_in = in;
    awd_in.driven = {true, true, true, true, false, false, false, false};
    BrakeHeatInput fwd_in = in;
    fwd_in.driven = {true, true, false, false, false, false, false, false};
    BrakeHeatOutput awd_out{};
    BrakeHeatOutput fwd_out{};
    for (int i = 0; i < 100; ++i) {
        awd_out = awd_m.step(awd_in, 0.05f);
        fwd_out = fwd_m.step(fwd_in, 0.05f);
    }
    CHECK(awd_out.wheel_temp_c[2] > fwd_out.wheel_temp_c[2] + 40.0f);
    CHECK(awd_out.wheel_temp_c[0] > awd_out.wheel_temp_c[2]);

    // Carbon Ceramic stays fade-free and cooler under identical stops compared to Cast Iron.
    BrakeHeatModel ccb_m;
    BrakeHeatInput ccb_in = in;
    ccb_in.mode = BrakeFadeMode::Subtle;  // Carbon Ceramic
    BrakeHeatOutput ccb_out{};
    for (int i = 0; i < 90; ++i) {
        ccb_out = ccb_m.step(ccb_in, 0.05f);
    }
    CHECK(ccb_out.brake_mult == doctest::Approx(1.0f));
    CHECK_FALSE(ccb_out.fading);

    // Low-speed safety restore: even when glowing hot, stopping below 1.5 m/s keeps 100% brake hold.
    BrakeHeatInput low_spd = in;
    low_spd.speed_mps = 1.0f;
    const BrakeHeatOutput hold_out = m.step(low_spd, 0.02f);
    CHECK(hold_out.brake_mult == doctest::Approx(1.0f));

    // Highway airflow cools faster than sitting still.
    BrakeHeatModel still_m;
    BrakeHeatModel air_m;
    const std::array<float, 8> hot_seed = {750.0f, 750.0f, 650.0f, 650.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    still_m.seed_from_native(hot_seed, 4);
    air_m.seed_from_native(hot_seed, 4);
    BrakeHeatInput cool_in = in;
    cool_in.brake_input = 0.0f;
    cool_in.speed_mps = 0.0f;
    for (int i = 0; i < 150; ++i) {
        (void)still_m.step(cool_in, 0.1f);
    }
    cool_in.speed_mps = 35.0f;
    for (int i = 0; i < 150; ++i) {
        (void)air_m.step(cool_in, 0.1f);
    }
    CHECK(air_m.peak_temp_c() + 25.0f < still_m.peak_temp_c());

    // Heavier vehicle heats rotors faster than a lightweight vehicle under identical braking.
    BrakeHeatModel light_m;
    BrakeHeatModel heavy_m;
    BrakeHeatInput light_in = in;
    light_in.vehicle_mass_kg = 900.0f;
    BrakeHeatInput heavy_in = in;
    heavy_in.vehicle_mass_kg = 2800.0f;
    for (int i = 0; i < 40; ++i) {
        (void)light_m.step(light_in, 0.05f);
        (void)heavy_m.step(heavy_in, 0.05f);
    }
    CHECK(heavy_m.peak_temp_c() > light_m.peak_temp_c() * 1.15f);

    // Off mode resets to ambient and returns 1.0 multiplier.
    BrakeHeatInput off_in = in;
    off_in.mode = BrakeFadeMode::Off;
    const BrakeHeatOutput off_out = m.step(off_in, 0.05f);
    CHECK(off_out.brake_mult == doctest::Approx(1.0f));
    CHECK(off_out.peak_temp_c == doctest::Approx(25.0f));
}

TEST_CASE("BrakeHeatModel scales cooling with ambient temperature, rain, wet puddles, and rotor material") {
    // Baseline dry normal (25 C) is 1.00x across all three rotor compounds.
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Subtle, 25.0f, 0.0f, 0.0f, 25.0f) == doctest::Approx(1.0f));
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 0.0f, 0.0f, 25.0f) == doctest::Approx(1.0f));
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Strong, 25.0f, 0.0f, 0.0f, 25.0f) == doctest::Approx(1.0f));

    // Cold air boosts cooling (> 1.05x); hot air reduces it (< 0.96x).
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 5.0f, 0.0f, 0.0f, 25.0f) > 1.07f);
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 40.0f, 0.0f, 0.0f, 25.0f) < 0.96f);

    // Full rain while rolling boosts cooling by +15% (Carbon Ceramic), +12% (Cast Iron), +8% (Heavy Heat Soak).
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Subtle, 25.0f, 1.0f, 0.0f, 25.0f) == doctest::Approx(1.15f));
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 1.0f, 0.0f, 25.0f) == doctest::Approx(1.12f));
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Strong, 25.0f, 1.0f, 0.0f, 25.0f) == doctest::Approx(1.08f));

    // Wet road puddles boost cooling when rolling, not when parked stationary.
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 0.0f, 1.0f, 0.0f) == doctest::Approx(1.0f));
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 0.0f, 1.0f, 25.0f) == doctest::Approx(1.084f));

    // Shallow creek / flooded road crossings quench rotors even in clear dry weather.
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 0.0f, 0.0f, 8.0f, 0.02f) ==
          doctest::Approx(1.0f));
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 0.0f, 0.0f, 8.0f, 0.14f) > 1.55f);
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 0.0f, 0.0f, 20.0f, 0.25f) ==
          doctest::Approx(2.50f));
    CHECK(brake_convective_cooling_mult(BrakeFadeMode::Realistic, 25.0f, 0.0f, 0.0f, 0.0f, 0.25f) ==
          doctest::Approx(2.125f));

    // End-to-end rotor cooldown: cold rain cools a 750 C Cast Iron rotor faster than hot dry air,
    // and crossing shallow water in clear weather cools dramatically faster than dry road at the same speed.
    BrakeHeatModel hot_dry;
    BrakeHeatModel cold_rain;
    BrakeHeatModel dry_slow;
    BrakeHeatModel creek_cross;
    const std::array<float, 8> seed = {750.0f, 750.0f, 650.0f, 650.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    hot_dry.seed_from_native(seed, 4);
    cold_rain.seed_from_native(seed, 4);
    dry_slow.seed_from_native(seed, 4);
    creek_cross.seed_from_native(seed, 4);

    BrakeHeatInput dry_in{};
    dry_in.mode = BrakeFadeMode::Realistic;
    dry_in.speed_mps = 25.0f;
    dry_in.grounded = {true, true, true, true, false, false, false, false};
    dry_in.ambient_temp_c = 40.0f;

    BrakeHeatInput rain_in = dry_in;
    rain_in.ambient_temp_c = 5.0f;
    rain_in.rain_level = 1.0f;

    BrakeHeatInput dry_slow_in = dry_in;
    dry_slow_in.ambient_temp_c = 25.0f;
    dry_slow_in.speed_mps = 10.0f;

    BrakeHeatInput water_in = dry_slow_in;
    water_in.water_submerged = 0.25f;

    for (int i = 0; i < 300; ++i) {
        (void)hot_dry.step(dry_in, 0.1f);
        (void)cold_rain.step(rain_in, 0.1f);
        (void)dry_slow.step(dry_slow_in, 0.1f);
        (void)creek_cross.step(water_in, 0.1f);
    }
    CHECK(cold_rain.peak_temp_c() + 20.0f < hot_dry.peak_temp_c());
    CHECK(creek_cross.peak_temp_c() + 35.0f < dry_slow.peak_temp_c());
}
