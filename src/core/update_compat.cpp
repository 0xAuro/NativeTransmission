#include "core/update_compat.hpp"

#include <algorithm>
#include <charconv>

namespace mt {
namespace {

bool is_ascii_ws(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::optional<std::uint32_t> parse_u32(std::string_view s) {
    if (s.empty()) return std::nullopt;
    std::uint32_t v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    return v;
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
    auto skip_ws = [&] {
        while (i < json.size() && is_ascii_ws(json[i])) ++i;
    };
    auto read_str = [&]() -> std::optional<std::string> {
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
    };

    while (i < json.size()) {
        skip_ws();
        if (i >= json.size()) break;
        const char ch = json[i];
        if (ch == '{') {
            ++depth;
            ++i;
        } else if (ch == '}') {
            --depth;
            ++i;
        } else if (ch == '"') {
            const auto s = read_str();
            if (!s) return std::nullopt;
            skip_ws();
            if (depth == 1 && i < json.size() && json[i] == ':') {
                ++i;
                skip_ws();
                if (*s == key && i < json.size() && json[i] == '"') return read_str();
            }
        } else {
            ++i;
        }
    }
    return std::nullopt;
}

std::pair<std::string, std::string> parse_vise_compat_json(std::string_view json,
                                                           std::string_view fallback_min,
                                                           std::string_view fallback_rec) {
    std::string min_v(fallback_min);
    if (auto v = extract_json_string(json, "min_vise_version"); v && parse_semver(*v)) min_v = std::move(*v);
    std::string rec_v(fallback_rec);
    if (auto v = extract_json_string(json, "recommended_vise_version"); v && parse_semver(*v)) rec_v = std::move(*v);
    return {std::move(min_v), std::move(rec_v)};
}

std::optional<UpdateNotice> evaluate_vise_compat(std::string_view installed,
                                                 std::string_view min_ver,
                                                 std::string_view rec_ver) {
    if (is_newer_version(min_ver, installed)) {
        return UpdateNotice{NoticeKind::ViseRequired, std::string(installed), std::string(min_ver)};
    }
    if (is_newer_version(rec_ver, installed)) {
        return UpdateNotice{NoticeKind::ViseRecommended, std::string(installed), std::string(rec_ver)};
    }
    return std::nullopt;
}

float toast_alpha(float elapsed_s, float total_s) {
    if (elapsed_s < 0.0f || elapsed_s >= total_s) return 0.0f;
    const float fade_in = std::clamp(elapsed_s / kToastFadeInS, 0.0f, 1.0f);
    const float fade_out = std::clamp((total_s - elapsed_s) / kToastFadeOutS, 0.0f, 1.0f);
    return std::min(fade_in, fade_out);
}

}  // namespace mt
