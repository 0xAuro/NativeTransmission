#include <doctest/doctest.h>

#include <array>
#include <limits>
#include <optional>

#include "core/game_facts.hpp"
#include "core/gear_logic.hpp"

using namespace mt;

namespace {

constexpr float kLimit = game::kOverRevLimit;

// Reverse at 0, first at 1, six forward gears (0..=6).
GearboxView gearbox() {
    GearboxView b;
    b.engaged = 2;
    b.wanted = 2;
    b.count = 7;
    b.highest = 6;
    b.lowest = 0;
    b.reverse = 0;
    b.first = 1;
    return b;
}

// Typical road car: 750 / 6000 rpm, ratios R, 1..6.
constexpr std::array<float, 7> kRatios = {-3.5f, 3.2f, 1.9f, 1.3f, 1.0f, 0.8f, 0.65f};
EngineReading engine(float speed) {
    return {0.5f, 78.54f, 628.3f, speed};
}

}  // namespace

// ---- Manual-6: shifts_stay_in_the_forward_range_and_refuse_over_rev ---------

TEST_CASE("shifts stay in the forward range and refuse over-rev") {
    const auto b = gearbox();
    auto free = [](std::int32_t) -> std::optional<float> { return 0.5f; };
    CHECK(decide(b, -1, 1, kLimit, free) == GearChoice{3, 0});
    CHECK(decide(b, 6, 2, kLimit, free) == GearChoice{6, 0});
    CHECK(decide(b, 1, -3, kLimit, free) == GearChoice{0, 0});
    CHECK(decide(b, 0, 1, kLimit, free) == GearChoice{1, 0});
    // Down from 4 to 3 would land at 1.2 of 3rd's top revs: refused.
    auto hot = [](std::int32_t g) -> std::optional<float> { return g == 3 ? 1.2f : 0.6f; };
    CHECK(decide(b, 4, -1, kLimit, hot) == GearChoice{4, 1});
    // Unknown revs: allowed.
    auto unknown = [](std::int32_t) -> std::optional<float> { return std::nullopt; };
    CHECK(decide(b, 4, -1, kLimit, unknown) == GearChoice{3, 0});
    // In reverse (engaged 0), held unknown: keeps reverse.
    auto r = b;
    r.engaged = 0;
    CHECK(decide(r, -1, 0, kLimit, free) == GearChoice{0, 0});
}

TEST_CASE("a refused downshift does not stop the next one in the same batch from being checked") {
    const auto b = gearbox();
    auto hot = [](std::int32_t g) -> std::optional<float> { return g == 3 ? 1.2f : 0.6f; };
    CHECK(decide(b, 4, -2, kLimit, hot) == GearChoice{4, 2});
}

// ---- Manual-6: limits_keep_reverse_in_first_and_respect_the_games_own -------

TEST_CASE("limits lock out reverse in first and hold reverse when selected") {
    const auto b = gearbox();
    CHECK(limits_for(b, 3) == GearLimits{3, 3});
    CHECK(limits_for(b, 1) == GearLimits{1, 1});
    CHECK(limits_for(b, 0) == GearLimits{0, 0});
    auto capped = b;
    capped.highest = 2;  // a mission caps the car at second
    CHECK(limits_for(capped, 5) == GearLimits{2, 2});
    auto no_reverse = b;
    no_reverse.reverse = -1;
    CHECK(limits_for(no_reverse, 1) == GearLimits{1, 1});
}

TEST_CASE("limits never invert when the game's own range is odd") {
    auto b = gearbox();
    b.lowest = 4;
    b.highest = 2;  // not sane, but must not crash or invert
    const auto l = limits_for(b, 3);
    CHECK(l.lowest <= l.highest);
}

// ---- Revs prediction (the over-rev rule) ------------------------------------

TEST_CASE("revs after a downshift scale with the ratio") {
    auto b = gearbox();
    b.engaged = 3;  // 3rd (1.3) at 3000 rpm → 2nd (1.9): ≈ 4385 rpm, 0.73 of top
    const auto share = revs_share_after(b, kRatios, engine(314.16f), 2);
    REQUIRE(share.has_value());
    CHECK(*share == doctest::Approx(314.16f * 1.9f / 1.3f / 628.3f));
}

TEST_CASE("decide from the ratio table refuses a money shift") {
    auto b = gearbox();
    b.engaged = 2;  // 2nd (1.9) at 5000 rpm → 1st (3.2): ≈ 8421 rpm, 1.40 of top
    CHECK(decide(b, 2, -1, kLimit, kRatios, engine(523.6f)) == GearChoice{2, 1});
    // At 3000 rpm the same shift lands at ≈ 0.84 of top: allowed.
    CHECK(decide(b, 2, -1, kLimit, kRatios, engine(314.16f)) == GearChoice{1, 0});
}

