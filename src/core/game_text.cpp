#include "core/game_text.hpp"

#include <cmath>

namespace mt {
namespace {

const AtlasGlyph* find_glyph(const AtlasFont& font, std::uint32_t code) {
    for (const auto& g : font.glyphs) {
        if (g.code == code) return &g;
    }
    return nullptr;
}

// The glyph a letter is drawn with: itself, else '?', else none.
const AtlasGlyph* glyph_for(const AtlasFont& font, char ch) {
    const auto code = static_cast<std::uint32_t>(static_cast<unsigned char>(ch));
    const AtlasGlyph* g = find_glyph(font, code);
    return g != nullptr ? g : find_glyph(font, '?');
}

float advance_of(const AtlasFont& font, char ch) {
    const AtlasGlyph* g = glyph_for(font, ch);
    return g != nullptr ? static_cast<float>(g->advance) : static_cast<float>(font.size) * 0.5f;
}

bool usable(float v) {
    return std::isfinite(v);
}

}  // namespace

std::string atlas_button_icon(std::string_view name) {
    std::string lower(name);
    for (auto& ch : lower) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    if (lower == "ls") return "btn_l3";
    if (lower == "rs") return "btn_r3";
    if (lower == "up" || lower == "down" || lower == "left" || lower == "right") return "btn_dpad_" + lower;
    return "btn_" + lower;
}

int pick_font(std::span<const AtlasFont> fonts, std::string_view face, float px) {
    if (fonts.empty()) return -1;
    bool has = false;
    for (const auto& f : fonts) has = has || f.face == face;
    if (!has) {
        face = "plain";
        has = false;
        for (const auto& f : fonts) has = has || f.face == face;
        if (!has) face = fonts.front().face;
    }
    int best = -1;
    int biggest = -1;
    for (std::size_t i = 0; i < fonts.size(); ++i) {
        const auto& f = fonts[i];
        if (f.face != face) continue;
        const auto size = static_cast<float>(f.size);
        if (size >= px * 0.95f && (best < 0 || f.size < fonts[static_cast<std::size_t>(best)].size)) {
            best = static_cast<int>(i);
        }
        if (biggest < 0 || f.size > fonts[static_cast<std::size_t>(biggest)].size) {
            biggest = static_cast<int>(i);
        }
    }
    return best >= 0 ? best : biggest;
}

float cap_scale(const AtlasFont& font, float cap_px) {
    const float cap = font.cap > 0 ? static_cast<float>(font.cap) : static_cast<float>(font.size) * 0.7f;
    if (!(cap > 0.0f) || !usable(cap_px)) return 0.0f;
    return cap_px / cap;
}

float text_width(const AtlasFont& font, std::string_view text, float scale, float tracking) {
    float w = 0.0f;
    for (const char ch : text) w += advance_of(font, ch);
    return w * scale + tracking * static_cast<float>(text.empty() ? 0 : text.size() - 1);
}

void layout_text(const AtlasFont& font, std::string_view text, float x, float cap_top_y, float scale, float tracking,
                 float atlas_w, float atlas_h, const Sprite& c, std::vector<Sprite>& out) {
    if (!(scale > 0.0f) || !(atlas_w > 0.0f) || !(atlas_h > 0.0f) || !usable(x) || !usable(cap_top_y)) return;
    const float top = cap_top_y - static_cast<float>(font.cap_top) * scale;
    float pen = x;
    for (const char ch : text) {
        const AtlasGlyph* g = glyph_for(font, ch);
        if (g == nullptr) {
            pen += static_cast<float>(font.size) * 0.5f * scale + tracking;
            continue;
        }
        if (ch != ' ' && g->w > 0 && g->h > 0) {
            Sprite s = c;
            s.x = pen + static_cast<float>(g->xoff) * scale;
            s.y = top;
            s.w = static_cast<float>(g->w) * scale;
            s.h = static_cast<float>(g->h) * scale;
            s.u1 = static_cast<float>(g->x) / atlas_w;
            s.v1 = static_cast<float>(g->y) / atlas_h;
            s.u2 = static_cast<float>(g->x + g->w) / atlas_w;
            s.v2 = static_cast<float>(g->y + g->h) / atlas_h;
            out.push_back(s);
        }
        pen += static_cast<float>(g->advance) * scale + tracking;
    }
}

std::vector<Sprite> prompt_sprites(const AtlasFont& font, const AtlasRect& button, const AtlasRect& button_a,
                                   float atlas_w, float atlas_h, const PromptRow& row, std::string_view word,
                                   float alpha) {
    std::vector<Sprite> out;
    if (!(row.px > 0.0f) || !(alpha > 0.0f) || button_a.h == 0 || button.w == 0 || button.h == 0 || !(atlas_w > 0.0f) ||
        !(atlas_h > 0.0f))
        return out;
    alpha = std::min(alpha, 1.0f);
    const float px = row.px;

    // The button, as tall as the game's circles; other buttons keep btn_a's scale.
    const float unit = kPromptCircle * px / static_cast<float>(button_a.h);
    const float bw = static_cast<float>(button.w) * unit;
    const float bh = static_cast<float>(button.h) * unit;
    Sprite b;
    b.x = row.right - bw;
    b.y = row.centre - bh * 0.5f;
    b.w = bw;
    b.h = bh;
    b.u1 = static_cast<float>(button.x) / atlas_w;
    b.v1 = static_cast<float>(button.y) / atlas_h;
    b.u2 = static_cast<float>(button.x + button.w) / atlas_w;
    b.v2 = static_cast<float>(button.y + button.h) / atlas_h;
    b.a = alpha;

    // The word: the game's capitals, the hints' letter spacing (1.3 at 17 px
    // capitals in the kit), right-aligned to the gap before the button, with
    // a 1.5 px dark outline (four diagonal copies, as the kit draws it).
    const float caps = kPromptCaps * px;
    const float scale = cap_scale(font, caps);
    const float tracking = caps * (1.3f / 17.0f);
    const float right = row.right - bw - kPromptGap * px;
    const float x = right - text_width(font, word, scale, tracking);
    const float cap_top = row.centre - caps * 0.5f;
    const float o = 1.5f * px;
    Sprite edge;
    edge.r = 2.0f / 255.0f;
    edge.g = 2.0f / 255.0f;
    edge.b = 4.0f / 255.0f;
    edge.a = alpha;
    for (const auto& [dx, dy] : {std::pair{-o, -o}, std::pair{o, -o}, std::pair{-o, o}, std::pair{o, o}})
        layout_text(font, word, x + dx, cap_top + dy, scale, tracking, atlas_w, atlas_h, edge, out);
    Sprite ink;
    ink.r = ink.g = ink.b = 249.0f / 255.0f;
    ink.a = alpha;
    layout_text(font, word, x, cap_top, scale, tracking, atlas_w, atlas_h, ink, out);
    out.push_back(b);
    return out;
}

}  // namespace mt
