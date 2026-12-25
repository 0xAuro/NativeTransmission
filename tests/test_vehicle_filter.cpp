#include <doctest/doctest.h>

#include "core/vehicle_filter.hpp"

using namespace mt;

TEST_CASE("model_hash64 matches verified build 1.0.2.1 64-bit model keys") {
    // Verified 64-bit MurmurHash3_x64_128 low64 model keys from build 1.0.2.1
    CHECK(model_hash64("apc") == 0x3E44C05A19E2EBBDULL);
    CHECK(model_hash64("buzzard") == 0x964E35F77D2E6F77ULL);
    CHECK(model_hash64("tempesta") == 0xC5DFEB180225A12AULL);
    CHECK(model_hash64("coquette4") == 0x96F79E5E3405B7E9ULL);
    CHECK(model_hash64("bison1800") == 0x090032E09079F6FEULL);
    CHECK(model_hash64("granger3600lx") == 0xEAA63C6E490A96D5ULL);

    // Case-insensitive and backslash normalization
    CHECK(model_hash64("COQUETTE4") == model_hash64("coquette4"));
    CHECK(model_hash64("Buzzard") == model_hash64("buzzard"));
    CHECK(model_hash64("a\\b") == model_hash64("a/b"));

    // Multi-block (>= 16 byte) input exercises full 16-byte loop + tail
    CHECK(model_hash64("inflatableflamingo") != 0ULL);
    CHECK(model_hash64("inflatableflamingo") == model_hash64("INFLATABLEFLAMINGO"));
    CHECK(model_hash64("") == 0ULL);
}

TEST_CASE("is_factory_turbo_model identifies 64-bit factory turbo models") {
    CHECK(is_factory_turbo_model(model_hash64("coquette4")));
    CHECK(is_factory_turbo_model(model_hash64("comet7")));
    CHECK(is_factory_turbo_model(model_hash64("bison3800")));
    CHECK_FALSE(is_factory_turbo_model(0u));
    CHECK_FALSE(is_factory_turbo_model(model_hash64("sanchez")));
    CHECK_FALSE(is_factory_turbo_model(model_hash64("futo")));
}

TEST_CASE("is_excluded_non_geared_model excludes scooters, bicycles, boats, planes, helis, trains, wheelchairs") {
    // Scooters, mopeds, wheelchairs
    CHECK(is_excluded_non_geared_model(model_hash64("nimbe")));
    CHECK(is_excluded_non_geared_model(model_hash64("ragno")));
    CHECK(is_excluded_non_geared_model(model_hash64("eboost")));
    CHECK(is_excluded_non_geared_model(model_hash64("mobilityscooter")));
    CHECK(is_excluded_non_geared_model(model_hash64("wheelchair")));
    CHECK(is_excluded_non_geared_model(model_hash64("faggio")));

    // Bicycles
    CHECK(is_excluded_non_geared_model(model_hash64("bmx")));
    CHECK(is_excluded_non_geared_model(model_hash64("cruiser")));
    CHECK(is_excluded_non_geared_model(model_hash64("crusher")));
    CHECK(is_excluded_non_geared_model(model_hash64("erode")));
    CHECK(is_excluded_non_geared_model(model_hash64("lombike")));
    CHECK(is_excluded_non_geared_model(model_hash64("scorcher")));
    CHECK(is_excluded_non_geared_model(model_hash64("tribike")));

    // Planes, helicopters, boats, trains
    CHECK(is_excluded_non_geared_model(model_hash64("dodo")));
    CHECK(is_excluded_non_geared_model(model_hash64("buzzard")));
    CHECK(is_excluded_non_geared_model(model_hash64("inflatableflamingo")));
    CHECK(is_excluded_non_geared_model(model_hash64("kayak")));
    CHECK(is_excluded_non_geared_model(model_hash64("seashark")));
    CHECK(is_excluded_non_geared_model(model_hash64("metrotrain2")));

    // Geared motorcycles and cars must NOT be excluded
    CHECK_FALSE(is_excluded_non_geared_model(0u));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("alvinov1")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("aphid")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("avarus")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("carbonrs")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("cliffhanger")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("double")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("enduro")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("esskey")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("fcr")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("lectro")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("manchez")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("nightblade2")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("pulsebike")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("sanchez")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("sfb1000")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("sovereign107")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("zombieb")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("coquette4")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("bison1800")));
    CHECK_FALSE(is_excluded_non_geared_model(model_hash64("phantom3")));
}

