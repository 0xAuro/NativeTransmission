#include "core/lang.hpp"

#include <array>
#include <atomic>
#include <string>

namespace mt {
namespace {

constexpr std::uint8_t kUnknownLang = 0xFFu;

struct LangCodeGroup {
    Lang lang;
    const char* const* codes;
    std::size_t count;
};

constexpr std::array<const char*, 7> kEnCodes = {"en", "en-us", "en-gb", "en_us", "en_gb", "american", "english"};
constexpr std::array<const char*, 4> kFrCodes = {"fr", "fr-fr", "fr_fr", "french"};
constexpr std::array<const char*, 4> kDeCodes = {"de", "de-de", "de_de", "german"};
constexpr std::array<const char*, 4> kItCodes = {"it", "it-it", "it_it", "italian"};
constexpr std::array<const char*, 10> kEsCodes = {"es",     "es-es", "es_es", "es-mx",   "es_mx",
                                                  "es-419", "mx",    "mex",   "spanish", "mexican"};
constexpr std::array<const char*, 7> kPtCodes = {"pt", "pt-br", "pt_br", "pt-pt", "br", "portuguese", "brazilian"};
constexpr std::array<const char*, 4> kPlCodes = {"pl", "pl-pl", "pl_pl", "polish"};
constexpr std::array<const char*, 4> kRuCodes = {"ru", "ru-ru", "ru_ru", "russian"};
constexpr std::array<const char*, 5> kKoCodes = {"ko", "ko-kr", "ko_kr", "kr", "korean"};
constexpr std::array<const char*, 5> kJaCodes = {"ja", "ja-jp", "ja_jp", "jp", "japanese"};
constexpr std::array<const char*, 8> kZhCodes = {"zh",  "zh-cn", "zh_cn",   "zh-hans",
                                                 "chs", "cn",    "chinese", "chinesesimp"};
constexpr std::array<const char*, 9> kZhTwCodes = {"zh-tw", "zh_tw", "zh-hant", "zh-hk",      "zh_hk",
                                                   "cht",   "tw",    "hk",      "chinesetrad"};
constexpr std::array<const char*, 4> kTrCodes = {"tr", "tr-tr", "tr_tr", "turkish"};

constexpr std::array<LangCodeGroup, kLangCount> kLangCodeGroups = {{
    {Lang::En, kEnCodes.data(), kEnCodes.size()},
    {Lang::Fr, kFrCodes.data(), kFrCodes.size()},
    {Lang::De, kDeCodes.data(), kDeCodes.size()},
    {Lang::It, kItCodes.data(), kItCodes.size()},
    {Lang::Es, kEsCodes.data(), kEsCodes.size()},
    {Lang::Pt, kPtCodes.data(), kPtCodes.size()},
    {Lang::Pl, kPlCodes.data(), kPlCodes.size()},
    {Lang::Ru, kRuCodes.data(), kRuCodes.size()},
    {Lang::Ko, kKoCodes.data(), kKoCodes.size()},
    {Lang::Ja, kJaCodes.data(), kJaCodes.size()},
    {Lang::Zh, kZhCodes.data(), kZhCodes.size()},
    {Lang::ZhTw, kZhTwCodes.data(), kZhTwCodes.size()},
    {Lang::Tr, kTrCodes.data(), kTrCodes.size()},
}};

constexpr std::array<Lang, kLangCount> kLegacyRageLangIds = {
    Lang::En, Lang::Fr, Lang::De,   Lang::It, Lang::Es, Lang::Pt, Lang::Pl,
    Lang::Ru, Lang::Ko, Lang::ZhTw, Lang::Ja, Lang::Es, Lang::Zh,
};

constexpr std::optional<Lang> lang_from_index(std::uint8_t raw) noexcept {
    if (raw > static_cast<std::uint8_t>(Lang::ZhTw)) return std::nullopt;
    return static_cast<Lang>(raw);
}

std::string_view trim_ascii(std::string_view s) noexcept {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1u);
}

char to_lower_ascii(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (to_lower_ascii(a[i]) != to_lower_ascii(b[i])) return false;
    }
    return true;
}

bool is_json_ws(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

void skip_json_ws(std::string_view s, std::size_t& i) noexcept {
    while (i < s.size() && is_json_ws(s[i])) ++i;
}

std::optional<std::string> read_json_string(std::string_view s, std::size_t& i) {
    if (i >= s.size() || s[i] != '"') return std::nullopt;
    ++i;
    std::string out;
    while (i < s.size()) {
        const char ch = s[i++];
        if (ch == '\\') {
            if (i >= s.size()) return std::nullopt;
            const char esc = s[i++];
            switch (esc) {
                case '"':
                case '\\':
                case '/':
                    out.push_back(esc);
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                default:
                    out.push_back(esc);
                    break;
            }
        } else if (ch == '"') {
            return out;
        } else {
            out.push_back(ch);
        }
    }
    return std::nullopt;
}

struct LangRuntimeState {
    std::atomic<std::uint8_t> detected{kUnknownLang};
    std::atomic<std::uint8_t> host_fallback{kUnknownLang};
    std::atomic<std::uint8_t> pinned{kUnknownLang};
};

LangRuntimeState& runtime_lang_state() noexcept {
    static LangRuntimeState state;
    return state;
}

struct JsonLangScan {
    int depth = 0;
    bool expect_ui = false;
    bool in_ui = false;
    std::optional<std::string> ui_lang;
    std::optional<std::string> top_lang;
};

bool scan_json_string_token(std::string_view json, std::size_t& i, JsonLangScan& scan) {
    const auto key = read_json_string(json, i);
    if (!key) return false;
    skip_json_ws(json, i);
    if (i >= json.size() || json[i] != ':') return true;
    ++i;
    skip_json_ws(json, i);
    if (i >= json.size()) return true;
    if (scan.depth == 1 && *key == "ui" && json[i] == '{') {
        scan.expect_ui = true;
    } else if (scan.depth == 1 && *key == "language" && json[i] == '"') {
        scan.top_lang = read_json_string(json, i);
    } else if (scan.depth == 2 && scan.in_ui && *key == "language" && json[i] == '"') {
        scan.ui_lang = read_json_string(json, i);
    }
    return true;
}

}  // namespace

