#include "core/update_compat.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <vector>

namespace mt {
namespace {

bool is_ascii_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::optional<std::uint32_t> parse_u32(std::string_view s) {
    if (s.empty()) return std::nullopt;
    std::uint32_t v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    return v;
}

void skip_json_ws(std::string_view json, std::size_t& i) {
    while (i < json.size() && is_ascii_ws(json[i])) ++i;
}

std::optional<std::string> read_json_string(std::string_view json, std::size_t& i) {
    if (i >= json.size() || json[i] != '"') return std::nullopt;
    ++i;
    std::string out;
    while (i < json.size()) {
        const char c = json[i++];
        if (c == '\\') {
            if (i < json.size()) out.push_back(json[i++]);
        } else if (c == '"') {
            return out;
        } else {
            out.push_back(c);
        }
    }
    return std::nullopt;
}

float sanitize_toast_height(float h) noexcept {
    return std::isfinite(h) ? std::clamp(h, 0.0f, 1080.0f) : 0.0f;
}

}  // namespace

std::optional<Semver> parse_semver(std::string_view version) {
    while (!version.empty() && is_ascii_ws(version.front())) version.remove_prefix(1);
    while (!version.empty() && is_ascii_ws(version.back())) version.remove_suffix(1);
    if (!version.empty() && (version.front() == 'v' || version.front() == 'V')) version.remove_prefix(1);
    if (const auto cut = version.find_first_of("-+"); cut != std::string_view::npos) version = version.substr(0, cut);

    const auto d1 = version.find('.');
    if (d1 == std::string_view::npos) return std::nullopt;
    const auto d2 = version.find('.', d1 + 1);
    if (d2 == std::string_view::npos) return std::nullopt;
    if (version.find('.', d2 + 1) != std::string_view::npos) return std::nullopt;

    const auto maj = parse_u32(version.substr(0, d1));
    const auto min = parse_u32(version.substr(d1 + 1, d2 - d1 - 1));
    const auto pat = parse_u32(version.substr(d2 + 1));
    if (!maj || !min || !pat) return std::nullopt;
    return Semver{*maj, *min, *pat};
}

bool is_newer_version(std::string_view latest, std::string_view current) {
    const auto l = parse_semver(latest);
    const auto c = parse_semver(current);
    return l && c && (*l > *c);
}

std::optional<std::string> version_from_redirect_location(std::string_view location) {
    constexpr std::string_view kMarker = "/releases/tag/";
    const auto idx = location.find(kMarker);
    if (idx == std::string_view::npos) return std::nullopt;
    std::string_view rest = location.substr(idx + kMarker.size());
    if (const auto end = rest.find_first_of("?#/"); end != std::string_view::npos) rest = rest.substr(0, end);
    const auto parsed = parse_semver(rest);
    if (!parsed) return std::nullopt;
    return std::to_string(parsed->major) + "." + std::to_string(parsed->minor) + "." + std::to_string(parsed->patch);
}

std::optional<std::string> extract_json_string(std::string_view json, std::string_view key) {
    std::size_t i = 0;
    int depth = 0;
    while (i < json.size()) {
        skip_json_ws(json, i);
        if (i >= json.size()) break;
        const char ch = json[i];
        if (ch == '{') {
            ++depth;
            ++i;
        } else if (ch == '}') {
            --depth;
            ++i;
        } else if (ch == '"') {
            const auto s = read_json_string(json, i);
            if (!s) return std::nullopt;
            skip_json_ws(json, i);
            if (depth == 1 && i < json.size() && json[i] == ':') {
                ++i;
                skip_json_ws(json, i);
                if (*s == key && i < json.size() && json[i] == '"') return read_json_string(json, i);
            }
        } else {
            ++i;
        }
    }
    return std::nullopt;
}

std::pair<std::string, std::string> parse_vise_compat_json(std::string_view json, std::string_view fallback_min,
                                                           std::string_view fallback_rec) {
    std::string min_v(fallback_min);
    if (auto v = extract_json_string(json, "min_vise_version"); v && parse_semver(*v)) min_v = std::move(*v);
    std::string rec_v(fallback_rec);
    if (auto v = extract_json_string(json, "recommended_vise_version"); v && parse_semver(*v)) rec_v = std::move(*v);
    return {std::move(min_v), std::move(rec_v)};
}

std::optional<UpdateNotice> evaluate_vise_compat(std::string_view installed, std::string_view min_ver,
                                                 std::string_view rec_ver) {
    if (is_newer_version(min_ver, installed)) {
        return UpdateNotice{NoticeKind::ViseRequired, std::string(installed), std::string(min_ver), {}};
    }
    if (is_newer_version(rec_ver, installed)) {
        return UpdateNotice{NoticeKind::ViseRecommended, std::string(installed), std::string(rec_ver), {}};
    }
    return std::nullopt;
}

float toast_alpha(float elapsed_s, float total_s) {
    if (elapsed_s < 0.0f || elapsed_s >= total_s) return 0.0f;
    const float fade_in = std::clamp(elapsed_s / kToastFadeInS, 0.0f, 1.0f);
    const float fade_out = std::clamp((total_s - elapsed_s) / kToastFadeOutS, 0.0f, 1.0f);
    return std::min(fade_in, fade_out);
}

void toast_board_expire_stale(ToastBoard& board, std::uint64_t now_ms) {
    if (board.version != 1) board.version = 1;
    constexpr std::uint64_t kMaxFutureSkewMs = 1000u;
    if (board.high_prio_wait_until_ms > now_ms + kMaxFutureSkewMs) {
        board.high_prio_wait_until_ms = 0;
    }
    for (auto& e : board.entries) {
        if (e.active == 0) continue;
        const bool stale = now_ms > e.heartbeat_ms && (now_ms - e.heartbeat_ms) > kToastStaleMs;
        const bool future_poisoned = e.heartbeat_ms > now_ms + kMaxFutureSkewMs;
        if (stale || future_poisoned) {
            e.active = 0;
        }
    }
}

bool toast_board_try_acquire(ToastBoard& board, std::uint64_t now_ms, std::uint64_t owner_key, std::uint32_t priority,
                             float initial_height) {
    const float safe_h = sanitize_toast_height(initial_height);
    for (auto& e : board.entries) {
        if (e.active != 0 && e.owner_key == owner_key) {
            e.heartbeat_ms = now_ms;
            return true;
        }
    }
    if (priority >= kToastPrioFeature && now_ms < board.high_prio_wait_until_ms) return false;
    for (auto& e : board.entries) {
        if (e.active == 0) {
            e = ToastBoardEntry{1, priority, owner_key, now_ms, now_ms, safe_h, 0};
            return true;
        }
    }
    if (priority < kToastPrioFeature) board.high_prio_wait_until_ms = now_ms + 500;
    return false;
}

float toast_board_target_y(ToastBoard& board, std::uint64_t now_ms, std::uint64_t owner_key, float height_px,
                           float base_y, float gap_px) {
    const float safe_h = sanitize_toast_height(height_px);
    std::vector<ToastBoardEntry> active;
    active.reserve(kMaxVisibleToasts);
    for (auto& e : board.entries) {
        if (e.active != 0) {
            if (e.owner_key == owner_key) {
                e.heartbeat_ms = now_ms;
                e.height_px = safe_h;
            }
            active.push_back(e);
        }
    }
    std::ranges::sort(active, [](const ToastBoardEntry& a, const ToastBoardEntry& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        if (a.started_ms != b.started_ms) return a.started_ms < b.started_ms;
        return a.owner_key < b.owner_key;
    });
    float cur_y = base_y;
    for (const auto& e : active) {
        if (e.owner_key == owner_key) break;
        cur_y += std::max(sanitize_toast_height(e.height_px), 40.0f) + gap_px;
    }
    return cur_y;
}

void toast_board_release(ToastBoard& board, std::uint64_t owner_key) {
    for (auto& e : board.entries) {
        if (e.active != 0 && e.owner_key == owner_key) e.active = 0;
    }
}

float sanitize_toast_height(float h) noexcept {
    return std::isfinite(h) ? std::clamp(h, 0.0f, 1080.0f) : 0.0f;
}

}  // namespace mt
