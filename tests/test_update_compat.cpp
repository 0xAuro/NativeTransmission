#include <doctest/doctest.h>

#include <array>
#include <limits>

#include "core/game_facts.hpp"
#include "core/hook_match.hpp"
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

TEST_CASE("fallback VISE compatibility pin targets v1.3.0 while keeping min 0.9.10") {
    const auto [min_v, rec_v] = parse_vise_compat_json("{}");
    CHECK(min_v == "0.9.10");
    CHECK(rec_v == "1.3.0");
}

TEST_CASE("match_prologue_or_detour accepts exact stock bytes and chained external detours") {
    constexpr std::array<std::uint8_t, 32> kTorqueStock = {
        0x48, 0x83, 0xec, 0x58, 0xc5, 0xf8, 0x29, 0x74, 0x24, 0x40, 0xc5, 0xfa, 0x10, 0x99, 0xc4, 0x00,
        0x00, 0x00, 0xc5, 0xfa, 0x10, 0x81, 0xbc, 0x00, 0x00, 0x00, 0xc5, 0xfa, 0x10, 0xa1, 0xc0, 0x00,
    };
    CHECK(match_prologue_or_detour(kTorqueStock, kTorqueStock, 10u, 18u) == PrologueMatch::Exact);

    // 5-byte E9 near jump leaving stolen tail untouched (MinHook style)
    auto e9_raw = kTorqueStock;
    e9_raw[0] = 0xE9u;
    e9_raw[1] = 0x11u;
    e9_raw[2] = 0x22u;
    e9_raw[3] = 0x33u;
    e9_raw[4] = 0x00u;
    CHECK(match_prologue_or_detour(e9_raw, kTorqueStock, 10u, 18u) == PrologueMatch::ChainedDetour);

    // 5-byte E9 near jump with NOP-padded remainder (SafetyHook style)
    auto e9_nop = e9_raw;
    for (std::size_t i = 5u; i < 10u; ++i) e9_nop[i] = 0x90u;
    CHECK(match_prologue_or_detour(e9_nop, kTorqueStock, 10u, 18u) == PrologueMatch::ChainedDetour);

    // 14-byte FF 25 [rip+0] <u64> with NOP pad to instruction boundary at 18
    auto abs_jmp = kTorqueStock;
    abs_jmp[0] = 0xFFu;
    abs_jmp[1] = 0x25u;
    abs_jmp[2] = 0u;
    abs_jmp[3] = 0u;
    abs_jmp[4] = 0u;
    abs_jmp[5] = 0u;
    const std::uint64_t dst = 0x00007FF712340000ull;
    std::memcpy(abs_jmp.data() + 6u, &dst, sizeof(dst));
    for (std::size_t i = 14u; i < 18u; ++i) abs_jmp[i] = 0x90u;
    CHECK(match_prologue_or_detour(abs_jmp, kTorqueStock, 10u, 18u) == PrologueMatch::ChainedDetour);

    // 12-byte 48 B8 <u64> FF E0 on 25-byte exhaust volume prologue (boundary at 12)
    constexpr std::array<std::uint8_t, 25> kVolStock = {
        0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48,
        0x81, 0xec, 0xf8, 0x00, 0x00, 0x00, 0xc5, 0x78, 0x29, 0xbc, 0x24, 0xe0,
    };
    auto mov_jmp = kVolStock;
    mov_jmp[0] = 0x48u;
    mov_jmp[1] = 0xB8u;
    std::memcpy(mov_jmp.data() + 2u, &dst, sizeof(dst));
    mov_jmp[10] = 0xFFu;
    mov_jmp[11] = 0xE0u;
    CHECK(match_prologue_or_detour(mov_jmp, kVolStock, 6u, 19u, 12u) == PrologueMatch::ChainedDetour);

    // Corrupted trailing stock byte must be rejected
    auto bad_tail = e9_nop;
    bad_tail[20] ^= 0xFFu;
    CHECK(match_prologue_or_detour(bad_tail, kTorqueStock, 10u, 18u) == PrologueMatch::Mismatch);

    // Non-canonical jump destination must be rejected
    auto bad_dst = abs_jmp;
    const std::uint64_t zero = 0ull;
    std::memcpy(bad_dst.data() + 6u, &zero, sizeof(zero));
    CHECK(match_prologue_or_detour(bad_dst, kTorqueStock, 10u, 18u) == PrologueMatch::Mismatch);
}

TEST_CASE("is_canonical_gearbox_detour validates E9 and FF 25 detours while rejecting garbage") {
    std::array<std::uint8_t, 14> e9_nop = {
        0xE9, 0x10, 0x20, 0x30, 0x00, 0x90, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81,
    };
    CHECK(is_canonical_gearbox_detour(e9_nop, game::kGearboxUpdatePrologue));

    // Wrong byte at [6..8) after E9 must be rejected
    auto e9_bad = e9_nop;
    e9_bad[6] = 0x00u;
    CHECK_FALSE(is_canonical_gearbox_detour(e9_bad, game::kGearboxUpdatePrologue));

    // Canonical 14-byte FF 25 [rip+0] <u64>
    std::array<std::uint8_t, 14> ff25 = {0xFF, 0x25, 0, 0, 0, 0};
    const std::uint64_t dst = 0x00007FF744550000ull;
    std::memcpy(ff25.data() + 6u, &dst, sizeof(dst));
    CHECK(is_canonical_gearbox_detour(ff25, game::kGearboxUpdatePrologue));

    // Arbitrary unrelated prologue must be rejected
    std::array<std::uint8_t, 14> unrelated = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0, 0, 0, 0};
    CHECK_FALSE(is_canonical_gearbox_detour(unrelated, game::kGearboxUpdatePrologue));
}
