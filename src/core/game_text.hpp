// Laying out words and button pictures from VISE's game atlas (the game's own
// font glyphs and controller icons, read from its files while it runs) as
// sprite quads, the way VISE's UI kit does (scripts/lib/ui_kit_draw.luau,
// draw_codes / cap_size; MIT, letilav0). Pure: the plugin copies the atlas in
// and draws the quads with the game's sprite native.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/hud.hpp"

namespace mt {

struct AtlasGlyph {
    std::uint32_t code = 0;
    std::uint16_t x = 0, y = 0, w = 0, h = 0;  // atlas pixels
    std::int16_t xoff = 0, advance = 0;
};

struct AtlasFont {
    std::string face;        // plain, bold, condensed, heavy
    std::uint32_t size = 0;  // the pixel size the glyphs were drawn at
    std::int32_t line = 0, pad = 0, cap_top = 0, cap = 0;
    std::vector<AtlasGlyph> glyphs;
};

struct AtlasRect {
    std::uint16_t x = 0, y = 0, w = 0, h = 0;
};

// The game atlas's icon for one of our button names (A B X Y LB RB LS RS UP
// DOWN LEFT RIGHT VIEW MENU, as pad.hpp names them): btn_b, btn_l3, btn_dpad_up ...
std::string atlas_button_icon(std::string_view button_name);

// One sprite: a rectangle on the screen (pixels) and the part of the atlas in it (0..1).
struct Sprite {
    float x = 0, y = 0, w = 0, h = 0;
    float u1 = 0, v1 = 0, u2 = 0, v2 = 0;
    float r = 1, g = 1, b = 1, a = 1;
};

// The font of `face` closest above `px` (the smallest drawn at 95% of it or more,
// else the biggest), as the kit picks; another face only if `face` is missing
// (plain first). -1 when there are no fonts.
int pick_font(std::span<const AtlasFont> fonts, std::string_view face, float px);

// The scale that makes the font's capitals `cap_px` tall (a font without a cap
// height counts it as 70% of its size).
float cap_scale(const AtlasFont& font, float cap_px);

// The width of `text` at `scale` with `tracking` px between letters.
float text_width(const AtlasFont& font, std::string_view text, float scale, float tracking);

// Quads for `text` (ASCII), its left edge at `x` and the top of its capitals at
// `cap_top_y`, in colour `c`; letters missing from the font are drawn as '?'
// (or skipped if that is missing too). Spaces take room and draw nothing.
void layout_text(const AtlasFont& font, std::string_view text, float x, float cap_top_y, float scale, float tracking,
                 float atlas_w, float atlas_h, const Sprite& c, std::vector<Sprite>& out);

// The gauge button's row in the hold-DOWN view, in the game's own pictures:
// the button's icon (its rectangle `button`, `button_a` for the size every
// button is drawn at, as btn_a's height) with its right edge at the column's,
// the word right of nothing and left of it with the game's dark outline.
// `alpha` fades it. Returns the quads, outline first.
std::vector<Sprite> prompt_sprites(const AtlasFont& font, const AtlasRect& button, const AtlasRect& button_a,
                                   float atlas_w, float atlas_h, const PromptRow& row, std::string_view word,
                                   float alpha);

}  // namespace mt