TEST_CASE("the limit itself is allowed, just above it is not") {
    auto b = gearbox();
    b.engaged = 4;  // ratio 1.0
    const std::array<float, 7> flat = {-3.5f, 3.2f, 1.9f, 1.0f, 1.0f, 0.8f, 0.65f};
    // top = 1 rad/s keeps the arithmetic exact: the share is the speed itself.
    CHECK(decide(b, 4, -1, kLimit, flat, {0.5f, 0.5f, 1.0f, kLimit}).refused == 0);
    CHECK(decide(b, 4, -1, kLimit, flat, {0.5f, 0.5f, 1.0f, kLimit * 1.01f}).refused == 1);
}

TEST_CASE("untrusted numbers predict nothing") {
    auto b = gearbox();
    b.engaged = 3;
    CHECK_FALSE(revs_share_after(b, kRatios, {0.5f, 0.0f, 628.3f, 300.0f}, 2));   // no idle
    CHECK_FALSE(revs_share_after(b, kRatios, {0.5f, 78.54f, 50.0f, 300.0f}, 2));  // top below idle
    CHECK_FALSE(revs_share_after(b, kRatios, engine(-1.0f), 2));                  // negative speed
    CHECK_FALSE(revs_share_after(b, kRatios, engine(628.3f * 1.6f), 2));          // past 1.5 x top
    b.engaged = 0;                                                                // in reverse
    CHECK_FALSE(revs_share_after(b, kRatios, engine(300.0f), 1));
    b.engaged = 3;
    CHECK_FALSE(revs_share_after(b, kRatios, engine(300.0f), 0));  // to reverse
    CHECK_FALSE(revs_share_after(b, kRatios, engine(300.0f), 7));  // out of range
}

// ---- Sanity and the driver's gear --------------------------------------------

TEST_CASE("a road car's gearbox is sane; nonsense is not") {
    CHECK(is_sane(gearbox()));
    auto b = gearbox();
    b.count = 1;
    CHECK_FALSE(is_sane(b));
    b = gearbox();
    b.count = 40;
    CHECK_FALSE(is_sane(b));
    b = gearbox();
    b.engaged = 7;
    CHECK_FALSE(is_sane(b));
    b = gearbox();
    b.lowest = 5;
    b.highest = 3;
    CHECK_FALSE(is_sane(b));
}

TEST_CASE("the driver's gear: R, N, then 1..") {
    auto b = gearbox();
    b.engaged = 0;
    CHECK(driver_gear(b) == -1);
    b.engaged = 1;
    CHECK(driver_gear(b) == 1);
    b.engaged = 6;
    CHECK(driver_gear(b) == 6);
    b.reverse = -1;
    b.first = 1;
    b.engaged = 0;
    CHECK(driver_gear(b) == 0);  // below first, not reverse: neutral
}

TEST_CASE("gear_logic rejects non-finite engine speeds and gear ratios cleanly") {
    GearboxView b{};
    b.engaged = 3;
    b.wanted = 3;
    b.count = 6;
    b.highest = 5;
    b.lowest = 0;
    b.reverse = 0;
    b.first = 1;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::array<float, 6> bad_ratios = {-3.0f, 3.0f, nan, 1.5f, 1.1f, 0.85f};
    const EngineReading e_nan{0.5f, 100.0f, 700.0f, nan};
    CHECK_FALSE(revs_share_after(b, bad_ratios, e_nan, 2).has_value());
    const EngineReading e_ok{0.5f, 100.0f, 700.0f, 500.0f};
    CHECK_FALSE(revs_share_after(b, bad_ratios, e_ok, 2).has_value());

    // is_sane validates final_drive bounds and finiteness.
    CHECK(is_sane(b));
    b.final_drive = nan;
    CHECK_FALSE(is_sane(b));
    b.final_drive = 0.005f;
    CHECK_FALSE(is_sane(b));
    b.final_drive = 60.0f;
    CHECK_FALSE(is_sane(b));
    b.final_drive = 3.73f;
    CHECK(is_sane(b));
}

TEST_CASE("should_snap_manual_shift handles Fast Manual Shifts and Shift Cut Duration expiry") {
    // No gear change -> never snaps.
    CHECK_FALSE(should_snap_manual_shift(true, true, 20u, 3, 3, 1000u, 1000u));

    // Fast Manual Shifts always snaps immediately on both upshifts and downshifts,
    // regardless of Shift Throttle Cut state or elapsed time.
    CHECK(should_snap_manual_shift(true, true, 120u, 2, 3, 1000u, 1000u));
    CHECK(should_snap_manual_shift(true, false, 120u, 4, 3, 1000u, 1000u));

    // Fast Manual Off + Shift Throttle Cut Off -> never snaps (keeps stock transition).
    CHECK_FALSE(should_snap_manual_shift(false, false, 20u, 2, 3, 1000u, 1500u));

    // Fast Manual Off + Shift Throttle Cut On (20 ms) -> waits during cut, snaps at 20 ms
    // so short durations bypass the game's built-in ~150-250 ms mechanical shift pause.
    CHECK_FALSE(should_snap_manual_shift(false, true, 20u, 2, 3, 1000u, 1019u));
    CHECK(should_snap_manual_shift(false, true, 20u, 2, 3, 1000u, 1020u));
    CHECK(should_snap_manual_shift(false, true, 20u, 2, 3, 1000u, 1035u));

    // Shift Throttle Cut only applies to upshifts; downshifts keep stock timing unless Fast Manual is On.
    CHECK_FALSE(should_snap_manual_shift(false, true, 20u, 4, 3, 1000u, 1050u));
    // Missing or future request timestamp does not snap.
    CHECK_FALSE(should_snap_manual_shift(false, true, 20u, 2, 3, 0u, 1050u));
    CHECK_FALSE(should_snap_manual_shift(false, true, 20u, 2, 3, 1100u, 1050u));
}

