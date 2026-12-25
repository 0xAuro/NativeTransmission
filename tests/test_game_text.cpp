#include <doctest/doctest.h>

#include <vector>

#include "core/game_text.hpp"

using namespace mt;

namespace {

// A tiny made-up font: 'A' and '?' 10 px wide cells, advance 8, drawn at 40 px
// with 28 px capitals starting 6 px down the cell.
AtlasFont fake_font(const char* face = "heavy", std::uint32_t size = 40) {
    AtlasFont f;
    f.face = face;
    f.size = size;
    f.line = 48;
    f.pad = 2;
    f.cap_top = 6;
    f.cap = 28;
    f.glyphs = {{'A', 100, 200, 10, 40, 1, 8}, {'?', 120, 200, 10, 40, 0, 9}, {' ', 0, 0, 0, 0, 0, 5}};
    return f;
}

}  // namespace

TEST_CASE("the font is picked like the kit: the smallest big enough, else the biggest, in the face asked") {
    const std::vector<AtlasFont> fonts = {fake_font("plain", 32), fake_font("heavy", 24), fake_font("heavy", 48),
                                          fake_font("heavy", 96)};
    CHECK(pick_font(fonts, "heavy", 40.0f) == 2);
    CHECK(pick_font(fonts, "heavy", 47.0f) == 2);  // 48 is within 95%
    CHECK(pick_font(fonts, "heavy", 200.0f) == 3);
    CHECK(pick_font(fonts, "condensed", 20.0f) == 0);  // missing face: plain
    CHECK(pick_font({}, "heavy", 20.0f) == -1);
}

TEST_CASE("cap scale and width") {
    const AtlasFont f = fake_font();
    CHECK(cap_scale(f, 14.0f) == doctest::Approx(0.5f));
    // A, ?, A at advance 8/9/8 and 2 px of tracking twice; 'B' isn't there: drawn as '?'.
    CHECK(text_width(f, "ABA", 0.5f, 2.0f) == doctest::Approx((8 + 9 + 8) * 0.5f + 4.0f));
}

TEST_CASE("glyphs sit on the cap line and step by their advance") {
    const AtlasFont f = fake_font();
    std::vector<Sprite> out;
    layout_text(f, "A A", 10.0f, 100.0f, 0.5f, 1.0f, 1000.0f, 500.0f, Sprite{}, out);
    REQUIRE(out.size() == 2);                   // the space draws nothing
    CHECK(out[0].x == doctest::Approx(10.5f));  // + xoff 1 * 0.5
    CHECK(out[0].y == doctest::Approx(97.0f));  // cap line - cap_top 6 * 0.5
    CHECK(out[0].w == doctest::Approx(5.0f));
    CHECK(out[0].h == doctest::Approx(20.0f));
    CHECK(out[0].u1 == doctest::Approx(0.1f));
    CHECK(out[0].v2 == doctest::Approx(0.48f));
    CHECK(out[1].x == doctest::Approx(10.0f + 4.0f + 1.0f + 2.5f + 1.0f + 0.5f));  // A, tracking, space, tracking
}

TEST_CASE("the prompt: the button at the column's right edge, the word left of it with an outline") {
    const AtlasFont f = fake_font();
    const AtlasRect b{300, 0, 64, 64}, a{400, 0, 64, 64};
    const PromptRow row{1900.0f, 500.0f, 1.0f};
    const auto s = prompt_sprites(f, b, a, 2048.0f, 1024.0f, row, "AA", 1.0f);
    REQUIRE(s.size() == 2 * 5 + 1);  // four outline copies and the word, then the button
    const Sprite& btn = s.back();
    CHECK(btn.x + btn.w == doctest::Approx(1900.0f));
    CHECK(btn.w == doctest::Approx(kPromptCircle));
    CHECK(btn.y + btn.h * 0.5f == doctest::Approx(500.0f));
    const Sprite& last_letter = s[s.size() - 2];
    CHECK(last_letter.r == doctest::Approx(249.0f / 255.0f));
    CHECK(s.front().r < 0.05f);  // outline first, dark
    // The word ends left of the gap (its last glyph's cell stays left of it).
    CHECK(last_letter.x < 1900.0f - kPromptCircle - kPromptGap);
}

TEST_CASE("no prompt sprites when faded out or with nothing to draw with") {
    const AtlasFont f = fake_font();
    const AtlasRect b{300, 0, 64, 64}, a{400, 0, 64, 64};
    CHECK(prompt_sprites(f, b, a, 2048.0f, 1024.0f, PromptRow{1900.0f, 500.0f, 1.0f}, "AA", 0.0f).empty());
    CHECK(prompt_sprites(f, b, AtlasRect{}, 2048.0f, 1024.0f, PromptRow{1900.0f, 500.0f, 1.0f}, "AA", 1.0f).empty());
    CHECK(prompt_sprites(f, b, a, 2048.0f, 1024.0f, PromptRow{}, "AA", 1.0f).empty());
}

TEST_CASE("our button names map to the game atlas's icons") {
    CHECK(atlas_button_icon("B") == "btn_b");
    CHECK(atlas_button_icon("LB") == "btn_lb");
    CHECK(atlas_button_icon("LS") == "btn_l3");
    CHECK(atlas_button_icon("UP") == "btn_dpad_up");
    CHECK(atlas_button_icon("MENU") == "btn_menu");
}
