// One-time in-game feature alerts tracked under
// <plugins_dir>/NativeSeries/NativeTransmission/seen_features.txt.
//
// Keeps seen-feature state outside NativeTransmission.ini so .asi-only upgrades still
// show one-time announcements without cluttering user config files. To announce a new
// feature in a future release, add an entry to kFeatureAlerts in feature_alert.cpp.
#pragma once

#include <cstddef>
#include <deque>
#include <filesystem>
#include <span>
#include <string_view>

namespace mt {

// Maximum number of unseen feature alerts shown to a returning user who skipped several releases.
// Older unseen entries beyond this cap are silently marked as seen.
inline constexpr std::size_t kMaxUnseenFeatureAlerts = 2;

struct FeatureAnnouncement {
    std::string_view id;
    std::string_view title;
    std::string_view line1;
    std::string_view line2;
    bool (*is_applicable)() = nullptr;   // nullptr means always applicable
    bool bypass_fresh_baseline = false;  // true only for a single transition release
};

// Ordered registry of one-time feature announcements.
std::span<const FeatureAnnouncement> registered_feature_alerts();

// Returns <plugin_dir>/NativeSeries/NativeTransmission/seen_features.txt.
std::filesystem::path feature_alert_state_path(const std::filesystem::path& plugin_dir);

// Returns true if feature_id is already recorded in path.
bool is_feature_seen(const std::filesystem::path& path, std::string_view feature_id);

// Appends feature_id into path (creating parent directories as needed). Idempotent.
bool record_feature_seen(const std::filesystem::path& path, std::string_view feature_id);

// Collects all unseen, applicable feature announcements in FIFO order.
std::deque<const FeatureAnnouncement*> collect_unseen_features(const std::filesystem::path& path,
                                                               std::span<const FeatureAnnouncement> features);

// Prepares the startup queue using seen_features.txt as the sole source of truth:
// when seen_features.txt does not exist yet, creates it immediately (even if empty) and
// silently seeds current features unless marked bypass_fresh_baseline. For returning users,
// caps the backlog to the latest kMaxUnseenFeatureAlerts and silently retires older entries.
std::deque<const FeatureAnnouncement*> prepare_feature_alert_queue(const std::filesystem::path& path,
                                                                   std::span<const FeatureAnnouncement> features);

}  // namespace mt
