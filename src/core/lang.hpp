// Supported languages and automatic detection via the game's localization state.
// Pure core module: no Windows / VISE / I/O dependencies.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mt {

// Languages supported by the native VISE Settings page, matching the shipped game set.
enum class Lang : std::uint8_t {
    En = 0,
    Fr = 1,
    De = 2,
    It = 3,
    Es = 4,
    Pt = 5,
    Pl = 6,
    Ru = 7,
    Ko = 8,
    Ja = 9,
    Zh = 10,
    Tr = 11,
    ZhTw = 12,
};

inline constexpr std::size_t kLangCount = 13u;

// Short code written in NativeTransmission.ini and logs (e.g. "en", "zh-tw").
[[nodiscard]] std::string_view lang_code(Lang lang) noexcept;

// Parses a short code ("ru"), locale ("zh-tw", "pt-br"), or English name ("russian").
// Returns std::nullopt for "auto", empty string, or unrecognized values.
[[nodiscard]] std::optional<Lang> parse_lang(std::string_view raw) noexcept;

// Returns true when `raw` is a valid `language` INI value ("auto" or any recognized language).
[[nodiscard]] bool is_valid_lang_setting(std::string_view raw) noexcept;

// RAGE joaat32 over lowercased ASCII bytes. LOCALIZATION::GET_CURRENT_LANGUAGE returns
// joaat("ru") == 0xCF079985u on a Russian client.
[[nodiscard]] std::uint32_t joaat32_lower(std::string_view text) noexcept;

// Maps the raw u32 returned by LOCALIZATION::GET_CURRENT_LANGUAGE to a Lang.
[[nodiscard]] std::optional<Lang> lang_from_native_id(std::uint32_t raw) noexcept;

// Brace-depth-aware extractor for `"ui": { "language": "..." }` or top-level `"language"`
// in `vise-menu-settings.json`, handling both pretty-printed and minified JSON.
[[nodiscard]] std::optional<Lang> parse_vise_menu_language(std::string_view json);

// Maps an optional pinned language to the 14-item picker index (0 = Auto, 1..13 = languages).
[[nodiscard]] constexpr std::int32_t lang_to_list_index(std::optional<Lang> lang) noexcept {
    if (!lang) return 0;
    switch (*lang) {
        case Lang::En:
            return 1;
        case Lang::Fr:
            return 2;
        case Lang::De:
            return 3;
        case Lang::It:
            return 4;
        case Lang::Es:
            return 5;
        case Lang::Pt:
            return 6;
        case Lang::Pl:
            return 7;
        case Lang::Ru:
            return 8;
        case Lang::Ko:
            return 9;
        case Lang::Ja:
            return 10;
        case Lang::Zh:
            return 11;
        case Lang::ZhTw:
            return 12;
        case Lang::Tr:
            return 13;
    }
    return 0;
}

// Maps a 14-item picker index (0 = Auto, 1..13 = languages) back to an optional pinned Lang.
[[nodiscard]] constexpr std::optional<Lang> list_index_to_lang(std::int32_t idx) noexcept {
    switch (idx) {
        case 1:
            return Lang::En;
        case 2:
            return Lang::Fr;
        case 3:
            return Lang::De;
        case 4:
            return Lang::It;
        case 5:
            return Lang::Es;
        case 6:
            return Lang::Pt;
        case 7:
            return Lang::Pl;
        case 8:
            return Lang::Ru;
        case 9:
            return Lang::Ko;
        case 10:
            return Lang::Ja;
        case 11:
            return Lang::Zh;
        case 12:
            return Lang::ZhTw;
        case 13:
            return Lang::Tr;
        default:
            return std::nullopt;
    }
}

// Precedence: pinned INI language > game native language > VISE menu fallback > English.
[[nodiscard]] constexpr Lang resolve_lang(std::optional<Lang> pinned, std::optional<Lang> detected,
                                          std::optional<Lang> host_fallback) noexcept {
    if (pinned) return *pinned;
    if (detected) return *detected;
    if (host_fallback) return *host_fallback;
    return Lang::En;
}

// Process-wide lock-free language state shared between INI loader, script tick, and UI.
void set_detected_lang(Lang lang) noexcept;
void clear_detected_lang() noexcept;
[[nodiscard]] std::optional<Lang> detected_lang() noexcept;

void set_host_fallback_lang(std::optional<Lang> lang) noexcept;
[[nodiscard]] std::optional<Lang> host_fallback_lang() noexcept;

void set_pinned_lang(std::optional<Lang> lang) noexcept;
[[nodiscard]] std::optional<Lang> pinned_lang() noexcept;

[[nodiscard]] Lang current_lang() noexcept;

}  // namespace mt
