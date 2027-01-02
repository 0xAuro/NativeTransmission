#include "core/feature_alert.hpp"

#include <fstream>
#include <string>

namespace mt {
namespace {

std::string_view trim_line(std::string_view line) {
    while (!line.empty() &&
           (line.front() == ' ' || line.front() == '\t' || line.front() == '\r' || line.front() == '\n')) {
        line.remove_prefix(1);
    }
    while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r' || line.back() == '\n')) {
        line.remove_suffix(1);
    }
    return line;
}

}  // namespace

std::span<const FeatureAnnouncement> registered_feature_alerts() {
    // Append FeatureAnnouncement entries here when shipping a new user-facing feature.
    static constexpr FeatureAnnouncement kFeatureAlerts[] = {
        {
            "v0_10_0_hud_physics",
            "New in NativeTransmission v0.10",
            "10 HUD designs, Brake Heat & Fade, ABS-CBC, Manual Neutral, and live HP/Torque sensors.",
            "Customize everything live under Pause Menu, VISE Plugins, Native Transmission.",
            nullptr,
            false,
        },
        {
            "v0_10_0_drivelab_compat",
            "Real-World Tunes Moved to DriveLab",
            "Per-vehicle real-world tunes are now maintained in standalone DriveLab.",
            "Install DriveLab alongside NativeTransmission; both mods auto-detect and work together.",
            nullptr,
            false,
        },
    };
    return kFeatureAlerts;
}

std::filesystem::path feature_alert_state_path(const std::filesystem::path& plugin_dir) {
    return plugin_dir / "NativeSeries" / "NativeTransmission" / "seen_features.txt";
}

bool is_feature_seen(const std::filesystem::path& path, std::string_view feature_id) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;

    std::string line;
    bool first_line = true;
    while (std::getline(in, line)) {
        std::string_view view(line);
        if (first_line) {
            first_line = false;
            constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";
            if (view.starts_with(kUtf8Bom)) view.remove_prefix(kUtf8Bom.size());
        }
        if (trim_line(view) == feature_id) return true;
    }
    return false;
}

bool record_feature_seen(const std::filesystem::path& path, std::string_view feature_id) {
    if (is_feature_seen(path, feature_id)) return true;
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) return false;
    }
    bool needs_leading_nl = false;
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (in.is_open() && in.tellg() > 0) {
            in.seekg(-1, std::ios::end);
            char last = '\n';
            if (in.get(last) && last != '\n') needs_leading_nl = true;
        }
    }
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out.is_open()) return false;
    if (needs_leading_nl) out << '\n';
    out << feature_id << '\n';
    return static_cast<bool>(out);
}

std::deque<const FeatureAnnouncement*> collect_unseen_features(const std::filesystem::path& path,
                                                               std::span<const FeatureAnnouncement> features) {
    std::deque<const FeatureAnnouncement*> queue;
    for (const auto& feat : features) {
        if (feat.is_applicable != nullptr && !feat.is_applicable()) continue;
        if (is_feature_seen(path, feat.id)) continue;
        queue.push_back(&feat);
    }
    return queue;
}

namespace {

void ensure_state_file_exists(const std::filesystem::path& path) {
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) return;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary | std::ios::app);
    (void)out;
}

}  // namespace

std::deque<const FeatureAnnouncement*> prepare_feature_alert_queue(const std::filesystem::path& path,
                                                                   std::span<const FeatureAnnouncement> features) {
    std::error_code ec;
    std::deque<const FeatureAnnouncement*> queue;
    if (!std::filesystem::exists(path, ec)) {
        ensure_state_file_exists(path);
        for (const auto& feat : features) {
            if (feat.bypass_fresh_baseline) {
                if (feat.is_applicable == nullptr || feat.is_applicable()) queue.push_back(&feat);
            } else {
                (void)record_feature_seen(path, feat.id);
            }
        }
    } else {
        queue = collect_unseen_features(path, features);
    }

    while (queue.size() > kMaxUnseenFeatureAlerts) {
        (void)record_feature_seen(path, queue.front()->id);
        queue.pop_front();
    }
    return queue;
}

}  // namespace mt
