#include <doctest/doctest.h>

#include <limits>

#include "core/update_compat.hpp"

using namespace mt;

TEST_CASE("semver parsing and comparison") {
    CHECK(parse_semver("0.1.0") == Semver{0, 1, 0});
    CHECK(parse_semver("v1.2.3") == Semver{1, 2, 3});
    CHECK(parse_semver("V2.0.0-beta.1") == Semver{2, 0, 0});
    CHECK_FALSE(parse_semver("1.2").has_value());
    CHECK_FALSE(parse_semver("1.2.3.4").has_value());
    CHECK_FALSE(parse_semver("abc").has_value());

    CHECK(is_newer_version("0.2.0", "0.1.0"));
    CHECK(is_newer_version("v1.0.0", "0.9.9"));
    CHECK_FALSE(is_newer_version("0.1.0", "0.1.0"));
    CHECK_FALSE(is_newer_version("0.1.0", "0.2.0"));
}

TEST_CASE("extracts version from GitHub release redirect") {
    CHECK(version_from_redirect_location("https://github.com/0xAuro/NativeTransmission/releases/tag/v0.2.0") ==
          "0.2.0");
    CHECK(version_from_redirect_location("https://github.com/0xAuro/NativeTransmission/releases/tag/v1.0.0?foo=bar") ==
          "1.0.0");
    CHECK_FALSE(version_from_redirect_location("https://github.com/0xAuro/NativeTransmission/releases").has_value());
}

TEST_CASE("extracts top-level string fields from vise-bundle.json and vise-compat.json") {
    constexpr std::string_view bundle =
        R"({ "nested": { "version": "0.1.0" }, "schema": "vise.bundle_manifest.v1", "version": "0.9.1" })";
    CHECK(extract_json_string(bundle, "version") == "0.9.1");

    constexpr std::string_view compat = R"({ "min_vise_version": "0.9.0", "recommended_vise_version": "0.9.2" })";
    const auto [min_v, rec_v] = parse_vise_compat_json(compat);
    CHECK(min_v == "0.9.0");
    CHECK(rec_v == "0.9.2");

    CHECK(evaluate_vise_compat("0.8.5", min_v, rec_v) == UpdateNotice{NoticeKind::ViseRequired, "0.8.5", "0.9.0", {}});
    CHECK(evaluate_vise_compat("0.9.1", min_v, rec_v) ==
          UpdateNotice{NoticeKind::ViseRecommended, "0.9.1", "0.9.2", {}});
    CHECK_FALSE(evaluate_vise_compat("0.9.2", min_v, rec_v).has_value());
}

TEST_CASE("toast alpha fades in, holds at 1, and fades out") {
    CHECK(toast_alpha(-0.1f) == 0.0f);
    CHECK(toast_alpha(0.0f) == 0.0f);
    CHECK(toast_alpha(1.0f) == doctest::Approx(1.0f));
    CHECK(toast_alpha(kToastTotalS - 0.3f) > 0.0f);
    CHECK(toast_alpha(kToastTotalS - 0.3f) < 1.0f);
    CHECK(toast_alpha(kToastTotalS) == 0.0f);
}

TEST_CASE("toast board caps at four and yields open slots to waiting update alerts") {
    ToastBoard b{};
    CHECK(toast_board_try_acquire(b, 100, 1, kToastPrioFeature, 80.0f));
    CHECK(toast_board_try_acquire(b, 101, 2, kToastPrioMod, 80.0f));
    CHECK(toast_board_try_acquire(b, 102, 3, kToastPrioMod, 80.0f));
    CHECK(toast_board_try_acquire(b, 103, 4, kToastPrioMod, 80.0f));
    CHECK_FALSE(toast_board_try_acquire(b, 110, 5, kToastPrioVise, 100.0f));
    toast_board_release(b, 1);
    CHECK_FALSE(toast_board_try_acquire(b, 120, 6, kToastPrioFeature, 80.0f));
    CHECK(toast_board_try_acquire(b, 125, 5, kToastPrioVise, 100.0f));
}

TEST_CASE("toast board sorts by priority, uses even gaps, and compacts upward") {
    ToastBoard b{};
    CHECK(toast_board_try_acquire(b, 10, 10, kToastPrioFeature, 80.0f));
    CHECK(toast_board_try_acquire(b, 20, 20, kToastPrioVise, 100.0f));
    CHECK(toast_board_try_acquire(b, 30, 30, kToastPrioMod, 85.0f));

    CHECK(toast_board_target_y(b, 31, 20, 100.0f, 300.0f, 12.0f) == doctest::Approx(300.0f));
    CHECK(toast_board_target_y(b, 31, 30, 85.0f, 300.0f, 12.0f) == doctest::Approx(412.0f));
    CHECK(toast_board_target_y(b, 31, 10, 80.0f, 300.0f, 12.0f) == doctest::Approx(509.0f));

    toast_board_release(b, 20);
    CHECK(toast_board_target_y(b, 32, 30, 85.0f, 300.0f, 12.0f) == doctest::Approx(300.0f));
    CHECK(toast_board_target_y(b, 32, 10, 80.0f, 300.0f, 12.0f) == doctest::Approx(397.0f));
}

TEST_CASE("toast board expires stale heartbeats") {
    ToastBoard b{};
    CHECK(toast_board_try_acquire(b, 100, 1, kToastPrioMod, 80.0f));
    toast_board_expire_stale(b, 100 + kToastStaleMs);
    CHECK(b.entries[0].active == 1u);
    toast_board_expire_stale(b, 100 + kToastStaleMs + 1);
    CHECK(b.entries[0].active == 0u);
}

TEST_CASE("toast board clamps poisoned heights and expires future-skewed timestamps") {
    ToastBoard b{};
    CHECK(toast_board_try_acquire(b, 1000, 1, kToastPrioVise, 50000.0f));
    CHECK(b.entries[0].height_px == doctest::Approx(1080.0f));
    // Simulate another process writing NaN or huge height directly into shared memory.
    b.entries[0].height_px = std::numeric_limits<float>::quiet_NaN();
    CHECK(toast_board_try_acquire(b, 1000, 2, kToastPrioMod, 80.0f));
    CHECK(toast_board_target_y(b, 1005, 2, 80.0f, 300.0f, 12.0f) == doctest::Approx(352.0f));
    b.entries[0].height_px = 99999.0f;
    CHECK(toast_board_target_y(b, 1006, 2, 80.0f, 300.0f, 12.0f) == doctest::Approx(300.0f + 1080.0f + 12.0f));

    // Future-poisoned heartbeat (> now + 1000) and high_prio_wait_until_ms are cleared.
    b.entries[0].heartbeat_ms = 5000u;
    b.high_prio_wait_until_ms = 999999u;
    toast_board_expire_stale(b, 2000u);
    CHECK(b.entries[0].active == 0u);
    CHECK(b.high_prio_wait_until_ms == 0u);
}

TEST_CASE("fallback VISE compatibility pin targets v1.0.1 while keeping min 0.9.10") {
    const auto [min_v, rec_v] = parse_vise_compat_json("{}");
    CHECK(min_v == "0.9.10");
    CHECK(rec_v == "1.0.1");
}
