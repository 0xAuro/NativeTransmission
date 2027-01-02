#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/feature_alert.hpp"

namespace {

std::filesystem::path temp_dir(const char* name) {
    const auto dir = std::filesystem::temp_directory_path() / (std::string("nt_feature_alert_") + name);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

bool always_on() {
    return true;
}
bool always_off() {
    return false;
}

}  // namespace

TEST_CASE("feature_alert state path uses unified NativeSeries hierarchy") {
    const auto path = mt::feature_alert_state_path(std::filesystem::path("plugins"));
    CHECK(path == (std::filesystem::path("plugins") / "NativeSeries" / "NativeTransmission" / "seen_features.txt"));
}

TEST_CASE("feature_alert records seen entries idempotently and handles UTF-8 BOM") {
    const auto root = temp_dir("record");
    const auto path = mt::feature_alert_state_path(root);

    CHECK_FALSE(mt::is_feature_seen(path, "feat_a"));
    REQUIRE(mt::record_feature_seen(path, "older_feature"));
    REQUIRE(mt::record_feature_seen(path, "feat_a"));
    REQUIRE(mt::record_feature_seen(path, "feat_a"));

    CHECK(mt::is_feature_seen(path, "older_feature"));
    CHECK(mt::is_feature_seen(path, "feat_a"));

    std::ifstream in(path);
    int lines = 0;
    std::string line;
    while (std::getline(in, line)) ++lines;
    CHECK(lines == 2);

    // Verify UTF-8 BOM on line 1 is stripped cleanly.
    const auto bom_path = root / "bom_seen.txt";
    {
        std::ofstream out(bom_path, std::ios::binary);
        out << "\xEF\xBB\xBF"
               "feat_bom\r\n";
    }
    CHECK(mt::is_feature_seen(bom_path, "feat_bom"));

    // Appending to a hand-edited file without a trailing newline must start on a new line.
    const auto no_nl = root / "no_nl.txt";
    {
        std::ofstream out(no_nl, std::ios::binary);
        out << "manual_entry";
    }
    REQUIRE(mt::record_feature_seen(no_nl, "next_entry"));
    CHECK(mt::is_feature_seen(no_nl, "manual_entry"));
    CHECK(mt::is_feature_seen(no_nl, "next_entry"));

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

TEST_CASE("collect_unseen_features preserves FIFO order and skips seen or inapplicable") {
    const auto root = temp_dir("queue");
    const auto path = mt::feature_alert_state_path(root);

    static const mt::FeatureAnnouncement kTestFeatures[] = {
        {"feat_a", "New in NativeTransmission", "Line A1", "Line A2", &always_on},
        {"feat_off", "Disabled", "Hidden", "", &always_off},
        {"feat_b", "New in NativeTransmission", "Line B1", "Line B2", nullptr},
    };

    const auto all = mt::collect_unseen_features(path, kTestFeatures);
    REQUIRE(all.size() == 2);
    CHECK(all[0]->id == "feat_a");
    CHECK(all[1]->id == "feat_b");

    REQUIRE(mt::record_feature_seen(path, "feat_a"));
    const auto remaining = mt::collect_unseen_features(path, kTestFeatures);
    REQUIRE(remaining.size() == 1);
    CHECK(remaining[0]->id == "feat_b");

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

TEST_CASE("fresh install creates seen_features.txt baseline and respects bypass exclusion") {
    const auto root = temp_dir("fresh");
    const auto path = mt::feature_alert_state_path(root);

    static const mt::FeatureAnnouncement kTestFeatures[] = {
        {"feat_a", "New", "A1", "A2", &always_on, false},
        {"feat_b", "New", "B1", "B2", nullptr, true},
    };

    const auto queued = mt::prepare_feature_alert_queue(path, kTestFeatures);
    CHECK(std::filesystem::exists(path));
    REQUIRE(queued.size() == 1);
    CHECK(queued[0]->id == "feat_b");
    CHECK(mt::is_feature_seen(path, "feat_a"));
    CHECK_FALSE(mt::is_feature_seen(path, "feat_b"));

    const auto empty_root = temp_dir("empty");
    const auto empty_path = mt::feature_alert_state_path(empty_root);
    const auto empty_q = mt::prepare_feature_alert_queue(empty_path, {});
    CHECK(empty_q.empty());
    CHECK(std::filesystem::exists(empty_path));

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::remove_all(empty_root, ec);
}

TEST_CASE("returning user backlog caps to latest alerts and retires older entries") {
    const auto root = temp_dir("cap");
    const auto path = mt::feature_alert_state_path(root);
    std::filesystem::create_directories(path.parent_path());
    {
        std::ofstream out(path, std::ios::binary);
    }

    static const mt::FeatureAnnouncement kMany[] = {
        {"f1", "New", "1", "", &always_on, false},
        {"f2", "New", "2", "", &always_on, false},
        {"f3", "New", "3", "", &always_on, false},
        {"f4", "New", "4", "", &always_on, false},
    };

    const auto queued = mt::prepare_feature_alert_queue(path, kMany);
    REQUIRE(queued.size() == mt::kMaxUnseenFeatureAlerts);
    CHECK(queued[0]->id == "f3");
    CHECK(queued[1]->id == "f4");
    CHECK(mt::is_feature_seen(path, "f1"));
    CHECK(mt::is_feature_seen(path, "f2"));
    CHECK_FALSE(mt::is_feature_seen(path, "f3"));
    CHECK_FALSE(mt::is_feature_seen(path, "f4"));

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

TEST_CASE("registered_feature_alerts exposes v0.10.0 announcements for returning users only") {
    const auto alerts = mt::registered_feature_alerts();
    REQUIRE(alerts.size() == 2);
    CHECK(alerts[0].id == "v0_10_0_hud_physics");
    CHECK(alerts[1].id == "v0_10_0_drivelab_compat");
    CHECK_FALSE(alerts[0].bypass_fresh_baseline);
    CHECK_FALSE(alerts[1].bypass_fresh_baseline);

    // Fresh install silently seeds both without showing pop-ups.
    const auto fresh_root = temp_dir("reg_fresh");
    const auto fresh_path = mt::feature_alert_state_path(fresh_root);
    CHECK(mt::prepare_feature_alert_queue(fresh_path, alerts).empty());
    CHECK(mt::is_feature_seen(fresh_path, "v0_10_0_hud_physics"));
    CHECK(mt::is_feature_seen(fresh_path, "v0_10_0_drivelab_compat"));

    // Returning user with an existing seen_features.txt gets both pop-ups once.
    const auto ret_root = temp_dir("reg_returning");
    const auto ret_path = mt::feature_alert_state_path(ret_root);
    std::filesystem::create_directories(ret_path.parent_path());
    {
        std::ofstream out(ret_path, std::ios::binary);
    }
    const auto queued = mt::prepare_feature_alert_queue(ret_path, alerts);
    REQUIRE(queued.size() == 2);
    CHECK(queued[0]->id == "v0_10_0_hud_physics");
    CHECK(queued[1]->id == "v0_10_0_drivelab_compat");

    std::error_code ec;
    std::filesystem::remove_all(fresh_root, ec);
    std::filesystem::remove_all(ret_root, ec);
}