TEST_CASE("repair_non_monotonic_forward_ratios fixes tuned transmissions universally and leaves healthy cars alone") {
    // 1. Healthy close-ratio 8-speed gearbox -> untouched (returns false).
    std::array<float, 9> healthy = {-2.80f, 3.60f, 2.45f, 1.85f, 1.48f, 1.22f, 1.02f, 0.88f, 0.78f};
    const auto healthy_orig = healthy;
    CHECK_FALSE(has_non_monotonic_forward_ratios(healthy, 1, 9));
    CHECK_FALSE(repair_non_monotonic_forward_ratios(healthy, 1, 9));
    CHECK(healthy == healthy_orig);

    // 2. Revenant Gauntlet scenario (Issue #146): 3-speed stock tuned to 6-speed where
    //    old 3rd gear (0.88) stays longer than newly appended 4th (1.15) and 5th (0.98).
    std::array<float, 7> gauntlet = {-2.50f, 3.33f, 1.95f, 0.88f, 1.15f, 0.98f, 0.85f};
    CHECK(has_non_monotonic_forward_ratios(gauntlet, 1, 7));
    CHECK(repair_non_monotonic_forward_ratios(gauntlet, 1, 7));
    CHECK(gauntlet[0] == doctest::Approx(-2.50f));  // reverse untouched
    CHECK(gauntlet[1] == doctest::Approx(3.33f));   // 1st untouched
    CHECK(gauntlet[2] == doctest::Approx(1.95f));   // 2nd untouched
    CHECK(gauntlet[6] == doctest::Approx(0.85f));   // top speed preserved
    CHECK_FALSE(has_non_monotonic_forward_ratios(gauntlet, 1, 7));
    for (std::size_t i = 1; i + 1 < gauntlet.size(); ++i) {
        CHECK(gauntlet[i] > gauntlet[i + 1] * 1.10f);
    }

    // 3. Old 3rd gear is even taller (0.82) than every appended gear (1.30, 1.10, 0.95):
    //    top gear preserves the tallest 0.82 ratio so top speed never drops.
    std::array<float, 7> tall_old_top = {-2.50f, 3.33f, 1.95f, 0.82f, 1.30f, 1.10f, 0.95f};
    CHECK(repair_non_monotonic_forward_ratios(tall_old_top, 1, 7));
    CHECK(tall_old_top[1] == doctest::Approx(3.33f));
    CHECK(tall_old_top[2] == doctest::Approx(1.95f));
    CHECK(tall_old_top[6] == doctest::Approx(0.82f));
    CHECK_FALSE(has_non_monotonic_forward_ratios(tall_old_top, 1, 7));

    // 4. Infernus-like case where added 6th gear (2.40) is shorter than 2nd gear (1.95).
    std::array<float, 7> infernus = {-2.80f, 3.33f, 1.95f, 1.45f, 1.12f, 0.90f, 2.40f};
    CHECK(repair_non_monotonic_forward_ratios(infernus, 1, 7));
    CHECK(infernus[1] == doctest::Approx(3.33f));
    CHECK(infernus[6] == doctest::Approx(0.90f));
    CHECK_FALSE(has_non_monotonic_forward_ratios(infernus, 1, 7));

    // 5. Inverted 1st gear (k == first) still repairs cleanly from max down to min.
    std::array<float, 5> bad_first = {-2.20f, 0.90f, 2.60f, 1.50f, 0.85f};
    CHECK(repair_non_monotonic_forward_ratios(bad_first, 1, 5));
    CHECK(bad_first[1] == doctest::Approx(2.60f));
    CHECK(bad_first[4] == doctest::Approx(0.85f));
    CHECK_FALSE(has_non_monotonic_forward_ratios(bad_first, 1, 5));

    // 6. All-identical or corrupt/NaN tables are safely ignored without modification.
    std::array<float, 4> flat = {-2.0f, 1.0f, 1.0f, 1.0f};
    CHECK_FALSE(repair_non_monotonic_forward_ratios(flat, 1, 4));
    std::array<float, 4> with_nan = {-2.0f, 3.0f, std::numeric_limits<float>::quiet_NaN(), 1.0f};
    CHECK_FALSE(repair_non_monotonic_forward_ratios(with_nan, 1, 4));
}
