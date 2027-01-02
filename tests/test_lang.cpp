#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>

#include "core/config.hpp"
#include "core/lang.hpp"
#include "core/pause_menu_logic.hpp"
#include "core/settings_lang.hpp"

using namespace mt;

namespace {

constexpr std::array<Lang, kLangCount> kAllLangs = {
    Lang::En, Lang::Fr, Lang::De, Lang::It, Lang::Es,   Lang::Pt, Lang::Pl,
    Lang::Ru, Lang::Ko, Lang::Ja, Lang::Zh, Lang::ZhTw, Lang::Tr,
};

bool is_valid_utf8(std::string_view s) {
    std::size_t i = 0u;
    while (i < s.size()) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x80u) {
            if (c < 0x20u || c == 0x7Fu) return false;
            ++i;
        } else if ((c & 0xE0u) == 0xC0u) {
            if (i + 1u >= s.size() || (static_cast<unsigned char>(s[i + 1u]) & 0xC0u) != 0x80u) return false;
            i += 2u;
        } else if ((c & 0xF0u) == 0xE0u) {
            if (i + 2u >= s.size() || (static_cast<unsigned char>(s[i + 1u]) & 0xC0u) != 0x80u ||
                (static_cast<unsigned char>(s[i + 2u]) & 0xC0u) != 0x80u) {
                return false;
            }
            i += 3u;
        } else if ((c & 0xF8u) == 0xF0u) {
            if (i + 3u >= s.size() || (static_cast<unsigned char>(s[i + 1u]) & 0xC0u) != 0x80u ||
                (static_cast<unsigned char>(s[i + 2u]) & 0xC0u) != 0x80u ||
                (static_cast<unsigned char>(s[i + 3u]) & 0xC0u) != 0x80u) {
                return false;
            }
            i += 4u;
        } else {
            return false;
        }
    }
    return true;
}

std::set<std::string> extract_tokens(std::string_view s) {
    std::set<std::string> out;
    std::size_t pos = 0u;
    while (pos < s.size()) {
        const auto open = s.find('{', pos);
        if (open == std::string_view::npos) break;
        const auto close = s.find('}', open + 1u);
        if (close == std::string_view::npos) break;
        out.emplace(s.substr(open + 1u, close - open - 1u));
        pos = close + 1u;
    }
    return out;
}

void check_valid_cstr(const char* ptr, std::size_t max_bytes = 254u) {
    REQUIRE(ptr != nullptr);
    const std::string_view sv(ptr);
    CHECK_FALSE(sv.empty());
    CHECK(is_valid_utf8(sv));
    CHECK(sv.size() <= max_bytes);
}

template <std::size_t N>
void check_cstr_array(const std::array<const char*, N>& arr, std::size_t max_bytes = 254u) {
    for (const char* s : arr) check_valid_cstr(s, max_bytes);
}

}  // namespace

TEST_CASE("native language IDs and joaat32 map cleanly across all 13 languages") {
    CHECK(joaat32_lower("ru") == 0xCF079985u);
    CHECK(lang_from_native_id(0xCF079985u) == Lang::Ru);
    CHECK(lang_from_native_id(7u) == Lang::Ru);
    CHECK(lang_from_native_id(0u) == Lang::En);
    CHECK(lang_from_native_id(joaat32_lower("es")) == Lang::Es);
    CHECK(lang_from_native_id(joaat32_lower("zh-cn")) == Lang::Zh);
    CHECK(lang_from_native_id(joaat32_lower("zh-tw")) == Lang::ZhTw);
    CHECK(lang_from_native_id(joaat32_lower("zh-hant")) == Lang::ZhTw);
    CHECK(lang_from_native_id(joaat32_lower("chinesetrad")) == Lang::ZhTw);
    CHECK(lang_from_native_id(9u) == Lang::ZhTw);
    CHECK(lang_from_native_id(12u) == Lang::Zh);
    CHECK(lang_from_native_id(joaat32_lower("pt-br")) == Lang::Pt);
    CHECK(lang_from_native_id(joaat32_lower("turkish")) == Lang::Tr);
    CHECK_FALSE(lang_from_native_id(0xFFFFFFFFu).has_value());
}

TEST_CASE("parse_lang and is_valid_lang_setting handle codes, locales, and auto") {
    CHECK(parse_lang("ru") == Lang::Ru);
    CHECK(parse_lang(" ru-RU ") == Lang::Ru);
    CHECK(parse_lang("russian") == Lang::Ru);
    CHECK(parse_lang("zh-tw") == Lang::ZhTw);
    CHECK(parse_lang("cht") == Lang::ZhTw);
    CHECK(parse_lang("zh-cn") == Lang::Zh);
    CHECK_FALSE(parse_lang("auto").has_value());
    CHECK_FALSE(parse_lang("").has_value());
    CHECK_FALSE(parse_lang("klingon").has_value());
    CHECK(is_valid_lang_setting("auto"));
    CHECK(is_valid_lang_setting("AUTO"));
    CHECK(is_valid_lang_setting("zh-tw"));
    CHECK_FALSE(is_valid_lang_setting("klingon"));
}

