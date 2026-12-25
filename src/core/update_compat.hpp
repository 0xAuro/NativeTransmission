// Pure logic for startup release update checks, remote vise-compat.json parsing,
// and toast fade timing (no Windows or VISE dependencies so mt_tests covers it).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mt {

inline constexpr std::string_view kFallbackMinViseVersion = "0.9.10";
inline constexpr std::string_view kFallbackRecViseVersion = "0.9.10";

inline constexpr float kToastTotalS = 15.0f;
inline constexpr float kFeatureToastTotalS = 15.0f;
inline constexpr float kToastFadeInS = 0.35f;
inline constexpr float kToastFadeOutS = 0.60f;

// Shared cross-mod ToastBoard layout (exact ABI match with NativeQuit & NativeFirstPerson).
inline constexpr std::size_t kMaxVisibleToasts = 4;
inline constexpr float kToastGapPx = 12.0f;
inline constexpr std::uint64_t kToastStaleMs = 2000;
inline constexpr std::uint32_t kToastPrioVise = 0;
inline constexpr std::uint32_t kToastPrioMod = 1;
inline constexpr std::uint32_t kToastPrioFeature = 2;

struct ToastBoardEntry {
    std::uint32_t active = 0;
    std::uint32_t priority = 0;
    std::uint64_t owner_key = 0;
    std::uint64_t started_ms = 0;
    std::uint64_t heartbeat_ms = 0;
    float height_px = 0.0f;
    std::uint32_t pad = 0;
};

struct ToastBoard {
    std::uint32_t version = 1;
    std::uint32_t pad = 0;
    std::uint64_t high_prio_wait_until_ms = 0;
    ToastBoardEntry entries[kMaxVisibleToasts]{};
};

void toast_board_expire_stale(ToastBoard& board, std::uint64_t now_ms);
bool toast_board_try_acquire(ToastBoard& board, std::uint64_t now_ms, std::uint64_t owner_key, std::uint32_t priority,
                             float initial_height);
float toast_board_target_y(ToastBoard& board, std::uint64_t now_ms, std::uint64_t owner_key, float height_px,
                           float base_y, float gap_px);
void toast_board_release(ToastBoard& board, std::uint64_t owner_key);

struct Semver {
    std::uint32_t major = 0;
    std::uint32_t minor = 0;
    std::uint32_t patch = 0;
    auto operator<=>(const Semver&) const = default;
};

enum class NoticeKind : std::uint8_t { ModUpdate, ViseRequired, ViseRecommended, FeatureAlert };

struct UpdateNotice {
    NoticeKind kind = NoticeKind::ModUpdate;
    std::string current;  // installed mod/VISE version, or line1 for FeatureAlert
    std::string target;   // latest mod or min/rec VISE version, or line2 for FeatureAlert
    std::string title;    // header title for FeatureAlert
    bool operator==(const UpdateNotice&) const = default;
};

// Parses vX.Y.Z or X.Y.Z (ignoring optional -prerelease / +build suffixes).
std::optional<Semver> parse_semver(std::string_view version);

// True when `latest` > `current` (both valid semver).
bool is_newer_version(std::string_view latest, std::string_view current);

// Extracts normalized X.Y.Z from a GitHub /releases/tag/<tag> redirect URL.
std::optional<std::string> version_from_redirect_location(std::string_view location);

// Extracts a top-level (brace depth 1) string field from a JSON object.
std::optional<std::string> extract_json_string(std::string_view json, std::string_view key);

// Parses min_vise_version and recommended_vise_version from vise-compat.json with fallbacks.
std::pair<std::string, std::string> parse_vise_compat_json(std::string_view json,
                                                           std::string_view fallback_min = kFallbackMinViseVersion,
                                                           std::string_view fallback_rec = kFallbackRecViseVersion);

// Evaluates installed VISE version against min and recommended pins.
std::optional<UpdateNotice> evaluate_vise_compat(std::string_view installed, std::string_view min_ver,
                                                 std::string_view rec_ver);

// Toast alpha curve (fade in, hold, fade out over total_s).
float toast_alpha(float elapsed_s, float total_s = kToastTotalS);

}  // namespace mt
