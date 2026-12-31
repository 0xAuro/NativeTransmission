#include <doctest/doctest.h>

#include <array>

#include "core/vehicle_tunes.hpp"

using namespace mt;

TEST_CASE("find_vehicle_tune resolves calibrated models via binary search") {
    CHECK(find_vehicle_tune(0u) == nullptr);
    CHECK(find_vehicle_tune(0xDEADBEEFu) == nullptr);

    // Dominator JOAAT (80636076 / 0x04CE68AC): has 6-speed real ratios and curve.
    const auto* dom = find_vehicle_tune(80636076u);
    REQUIRE(dom != nullptr);
    CHECK(dom->gear_scale == doctest::Approx(1.189f));
    CHECK(dom->tq_scale == doctest::Approx(1.9728f));
    CHECK(dom->curve_len > 0u);
    CHECK(dom->ratio_len == 6u);
}

TEST_CASE("compute_tuned_ratios preserves reverse stock and resamples forward spacing") {
    const auto* dom = find_vehicle_tune(80636076u);
    REQUIRE(dom != nullptr);
    const std::array<float, 6> stock = {-3.0f, 3.33f, 2.20f, 1.55f, 1.15f, 0.90f};
    std::array<float, 6> out{};
    const std::size_t n = compute_tuned_ratios(stock.data(), stock.size(), *dom, out.data());
    REQUIRE(n == 6u);
    // Reverse stays untouched at stock.
    CHECK(out[0] == doctest::Approx(-3.0f));
    // Forward gears are strictly descending and preserve exact first/top game spread scaled by gear_scale.
    CHECK(out[1] == doctest::Approx(stock[1] / dom->gear_scale));
    CHECK(out[5] == doctest::Approx(stock[5] / dom->gear_scale));
    for (std::size_t i = 1; i + 1 < n; ++i) {
        CHECK(out[i] > out[i + 1]);
    }
}

TEST_CASE("eval_tune_torque_mult interpolates curve and clamps reverse push") {
    const auto* dom = find_vehicle_tune(80636076u);
    REQUIRE(dom != nullptr);
    const std::array<float, 6> stock = {-4.0f, 1.0f, 0.8f, 0.6f, 0.5f, 0.4f};
    const float low = eval_tune_torque_mult(*dom, 0.0f, stock.data(), stock.size(), false);
    const float mid = eval_tune_torque_mult(*dom, 100.0f, stock.data(), stock.size(), false);
    CHECK(low == doctest::Approx(1.6304f));
    CHECK(mid == doctest::Approx(1.8355f));
    // Reverse gear (gear 0 with negative stock[0] = -4.0 vs forward[0] = 1.0) clamps to <= 0.25.
    const float rev = eval_tune_torque_mult(*dom, 0.0f, stock.data(), stock.size(), true);
    CHECK(rev == doctest::Approx(0.25f));
    // Motorcycle (no negative ratio): gear 0 is 1st gear and keeps full tune.
    const std::array<float, 5> bike = {2.5f, 1.9f, 1.5f, 1.2f, 1.0f};
    CHECK(eval_tune_torque_mult(*dom, 0.0f, bike.data(), bike.size(), true) == doctest::Approx(low));
}

TEST_CASE("VehicleTuneCache records valid baselines once and tracks stock restore per entity") {
    VehicleTuneCache cache;
    const std::array<float, 5> bad_ratios = {-3.0f, 0.0f, 1.5f, 1.0f, 0.8f};
    CHECK(cache.record_or_get(80636076u, bad_ratios.data(), bad_ratios.size(), 400.0f) == nullptr);

    const std::array<float, 5> stock = {-3.0f, 3.2f, 2.1f, 1.4f, 0.9f};
    const auto* b1 = cache.record_or_get(80636076u, stock.data(), stock.size(), 420.0f);
    REQUIRE(b1 != nullptr);
    CHECK(b1->stock_tq == doctest::Approx(420.0f));
    // Repeat record keeps original baseline idempotently.
    const std::array<float, 5> tuned = {-3.0f, 2.7f, 1.8f, 1.2f, 0.75f};
    const auto* b2 = cache.record_or_get(80636076u, tuned.data(), tuned.size(), 780.0f);
    REQUIRE(b2 == b1);
    CHECK(b2->stock_tq == doctest::Approx(420.0f));

    CHECK_FALSE(cache.needs_restore(80636076u, 5u, 11u, 22u));
    cache.mark_tuned(80636076u, 5u);
    CHECK(cache.needs_restore(80636076u, 5u, 11u, 22u));
    cache.mark_restored(11u, 22u);
    CHECK_FALSE(cache.needs_restore(80636076u, 5u, 11u, 22u));
    CHECK(cache.needs_restore(80636076u, 5u, 33u, 44u));

    // Upgrading transmission in mod shop (e.g. 5-slot -> 6-slot adding a gear) records a fresh baseline
    // keyed on (joaat, count) so the newly added top gear is never left unscaled.
    const std::array<float, 6> upgraded = {-3.0f, 3.3f, 2.2f, 1.5f, 1.1f, 0.85f};
    const auto* b3 = cache.record_or_get(80636076u, upgraded.data(), upgraded.size(), 420.0f);
    REQUIRE(b3 != nullptr);
    REQUIRE(b3 != b1);
    CHECK(b3->count == 6u);
    CHECK(b3->stock_ratios[5] == doctest::Approx(0.85f));
}