TEST_CASE("resolve_lang follows pinned > detected > host fallback > English") {
    CHECK(resolve_lang(std::nullopt, Lang::De, Lang::Zh) == Lang::De);
    CHECK(resolve_lang(Lang::Ru, Lang::De, Lang::Zh) == Lang::Ru);
    CHECK(resolve_lang(Lang::Ru, std::nullopt, Lang::Zh) == Lang::Ru);
    CHECK(resolve_lang(std::nullopt, std::nullopt, Lang::Zh) == Lang::Zh);
    CHECK(resolve_lang(std::nullopt, std::nullopt, Lang::ZhTw) == Lang::ZhTw);
    CHECK(resolve_lang(std::nullopt, std::nullopt, std::nullopt) == Lang::En);
}

TEST_CASE("parse_vise_menu_language reads nested ui.language and top-level language") {
    CHECK(parse_vise_menu_language("{\n  \"ui\": {\n    \"theme\": \"dark\",\n    \"language\": \"zh-tw\"\n  }\n}") ==
          Lang::ZhTw);
    CHECK(parse_vise_menu_language("\xEF\xBB\xBF{\"language\":\"fr\",\"ui\":{\"language\":\"ja\"}}") == Lang::Ja);
    CHECK(parse_vise_menu_language("{\"language\":\"pt-br\"}") == Lang::Pt);
    CHECK_FALSE(parse_vise_menu_language("{\"other\":{\"language\":\"de\"}}").has_value());
    CHECK_FALSE(parse_vise_menu_language("{\"ui\":{\"language\":\"auto\"}}").has_value());
}

TEST_CASE("language picker list index round-trips Auto and every language") {
    constexpr std::array<std::optional<Lang>, kLangCount + 1u> kOrder = {
        std::nullopt, Lang::En, Lang::Fr, Lang::De, Lang::It, Lang::Es,   Lang::Pt,
        Lang::Pl,     Lang::Ru, Lang::Ko, Lang::Ja, Lang::Zh, Lang::ZhTw, Lang::Tr,
    };
    for (std::size_t i = 0; i < kOrder.size(); ++i) {
        const auto idx = lang_to_list_index(kOrder[i]);
        CHECK(idx == static_cast<std::int32_t>(i));
        CHECK(list_index_to_lang(idx) == kOrder[i]);
    }
    CHECK_FALSE(list_index_to_lang(-1).has_value());
    CHECK_FALSE(list_index_to_lang(99).has_value());
}

TEST_CASE("language INI setting parses, validates, and round-trips through update_ini_from_pause_state") {
    CHECK_FALSE(parse_config("").config.language.has_value());
    const auto zh_tw = parse_config("language = zh-tw\n");
    CHECK(zh_tw.warnings.empty());
    CHECK(zh_tw.config.language == Lang::ZhTw);

    const auto bad = parse_config("language = klingon\n");
    CHECK(bad.warnings.size() == 1u);
    CHECK_FALSE(bad.config.language.has_value());

    PauseMenuState st;
    st.open_with(Config{});
    st.cfg.language = Lang::Ja;
    const std::string updated = update_ini_from_pause_state("[NativeTransmission]\nlanguage = auto\n", st);
    CHECK(updated.find("language = ja") != std::string::npos);
    CHECK(parse_config(updated).config.language == Lang::Ja);
}