TEST_CASE("evaluate_vehicle_eligibility allows cars, trucks, ATVs, and motorcycles") {
    SUBCASE("Sports car") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("coquette4");
        in.vehicle_class = 6;
        in.type_probes_ok = true;
        in.is_car = true;
        in.has_ecs_id = true;
        in.has_ecs_gearbox = true;

        const VehicleEligibilityResult r = evaluate_vehicle_eligibility(in);
        CHECK(r.eligible);
        CHECK_FALSE(r.heavy_truck);
        CHECK_FALSE(r.is_motorcycle);
        CHECK_FALSE(r.model_excluded);
        CHECK_FALSE(r.no_ecs_gearbox);
    }

    SUBCASE("Heavy truck sets heavy_truck flag") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("phantom3");
        in.vehicle_class = 20;  // Commercial
        in.type_probes_ok = true;
        in.is_car = true;
        in.has_ecs_id = true;
        in.has_ecs_gearbox = true;

        const VehicleEligibilityResult r = evaluate_vehicle_eligibility(in);
        CHECK(r.eligible);
        CHECK(r.heavy_truck);
    }

    SUBCASE("Motorcycle in class 8 with is_bike=true and is_car=false is eligible") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("sfb1000");
        in.vehicle_class = 8;
        in.type_probes_ok = true;
        in.is_car = false;
        in.is_bike = true;
        in.has_ecs_id = true;
        in.has_ecs_gearbox = true;

        const VehicleEligibilityResult r = evaluate_vehicle_eligibility(in);
        CHECK(r.eligible);
        CHECK_FALSE(r.heavy_truck);
        CHECK(r.is_motorcycle);
        CHECK_FALSE(r.model_excluded);
    }

    SUBCASE("ATV / quadbike is eligible") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("blazer4");
        in.vehicle_class = 9;
        in.type_probes_ok = true;
        in.is_quadbike = true;
        in.has_ecs_id = true;
        in.has_ecs_gearbox = true;

        const VehicleEligibilityResult r = evaluate_vehicle_eligibility(in);
        CHECK(r.eligible);
        CHECK_FALSE(r.is_motorcycle);
    }
}

TEST_CASE("evaluate_vehicle_eligibility excludes scooters, bicycles, boats, aircraft, trains, and non-geared ECS") {
    SUBCASE("Scooter in class 8 with is_bike=true is excluded by 64-bit model denylist") {
        for (const std::string_view name : {"nimbe", "ragno", "eboost", "mobilityscooter"}) {
            VehicleEligibilityInput in{};
            in.model_hash = model_hash64(name);
            in.vehicle_class = 8;
            in.type_probes_ok = true;
            in.is_bike = true;
            in.has_ecs_id = true;
            in.has_ecs_gearbox = true;

            const VehicleEligibilityResult r = evaluate_vehicle_eligibility(in);
            CHECK_FALSE(r.eligible);
            CHECK(r.model_excluded);
        }
    }

    SUBCASE("Bicycle is excluded by is_bicycle flag and class 13") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("bmx");
        in.vehicle_class = 13;
        in.type_probes_ok = true;
        in.is_bicycle = true;

        const VehicleEligibilityResult r = evaluate_vehicle_eligibility(in);
        CHECK_FALSE(r.eligible);
        CHECK(r.model_excluded);
    }

    SUBCASE("Unknown bicycle without denylist hit is still excluded by native flag or class 13") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("custom_bicycle");
        in.vehicle_class = 13;
        in.type_probes_ok = true;
        in.is_bike = true;

        CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);

        in.vehicle_class = 8;
        in.is_bicycle = true;
        CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
    }

    SUBCASE("Boats, jetskis, helicopters, planes, and trains are excluded") {
        VehicleEligibilityInput base{};
        base.model_hash = model_hash64("custom_craft");
        base.type_probes_ok = true;
        base.is_car = true;  // even if misclassified as car

        {
            auto in = base;
            in.in_boat = true;
            CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
        }
        {
            auto in = base;
            in.is_boat = true;
            CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
        }
        {
            auto in = base;
            in.is_jetski = true;
            CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
        }
        {
            auto in = base;
            in.is_heli = true;
            CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
        }
        {
            auto in = base;
            in.is_plane = true;
            CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
        }
        {
            auto in = base;
            in.is_train = true;
            CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
        }
        for (const std::int32_t bad_class : {14, 15, 16, 21}) {
            auto in = base;
            in.vehicle_class = bad_class;
            CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
        }
    }

    SUBCASE("Non-car/non-bike/non-quadbike type is excluded when type probes succeeded") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("mystery_blimp");
        in.vehicle_class = 0;
        in.type_probes_ok = true;
        in.is_car = false;
        in.is_bike = false;
        in.is_quadbike = false;

        CHECK_FALSE(evaluate_vehicle_eligibility(in).eligible);
    }

    SUBCASE("ECS vehicle without gearbox component is excluded") {
        VehicleEligibilityInput in{};
        in.model_hash = model_hash64("custom_trailer");
        in.vehicle_class = 11;
        in.type_probes_ok = true;
        in.is_car = true;
        in.has_ecs_id = true;
        in.has_ecs_gearbox = false;

        const VehicleEligibilityResult r = evaluate_vehicle_eligibility(in);
        CHECK_FALSE(r.eligible);
        CHECK(r.no_ecs_gearbox);
        CHECK_FALSE(r.heavy_truck);
    }
}