std::string_view lang_code(Lang lang) noexcept {
    switch (lang) {
        case Lang::En:
            return "en";
        case Lang::Fr:
            return "fr";
        case Lang::De:
            return "de";
        case Lang::It:
            return "it";
        case Lang::Es:
            return "es";
        case Lang::Pt:
            return "pt";
        case Lang::Pl:
            return "pl";
        case Lang::Ru:
            return "ru";
        case Lang::Ko:
            return "ko";
        case Lang::Ja:
            return "ja";
        case Lang::Zh:
            return "zh";
        case Lang::Tr:
            return "tr";
        case Lang::ZhTw:
            return "zh-tw";
    }
    return "en";
}

std::optional<Lang> parse_lang(std::string_view raw) noexcept {
    const std::string_view tok = trim_ascii(raw);
    if (tok.empty() || iequals_ascii(tok, "auto")) return std::nullopt;
    for (const auto& group : kLangCodeGroups) {
        for (std::size_t i = 0; i < group.count; ++i) {
            if (iequals_ascii(tok, group.codes[i])) return group.lang;
        }
    }
    return std::nullopt;
}

bool is_valid_lang_setting(std::string_view raw) noexcept {
    const std::string_view tok = trim_ascii(raw);
    if (iequals_ascii(tok, "auto")) return true;
    return parse_lang(tok).has_value();
}

std::uint32_t joaat32_lower(std::string_view text) noexcept {
    std::uint32_t hash = 0u;
    for (const char ch : text) {
        const auto byte = static_cast<std::uint8_t>(to_lower_ascii(ch));
        hash += static_cast<std::uint32_t>(byte);
        hash += (hash << 10u);
        hash ^= (hash >> 6u);
    }
    hash += (hash << 3u);
    hash ^= (hash >> 11u);
    hash += (hash << 15u);
    return hash;
}

std::optional<Lang> lang_from_native_id(std::uint32_t raw) noexcept {
    if (raw < static_cast<std::uint32_t>(kLegacyRageLangIds.size())) {
        return kLegacyRageLangIds[static_cast<std::size_t>(raw)];
    }
    for (const auto& group : kLangCodeGroups) {
        for (std::size_t i = 0; i < group.count; ++i) {
            if (raw == joaat32_lower(group.codes[i])) return group.lang;
        }
    }
    return std::nullopt;
}

std::optional<Lang> parse_vise_menu_language(std::string_view json) {
    if (json.starts_with("\xEF\xBB\xBF")) json.remove_prefix(3u);
    std::size_t i = 0u;
    JsonLangScan scan{};

    while (i < json.size()) {
        skip_json_ws(json, i);
        if (i >= json.size()) break;
        const char ch = json[i];
        if (ch == '{') {
            ++scan.depth;
            if (scan.depth == 2 && scan.expect_ui) scan.in_ui = true;
            scan.expect_ui = false;
            ++i;
        } else if (ch == '}') {
            if (scan.depth == 2) scan.in_ui = false;
            if (scan.depth > 0) --scan.depth;
            ++i;
        } else if (ch == '"') {
            if (!scan_json_string_token(json, i, scan)) return std::nullopt;
        } else {
            ++i;
        }
    }
    if (scan.ui_lang) return parse_lang(*scan.ui_lang);
    if (scan.top_lang) return parse_lang(*scan.top_lang);
    return std::nullopt;
}

void set_detected_lang(Lang lang) noexcept {
    runtime_lang_state().detected.store(static_cast<std::uint8_t>(lang), std::memory_order_release);
}

void clear_detected_lang() noexcept {
    runtime_lang_state().detected.store(kUnknownLang, std::memory_order_release);
}

std::optional<Lang> detected_lang() noexcept {
    return lang_from_index(runtime_lang_state().detected.load(std::memory_order_acquire));
}

void set_host_fallback_lang(std::optional<Lang> lang) noexcept {
    runtime_lang_state().host_fallback.store(lang ? static_cast<std::uint8_t>(*lang) : kUnknownLang,
                                             std::memory_order_release);
}

std::optional<Lang> host_fallback_lang() noexcept {
    return lang_from_index(runtime_lang_state().host_fallback.load(std::memory_order_acquire));
}

void set_pinned_lang(std::optional<Lang> lang) noexcept {
    runtime_lang_state().pinned.store(lang ? static_cast<std::uint8_t>(*lang) : kUnknownLang,
                                      std::memory_order_release);
}

std::optional<Lang> pinned_lang() noexcept {
    return lang_from_index(runtime_lang_state().pinned.load(std::memory_order_acquire));
}

Lang current_lang() noexcept {
    return resolve_lang(pinned_lang(), detected_lang(), host_fallback_lang());
}

}  // namespace mt