TEST_CASE("every language table has valid UTF-8, bounded length, invariant autonyms, and matching tokens") {
    CHECK(std::string_view(kSettingsPageTitle) == "Native Transmission");
    const auto& en = settings_strings(Lang::En);
    const auto en_picker = language_picker_options(Lang::En);

    for (const Lang lang : kAllLangs) {
        const auto& t = settings_strings(lang);
        check_cstr_array(t.tabs, 80u);
        check_cstr_array(t.sections, 80u);
        for (std::size_t i = 0; i < kLocalizedRowCount; ++i) {
            CAPTURE(lang_code(lang));
            CAPTURE(i);
            check_valid_cstr(t.rows[i].label, 120u);
            check_valid_cstr(t.rows[i].help, 254u);
            const auto tokens = extract_tokens(t.rows[i].help);
            for (const auto& tok : tokens) {
                CHECK(is_known_inline_token(tok));
            }
            CHECK(tokens == extract_tokens(en.rows[i].help));
        }

        check_cstr_array(t.hud_layout.sections, 80u);
        check_cstr_array(t.hud_layout.names, 80u);
        check_valid_cstr(t.hud_layout.core_x_label, 80u);
        check_valid_cstr(t.hud_layout.core_y_label, 80u);
        check_valid_cstr(t.hud_layout.core_size_label, 80u);
        check_valid_cstr(t.hud_layout.custom_position_label, 80u);
        check_valid_cstr(t.hud_layout.x_suffix, 40u);
        check_valid_cstr(t.hud_layout.y_suffix, 40u);
        check_valid_cstr(t.hud_layout.size_suffix, 40u);
        check_valid_cstr(t.hud_layout.core_pos_help, 254u);
        check_valid_cstr(t.hud_layout.core_size_help, 254u);
        check_valid_cstr(t.hud_layout.widget_custom_pos_help, 254u);
        check_valid_cstr(t.hud_layout.widget_xy_help, 254u);
        check_valid_cstr(t.hud_layout.widget_size_help, 254u);

        check_valid_cstr(t.options.off, 40u);
        check_valid_cstr(t.options.left_right, 40u);
        check_valid_cstr(t.options.language_auto, 80u);
        check_cstr_array(t.options.start_mode, 80u);
        check_cstr_array(t.options.start_gear, 80u);
        check_cstr_array(t.options.engine_brake, 80u);
        check_cstr_array(t.options.brake_fade, 80u);
        check_cstr_array(t.options.brake_fade_fb, 80u);
        check_cstr_array(t.options.launch_mode, 80u);
        check_cstr_array(t.options.launch_trigger, 80u);
        check_cstr_array(t.options.rev_limiter, 80u);
        check_cstr_array(t.options.exhaust_flame, 80u);
        check_cstr_array(t.options.exhaust_dynamics, 80u);
        check_cstr_array(t.options.exhaust_smoke, 80u);
        check_cstr_array(t.options.assist_level, 80u);
        check_cstr_array(t.options.drift_assist, 80u);
        check_cstr_array(t.options.trigger_feedback, 80u);
        check_cstr_array(t.options.truck_mode, 80u);
        check_cstr_array(t.options.speed_unit, 40u);
        check_cstr_array(t.options.hud_start, 80u);
        check_cstr_array(t.options.hud_theme, 80u);
        check_cstr_array(t.options.hud_color, 80u);
        check_cstr_array(t.options.hud_font, 80u);
        check_cstr_array(t.options.hud_badge_style, 80u);
        check_cstr_array(t.options.hud_badge_color, 80u);
        check_cstr_array(t.options.temp_unit, 80u);
        check_cstr_array(t.options.power_unit, 80u);
        check_cstr_array(t.options.input_mode, 80u);

        const auto picker = language_picker_options(lang);
        for (std::size_t i = 1u; i < picker.size(); ++i) {
            CHECK(std::string_view(picker[i]) == std::string_view(en_picker[i]));
        }
        if (lang != Lang::En) {
            CHECK(std::string_view(picker[0]) != std::string_view(en_picker[0]));
            CHECK(std::string_view(t.rows[static_cast<std::size_t>(LocalizedRowId::Language)].label) !=
                  std::string_view(en.rows[static_cast<std::size_t>(LocalizedRowId::Language)].label));
            CHECK(std::string_view(t.rows[static_cast<std::size_t>(LocalizedRowId::Language)].help) !=
                  std::string_view(en.rows[static_cast<std::size_t>(LocalizedRowId::Language)].help));
        }

        const auto core_x = localized_hud_layout_row(lang, PauseRow::PosCoreX);
        REQUIRE(core_x.has_value());
        CHECK_FALSE(core_x->section.empty());
        CHECK_FALSE(core_x->label.empty());
        const auto speed_x = localized_hud_layout_row(lang, PauseRow::PosSpeedX);
        REQUIRE(speed_x.has_value());
        CHECK(speed_x->section.empty());
        CHECK_FALSE(speed_x->label.empty());
    }

    // Simplified vs Traditional Chinese must stay strictly distinct.
    const auto& zh = settings_strings(Lang::Zh);
    const auto& zh_tw = settings_strings(Lang::ZhTw);
    CHECK(std::string_view(zh.options.language_auto) == "自动（跟随游戏）");
    CHECK(std::string_view(zh_tw.options.language_auto) == "自動（跟隨遊戲）");
    CHECK(std::string_view(zh.tabs[0]) != std::string_view(zh_tw.tabs[0]));
}
