#include "plugin/hud.hpp"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <mutex>
#include <string_view>
#include <vector>

#include "core/hud.hpp"
#include "core/hud_layout.hpp"
#include "core/telemetry_logic.hpp"
#include "plugin/host_log.hpp"
#include "plugin/input_gameinput.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_ui_bridge.hpp"
#include "plugin/vise_util.hpp"
#include "plugin/wgi_rumble_bridge.hpp"

namespace mt::plugin {
namespace {

constexpr auto kRelaxed = std::memory_order_relaxed;
constexpr float kPi = 3.14159265f;

vise_handle_t g_hud{};
vise_handle_t g_watch{};
const vise_host_api_v1* g_host = nullptr;

// The gauge's settings, live: set at install, then again whenever the ini is
// saved (the script tick watches it), read by the overlay thread.
struct Live {
    AtomicFloat size, x, y;
    std::atomic<bool> mph{false};
    void set(const Config& c) {
        size.store(c.hud_size);
        x.store(c.hud_x);
        y.store(c.hud_y);
        mph.store(c.speed_unit == SpeedUnit::Mph, kRelaxed);
    }
} g_live;

// The ini watch (script tick + synchronized Pause Menu saves).
std::wstring g_ini;
std::mutex g_ini_mu;
FILETIME g_ini_written{};
double g_since_check = 0;

// The gauge's font, Segoe UI Bold Italic from Windows, copied into VISE's
// scripts folder (VISE loads fonts only from there), rasterised at kFontPx and
// drawn scaled down. A file already there is kept, so a player may put another
// font in its place. Without it, ImGui's own small font, scaled up.
// Multi-tier native font rasterization (22 / 48 / 96 px) eliminates GPU bilinear
// downscale aliasing on small telemetry labels, pedal letters, and status pills.
constexpr float kFontTierPx[3] = {22.0f, 48.0f, 96.0f};
ViseUiBridge g_bridge{};
bool g_font_ready = false;       // the bridge is there and at least one font file is in place
bool g_font_staged[5]{};         // indexed by HudFontPreset (0..4)
bool g_font_asked[5][3]{};       // overlay thread only: [preset][tier]
std::uint32_t g_fonts[5][3]{};   // overlay thread only: [preset][tier]
AtomicFloat g_view_w, g_view_h;  // the screen, as the overlay last saw it
HANDLE g_nq_closing_event = nullptr;
std::uint64_t g_nq_probe_ms = 0;
bool g_prev_screen_hidden = false;  // overlay thread only

// True while NativeQuit is showing its saving/quitting black screen (shared named event
// `Local\AuroNativeQuitClosing_<pid>`). Returns false immediately if NativeQuit isn't present.
// `force_probe` bypasses the 500 ms backoff when `screen_hidden` transitions true -> false so a
// lazily created closing event is caught on frame 0 without a brief gauge flash.
bool native_quit_closing(std::uint64_t now_t, bool force_probe) {
    if (g_nq_closing_event == nullptr && (force_probe || g_nq_probe_ms == 0 || now_t >= g_nq_probe_ms)) {
        g_nq_probe_ms = now_t + 500;
        wchar_t name[64]{};
        std::swprintf(name, std::size(name), L"Local\\AuroNativeQuitClosing_%lu", GetCurrentProcessId());
        g_nq_closing_event = OpenEventW(SYNCHRONIZE, FALSE, name);
    }
    return g_nq_closing_event != nullptr && WaitForSingleObject(g_nq_closing_event, 0) == WAIT_OBJECT_0;
}

// What the needle and the speed show, eased toward the readings (overlay thread only).
float g_rpm_shown = std::numeric_limits<float>::quiet_NaN();
float g_speed_shown = std::numeric_limits<float>::quiet_NaN();
std::chrono::steady_clock::time_point g_last_frame{};

struct Rgba {
    float r, g, b, a;
    Rgba with(float alpha) const { return {r, g, b, alpha}; }
};
constexpr Rgba kWhite{0.96f, 0.96f, 0.96f, 1.0f};
constexpr Rgba kRed{0.95f, 0.16f, 0.18f, 1.0f};
constexpr Rgba kGreen{0.16f, 0.86f, 0.50f, 1.0f};
constexpr Rgba kYellow{1.0f, 0.80f, 0.16f, 1.0f};
constexpr Rgba kBlue{0.25f, 0.62f, 1.0f, 1.0f};
constexpr Rgba kPink{0.933f, 0.467f, 0.659f, 1.0f};
constexpr Rgba kCyan{0.25f, 0.82f, 0.96f, 1.0f};
constexpr Rgba kSportAmber{1.0f, 0.56f, 0.14f, 1.0f};
constexpr Rgba kBlack{0.0f, 0.0f, 0.0f, 1.0f};

Rgba rgba_from_rgb(HudRgb c, float a = 1.0f) noexcept {
    return {c.r, c.g, c.b, a};
}

struct HudStyle {
    HudTheme theme = HudTheme::Classic;
    Rgba accent = kPink;
    Rgba needle = kWhite;
    Rgba text = kWhite;
    HudFontPreset font = HudFontPreset::Classic;
    bool show_badges = true;
    HudBadgeStyle badge_style = HudBadgeStyle::Text;
    Rgba badge_color = kPink;
};

HudStyle hud_style_from_config(const Config& c) noexcept {
    HudStyle st{};
    st.theme = c.hud_theme;
    const auto acc_idx = static_cast<std::uint8_t>(c.hud_accent_color);
    st.accent = rgba_from_rgb(hud_color_rgb(acc_idx));
    st.needle = rgba_from_rgb(hud_color_rgb(static_cast<std::uint8_t>(c.hud_needle_color)));
    st.text = rgba_from_rgb(hud_color_rgb(static_cast<std::uint8_t>(c.hud_text_color)));
    st.font = c.hud_font;
    st.show_badges = c.hud_status_badges;
    st.badge_style = c.hud_badge_style;
    st.badge_color = rgba_from_rgb(hud_badge_rgb(static_cast<std::uint8_t>(c.hud_badge_color), acc_idx));
    return st;
}

HudStyle hud_style_from_shared(const SharedState& s) noexcept {
    HudStyle st{};
    st.theme = static_cast<HudTheme>(std::min<std::uint8_t>(s.live_hud_theme.load(kRelaxed), 9u));
    const std::uint8_t acc_idx = s.live_hud_accent_color.load(kRelaxed);
    st.accent = rgba_from_rgb(hud_color_rgb(acc_idx));
    st.needle = rgba_from_rgb(hud_color_rgb(s.live_hud_needle_color.load(kRelaxed)));
    st.text = rgba_from_rgb(hud_color_rgb(s.live_hud_text_color.load(kRelaxed)));
    st.font = static_cast<HudFontPreset>(std::min<std::uint8_t>(s.live_hud_font.load(kRelaxed), 4u));
    st.show_badges = s.live_hud_status_badges.load(kRelaxed);
    st.badge_style = static_cast<HudBadgeStyle>(std::min<std::uint8_t>(s.live_hud_badge_style.load(kRelaxed), 1u));
    st.badge_color = rgba_from_rgb(hud_badge_rgb(s.live_hud_badge_color.load(kRelaxed), acc_idx));
    return st;
}

struct FontPyramid {
    std::uint32_t id[3]{};
    float digit_h[3]{};
    float fallback_h = 0.0f;
};

std::uint32_t resolve_hud_font_tier(HudFontPreset preset, int tier) noexcept {
    if (!g_font_ready || g_bridge.load_font == nullptr || tier < 0 || tier >= 3) return 0u;
    std::size_t idx = static_cast<std::size_t>(preset);
    if (idx >= 5u || idx == 4u) idx = 0u;  // Custom shares gauge.ttf slot
    if (!g_font_staged[idx]) idx = 0u;
    if (!g_font_staged[idx]) return 0u;
    if (!g_font_asked[idx][tier]) {
        g_font_asked[idx][tier] = true;
        const std::string_view rel = hud_font_relative_path(static_cast<std::uint8_t>(idx));
        g_fonts[idx][tier] = g_bridge.load_font(g_bridge.ctx, rel.data(), kFontTierPx[tier]);
        if (g_fonts[idx][tier] == 0u) {
            MT_WARN("hud: VISE wouldn't load %.*s @ %.0fpx; using fallback font", static_cast<int>(rel.size()),
                    rel.data(), static_cast<double>(kFontTierPx[tier]));
        }
    }
    return g_fonts[idx][tier] != 0u ? g_fonts[idx][tier] : g_fonts[0][tier];
}

// Drawing in dial units: (0, 0) is the dial box's top-left, 1 is the dial's
// size, the dial's centre is (0.5, 0.5) (larp-gauge's coordinates).
struct Painter {
    const vise_draw_api_v1* d;
    float left, top, unit;
    FontPyramid fonts{};

    static float measure_digit_h(const vise_draw_api_v1* draw) {
        float w = 0.0f, h = 0.0f;
        draw->measure_text(draw->ctx, sv("0"), 1.0f, &w, &h);
        return (h > 0.0f && std::isfinite(h)) ? h : 0.0f;
    }

    static FontPyramid prepare_fonts(const vise_draw_api_v1* draw, HudFontPreset preset) {
        FontPyramid fp{};
        fp.fallback_h = measure_digit_h(draw);
        if (g_bridge.push_font == nullptr || g_bridge.pop_font == nullptr) return fp;
        for (int t = 0; t < 3; ++t) {
            const std::uint32_t fid = resolve_hud_font_tier(preset, t);
            if (fid != 0u && g_bridge.push_font(g_bridge.ctx, fid) != 0) {
                const float dh = measure_digit_h(draw);
                g_bridge.pop_font(g_bridge.ctx);
                if (dh > 0.0f) {
                    fp.id[t] = fid;
                    fp.digit_h[t] = dh;
                }
            }
        }
        return fp;
    }

    int pick_tier(float height_px) const noexcept {
        const int want = (height_px <= 26.0f) ? 0 : ((height_px <= 56.0f) ? 1 : 2);
        if (fonts.id[want] != 0u && fonts.digit_h[want] > 0.0f) return want;
        for (int t = 2; t >= 0; --t) {
            if (fonts.id[t] != 0u && fonts.digit_h[t] > 0.0f) return t;
        }
        return -1;
    }

    float x(float u) const { return left + u * unit; }
    float y(float v) const { return top + v * unit; }
    // A point at `radius` from the centre, `deg` clockwise from straight up.
    float px(float deg, float radius) const { return x(0.5f + std::sin(deg * kPi / 180.0f) * radius); }
    float py(float deg, float radius) const { return y(0.5f - std::cos(deg * kPi / 180.0f) * radius); }

    void line(float x1, float y1, float x2, float y2, Rgba c, float thickness) const {
        d->draw_line(d->ctx, x1, y1, x2, y2, c.r, c.g, c.b, c.a, thickness * unit);
    }
    void disc(float radius, Rgba c) const {
        const float r = radius * unit;
        d->draw_rect(d->ctx, x(0.5f) - r, y(0.5f) - r, 2 * r, 2 * r, c.r, c.g, c.b, c.a, r);
    }
    void ring(float radius, Rgba c, float thickness) const {
        if (d->draw_rect_outline == nullptr) return;
        const float r = radius * unit;
        d->draw_rect_outline(d->ctx, x(0.5f) - r, y(0.5f) - r, 2 * r, 2 * r, c.r, c.g, c.b, c.a, r, thickness * unit);
    }
    void line_px(float x1, float y1, float x2, float y2, Rgba c, float thickness_px) const {
        d->draw_line(d->ctx, x1, y1, x2, y2, c.r, c.g, c.b, c.a, thickness_px);
    }
    void draw_text_snapped(std::string_view s, float px_x, float px_y, float height_px, Rgba c, int hmode,
                           bool v_top) const {
        if (!(height_px > 0.0f) || s.empty()) return;
        const int tier = pick_tier(height_px);
        const bool pushed =
            (tier >= 0 && g_bridge.push_font != nullptr && g_bridge.push_font(g_bridge.ctx, fonts.id[tier]) != 0);
        const float h0 =
            pushed ? fonts.digit_h[tier] : (fonts.fallback_h > 0.0f ? fonts.fallback_h : measure_digit_h(d));
        if (h0 > 0.0f) {
            const float scale = height_px / h0;
            float w = 0.0f, h = 0.0f;
            d->measure_text(d->ctx, sv(s), scale, &w, &h);
            const float raw_x = (hmode < 0) ? px_x : ((hmode > 0) ? (px_x - w) : (px_x - w * 0.5f));
            const float raw_y = v_top ? px_y : (px_y - h * 0.5f);
            d->draw_text(d->ctx, std::round(raw_x), std::round(raw_y), sv(s), scale, c.r, c.g, c.b, c.a,
                         VISE_TEXT_ALIGN_LEFT);
        }
        if (pushed && g_bridge.pop_font != nullptr) g_bridge.pop_font(g_bridge.ctx);
    }
    // Text `height` pixels tall at explicit screen pixel coordinates `(tx_anchor, ty_anchor)`.
    void text_px(std::string_view s, float px_x, float px_y, float height_px, Rgba c, bool right_top = false,
                 bool left_top = false) const {
        const int hmode = left_top ? -1 : (right_top ? 1 : 0);
        draw_text_snapped(s, px_x, px_y, height_px, c, hmode, right_top || left_top);
    }
    void text_left_mid(std::string_view s, float px_left, float cy, float height_px, Rgba c) const {
        draw_text_snapped(s, px_left, cy, height_px, c, -1, false);
    }
    void text_right_mid(std::string_view s, float px_right, float cy, float height_px, Rgba c) const {
        draw_text_snapped(s, px_right, cy, height_px, c, 1, false);
    }
    float measure_w_px(std::string_view s, float height_px) const {
        if (!(height_px > 0.0f) || s.empty()) return 0.0f;
        const int tier = pick_tier(height_px);
        const bool pushed =
            (tier >= 0 && g_bridge.push_font != nullptr && g_bridge.push_font(g_bridge.ctx, fonts.id[tier]) != 0);
        const float h0 =
            pushed ? fonts.digit_h[tier] : (fonts.fallback_h > 0.0f ? fonts.fallback_h : measure_digit_h(d));
        float w = 0.0f, h = 0.0f;
        if (h0 > 0.0f) {
            d->measure_text(d->ctx, sv(s), height_px / h0, &w, &h);
        }
        if (pushed && g_bridge.pop_font != nullptr) g_bridge.pop_font(g_bridge.ctx);
        return w;
    }
    // Text `height` dial units tall (the font's line height), placed by its
    // centre, or by its right edge and top when `right_top` is set.
    void text(std::string_view s, float u, float v, float height, Rgba c, bool right_top = false) const {
        text_px(s, x(u), y(v), height * unit, c, right_top);
    }
};

struct DialSeg {
    float x1, y1, x2, y2;
    Rgba color;
    float thickness;
};

struct DialNumLabel {
    float px_x, px_y;
    Rgba color;
    char text[4];
    std::uint8_t len;
};

// Caches static dial arcs, tick lines, and thousand-label positions across frames
// so draw_dial avoids ~300+ trig calls every DX12 frame.
struct StaticDialCache {
    bool valid = false;
    float left = 0.0f, top = 0.0f, unit = 0.0f;
    int top_k = 0;
    float red_from = 0.0f;
    std::vector<DialSeg> segs;
    std::vector<DialNumLabel> labels;

    void ensure(const Painter& p, const DialScale& dial) {
        if (valid && left == p.left && top == p.top && unit == p.unit && top_k == dial.top_k &&
            red_from == dial.red_from) {
            return;
        }
        valid = true;
        left = p.left;
        top = p.top;
        unit = p.unit;
        top_k = dial.top_k;
        red_from = dial.red_from;
        segs.clear();
        labels.clear();

        constexpr float R = 0.47f;
        auto add_arc = [&](float radius, float from, float to, Rgba c, float thickness) {
            const float a0 = dial_angle_deg(from), a1 = dial_angle_deg(to);
            const float span_deg = std::fabs(a1 - a0);
            const int n = std::max(1, static_cast<int>(std::ceil(span_deg / 1.5f)));
            const float step_rad = (span_deg / static_cast<float>(n)) * (kPi / 180.0f);
            const float thick_px = thickness * p.unit;
            const float overhang_px = (n > 1) ? (0.5f * thick_px * std::tan(step_rad * 0.5f) + 0.75f) : 0.0f;
            for (int i = 0; i < n; ++i) {
                const float s0 = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(n);
                const float s1 = a0 + (a1 - a0) * static_cast<float>(i + 1) / static_cast<float>(n);
                float x1 = p.px(s0, radius);
                float y1 = p.py(s0, radius);
                float x2 = p.px(s1, radius);
                float y2 = p.py(s1, radius);
                if (overhang_px > 0.0f) {
                    const float dx = x2 - x1;
                    const float dy = y2 - y1;
                    const float len = std::hypot(dx, dy);
                    if (len > 1e-4f) {
                        const float ux = dx / len;
                        const float uy = dy / len;
                        if (i > 0) {
                            x1 -= ux * overhang_px;
                            y1 -= uy * overhang_px;
                        }
                        if (i + 1 < n) {
                            x2 += ux * overhang_px;
                            y2 += uy * overhang_px;
                        }
                    }
                }
                segs.push_back(DialSeg{x1, y1, x2, y2, c, thick_px});
            }
        };
        add_arc(R, 0.0f, 1.0f, Rgba{0.45f, 0.45f, 0.45f, 0.96f}, 0.005f);
        add_arc(R - 0.015f, dial.red_from, 1.0f, kRed.with(1.0f), 0.022f);

        const int ticks = dial.top_k * 5;
        for (int m = 0; m <= ticks; ++m) {
            const float share = static_cast<float>(m) / static_cast<float>(ticks);
            const bool major = m % 5 == 0;
            const float deg = dial_angle_deg(share);
            const float inner = major ? R - 0.065f : R - 0.028f;
            const Rgba c = (share >= dial.red_from ? kRed : kWhite).with(major ? 0.9f : 0.5f);
            segs.push_back(DialSeg{p.px(deg, inner), p.py(deg, inner), p.px(deg, R - 0.004f), p.py(deg, R - 0.004f), c,
                                   (major ? 0.009f : 0.0048f) * p.unit});
        }
        for (int k = 0; k <= dial.top_k; ++k) {
            const float share = static_cast<float>(k) / static_cast<float>(dial.top_k);
            const float deg = dial_angle_deg(share);
            DialNumLabel lbl{};
            lbl.px_x = p.px(deg, R - 0.115f);
            lbl.px_y = p.py(deg, R - 0.115f);
            lbl.color = (share >= dial.red_from ? kRed : kWhite).with(0.85f);
            const int n = std::snprintf(lbl.text, sizeof(lbl.text), "%d", k);
            if (n > 0) {
                lbl.len = static_cast<std::uint8_t>(std::min<int>(n, static_cast<int>(sizeof(lbl.text) - 1)));
                labels.push_back(lbl);
            }
        }
    }
};

StaticDialCache g_dial_cache;

// The dial, after larp-gauge's gauge.hlsl (sizes in dial units).
void draw_dial(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
               Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    constexpr float R = 0.47f;
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;

    p.disc(R + 0.01f, kBlack.with(0.26f));

    g_dial_cache.ensure(p, dial);
    for (const auto& seg : g_dial_cache.segs) {
        p.d->draw_line(p.d->ctx, seg.x1, seg.y1, seg.x2, seg.y2, seg.color.r, seg.color.g, seg.color.b, seg.color.a,
                       seg.thickness);
    }
    const float label_h_px = 0.075f * p.unit;
    for (const auto& lbl : g_dial_cache.labels) {
        p.text_px(std::string_view(lbl.text, lbl.len), lbl.px_x, lbl.px_y, label_h_px, lbl.color);
    }

    // The needle: a soft glow and a line thinning toward its tip.
    const float deg = dial_angle_deg(rpm / top_rpm);
    const float from = 0.085f, mid = (0.085f + R - 0.02f) * 0.5f, to = R - 0.02f;
    p.line(p.px(deg, from), p.py(deg, from), p.px(deg, to), p.py(deg, to), style.needle.with(0.24f), 0.027f);
    p.line(p.px(deg, from), p.py(deg, from), p.px(deg, mid), p.py(deg, mid), style.needle.with(0.97f), 0.012f);
    p.line(p.px(deg, mid), p.py(deg, mid), p.px(deg, to), p.py(deg, to), style.needle.with(0.97f), 0.007f);

    // The gear in a ring at the centre.
    p.disc(0.072f, kBlack.with(0.55f));
    p.ring(0.072f, ring_color.with(0.95f), 0.012f);
    p.text(gear, 0.5f, 0.5f, 0.10f, ring_color);

    // Left-aligned speedometer digits & unit from lay.speed.x so 1-digit, 2-digit, and 3-digit
    // speeds stay snug beside the RPM gauge without ever clipping left into the dial.
    if (show_speed) {
        const float spd_u = lay.unit * lay.s_speed;
        const float su_u = lay.unit * lay.s_speed_unit;
        char line[16];
        const int n = std::snprintf(line, sizeof(line), "%d", static_cast<int>(std::lround(speed)));
        if (n > 0) {
            const std::string_view s(line, static_cast<std::size_t>(n));
            p.text_px(s, lay.speed.x + 0.006f * spd_u, lay.speed.y + 0.008f * spd_u, 0.28f * spd_u, kBlack.with(0.45f),
                      false, true);
            p.text_px(s, lay.speed.x, lay.speed.y, 0.28f * spd_u, style.text, false, true);
        }
        p.text_px(units, lay.speed_unit.x, lay.speed_unit.y, 0.059f * su_u, style.accent.with(0.95f), false, true);
    }
}

Rgba blend_rgb_over(Rgba bg, Rgba fg, float out_alpha = 1.0f) noexcept {
    const float a = std::clamp(fg.a, 0.0f, 1.0f);
    return {bg.r * (1.0f - a) + fg.r * a, bg.g * (1.0f - a) + fg.g * a, bg.b * (1.0f - a) + fg.b * a, out_alpha};
}

// Smooth, gap-free circular arc tessellated at <= 1.5 deg per chord with exact miter overhang
// on interior joints so butt-capped DX12/ImGui lines seal completely at the outer rim with zero
// dark triangular wedge notches or dead-pixel smudges.
void draw_arc_live(const Painter& p, float radius, float from_share, float to_share, Rgba c, float thickness) {
    if (to_share <= from_share + 0.002f) return;
    const float a0 = dial_angle_deg(from_share);
    const float a1 = dial_angle_deg(to_share);
    const float span_deg = std::fabs(a1 - a0);
    const int n = std::max(1, static_cast<int>(std::ceil(span_deg / 1.5f)));
    const float step_rad = (span_deg / static_cast<float>(n)) * (kPi / 180.0f);
    const float thick_px = thickness * p.unit;
    const float overhang_px = (n > 1) ? (0.5f * thick_px * std::tan(step_rad * 0.5f) + 0.75f) : 0.0f;
    for (int i = 0; i < n; ++i) {
        const float s0 = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(n);
        const float s1 = a0 + (a1 - a0) * static_cast<float>(i + 1) / static_cast<float>(n);
        float x1 = p.px(s0, radius);
        float y1 = p.py(s0, radius);
        float x2 = p.px(s1, radius);
        float y2 = p.py(s1, radius);
        if (overhang_px > 0.0f) {
            const float dx = x2 - x1;
            const float dy = y2 - y1;
            const float len = std::hypot(dx, dy);
            if (len > 1e-4f) {
                const float ux = dx / len;
                const float uy = dy / len;
                if (i > 0) {
                    x1 -= ux * overhang_px;
                    y1 -= uy * overhang_px;
                }
                if (i + 1 < n) {
                    x2 += ux * overhang_px;
                    y2 += uy * overhang_px;
                }
            }
        }
        p.d->draw_line(p.d->ctx, x1, y1, x2, y2, c.r, c.g, c.b, c.a, thick_px);
    }
}

void draw_dial_modern(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                      Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    constexpr float R = 0.46f;
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.02f);
    constexpr Rgba kDiscBg{0.03f, 0.04f, 0.06f, 0.72f};

    // Frosted dark glass bezel + crisp outer accent ring
    p.disc(R + 0.03f, kDiscBg);
    p.ring(R + 0.028f, style.accent.with(0.32f), 0.007f);

    // Pre-blended opaque track & redzone so segment overlaps produce zero radial alpha banding
    draw_arc_live(p, R - 0.035f, 0.0f, dial.red_from, blend_rgb_over(kDiscBg, style.text.with(0.16f)), 0.046f);
    draw_arc_live(p, R - 0.035f, dial.red_from, 1.0f, blend_rgb_over(kDiscBg, kRed.with(0.30f)), 0.046f);

    // Active glowing RPM progress arc (opaque pre-blended halo + solid core)
    const float main_end = std::min(share, dial.red_from);
    if (main_end > 0.005f) {
        draw_arc_live(p, R - 0.035f, 0.0f, main_end, blend_rgb_over(kDiscBg, style.needle.with(0.24f)), 0.060f);
        draw_arc_live(p, R - 0.035f, 0.0f, main_end, style.needle.with(1.0f), 0.042f);
    }
    if (share > dial.red_from) {
        draw_arc_live(p, R - 0.035f, dial.red_from, share, blend_rgb_over(kDiscBg, kRed.with(0.30f)), 0.064f);
        draw_arc_live(p, R - 0.035f, dial.red_from, share, kRed.with(1.0f), 0.044f);
    }

    // Crisp major thousand ticks + numerals inside the arc
    const float label_h_px = 0.066f * p.unit;
    for (int k = 0; k <= dial.top_k; ++k) {
        const float ts = static_cast<float>(k) / static_cast<float>(dial.top_k);
        const float deg = dial_angle_deg(ts);
        const bool is_red = ts >= dial.red_from;
        const Rgba tc = is_red ? kRed.with(0.95f) : style.text.with(ts <= share ? 0.96f : 0.45f);
        p.line(p.px(deg, R - 0.082f), p.py(deg, R - 0.082f), p.px(deg, R - 0.060f), p.py(deg, R - 0.060f), tc, 0.008f);
        char nb[4]{};
        const int n = std::snprintf(nb, sizeof(nb), "%d", k);
        if (n > 0) {
            p.text_px(std::string_view(nb, static_cast<std::size_t>(n)), p.px(deg, R - 0.132f), p.py(deg, R - 0.132f),
                      label_h_px, tc);
        }
    }

    // Bold center gear badge
    p.disc(0.145f, Rgba{0.05f, 0.06f, 0.09f, 0.90f});
    p.ring(0.145f, ring_color.with(0.96f), 0.015f);
    p.text(gear, 0.5f, 0.5f, 0.175f, ring_color);

    // Sleek digital speedo + subtle accent underline (left-aligned snug beside the dial)
    if (show_speed) {
        const float spd_u = lay.unit * lay.s_speed;
        const float su_u = lay.unit * lay.s_speed_unit;
        char line[16]{};
        const int n = std::snprintf(line, sizeof(line), "%d", static_cast<int>(std::lround(speed)));
        if (n > 0) {
            const std::string_view s(line, static_cast<std::size_t>(n));
            p.text_px(s, lay.speed.x + 0.005f * spd_u, lay.speed.y + 0.006f * spd_u, 0.27f * spd_u, kBlack.with(0.50f),
                      false, true);
            p.text_px(s, lay.speed.x, lay.speed.y, 0.27f * spd_u, style.text, false, true);
        }
        p.d->draw_rect(p.d->ctx, lay.speed.x, lay.speed.y + lay.speed.h - 2.0f, lay.speed.w * 0.72f,
                       std::max(2.0f, 0.014f * spd_u), style.accent.r, style.accent.g, style.accent.b, 0.85f, 1.5f);
        p.text_px(units, lay.speed_unit.x, lay.speed_unit.y, 0.060f * su_u, style.accent.with(0.96f), false, true);
    }
}

void draw_speedo_standard(const Painter& p, const HudLayout& lay, float speed, std::string_view units, bool show_speed,
                          const HudStyle& style, bool accent_underline) {
    if (!show_speed) return;
    const float spd_u = lay.unit * lay.s_speed;
    const float su_u = lay.unit * lay.s_speed_unit;
    char line[16]{};
    const int n = std::snprintf(line, sizeof(line), "%d", static_cast<int>(std::lround(speed)));
    if (n > 0) {
        const std::string_view s(line, static_cast<std::size_t>(n));
        p.text_px(s, lay.speed.x + 0.005f * spd_u, lay.speed.y + 0.006f * spd_u, 0.27f * spd_u, kBlack.with(0.50f),
                  false, true);
        p.text_px(s, lay.speed.x, lay.speed.y, 0.27f * spd_u, style.text, false, true);
    }
    if (accent_underline) {
        p.d->draw_rect(p.d->ctx, lay.speed.x, lay.speed.y + lay.speed.h - 2.0f, lay.speed.w * 0.72f,
                       std::max(2.0f, 0.014f * spd_u), style.accent.r, style.accent.g, style.accent.b, 0.85f, 1.5f);
    }
    p.text_px(units, lay.speed_unit.x, lay.speed_unit.y, 0.060f * su_u, style.accent.with(0.96f), false, true);
}

void draw_dial_minimal(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                       Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.0f);
    const float cx = lay.core.x;
    const float cy = lay.core.y;
    const float cw = lay.core.w;
    const float ch = lay.core.h;

    p.d->draw_rect(p.d->ctx, cx, cy, cw, ch, 0.03f, 0.04f, 0.06f, 0.78f, 8.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx, cy, cw, ch, style.accent.r, style.accent.g, style.accent.b, 0.38f, 8.0f,
                               1.4f);
    }

    // Full-width sleek RPM bar along the top edge of the compact card
    const float bar_pad = ch * 0.14f;
    const float bar_x = cx + bar_pad;
    const float bar_y = cy + bar_pad;
    const float bar_w = cw - bar_pad * 2.0f;
    const float bar_h = std::max(4.0f, ch * 0.16f);
    p.d->draw_rect(p.d->ctx, bar_x, bar_y, bar_w, bar_h, style.text.r, style.text.g, style.text.b, 0.16f, 2.5f);
    const float red_x = bar_x + bar_w * dial.red_from;
    p.d->draw_rect(p.d->ctx, red_x, bar_y, bar_w * (1.0f - dial.red_from), bar_h, kRed.r, kRed.g, kRed.b, 0.30f, 2.5f);
    const Rgba fill_c = (share >= dial.red_from) ? kRed : style.needle;
    if (share > 0.005f) {
        p.d->draw_rect(p.d->ctx, bar_x, bar_y, bar_w * share, bar_h, fill_c.r, fill_c.g, fill_c.b, 0.96f, 2.5f);
    }

    // Left: gear pill badge; Right: compact digital RPM (Speedometer uses lay.speed so its size/pos work freely)
    const float body_y = bar_y + bar_h + ch * 0.10f;
    const float body_h = (cy + ch - bar_pad) - body_y;
    const float g_size = std::max(12.0f, body_h);
    p.d->draw_rect(p.d->ctx, bar_x, body_y, g_size * 1.15f, g_size, 0.06f, 0.08f, 0.11f, 0.92f, 5.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, bar_x, body_y, g_size * 1.15f, g_size, ring_color.r, ring_color.g,
                               ring_color.b, 0.95f, 5.0f, 1.8f);
    }
    p.text_px(gear, bar_x + g_size * 0.575f, body_y + g_size * 0.50f, g_size * 0.62f, ring_color);

    char rbuf[20]{};
    const int rn = std::snprintf(rbuf, sizeof(rbuf), "%d", std::max(0, static_cast<int>(std::lround(rpm))));
    const float right_edge = cx + cw - bar_pad;
    if (rn > 0) {
        p.text_px(std::string_view(rbuf, static_cast<std::size_t>(rn)), right_edge, body_y + body_h * 0.10f,
                  body_h * 0.56f, (share >= dial.red_from ? kRed : style.text).with(0.95f), true);
    }
    p.text_px("RPM", right_edge, body_y + body_h * 0.68f, body_h * 0.25f, style.accent.with(0.90f), true);
    draw_speedo_standard(p, lay, speed, units, show_speed, style, true);
}

void draw_dial_sport(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                     Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.0f);
    const float cx = lay.core.x;
    const float cy = lay.core.y;
    const float cw = lay.core.w;
    const float ch = lay.core.h;

    // Authentic GT3 / F1 steering wheel dash bezel (clean, zero duplicate RPM bars)
    p.d->draw_rect(p.d->ctx, cx, cy, cw, ch, 0.03f, 0.035f, 0.05f, 0.86f, 7.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx, cy, cw, ch, style.accent.r, style.accent.g, style.accent.b, 0.55f, 7.0f,
                               1.6f);
    }

    // 16-LED progressive top shift strip
    const float pad = cw * 0.06f;
    const float strip_y = cy + ch * 0.09f;
    const float strip_w = cw - pad * 2.0f;
    const float led_h = std::max(5.0f, ch * 0.13f);
    constexpr int kLeds = 16;
    const float led_gap = std::max(1.5f, strip_w * 0.014f);
    const float led_w = (strip_w - led_gap * (kLeds - 1)) / static_cast<float>(kLeds);
    for (int i = 0; i < kLeds; ++i) {
        const float frac = static_cast<float>(i + 1) / static_cast<float>(kLeds);
        const bool lit = share >= (frac - 0.04f);
        Rgba lc = (frac >= dial.red_from) ? kRed : (frac >= dial.red_from * 0.82f ? kSportAmber : style.needle);
        const float lx = cx + pad + static_cast<float>(i) * (led_w + led_gap);
        p.d->draw_rect(p.d->ctx, lx, strip_y, led_w, led_h, lc.r, lc.g, lc.b, lit ? 0.96f : 0.14f, 1.5f);
    }

    // Subtle divider under LED strip
    const float div_y = strip_y + led_h + ch * 0.055f;
    p.d->draw_rect(p.d->ctx, cx + pad, div_y, strip_w, 1.0f, style.text.r, style.text.g, style.text.b, 0.14f, 0.0f);

    // Center high-contrast Gear window
    const float box_y = div_y + ch * 0.06f;
    const float box_h = ch * 0.44f;
    const float box_w = cw * 0.46f;
    const float box_x = cx + (cw - box_w) * 0.5f;
    p.d->draw_rect(p.d->ctx, box_x, box_y, box_w, box_h, 0.06f, 0.07f, 0.10f, 0.95f, 5.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, box_x, box_y, box_w, box_h, ring_color.r, ring_color.g, ring_color.b, 0.96f,
                               5.0f, 2.0f);
    }
    p.text_px(gear, box_x + box_w * 0.5f, box_y + box_h * 0.5f, box_h * 0.74f, ring_color);

    // Bottom live numeric RPM readout
    char rbuf[24]{};
    const int rn = std::snprintf(rbuf, sizeof(rbuf), "%d RPM", std::max(0, static_cast<int>(std::lround(rpm))));
    if (rn > 0) {
        p.text_px(std::string_view(rbuf, static_cast<std::size_t>(rn)), cx + cw * 0.5f, cy + ch * 0.87f, ch * 0.15f,
                  (share >= dial.red_from ? kRed : style.text).with(0.94f));
    }
    draw_speedo_standard(p, lay, speed, units, show_speed, style, true);
}

void draw_dial_retro(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                     Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.0f);
    const float cx = lay.core.x;
    const float cy = lay.core.y;
    const float cw = lay.core.w;
    const float ch = lay.core.h;

    // 80s JDM / Synthwave double-framed digidash housing (strictly inside lay.core)
    p.d->draw_rect(p.d->ctx, cx, cy, cw, ch, 0.025f, 0.02f, 0.045f, 0.86f, 4.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx, cy, cw, ch, style.accent.r, style.accent.g, style.accent.b, 0.78f, 4.0f,
                               1.6f);
        p.d->draw_rect_outline(p.d->ctx, cx + 3.0f, cy + 3.0f, cw - 6.0f, ch - 6.0f, style.accent.r, style.accent.g,
                               style.accent.b, 0.25f, 3.0f, 1.0f);
    }

    // 20-bar rising staircase tachometer curve
    const float pad = cw * 0.065f;
    const float bar_area_w = cw - pad * 2.0f;
    const float bar_base_y = cy + ch * 0.56f;
    const float max_bar_h = ch * 0.44f;
    constexpr int kBars = 20;
    const float gap = std::max(1.5f, bar_area_w * 0.015f);
    const float bw = (bar_area_w - gap * (kBars - 1)) / static_cast<float>(kBars);
    for (int i = 0; i < kBars; ++i) {
        const float frac = static_cast<float>(i + 1) / static_cast<float>(kBars);
        const float curve = 0.24f + 0.76f * std::pow(frac, 0.72f);
        const float bh = max_bar_h * curve;
        const float bx = cx + pad + static_cast<float>(i) * (bw + gap);
        const float by = bar_base_y - bh;
        const bool is_red = frac >= dial.red_from;
        const bool lit = share >= (frac - 0.035f);
        const Rgba bc = is_red ? kRed : style.needle;
        p.d->draw_rect(p.d->ctx, bx, by, bw, bh, bc.r, bc.g, bc.b, lit ? 0.94f : 0.14f, 1.0f);
        if (lit) {
            p.d->draw_rect(p.d->ctx, bx, by, bw, std::max(2.0f, bh * 0.14f), kWhite.r, kWhite.g, kWhite.b, 0.65f, 0.5f);
        }
    }

    // Baseline divider + framed gear block on bottom-left + digital RPM on bottom-right
    p.d->draw_rect(p.d->ctx, cx + pad, bar_base_y + 2.0f, bar_area_w, 1.5f, style.accent.r, style.accent.g,
                   style.accent.b, 0.55f, 0.0f);
    const float low_y = bar_base_y + ch * 0.07f;
    const float low_h = ch * 0.30f;
    const float g_w = low_h * 1.25f;
    p.d->draw_rect(p.d->ctx, cx + pad, low_y, g_w, low_h, 0.05f, 0.04f, 0.08f, 0.92f, 3.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx + pad, low_y, g_w, low_h, ring_color.r, ring_color.g, ring_color.b, 0.95f,
                               3.0f, 1.6f);
    }
    p.text_px(gear, cx + pad + g_w * 0.5f, low_y + low_h * 0.5f, low_h * 0.68f, ring_color);

    char rbuf[24]{};
    const int rn = std::snprintf(rbuf, sizeof(rbuf), "%d", std::max(0, static_cast<int>(std::lround(rpm))));
    if (rn > 0) {
        p.text_px(std::string_view(rbuf, static_cast<std::size_t>(rn)), cx + cw - pad, low_y + low_h * 0.12f,
                  low_h * 0.54f, (share >= dial.red_from ? kRed : style.text).with(0.95f), true);
    }
    p.text_px("RPM", cx + cw - pad, low_y + low_h * 0.68f, low_h * 0.24f, style.accent.with(0.88f), true);
    draw_speedo_standard(p, lay, speed, units, show_speed, style, false);
}

void draw_dial_tach(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                    Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    constexpr float R = 0.47f;
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.03f);

    // Supercar dual-ring brushed bezel
    constexpr Rgba kDiscBg{0.02f, 0.025f, 0.035f, 0.86f};
    p.disc(R + 0.025f, kDiscBg);
    p.ring(R + 0.022f, style.accent.with(0.62f), 0.012f);
    p.ring(R - 0.012f, style.text.with(0.24f), 0.005f);

    // Subtle sweep trail behind the needle (pre-blended solid to avoid radial alpha banding) + bold redzone band
    if (share > 0.01f) {
        const float trail_end = std::min(share, dial.red_from);
        if (trail_end > 0.01f) {
            draw_arc_live(p, R - 0.048f, 0.0f, trail_end, blend_rgb_over(kDiscBg, style.needle.with(0.20f)), 0.052f);
        }
        if (share > dial.red_from) {
            draw_arc_live(p, R - 0.048f, dial.red_from, share, blend_rgb_over(kDiscBg, kRed.with(0.32f)), 0.056f);
        }
    }
    draw_arc_live(p, R - 0.022f, dial.red_from, 1.0f, kRed.with(1.0f), 0.024f);

    // Radial major + minor ticks & numerals
    const int ticks = dial.top_k * 4;
    for (int m = 0; m <= ticks; ++m) {
        const float ts = static_cast<float>(m) / static_cast<float>(ticks);
        const bool major = (m % 4 == 0);
        const float deg = dial_angle_deg(ts);
        const float inner = major ? R - 0.080f : R - 0.042f;
        const Rgba tc = (ts >= dial.red_from ? kRed : style.text).with(major ? 0.96f : 0.42f);
        p.line(p.px(deg, inner), p.py(deg, inner), p.px(deg, R - 0.016f), p.py(deg, R - 0.016f), tc,
               major ? 0.011f : 0.005f);
    }
    const float label_h_px = 0.068f * p.unit;
    for (int k = 0; k <= dial.top_k; ++k) {
        const float ts = static_cast<float>(k) / static_cast<float>(dial.top_k);
        const float deg = dial_angle_deg(ts);
        char nb[4]{};
        const int n = std::snprintf(nb, sizeof(nb), "%d", k);
        if (n > 0) {
            p.text_px(std::string_view(nb, static_cast<std::size_t>(n)), p.px(deg, R - 0.138f), p.py(deg, R - 0.138f),
                      label_h_px, (ts >= dial.red_from ? kRed : style.text).with(0.92f));
        }
    }

    // Tapered supercar needle with counterweight tail
    const float deg = dial_angle_deg(share);
    const float back_deg = deg + 180.0f;
    p.line(p.px(back_deg, 0.10f), p.py(back_deg, 0.10f), p.px(deg, R - 0.024f), p.py(deg, R - 0.024f),
           style.needle.with(0.24f), 0.032f);
    p.line(p.px(back_deg, 0.09f), p.py(back_deg, 0.09f), p.px(deg, R - 0.024f), p.py(deg, R - 0.024f),
           style.needle.with(0.98f), 0.013f);

    // Center hub + framed gear window + 6-o'clock digital RPM
    p.disc(0.118f, Rgba{0.04f, 0.045f, 0.06f, 0.96f});
    p.ring(0.118f, ring_color.with(0.96f), 0.014f);
    p.text(gear, 0.5f, 0.5f, 0.145f, ring_color);

    char rbuf[16]{};
    const int rn = std::snprintf(rbuf, sizeof(rbuf), "%d", std::max(0, static_cast<int>(std::lround(rpm))));
    if (rn > 0) {
        p.text_px(std::string_view(rbuf, static_cast<std::size_t>(rn)), p.x(0.5f), p.y(0.79f), 0.070f * p.unit,
                  style.accent.with(0.94f));
    }
    draw_speedo_standard(p, lay, speed, units, show_speed, style, true);
}

void draw_dial_cyber(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                     Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    constexpr float R = 0.46f;
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.02f);

    // Clean translucent HUD disc (no corner brackets) + subtle outer accent hairline
    constexpr Rgba kDiscBg{0.015f, 0.03f, 0.05f, 0.68f};
    p.disc(R + 0.015f, kDiscBg);
    p.ring(R + 0.014f, style.accent.with(0.28f), 0.005f);

    // 24 discrete glowing radial energy segments around the 255-degree sweep
    constexpr int kSegs = 24;
    constexpr float kGapFrac = 0.18f;
    for (int i = 0; i < kSegs; ++i) {
        const float s0 = (static_cast<float>(i) + kGapFrac) / static_cast<float>(kSegs);
        const float s1 = (static_cast<float>(i + 1) - kGapFrac) / static_cast<float>(kSegs);
        const float mid = (s0 + s1) * 0.5f;
        const bool is_red = mid >= dial.red_from;
        const bool lit = share >= (s0 - 0.015f);
        const Rgba sc = is_red ? kRed : style.needle;
        if (lit) {
            draw_arc_live(p, R - 0.042f, s0, s1, blend_rgb_over(kDiscBg, sc.with(0.26f)), 0.064f);
            draw_arc_live(p, R - 0.042f, s0, s1, sc.with(1.0f), 0.046f);
        } else {
            draw_arc_live(p, R - 0.042f, s0, s1, blend_rgb_over(kDiscBg, (is_red ? kRed : style.text).with(0.16f)),
                          0.042f);
        }
    }

    // Inner reticle ring + floating gear + live RPM telemetry
    p.ring(0.21f, style.accent.with(0.32f), 0.006f);
    p.ring(0.155f, ring_color.with(0.92f), 0.013f);
    p.text(gear, 0.5f, 0.49f, 0.185f, ring_color);
    char rbuf[20]{};
    const int rn = std::snprintf(rbuf, sizeof(rbuf), "%.1fk", static_cast<double>(std::max(0.0f, rpm) / 1000.0f));
    if (rn > 0) {
        p.text_px(std::string_view(rbuf, static_cast<std::size_t>(rn)), p.x(0.5f), p.y(0.76f), 0.072f * p.unit,
                  (share >= dial.red_from ? kRed : style.text).with(0.90f));
    }
    draw_speedo_standard(p, lay, speed, units, show_speed, style, true);
}

void draw_dial_horizon(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                       Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    constexpr float R = 0.46f;
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.02f);

    // Open street-racer sweeping ribbon (airy translucent disc + crisp opaque arc ribbon)
    constexpr Rgba kDiscBg{0.02f, 0.025f, 0.04f, 0.44f};
    p.disc(R + 0.01f, kDiscBg);
    draw_arc_live(p, R - 0.032f, 0.0f, dial.red_from, blend_rgb_over(kDiscBg, style.text.with(0.18f), 0.96f), 0.056f);
    draw_arc_live(p, R - 0.032f, dial.red_from, 1.0f, blend_rgb_over(kDiscBg, kRed.with(0.32f), 0.96f), 0.056f);

    const float main_end = std::min(share, dial.red_from);
    if (main_end > 0.005f) {
        draw_arc_live(p, R - 0.032f, 0.0f, main_end, blend_rgb_over(kDiscBg, style.needle.with(0.26f), 0.96f), 0.068f);
        draw_arc_live(p, R - 0.032f, 0.0f, main_end, style.needle.with(1.0f), 0.052f);
    }
    if (share > dial.red_from) {
        draw_arc_live(p, R - 0.032f, dial.red_from, share, blend_rgb_over(kDiscBg, kRed.with(0.32f), 0.96f), 0.072f);
        draw_arc_live(p, R - 0.032f, dial.red_from, share, kRed.with(1.0f), 0.054f);
    }

    // Crisp outer crest ticks + bright leading tip marker
    for (int k = 0; k <= dial.top_k; ++k) {
        const float ts = static_cast<float>(k) / static_cast<float>(dial.top_k);
        const float deg = dial_angle_deg(ts);
        const Rgba tc = (ts >= dial.red_from) ? kRed.with(0.92f) : style.text.with(0.55f);
        p.line(p.px(deg, R + 0.002f), p.py(deg, R + 0.002f), p.px(deg, R + 0.024f), p.py(deg, R + 0.024f), tc, 0.008f);
    }
    const float tip_deg = dial_angle_deg(share);
    p.line(p.px(tip_deg, R - 0.075f), p.py(tip_deg, R - 0.075f), p.px(tip_deg, R + 0.008f), p.py(tip_deg, R + 0.008f),
           kWhite.with(0.98f), 0.014f);

    // Bold floating gear pill in the center + compact RPM readout beneath
    p.text(gear, 0.5f, 0.47f, 0.27f, ring_color);
    char rbuf[20]{};
    const int rn = std::snprintf(rbuf, sizeof(rbuf), "%d", std::max(0, static_cast<int>(std::lround(rpm))));
    if (rn > 0) {
        p.text_px(std::string_view(rbuf, static_cast<std::size_t>(rn)), p.x(0.5f), p.y(0.73f), 0.076f * p.unit,
                  style.accent.with(0.92f));
    }
    draw_speedo_standard(p, lay, speed, units, show_speed, style, true);
}

void draw_dial_rally(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                     Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.0f);
    const float cx = lay.core.x;
    const float cy = lay.core.y;
    const float cw = lay.core.w;
    const float ch = lay.core.h;

    // WRC cockpit split cluster: dark slate housing + top accent header bar
    p.d->draw_rect(p.d->ctx, cx, cy, cw, ch, 0.03f, 0.035f, 0.045f, 0.88f, 5.0f);
    p.d->draw_rect(p.d->ctx, cx, cy, cw, std::max(2.5f, ch * 0.04f), style.accent.r, style.accent.g, style.accent.b,
                   0.92f, 2.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx, cy, cw, ch, style.text.r, style.text.g, style.text.b, 0.22f, 5.0f, 1.2f);
    }

    const float pad = cw * 0.055f;
    const float inner_y = cy + ch * 0.11f;
    const float inner_h = ch - ch * 0.18f;
    // Left: chunky high-visibility WRC gear block
    const float gw = cw * 0.34f;
    p.d->draw_rect(p.d->ctx, cx + pad, inner_y, gw, inner_h, 0.06f, 0.07f, 0.09f, 0.96f, 4.0f);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx + pad, inner_y, gw, inner_h, ring_color.r, ring_color.g, ring_color.b,
                               0.95f, 4.0f, 2.0f);
    }
    p.text_px(gear, cx + pad + gw * 0.5f, inner_y + inner_h * 0.50f, inner_h * 0.68f, ring_color);

    // Right: top 12-block horizontal RPM bar + bottom large numeric RPM
    const float rx = cx + pad + gw + cw * 0.05f;
    const float rw = (cx + cw - pad) - rx;
    const float bar_h = inner_h * 0.34f;
    constexpr int kBlocks = 12;
    const float gap = std::max(1.5f, rw * 0.02f);
    const float bw = (rw - gap * (kBlocks - 1)) / static_cast<float>(kBlocks);
    for (int i = 0; i < kBlocks; ++i) {
        const float frac = static_cast<float>(i + 1) / static_cast<float>(kBlocks);
        const bool lit = share >= (frac - 0.045f);
        const Rgba bc = (frac >= dial.red_from) ? kRed : style.needle;
        p.d->draw_rect(p.d->ctx, rx + static_cast<float>(i) * (bw + gap), inner_y, bw, bar_h, bc.r, bc.g, bc.b,
                       lit ? 0.96f : 0.15f, 1.5f);
    }
    char rbuf[24]{};
    const int rn = std::snprintf(rbuf, sizeof(rbuf), "%d", std::max(0, static_cast<int>(std::lround(rpm))));
    if (rn > 0) {
        p.text_px(std::string_view(rbuf, static_cast<std::size_t>(rn)), rx + rw, inner_y + bar_h + inner_h * 0.12f,
                  inner_h * 0.42f, (share >= dial.red_from ? kRed : style.text).with(0.96f), true);
    }
    p.text_px("RPM", rx + rw, inner_y + inner_h * 0.80f, inner_h * 0.20f, style.accent.with(0.90f), true);
    draw_speedo_standard(p, lay, speed, units, show_speed, style, true);
}

void draw_dial_ring(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                    Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    constexpr float R = 0.46f;
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;
    const float share = std::clamp(rpm / top_rpm, 0.0f, 1.02f);

    // Hypercar minimalist edge-lit halo (whisper-subtle glass shadow, razor-thin ring)
    constexpr Rgba kDiscBg{0.01f, 0.015f, 0.025f, 0.34f};
    p.disc(R, kDiscBg);
    draw_arc_live(p, R - 0.012f, 0.0f, 1.0f, blend_rgb_over(kDiscBg, style.text.with(0.18f), 0.96f), 0.014f);
    draw_arc_live(p, R - 0.012f, dial.red_from, 1.0f, blend_rgb_over(kDiscBg, kRed.with(0.38f), 0.96f), 0.016f);

    const float main_end = std::min(share, dial.red_from);
    if (main_end > 0.005f) {
        draw_arc_live(p, R - 0.012f, 0.0f, main_end, style.needle.with(1.0f), 0.017f);
    }
    if (share > dial.red_from) {
        draw_arc_live(p, R - 0.012f, dial.red_from, share, kRed.with(1.0f), 0.019f);
    }

    // Minimalist thousand pips inside the halo
    for (int k = 0; k <= dial.top_k; ++k) {
        const float ts = static_cast<float>(k) / static_cast<float>(dial.top_k);
        const float deg = dial_angle_deg(ts);
        const Rgba tc = (ts >= dial.red_from) ? kRed.with(0.85f) : style.text.with(ts <= share ? 0.90f : 0.30f);
        p.line(p.px(deg, R - 0.056f), p.py(deg, R - 0.056f), p.px(deg, R - 0.032f), p.py(deg, R - 0.032f), tc, 0.007f);
    }

    // Clean floating center gear numeral with zero extra rings
    p.text(gear, 0.5f, 0.49f, 0.28f, ring_color);
    draw_speedo_standard(p, lay, speed, units, show_speed, style, false);
}

void draw_dial_themed(const Painter& p, const HudLayout& lay, const DialScale& dial, float rpm, std::string_view gear,
                      Rgba ring_color, float speed, std::string_view units, bool show_speed, const HudStyle& style) {
    switch (style.theme) {
        case HudTheme::Modern:
            draw_dial_modern(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Minimal:
            draw_dial_minimal(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Sport:
            draw_dial_sport(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Retro:
            draw_dial_retro(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Tach:
            draw_dial_tach(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Cyber:
            draw_dial_cyber(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Horizon:
            draw_dial_horizon(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Rally:
            draw_dial_rally(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Ring:
            draw_dial_ring(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
        case HudTheme::Classic:
        default:
            draw_dial(p, lay, dial, rpm, gear, ring_color, speed, units, show_speed, style);
            break;
    }
}

void draw_gear_only(const Painter& p, const HudRect& r, std::string_view gear, Rgba ring_color) {
    const float radius = std::min(r.w, r.h) * 0.5f;
    if (!(radius > 1.0f)) return;
    const float cx = r.x + r.w * 0.5f;
    const float cy = r.y + r.h * 0.5f;
    const float ring_w = std::max(1.5f, radius * 0.145f);
    p.d->draw_rect(p.d->ctx, cx - radius, cy - radius, 2.0f * radius, 2.0f * radius, 0.0f, 0.0f, 0.0f, 0.55f, radius);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx - radius, cy - radius, 2.0f * radius, 2.0f * radius, ring_color.r,
                               ring_color.g, ring_color.b, 0.95f, radius, ring_w);
    }
    p.text_px(gear, cx, cy, radius * 1.36f, ring_color);
}

// Draws a subtle wireframe safe-zone guide showing where the in-game minimap sits so players
// positioning Full or Minimal (Gear-Only) HUD elements can see radar clearance immediately.
void draw_minimap_guide(const Painter& p, float vw, float vh, float alpha) {
    const HudRect mr = compute_minimap_guide_rect(vw, vh);
    if (!(mr.w > 12.0f && mr.h > 12.0f)) return;
    const float a = std::clamp(alpha, 0.0f, 1.0f);
    const float rad = std::min(10.0f, std::min(mr.w, mr.h) * 0.12f);
    p.d->draw_rect(p.d->ctx, mr.x, mr.y, mr.w, mr.h, 0.06f, 0.08f, 0.11f, 0.26f * a, rad);
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, mr.x, mr.y, mr.w, mr.h, 0.92f, 0.95f, 1.0f, 0.34f * a, rad, 1.3f);
    }
    const float cx = mr.x + mr.w * 0.5f;
    const float cy = mr.y + mr.h * 0.5f;
    const float lbl_h = std::clamp(mr.h * 0.11f, 11.0f, 20.0f);
    p.text_px("N", cx, mr.y + lbl_h * 0.85f, lbl_h * 0.82f, kWhite.with(0.46f * a));
    p.text_px("MINIMAP", cx, cy, lbl_h, kWhite.with(0.48f * a));
}

// ---- Crisp geometric vector icons (consistent stroke, zero allocations) -----
void draw_icon_turbo(const Painter& p, float cx, float cy, float sz, Rgba c) {
    const float r = sz * 0.36f;
    const float lw = std::max(1.15f, sz * 0.11f);
    const float hx = cx - r * 0.22f;
    const float hy = cy + r * 0.12f;
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, hx - r, hy - r, 2.0f * r, 2.0f * r, c.r, c.g, c.b, c.a, r, lw);
    }
    const float hub = r * 0.34f;
    p.d->draw_rect(p.d->ctx, hx - hub, hy - hub, 2.0f * hub, 2.0f * hub, c.r, c.g, c.b, c.a, hub);
    const float sp = r * 0.58f;
    p.line_px(hx - sp, hy - sp, hx + sp, hy + sp, c.with(c.a * 0.50f), lw * 0.78f);
    p.line_px(hx - sp, hy + sp, hx + sp, hy - sp, c.with(c.a * 0.50f), lw * 0.78f);
    const float pipe_y = hy - r;
    const float pipe_x1 = hx + r * 1.48f;
    p.line_px(hx, pipe_y, pipe_x1, pipe_y, c, lw);
    p.line_px(pipe_x1, pipe_y - lw * 1.15f, pipe_x1, pipe_y + lw * 1.15f, c, lw);
}

void draw_icon_fuel(const Painter& p, float cx, float cy, float sz, Rgba c) {
    const float lw = std::max(1.10f, sz * 0.10f);
    const float bw = sz * 0.50f;
    const float bh = sz * 0.78f;
    const float bx = cx - bw * 0.65f;
    const float by = cy - bh * 0.50f;
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, bx, by, bw, bh, c.r, c.g, c.b, c.a, 1.8f, lw);
    }
    p.d->draw_rect(p.d->ctx, bx + lw * 1.25f, by + lw * 1.35f, std::max(1.0f, bw - lw * 2.5f), bh * 0.32f, c.r, c.g,
                   c.b, c.a * 0.55f, 0.8f);
    p.line_px(bx - lw, by + bh, bx + bw + lw, by + bh, c, lw * 1.1f);
    const float hx0 = bx + bw;
    const float hy0 = by + bh * 0.44f;
    const float hx1 = hx0 + sz * 0.22f;
    const float hy1 = by + bh * 0.78f;
    const float hx2 = hx1 + sz * 0.04f;
    const float hy2 = by + bh * 0.22f;
    const float hx3 = hx0 + sz * 0.10f;
    const float hy3 = by + bh * 0.08f;
    p.line_px(hx0, hy0, hx1, hy1, c, lw * 0.92f);
    p.line_px(hx1, hy1, hx2, hy2, c, lw * 0.92f);
    p.line_px(hx2, hy2, hx3, hy3, c, lw * 1.05f);
}

void draw_icon_drift(const Painter& p, float cx, float cy, float sz, Rgba c) {
    const float lw = std::max(1.15f, sz * 0.10f);
    // Angled car chassis tilted ~28 deg nose-up-right + twin sweeping skid lines behind rear wheels.
    const float vx = cx + sz * 0.16f;
    const float vy = cy - sz * 0.08f;
    const float ca = 0.883f;  // cos(28 deg)
    const float sa = 0.469f;  // sin(28 deg)
    const float hl = sz * 0.28f;
    const float hw = sz * 0.14f;
    const float fl_x = vx + hl * ca - hw * sa, fl_y = vy - hl * sa - hw * ca;
    const float fr_x = vx + hl * ca + hw * sa, fr_y = vy - hl * sa + hw * ca;
    const float rl_x = vx - hl * ca - hw * sa, rl_y = vy + hl * sa - hw * ca;
    const float rr_x = vx - hl * ca + hw * sa, rr_y = vy + hl * sa + hw * ca;
    p.line_px(fl_x, fl_y, fr_x, fr_y, c, lw * 1.15f);
    p.line_px(fr_x, fr_y, rr_x, rr_y, c, lw);
    p.line_px(rr_x, rr_y, rl_x, rl_y, c, lw);
    p.line_px(rl_x, rl_y, fl_x, fl_y, c, lw);
    const Rgba skid = c.with(c.a * 0.56f);
    p.line_px(rl_x, rl_y, rl_x - sz * 0.22f, rl_y + sz * 0.08f, skid, lw * 0.88f);
    p.line_px(rl_x - sz * 0.22f, rl_y + sz * 0.08f, rl_x - sz * 0.42f, rl_y + sz * 0.22f, skid, lw * 0.80f);
    p.line_px(rr_x, rr_y, rr_x - sz * 0.20f, rr_y + sz * 0.10f, skid, lw * 0.88f);
    p.line_px(rr_x - sz * 0.20f, rr_y + sz * 0.10f, rr_x - sz * 0.38f, rr_y + sz * 0.24f, skid, lw * 0.80f);
}

void draw_icon_stopwatch(const Painter& p, float cx, float cy, float sz, Rgba c) {
    const float lw = std::max(1.15f, sz * 0.10f);
    const float r = sz * 0.36f;
    const float wy = cy + sz * 0.07f;
    if (p.d->draw_rect_outline != nullptr) {
        p.d->draw_rect_outline(p.d->ctx, cx - r, wy - r, 2.0f * r, 2.0f * r, c.r, c.g, c.b, c.a, r, lw);
    }
    const float top_y = wy - r - sz * 0.14f;
    p.line_px(cx, wy - r, cx, top_y, c, lw);
    p.line_px(cx - sz * 0.15f, top_y, cx + sz * 0.15f, top_y, c, lw);
    p.line_px(cx + r * 0.65f, wy - r * 0.65f, cx + r * 0.96f, wy - r * 0.96f, c, lw);
    p.line_px(cx, wy, cx + r * 0.56f, wy - r * 0.42f, c, lw * 1.05f);
}

// ---- Per-theme telemetry card chrome & bar geometry -------------------------
void draw_themed_card(const Painter& p, const HudRect& r, const WidgetThemeSpec& tok, Rgba semantic_tint,
                      float header_band_h = 0.0f) {
    const Rgba bg{tok.bg_r, tok.bg_g, tok.bg_b, tok.bg_a};
    const float rad = std::min(tok.radius, std::min(r.w, r.h) * 0.45f);

    // Always draw the card body with matching corner radius so zero square corners ever poke
    // outside a rounded outline (draw_rect_gradient has no rounding parameter).
    p.d->draw_rect(p.d->ctx, r.x, r.y, r.w, r.h, bg.r, bg.g, bg.b, bg.a, rad);

    if (tok.chrome == CardChrome::Frameless) {
        p.line_px(r.x + 2.0f, r.y + r.h - 1.0f, r.x + r.w - 2.0f, r.y + r.h - 1.0f, semantic_tint.with(0.62f), 1.4f);
        return;
    }

    if (tok.chrome == CardChrome::Glass) {
        if (!tok.gradient_horizontal && r.w > rad * 2.0f + 4.0f) {
            // Modern: uniform ultra-subtle frosted tint strictly inside the rounded body (no
            // mid-card horizontal shelf cutting across text/bars) + crisp top specular rim.
            p.d->draw_rect(p.d->ctx, r.x, r.y, r.w, r.h, semantic_tint.r, semantic_tint.g, semantic_tint.b, 0.03f, rad);
            p.line_px(r.x + rad, r.y + 1.1f, r.x + r.w - rad, r.y + 1.1f, kWhite.with(0.18f), 1.0f);
        } else if (r.w > rad * 2.0f + 4.0f) {
            // Horizon: airy open glass with crisp bottom semantic horizon glow strictly inside corners.
            p.line_px(r.x + rad, r.y + r.h - 1.1f, r.x + r.w - rad, r.y + r.h - 1.1f, semantic_tint.with(0.42f), 1.2f);
        }
    } else if (tok.chrome == CardChrome::HeaderBand && header_band_h > 5.0f && header_band_h < r.h * 0.65f) {
        p.d->draw_rect(p.d->ctx, r.x + 1.5f, r.y + 1.5f, std::max(0.0f, r.w - 3.0f), header_band_h - 1.5f,
                       semantic_tint.r, semantic_tint.g, semantic_tint.b, 0.16f, std::max(0.5f, rad - 1.5f));
        p.line_px(r.x + 1.5f, r.y + header_band_h, r.x + r.w - 1.5f, r.y + header_band_h, semantic_tint.with(0.32f),
                  1.0f);
    } else if (tok.chrome == CardChrome::TopStripe) {
        const float inset = std::max(2.0f, rad * 0.65f);
        if (r.w > inset * 2.0f + 2.0f) {
            p.d->draw_rect(p.d->ctx, r.x + inset, r.y + 1.0f, r.w - inset * 2.0f, 2.2f, semantic_tint.r,
                           semantic_tint.g, semantic_tint.b, 0.90f, 1.0f);
        }
    } else if (tok.chrome == CardChrome::Instrument) {
        if (r.w > rad * 2.0f + 2.0f) {
            p.line_px(r.x + rad, r.y + 1.2f, r.x + r.w - rad, r.y + 1.2f, kWhite.with(0.14f), 1.0f);
        }
    } else if (tok.chrome == CardChrome::CrtBezel && r.h > 18.0f) {
        for (float sy = r.y + 4.5f; sy < r.y + r.h - 3.5f; sy += 4.5f) {
            p.line_px(r.x + 3.0f, sy, r.x + r.w - 3.0f, sy, kWhite.with(0.045f), 0.9f);
        }
    }

    if (p.d->draw_rect_outline != nullptr && tok.border_alpha > 0.01f) {
        p.d->draw_rect_outline(p.d->ctx, r.x, r.y, r.w, r.h, semantic_tint.r, semantic_tint.g, semantic_tint.b,
                               tok.border_alpha, rad, tok.border_w);
        if (tok.chrome == CardChrome::CrtBezel && r.w > 10.0f && r.h > 10.0f) {
            p.d->draw_rect_outline(p.d->ctx, r.x + 2.5f, r.y + 2.5f, r.w - 5.0f, r.h - 5.0f, semantic_tint.r,
                                   semantic_tint.g, semantic_tint.b, 0.24f, std::max(1.0f, rad - 1.0f), 1.0f);
        }
    }

    if (tok.chrome == CardChrome::TechRails) {
        const float inset = std::max(rad + 2.0f, std::min(12.0f, r.w * 0.14f));
        if (r.w > inset * 2.0f + 2.0f) {
            p.line_px(r.x + inset, r.y, r.x + r.w - inset, r.y, semantic_tint.with(0.85f), 1.6f);
            p.line_px(r.x + inset, r.y + r.h, r.x + r.w - inset, r.y + r.h, semantic_tint.with(0.58f), 1.3f);
        }
    }
}

void draw_segmented_bar(const Painter& p, float x, float y, float w, float h, float frac, Rgba fill_c, int segs,
                        float gap_scale, float seg_round, bool highlight_tip) {
    const float gap = std::max(1.4f, w * gap_scale);
    const float sw = (w - gap * static_cast<float>(segs - 1)) / static_cast<float>(segs);
    int last_lit = -1;
    for (int i = 0; i < segs; ++i) {
        const float thresh = static_cast<float>(i + 1) / static_cast<float>(segs);
        if (frac >= (thresh - 0.045f)) last_lit = i;
    }
    for (int i = 0; i < segs; ++i) {
        const bool lit = (i <= last_lit);
        const bool tip = highlight_tip && lit && (i == last_lit);
        const Rgba c = tip ? kWhite.with(0.98f) : fill_c;
        p.d->draw_rect(p.d->ctx, x + static_cast<float>(i) * (sw + gap), y, sw, h, c.r, c.g, c.b, lit ? 0.95f : 0.14f,
                       seg_round);
    }
}

void draw_themed_bar(const Painter& p, float x, float y, float w, float h, float frac, Rgba fill_c,
                     const WidgetThemeSpec& tok) {
    const float f = std::clamp(frac, 0.0f, 1.0f);
    switch (tok.bar) {
        case BarStyle::Seg14:
            draw_segmented_bar(p, x, y, w, h, f, fill_c, 14, 0.015f, 1.0f, true);
            return;
        case BarStyle::Seg10Block:
            draw_segmented_bar(p, x, y, w, h * 1.15f, f, fill_c, 10, 0.022f, 0.6f, false);
            return;
        case BarStyle::Seg16Eq:
            draw_segmented_bar(p, x, y, w, h, f, fill_c, 16, 0.016f, 0.8f, true);
            return;
        case BarStyle::Seg8Rally:
            draw_segmented_bar(p, x, y, w, h * 1.25f, f, fill_c, 8, 0.026f, 1.2f, false);
            return;
        case BarStyle::Hairline: {
            const float hh = std::max(2.2f, h * 0.48f);
            const float hy = y + (h - hh) * 0.5f;
            p.d->draw_rect(p.d->ctx, x, hy, w, hh, 1.0f, 1.0f, 1.0f, 0.16f, hh * 0.5f);
            if (f > 0.005f) {
                p.d->draw_rect(p.d->ctx, x, hy, w * f, hh, fill_c.r, fill_c.g, fill_c.b, 0.96f, hh * 0.5f);
            }
            return;
        }
        case BarStyle::BeadSlider: {
            const float th = std::max(2.4f, h * 0.52f);
            const float ty = y + (h - th) * 0.5f;
            p.d->draw_rect(p.d->ctx, x, ty, w, th, 1.0f, 1.0f, 1.0f, 0.16f, th * 0.5f);
            if (f > 0.005f) {
                p.d->draw_rect(p.d->ctx, x, ty, w * f, th, fill_c.r, fill_c.g, fill_c.b, 0.88f, th * 0.5f);
            }
            const float br = std::max(3.2f, h * 0.68f);
            const float bx = x + std::clamp(w * f, br, std::max(br, w - br));
            const float by = y + h * 0.5f;
            p.d->draw_rect(p.d->ctx, bx - br, by - br, 2.0f * br, 2.0f * br, kWhite.r, kWhite.g, kWhite.b, 0.96f, br);
            if (p.d->draw_rect_outline != nullptr) {
                p.d->draw_rect_outline(p.d->ctx, bx - br, by - br, 2.0f * br, 2.0f * br, fill_c.r, fill_c.g, fill_c.b,
                                       0.95f, br, 1.4f);
            }
            return;
        }
        case BarStyle::SmoothTicked: {
            const float r = h * 0.48f;
            p.d->draw_rect(p.d->ctx, x, y, w, h, 1.0f, 1.0f, 1.0f, 0.13f, r);
            if (f > 0.005f) {
                const float fw = w * f;
                p.d->draw_rect(p.d->ctx, x, y, fw, h, fill_c.r, fill_c.g, fill_c.b, 0.92f, r);
                const float tip_w = std::min(3.0f, fw);
                p.d->draw_rect(p.d->ctx, x + fw - tip_w, y, tip_w, h, kWhite.r, kWhite.g, kWhite.b, 0.86f,
                               tip_w * 0.4f);
            }
            for (int k = 1; k <= 3; ++k) {
                const float tx = x + w * (0.25f * static_cast<float>(k));
                p.line_px(tx, y, tx, y + h, kBlack.with(0.45f), 1.0f);
            }
            return;
        }
        case BarStyle::Solid: {
            p.d->draw_rect(p.d->ctx, x, y, w, h, 1.0f, 1.0f, 1.0f, 0.14f, 1.2f);
            if (f > 0.005f) {
                p.d->draw_rect(p.d->ctx, x, y, w * f, h, fill_c.r, fill_c.g, fill_c.b, 0.95f, 1.2f);
            }
            return;
        }
        case BarStyle::Capsule:
        default: {
            p.d->draw_rect(p.d->ctx, x, y, w, h, 1.0f, 1.0f, 1.0f, 0.14f, h * 0.5f);
            if (f > 0.005f) {
                p.d->draw_rect(p.d->ctx, x, y, w * f, h, fill_c.r, fill_c.g, fill_c.b, 0.95f, h * 0.5f);
            }
            return;
        }
    }
}

struct WidgetSample {
    bool show_shift_light = false;
    bool launch_staged = false;
    bool launch_ready = false;
    bool show_pedals = false;
    float gas = 0.0f;
    float brake = 0.0f;
    float clutch = 0.0f;
    std::array<std::string_view, 10> badge_tags{};
    std::size_t badge_count = 0;

    void append_badge(std::string_view tag) {
        if (tag.empty() || badge_count >= badge_tags.size()) return;
        badge_tags[badge_count++] = tag;
    }
    bool show_boost = false;
    float boost_psi = 0.0f;
    bool show_fuel = false;
    float fuel_pct = 0.0f;
    float fuel_warn_pct = 15.0f;
    float shift_pre_rpm = 0.0f;
    float shift_start_rpm = 0.0f;
    float shift_opt_rpm = 0.0f;
    bool limiter_cutting = false;
    bool in_top_gear = false;
    std::uint64_t now_ms = 0;
    bool show_sensors = false;
    bool use_fahrenheit = false;
    PowerUnit power_unit = PowerUnit::Imperial;
    float coolant_c = std::numeric_limits<float>::quiet_NaN();
    float oil_c = std::numeric_limits<float>::quiet_NaN();
    float outside_c = std::numeric_limits<float>::quiet_NaN();
    float battery_v = std::numeric_limits<float>::quiet_NaN();
    float load_pct = 0.0f;
    float brake_temp_c = 0.0f;
    bool brake_hot = false;
    bool brake_fade = false;
    float engine_health_pct = -1.0f;
    float engine_torque_nm = 0.0f;
    float engine_hp = 0.0f;
    float wheel_slip_pct = 0.0f;
    bool show_drift = false;
    float drift_angle_deg = 0.0f;
    float drift_timer_sec = 0.0f;
    bool show_gforce = false;
    float g_lat = 0.0f;
    float g_lon = 0.0f;
    bool show_drag = false;
    bool drag_armed = false;
    bool drag_running = false;
    float drag_0_60 = 0.0f;
    float drag_0_100 = 0.0f;
    float drag_qmile = 0.0f;
    float drag_qmile_trap_ms = 0.0f;
    float drag_brake_m = 0.0f;
};

void draw_status_badges(const Painter& p, const HudRect& rect, const WidgetSample& w, const HudStyle& style) {
    if (!style.show_badges || w.badge_count == 0u || !(rect.h > 0.0f)) return;
    const float h_px = std::max(8.0f, rect.h * 0.68f);
    const float cy = rect.y + rect.h * 0.5f;
    if (style.badge_style == HudBadgeStyle::Text) {
        char line[128]{};
        std::size_t pos = 0;
        for (std::size_t i = 0; i < w.badge_count; ++i) {
            if (i > 0 && pos + 2u < sizeof(line)) {
                line[pos++] = ' ';
                line[pos++] = ' ';
            }
            const std::size_t avail = sizeof(line) - 1u - pos;
            const std::size_t n = std::min(w.badge_tags[i].size(), avail);
            if (n == 0u) break;
            std::memcpy(line + pos, w.badge_tags[i].data(), n);
            pos += n;
        }
        line[pos] = '\0';
        p.text_px(std::string_view(line, pos), rect.x + rect.w * 0.5f, cy, h_px, style.badge_color);
        return;
    }

    // Pills style: mathematically centered around rect center regardless of pill count.
    const WidgetThemeSpec tok = widget_theme_spec(style.theme);
    const float text_h = std::max(7.0f, rect.h * 0.54f);
    const float pad_x = text_h * 0.52f;
    const float gap = text_h * 0.36f;
    const float pill_h = rect.h * 0.90f;
    const float pill_y = cy - pill_h * 0.5f;
    float widths[10]{};
    float total_w = 0.0f;
    for (std::size_t i = 0; i < w.badge_count; ++i) {
        const float tw = p.measure_w_px(w.badge_tags[i], text_h);
        widths[i] = tw + pad_x * 2.0f;
        total_w += widths[i] + (i > 0 ? gap : 0.0f);
    }
    const float vw = std::max(640.0f, p.d->viewport_width);
    float cur_x = std::clamp(rect.x + (rect.w - total_w) * 0.5f, 8.0f, std::max(8.0f, vw - total_w - 8.0f));
    const float pr = std::min(tok.radius, pill_h * 0.48f);
    for (std::size_t i = 0; i < w.badge_count; ++i) {
        const float pw = widths[i];
        if (tok.chrome == CardChrome::Frameless) {
            p.d->draw_rect(p.d->ctx, cur_x, pill_y, pw, pill_h, tok.bg_r, tok.bg_g, tok.bg_b, 0.32f, 2.0f);
            p.line_px(cur_x + 2.0f, pill_y + pill_h - 1.0f, cur_x + pw - 2.0f, pill_y + pill_h - 1.0f,
                      style.badge_color.with(0.88f), 1.4f);
        } else {
            p.d->draw_rect(p.d->ctx, cur_x, pill_y, pw, pill_h, tok.bg_r, tok.bg_g, tok.bg_b, std::max(0.76f, tok.bg_a),
                           pr);
            if (p.d->draw_rect_outline != nullptr) {
                p.d->draw_rect_outline(p.d->ctx, cur_x, pill_y, pw, pill_h, style.badge_color.r, style.badge_color.g,
                                       style.badge_color.b, 0.86f, pr, 1.3f);
            }
        }
        p.text_px(w.badge_tags[i], cur_x + pw * 0.5f, cy, text_h, style.badge_color);
        cur_x += pw + gap;
    }
}

void draw_widget_shift_light(const Painter& p, const HudLayout& lay, const WidgetSample& w, float top_rpm, float rpm,
                             const WidgetThemeSpec& tok) {
    if (!w.show_shift_light || !(top_rpm > 100.0f)) return;
    const float sl_u = lay.unit * lay.s_shift_light;
    const ShiftLightState sl = evaluate_shift_light(rpm, top_rpm, w.shift_pre_rpm, w.shift_start_rpm, w.shift_opt_rpm,
                                                    w.limiter_cutting, w.now_ms, w.in_top_gear);
    if (tok.led != LedStyle::FramelessPip) {
        const HudRect backing{lay.shift_light.x - 4.0f, lay.shift_light.y - 3.0f, lay.shift_light.w + 8.0f,
                              lay.shift_light.h + 6.0f};
        draw_themed_card(p, backing, tok, sl.flashing && sl.flash_on ? kRed : kWhite);
    }
    constexpr int kLeds = 8;
    const float gap_px = (tok.led == LedStyle::MotorsportBar) ? (0.012f * sl_u) : (0.022f * sl_u);
    const float led_w = (lay.shift_light.w - gap_px * (kLeds - 1)) / static_cast<float>(kLeds);
    for (int i = 0; i < kLeds; ++i) {
        bool lit = false;
        Rgba c = (i < 4) ? kGreen : (i < 6 ? kYellow : kRed);
        if (w.launch_staged) {
            lit = w.launch_ready;
            c = w.launch_ready ? kPink : kYellow;
        } else if (sl.flashing) {
            lit = sl.flash_on;
            c = kRed;
        } else {
            lit = (i < sl.lit_count);
        }
        const float lx = lay.shift_light.x + static_cast<float>(i) * (led_w + gap_px);
        const float a = lit ? 0.98f : 0.14f;
        if (tok.led == LedStyle::RoundBulb) {
            const float d = std::min(led_w, lay.shift_light.h);
            const float ox = lx + (led_w - d) * 0.5f;
            const float oy = lay.shift_light.y + (lay.shift_light.h - d) * 0.5f;
            p.d->draw_rect(p.d->ctx, ox, oy, d, d, c.r, c.g, c.b, a, d * 0.5f);
            if (lit && p.d->draw_rect_outline != nullptr) {
                p.d->draw_rect_outline(p.d->ctx, ox, oy, d, d, kWhite.r, kWhite.g, kWhite.b, 0.55f, d * 0.5f, 1.0f);
            }
        } else {
            const float r = (tok.led == LedStyle::SquareLamp || tok.led == LedStyle::MotorsportBar) ? 1.0f : 2.5f;
            p.d->draw_rect(p.d->ctx, lx, lay.shift_light.y, led_w, lay.shift_light.h, c.r, c.g, c.b, a, r);
        }
    }
    if (w.launch_staged) {
        p.text_px(w.launch_ready ? "LAUNCH READY" : "STAGING", lay.shift_light.x + lay.shift_light.w * 0.5f,
                  lay.shift_light.y - 0.062f * sl_u, 0.055f * sl_u, w.launch_ready ? kPink : kYellow);
    }
}

void draw_widget_pedals(const Painter& p, const HudLayout& lay, const WidgetSample& w, const HudStyle& style,
                        const WidgetThemeSpec& tok) {
    if (!w.show_pedals) return;
    const HudRect& pr = lay.pedals;
    draw_themed_card(p, pr, tok, kWhite);
    const float pad_x = pr.w * 0.13f;
    const float pad_y = pr.h * 0.09f;
    const float lbl_h = pr.h * 0.15f;
    const float bar_h = std::max(8.0f, pr.h - pad_y * 2.0f - lbl_h);
    const float gap_x = pr.w * 0.08f;
    const float bw_px = (pr.w - pad_x * 2.0f - gap_x * 2.0f) / 3.0f;
    const float vals[3] = {std::clamp(w.clutch, 0.0f, 1.0f), std::clamp(w.brake, 0.0f, 1.0f),
                           std::clamp(w.gas, 0.0f, 1.0f)};
    const Rgba cols[3] = {kBlue, kRed, kGreen};
    static constexpr std::string_view kLbls[3] = {"C", "B", "G"};
    for (int i = 0; i < 3; ++i) {
        const float bx = pr.x + pad_x + static_cast<float>(i) * (bw_px + gap_x);
        if (tok.segmented_pedals) {
            constexpr int kBlocks = 8;
            const float bgap = std::max(1.5f, bar_h * 0.032f);
            const float bh = (bar_h - bgap * (kBlocks - 1)) / static_cast<float>(kBlocks);
            for (int b = 0; b < kBlocks; ++b) {
                const float thresh = static_cast<float>(b + 1) / static_cast<float>(kBlocks);
                const bool lit = vals[i] >= (thresh - 0.06f);
                const float by = pr.y + pad_y + bar_h - static_cast<float>(b + 1) * bh - static_cast<float>(b) * bgap;
                p.d->draw_rect(p.d->ctx, bx, by, bw_px, bh, cols[i].r, cols[i].g, cols[i].b, lit ? 0.95f : 0.14f, 1.0f);
            }
        } else {
            const float rad = (tok.bar == BarStyle::BeadSlider || tok.bar == BarStyle::Capsule) ? bw_px * 0.45f : 2.0f;
            p.d->draw_rect(p.d->ctx, bx, pr.y + pad_y, bw_px, bar_h, style.text.r, style.text.g, style.text.b, 0.12f,
                           rad);
            const float fh = bar_h * vals[i];
            if (fh > 0.5f) {
                p.d->draw_rect(p.d->ctx, bx, pr.y + pad_y + bar_h - fh, bw_px, fh, cols[i].r, cols[i].g, cols[i].b,
                               0.95f, rad);
            }
            if (tok.bar == BarStyle::SmoothTicked) {
                for (int t = 1; t <= 3; ++t) {
                    const float ty = pr.y + pad_y + bar_h * (0.25f * static_cast<float>(t));
                    p.line_px(bx, ty, bx + bw_px, ty, kBlack.with(0.38f), 1.0f);
                }
            }
        }
        p.text_px(kLbls[i], bx + bw_px * 0.5f, pr.y + pr.h - pad_y * 0.55f - lbl_h * 0.35f, lbl_h * 0.72f,
                  style.text.with(0.78f));
    }
}

void draw_widget_boost(const Painter& p, const HudLayout& lay, const WidgetSample& w, const HudStyle& style,
                       const WidgetThemeSpec& tok) {
    if (!w.show_boost) return;
    const HudRect& r = lay.boost;
    const float su = lay.ws * lay.s_boost * lay.unit;
    const float psi = w.boost_psi;
    const float frac = std::clamp((psi + 8.0f) / 30.0f, 0.0f, 1.0f);
    const Rgba val_c = psi > 0.5f ? kCyan : style.text.with(0.90f);
    draw_themed_card(p, r, tok, kCyan, r.h * 0.50f);
    const float pad = 0.058f * su;
    const float hdr_y = r.y + r.h * 0.32f;
    const float icon_sz = 0.068f * su;
    draw_icon_turbo(p, r.x + pad + icon_sz * 0.48f, hdr_y, icon_sz, kCyan.with(0.94f));
    p.text_left_mid("BOOST", r.x + pad + icon_sz * 1.18f, hdr_y, 0.050f * su, style.text.with(0.78f));
    char vbuf[24];
    std::snprintf(vbuf, sizeof(vbuf), "%+.1f PSI", static_cast<double>(psi));
    p.text_right_mid(vbuf, r.x + r.w - pad, hdr_y, 0.056f * su, val_c);
    draw_themed_bar(p, r.x + pad, r.y + r.h * 0.66f, r.w - 2.0f * pad, 0.032f * su, frac, kCyan, tok);
}

void draw_widget_fuel(const Painter& p, const HudLayout& lay, const WidgetSample& w, const HudStyle& style,
                      const WidgetThemeSpec& tok) {
    if (!w.show_fuel) return;
    const HudRect& r = lay.fuel;
    const float su = lay.ws * lay.s_fuel * lay.unit;
    const float pct = std::clamp(w.fuel_pct, 0.0f, 100.0f);
    const bool low = pct <= w.fuel_warn_pct;
    const Rgba fc = low ? kRed : kGreen;
    draw_themed_card(p, r, tok, fc, r.h * 0.50f);
    const float pad = 0.058f * su;
    const float hdr_y = r.y + r.h * 0.32f;
    const float icon_sz = 0.068f * su;
    draw_icon_fuel(p, r.x + pad + icon_sz * 0.48f, hdr_y, icon_sz, fc.with(0.94f));
    p.text_left_mid("FUEL", r.x + pad + icon_sz * 1.18f, hdr_y, 0.050f * su, style.text.with(0.78f));
    char vbuf[16];
    std::snprintf(vbuf, sizeof(vbuf), "%d%%", static_cast<int>(std::lround(pct)));
    p.text_right_mid(vbuf, r.x + r.w - pad, hdr_y, 0.058f * su, low ? kRed : style.text.with(0.96f));
    draw_themed_bar(p, r.x + pad, r.y + r.h * 0.66f, r.w - 2.0f * pad, 0.032f * su, pct * 0.01f, fc, tok);
}

void draw_widget_sensors(const Painter& p, const HudLayout& lay, const WidgetSample& w, const HudStyle& style,
                         const WidgetThemeSpec& tok) {
    if (!w.show_sensors) return;
    const HudRect& r = lay.sensors;
    const float su = lay.ws * lay.s_sensors * lay.unit;
    const bool use_f = w.use_fahrenheit;
    const char* tu = use_f ? "\xC2\xB0"
                             "F"
                           : "\xC2\xB0"
                             "C";
    auto conv_t = [use_f](float c) { return use_f ? (c * 9.0f / 5.0f + 32.0f) : c; };
    draw_themed_card(p, r, tok, kSportAmber, r.h * 0.27f);

    // Subtle hairline separator under Row 1 power/torque hero line for crisp visual hierarchy.
    const float pad = 0.055f * su;
    if (tok.chrome != CardChrome::HeaderBand) {
        p.line_px(r.x + pad, r.y + r.h * 0.28f, r.x + r.w - pad, r.y + r.h * 0.28f, kSportAmber.with(0.22f), 1.0f);
    }

    char l1[56];
    const int hp_i = static_cast<int>(std::lround(std::max(0.0f, w.engine_hp)));
    const int ld_i = static_cast<int>(std::lround(std::clamp(w.load_pct, 0.0f, 100.0f)));
    if (w.power_unit == PowerUnit::Metric) {
        const int nm_i = static_cast<int>(std::lround(std::max(0.0f, w.engine_torque_nm)));
        std::snprintf(l1, sizeof(l1), "%d BHP  %d Nm", hp_i, nm_i);
    } else {
        const int lbft_i = static_cast<int>(std::lround(std::max(0.0f, torque_nm_to_lbft(w.engine_torque_nm))));
        std::snprintf(l1, sizeof(l1), "%d HP  %d lb-ft", hp_i, lbft_i);
    }

    char clt_buf[24], brk_buf[24];
    const bool has_clt = std::isfinite(w.coolant_c);
    const bool has_brk = std::isfinite(w.brake_temp_c) && w.brake_temp_c > 1.0f;
    if (has_clt) {
        std::snprintf(clt_buf, sizeof(clt_buf), "CLT %.0f%s", static_cast<double>(conv_t(w.coolant_c)), tu);
    } else {
        std::snprintf(clt_buf, sizeof(clt_buf), "CLT --");
    }
    if (has_brk) {
        std::snprintf(brk_buf, sizeof(brk_buf), "BRK %.0f%s", static_cast<double>(conv_t(w.brake_temp_c)), tu);
    } else {
        std::snprintf(brk_buf, sizeof(brk_buf), "BRK --");
    }
    const Rgba clt_c = (has_clt && w.coolant_c >= 120.0f)
                           ? kRed
                           : ((has_clt && w.coolant_c > 105.0f) ? kSportAmber : style.text.with(0.92f));
    const Rgba brk_c = w.brake_fade ? kRed : (w.brake_hot ? kSportAmber : style.text.with(0.92f));

    char eng_buf[24], slp_buf[24];
    const bool has_eng = std::isfinite(w.engine_health_pct) && w.engine_health_pct >= 0.0f;
    const int slp_i = static_cast<int>(std::lround(std::clamp(w.wheel_slip_pct, 0.0f, 100.0f)));
    if (has_eng) {
        const int eng_i = static_cast<int>(std::lround(std::clamp(w.engine_health_pct, 0.0f, 100.0f)));
        std::snprintf(eng_buf, sizeof(eng_buf), "ENG %d%%", eng_i);
    } else {
        std::snprintf(eng_buf, sizeof(eng_buf), "ENG --");
    }
    std::snprintf(slp_buf, sizeof(slp_buf), "SLP %d%%", slp_i);
    const Rgba eng_c = (has_eng && w.engine_health_pct < 30.0f)
                           ? kRed
                           : ((has_eng && w.engine_health_pct < 60.0f) ? kSportAmber : style.text.with(0.90f));
    const Rgba slp_c = (slp_i >= 60) ? kRed : ((slp_i >= 25) ? kSportAmber : style.text.with(0.90f));

    char l4[64];
    if (std::isfinite(w.battery_v) && std::isfinite(w.outside_c)) {
        std::snprintf(l4, sizeof(l4), "LD %d%%  %.1fV  %.0f%s", ld_i, static_cast<double>(w.battery_v),
                      static_cast<double>(conv_t(w.outside_c)), tu);
    } else if (std::isfinite(w.battery_v)) {
        std::snprintf(l4, sizeof(l4), "LD %d%%  %.1fV", ld_i, static_cast<double>(w.battery_v));
    } else {
        std::snprintf(l4, sizeof(l4), "LD %d%%", ld_i);
    }

    const float fs = 0.047f * su;
    const float col_l = r.x + r.w * 0.27f;
    const float col_r = r.x + r.w * 0.73f;
    p.text_px(l1, r.x + r.w * 0.5f, r.y + r.h * 0.15f, fs * 1.08f, style.text.with(0.98f));
    p.text_px(clt_buf, col_l, r.y + r.h * 0.41f, fs, clt_c);
    p.text_px(brk_buf, col_r, r.y + r.h * 0.41f, fs, brk_c);
    p.text_px(eng_buf, col_l, r.y + r.h * 0.64f, fs, eng_c);
    p.text_px(slp_buf, col_r, r.y + r.h * 0.64f, fs, slp_c);
    p.text_px(l4, r.x + r.w * 0.5f, r.y + r.h * 0.87f, fs * 0.96f, kSportAmber.with(0.92f));
}

void draw_widget_drift(const Painter& p, const HudLayout& lay, const WidgetSample& w, const HudStyle& style,
                       const WidgetThemeSpec& tok) {
    if (!w.show_drift) return;
    const HudRect& r = lay.drift;
    const float su = lay.ws * lay.s_drift * lay.unit;
    const float ang = std::fabs(w.drift_angle_deg);
    const float dsec = w.drift_timer_sec;
    const bool sliding = ang >= 6.0f || dsec > 0.1f;
    const Rgba tint = sliding ? kPink : kWhite;
    draw_themed_card(p, r, tok, tint);
    const float pad = 0.058f * su;
    const float cy = r.y + r.h * 0.5f;
    const float icon_sz = 0.072f * su;
    draw_icon_drift(p, r.x + pad + icon_sz * 0.48f, cy, icon_sz, sliding ? kPink : style.text.with(0.74f));
    p.text_left_mid(sliding ? "DRIFT" : "SLIDE", r.x + pad + icon_sz * 1.18f, cy, 0.050f * su,
                    sliding ? kPink : style.text.with(0.78f));
    char vbuf[32];
    if (sliding) {
        std::snprintf(vbuf, sizeof(vbuf), "%.0f\xC2\xB0  %.1fs", static_cast<double>(ang), static_cast<double>(dsec));
    } else {
        std::snprintf(vbuf, sizeof(vbuf), "%.0f\xC2\xB0", static_cast<double>(ang));
    }
    p.text_right_mid(vbuf, r.x + r.w - pad, cy, 0.056f * su, sliding ? kPink : style.text.with(0.88f));
}

void draw_widget_gforce(const Painter& p, const HudLayout& lay, const WidgetSample& w, const HudStyle& style,
                        const WidgetThemeSpec& tok) {
    if (!w.show_gforce) return;
    const HudRect& r = lay.gforce;
    const float su = lay.ws * lay.s_gforce * lay.unit;
    const float gx = std::isfinite(w.g_lat) ? w.g_lat : 0.0f;
    const float gy = std::isfinite(w.g_lon) ? w.g_lon : 0.0f;
    const float rpx = 0.17f * su;
    const float cx = r.x + r.w * 0.5f;
    const float cy = r.y + rpx + 0.02f * su;
    const GForceDotOffset dot = compute_gforce_dot_offset(gx, gy, rpx * 0.88f);
    const float dot_r = 0.026f * su;

    if (tok.gforce == GForceStyle::SquareOscilloscope) {
        // Retro 80s CRT square oscilloscope grid + phosphor pip.
        p.d->draw_rect(p.d->ctx, cx - rpx, cy - rpx, 2.0f * rpx, 2.0f * rpx, tok.bg_r, tok.bg_g, tok.bg_b, tok.bg_a,
                       2.5f);
        if (p.d->draw_rect_outline != nullptr) {
            p.d->draw_rect_outline(p.d->ctx, cx - rpx, cy - rpx, 2.0f * rpx, 2.0f * rpx, kPink.r, kPink.g, kPink.b,
                                   0.58f, 2.5f, 1.4f);
            p.d->draw_rect_outline(p.d->ctx, cx - rpx + 2.5f, cy - rpx + 2.5f, 2.0f * rpx - 5.0f, 2.0f * rpx - 5.0f,
                                   kPink.r, kPink.g, kPink.b, 0.22f, 1.5f, 1.0f);
        }
        for (float f : {-0.5f, 0.0f, 0.5f}) {
            const float a = (f == 0.0f) ? 0.26f : 0.12f;
            p.line_px(cx - rpx + 2.0f, cy + f * rpx, cx + rpx - 2.0f, cy + f * rpx, kWhite.with(a), 1.0f);
            p.line_px(cx + f * rpx, cy - rpx + 2.0f, cx + f * rpx, cy + rpx - 2.0f, kWhite.with(a), 1.0f);
        }
        p.line_px(cx, cy, cx + dot.dx, cy + dot.dy, kPink.with(0.60f), 1.5f);
        p.d->draw_rect(p.d->ctx, cx + dot.dx - dot_r, cy + dot.dy - dot_r, 2.0f * dot_r, 2.0f * dot_r, kPink.r, kPink.g,
                       kPink.b, 0.98f, 1.2f);
    } else {
        const float bg_a = (tok.gforce == GForceStyle::FloatingRing) ? (tok.bg_a * 0.45f) : tok.bg_a;
        if (bg_a > 0.02f) {
            p.d->draw_rect(p.d->ctx, cx - rpx, cy - rpx, 2.0f * rpx, 2.0f * rpx, tok.bg_r, tok.bg_g, tok.bg_b, bg_a,
                           rpx);
        }
        if (p.d->draw_rect_outline != nullptr) {
            const float out_a = (tok.gforce == GForceStyle::RallyCompass) ? 0.58f : 0.38f;
            p.d->draw_rect_outline(p.d->ctx, cx - rpx, cy - rpx, 2.0f * rpx, 2.0f * rpx, kWhite.r, kWhite.g, kWhite.b,
                                   out_a, rpx, tok.gforce == GForceStyle::RallyCompass ? 1.6f : 1.2f);
            if (tok.gforce != GForceStyle::FloatingRing) {
                p.d->draw_rect_outline(p.d->ctx, cx - rpx * 0.5f, cy - rpx * 0.5f, rpx, rpx, kWhite.r, kWhite.g,
                                       kWhite.b, 0.22f, rpx * 0.5f, 1.0f);
            }
        }
        p.line_px(cx - rpx, cy, cx + rpx, cy, kWhite.with(0.18f), 1.0f);
        p.line_px(cx, cy - rpx, cx, cy + rpx, kWhite.with(0.18f), 1.0f);

        if (tok.gforce == GForceStyle::MotorsportScope) {
            constexpr float kDiag = 0.70710678f;
            const float r0 = rpx * 0.80f;
            const float r1 = rpx * 0.98f;
            for (int sx : {-1, 1}) {
                for (int sy : {-1, 1}) {
                    const float fx = static_cast<float>(sx) * kDiag;
                    const float fy = static_cast<float>(sy) * kDiag;
                    p.line_px(cx + fx * r0, cy + fy * r0, cx + fx * r1, cy + fy * r1, kPink.with(0.55f), 1.3f);
                }
            }
        } else if (tok.gforce == GForceStyle::RallyCompass) {
            const float r0 = rpx * 0.76f;
            p.line_px(cx, cy - rpx, cx, cy - r0, kWhite.with(0.75f), 1.8f);
            p.line_px(cx, cy + r0, cx, cy + rpx, kWhite.with(0.75f), 1.8f);
            p.line_px(cx - rpx, cy, cx - r0, cy, kWhite.with(0.75f), 1.8f);
            p.line_px(cx + r0, cy, cx + rpx, cy, kWhite.with(0.75f), 1.8f);
        } else if (tok.gforce == GForceStyle::AnalogRing && p.d->draw_rect_outline != nullptr) {
            const float cr = rpx * 0.14f;
            p.d->draw_rect_outline(p.d->ctx, cx - cr, cy - cr, 2.0f * cr, 2.0f * cr, kWhite.r, kWhite.g, kWhite.b,
                                   0.34f, cr, 1.0f);
        }
        if (tok.gforce != GForceStyle::AnalogRing) {
            p.line_px(cx, cy, cx + dot.dx, cy + dot.dy, kPink.with(0.58f), 1.5f);
        }
        p.d->draw_rect(p.d->ctx, cx + dot.dx - dot_r, cy + dot.dy - dot_r, 2.0f * dot_r, 2.0f * dot_r, kPink.r, kPink.g,
                       kPink.b, 0.98f, dot_r);
    }
    char gbuf[24];
    std::snprintf(gbuf, sizeof(gbuf), "%.2f G", static_cast<double>(std::hypot(gx, gy)));
    p.text_px(gbuf, cx, cy + rpx + 0.055f * su, 0.055f * su, style.text.with(0.94f));
}

void draw_widget_drag(const Painter& p, const HudLayout& lay, const WidgetSample& w, SpeedUnit unit,
                      const HudStyle& style, const WidgetThemeSpec& tok) {
    if (!w.show_drag) return;
    const HudRect& r = lay.drag;
    const float su = lay.ws * lay.s_drag * lay.unit;
    const Rgba hdr_c = w.drag_armed ? kGreen : (w.drag_running ? kSportAmber : kPink);
    draw_themed_card(p, r, tok, hdr_c, r.h * 0.36f);
    char r1[48], r2[48], r3[48];
    if (w.drag_armed) {
        std::snprintf(r1, sizeof(r1), "DRAG: ARMED");
    } else if (w.drag_running) {
        std::snprintf(r1, sizeof(r1), "DRAG: RUNNING");
    } else {
        std::snprintf(r1, sizeof(r1), "0-60: %.2fs", static_cast<double>(w.drag_0_60));
    }
    std::snprintf(r2, sizeof(r2), "0-100: %.2fs  1/4: %.2fs", static_cast<double>(w.drag_0_100),
                  static_cast<double>(w.drag_qmile));
    const float trap = speed_in(unit, w.drag_qmile_trap_ms);
    if (w.drag_brake_m > 0.5f) {
        std::snprintf(r3, sizeof(r3), "60-0: %.1fm", static_cast<double>(w.drag_brake_m));
    } else if (trap > 1.0f) {
        std::snprintf(r3, sizeof(r3), "TRAP: %.0f %.*s", static_cast<double>(trap),
                      static_cast<int>(speed_unit_name(unit).size()), speed_unit_name(unit).data());
    } else {
        std::snprintf(r3, sizeof(r3), "STOP TO ARM");
    }
    const float hdr_y = r.y + r.h * 0.21f;
    const float hdr_h = 0.056f * su;
    const float icon_sz = 0.064f * su;
    const float tw = p.measure_w_px(r1, hdr_h);
    const float group_w = icon_sz + 5.0f + tw;
    const float gx = r.x + (r.w - group_w) * 0.5f;
    draw_icon_stopwatch(p, gx + icon_sz * 0.45f, hdr_y, icon_sz, hdr_c);
    p.text_left_mid(r1, gx + icon_sz + 5.0f, hdr_y, hdr_h, hdr_c);
    if (tok.chrome != CardChrome::HeaderBand) {
        const float pad = 0.055f * su;
        p.line_px(r.x + pad, r.y + r.h * 0.36f, r.x + r.w - pad, r.y + r.h * 0.36f, hdr_c.with(0.22f), 1.0f);
    }
    p.text_px(r2, r.x + r.w * 0.5f, r.y + r.h * 0.54f, 0.053f * su, style.text.with(0.94f));
    p.text_px(r3, r.x + r.w * 0.5f, r.y + r.h * 0.81f, 0.052f * su, style.text.with(0.76f));
}

void draw_telemetry_widgets(const Painter& p, const HudLayout& lay, const WidgetSample& w, float top_rpm, float rpm,
                            SpeedUnit unit, const HudStyle& style) {
    const WidgetThemeSpec tok = widget_theme_spec(style.theme);
    draw_widget_shift_light(p, lay, w, top_rpm, rpm, tok);
    draw_widget_pedals(p, lay, w, style, tok);
    draw_status_badges(p, lay.badges, w, style);
    draw_widget_boost(p, lay, w, style, tok);
    draw_widget_fuel(p, lay, w, style, tok);
    draw_widget_sensors(p, lay, w, style, tok);
    draw_widget_drift(p, lay, w, style, tok);
    draw_widget_gforce(p, lay, w, style, tok);
    draw_widget_drag(p, lay, w, unit, style, tok);
}

void VISE_CALL draw(void* /*user*/, const vise_draw_api_v1* d) {
    constexpr std::size_t kHudDrawNeeded =
        offsetof(vise_draw_api_v1, measure_text) + sizeof(vise_draw_api_v1::measure_text);
    if (d == nullptr || d->size < kHudDrawNeeded || d->draw_rect == nullptr || d->draw_line == nullptr ||
        d->draw_text == nullptr || d->measure_text == nullptr)
        return;
    const float vw = d->viewport_width, vh = d->viewport_height;
    if (!(vw > 0.0f && vh > 0.0f && std::isfinite(vw) && std::isfinite(vh))) return;
    g_view_w.store(vw);
    g_view_h.store(vh);
    const SharedState& s = shared();
    const std::uint64_t frame_now = now_ms();
    const bool pause_or_unfocused = s.pause_menu_open.load(kRelaxed) || s.is_paused(frame_now) ||
                                    host_is_menu_open(g_host) || !game_input_focus_allowed();
    if (wgi_rumble_bridge_watchdog(frame_now, pause_or_unfocused) || pause_or_unfocused) {
        gameinput_rumble_bridge_silence();
    }
    if (!s.live_hud.load(kRelaxed)) return;

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - g_last_frame).count();
    g_last_frame = now;

    const std::uint64_t now_t = now_ms();
    const bool screen_hidden = s.screen_hidden.load(kRelaxed);
    const bool screen_unhid = g_prev_screen_hidden && !screen_hidden;
    g_prev_screen_hidden = screen_hidden;
    const bool hidden =
        screen_hidden || s.in_shop_or_cutscene.load(kRelaxed) || native_quit_closing(now_t, screen_unhid);

    const GaugeMode mode = s.current_gauge_mode();
    // Require confirmed InVehicle::Yes so the gauge never appears at startup, on title screens,
    // or on foot. Respect Passenger Mode (hide in passenger seat unless enabled). Hide promptly when paused.
    const bool in_car_confirmed = s.vehicle() == InVehicle::Yes;
    const bool passenger_ok = s.is_driver.load(kRelaxed) || s.live_hud_passenger_mode.load(kRelaxed);
    const bool probe_fresh = s.hud_probe_fresh(now_t);
    const bool show = in_car_confirmed && passenger_ok && probe_fresh && !hidden && mode != GaugeMode::Off;
    if (!show) {
        g_rpm_shown = g_speed_shown = std::numeric_limits<float>::quiet_NaN();
        // Compact cruise pill for opt-in Plane Throttle Hold (car gauge stays hidden on planes).
        if (probe_fresh && !hidden && s.in_plane.load(kRelaxed) && s.plane_hold_active.load(kRelaxed) &&
            d->draw_rect != nullptr && d->draw_text != nullptr && d->measure_text != nullptr) {
            const float pct = std::clamp(s.plane_hold_level.load(), 0.0f, 1.0f) * 100.0f;
            char pill[32]{};
            const int n = std::snprintf(pill, sizeof(pill), "THROTTLE HOLD %d%%", static_cast<int>(std::lround(pct)));
            if (n > 0) {
                const float h0 = Painter::measure_digit_h(d);
                if (h0 > 0.0f) {
                    const float scale = std::clamp(vh / 1080.0f, 0.65f, 2.5f);
                    const float text_scale = (18.0f * scale) / h0;
                    float tw = 0.0f, th = 0.0f;
                    const auto label = std::string_view(pill, static_cast<std::size_t>(n));
                    d->measure_text(d->ctx, sv(label), text_scale, &tw, &th);
                    const float pad_x = 12.0f * scale;
                    const float pad_y = 6.0f * scale;
                    const float pw = tw + pad_x * 2.0f;
                    const float ph = th + pad_y * 2.0f;
                    const float px = std::clamp(g_live.x.load() * 0.01f * vw, 10.0f, std::max(10.0f, vw - pw - 10.0f));
                    const float py =
                        std::clamp(g_live.y.load() * 0.01f * vh - ph, 10.0f, std::max(10.0f, vh - ph - 10.0f));
                    d->draw_rect(d->ctx, px, py, pw, ph, 0.06f, 0.08f, 0.11f, 0.82f, 6.0f * scale);
                    if (d->draw_rect_outline != nullptr) {
                        d->draw_rect_outline(d->ctx, px, py, pw, ph, kCyan.r, kCyan.g, kCyan.b, 0.85f, 6.0f * scale,
                                             1.5f * scale);
                    }
                    d->draw_text(d->ctx, px + pad_x, py + pad_y, sv(label), text_scale, kCyan.r, kCyan.g, kCyan.b,
                                 0.98f, VISE_TEXT_ALIGN_LEFT);
                }
            }
        }
        return;
    }

    const float top_rpm = s.top_rpm.load();
    // Wait until the vehicle's real top_rpm has been reported by gearbox_hook before drawing
    // the dial so entering a parked car never flashes the 7k fallback before jumping to 10k.
    if (top_rpm <= 100.0f) return;
    const DialScale dial = dial_scale(top_rpm);
    g_rpm_shown = ease_toward(g_rpm_shown, s.rpm.load(), dt, 18.0f);
    const SpeedUnit unit_of_speed = g_live.mph.load(kRelaxed) ? SpeedUnit::Mph : SpeedUnit::Kmh;
    float speed = speed_in(unit_of_speed, s.road_speed.load());
    if (!std::isfinite(speed) || speed < 0.0f) speed = 0.0f;
    g_speed_shown = ease_toward(g_speed_shown, speed, dt, 10.0f);

    const DriveMode dmode = s.input_ready.load(kRelaxed) ? s.current_drive_mode() : DriveMode::Stock;
    const bool manual = (dmode == DriveMode::Manual);
    const bool real_auto = (dmode == DriveMode::RealAuto);
    const std::int32_t raw_g = s.gear.load(kRelaxed);
    const std::int32_t display_gear =
        resolve_display_gear(dmode, s.driving(now_t), s.parked.load(kRelaxed), s.in_reverse.load(kRelaxed),
                             s.neutral_gear.load(kRelaxed), raw_g);
    const bool ra_sport = real_auto && s.sport_active.load(kRelaxed);
    Rgba ring = kWhite;
    if (real_auto) {
        if (s.parked.load(kRelaxed)) {
            ring = kRed;
        } else if (s.neutral_gear.load(kRelaxed)) {
            ring = kYellow;
        } else {
            ring = ra_sport ? kSportAmber : kCyan;
        }
    } else if (manual) {
        if (s.parked.load(kRelaxed) || s.stalled.load(kRelaxed)) {
            ring = kRed;
        } else if (s.clutch.load(kRelaxed) || s.neutral_gear.load(kRelaxed)) {
            ring = kYellow;
        } else {
            ring = kGreen;
        }
    }
    char gear_buf[16]{};
    std::string_view gear_sv = gear_label(display_gear);
    if (real_auto && display_gear > 0) {
        const char prefix = ra_sport ? 'S' : 'D';
        const int gn = std::snprintf(gear_buf, sizeof(gear_buf), "%c%d", prefix, static_cast<int>(display_gear));
        if (gn > 0) gear_sv = std::string_view(gear_buf, static_cast<std::size_t>(gn));
    }
    const std::string_view units = unit_of_speed == SpeedUnit::Mph ? "MPH" : "KM/H";

    const bool show_speed = s.live_hud_speedometer.load(kRelaxed);
    const bool show_pedals = s.live_hud_pedal_bars.load(kRelaxed);
    const bool show_boost = s.live_hud_boost_gauge.load(kRelaxed) && s.turbo_fitted.load(kRelaxed);
    const bool show_fuel = s.live_hud_fuel_gauge.load(kRelaxed) && s.fuel_capacity.load() > 0.0f;
    const bool show_sensors = s.live_hud_engine_sensors.load(kRelaxed);
    const bool show_drift = s.live_hud_drift_telemetry.load(kRelaxed);
    const bool show_gforce = s.live_hud_gforce_globe.load(kRelaxed);
    const bool show_drag = s.live_hud_drag_timers.load(kRelaxed);

    const HudStyle style = hud_style_from_shared(s);
    const std::uint32_t cfg_gen = s.config_gen.load(std::memory_order_acquire);
    const std::uint16_t vis_mask = static_cast<std::uint16_t>(
        (show_boost ? 1u : 0u) | (show_fuel ? 2u : 0u) | (show_sensors ? 8u : 0u) | (show_drift ? 16u : 0u) |
        (show_gforce ? 32u : 0u) | (show_drag ? 64u : 0u) | (show_speed ? 128u : 0u) | (show_pedals ? 256u : 0u));
    static bool lay_valid = false;
    static std::uint32_t lay_gen = 0;
    static float lay_vw = 0.0f, lay_vh = 0.0f;
    static std::uint16_t lay_mask = 0;
    static HudTheme lay_theme = HudTheme::Tach;
    static HudLayout cached_lay{};
    if (!lay_valid || lay_gen != cfg_gen || lay_vw != vw || lay_vh != vh || lay_mask != vis_mask ||
        lay_theme != style.theme) {
        Config lay_cfg{};
        lay_cfg.hud_theme = style.theme;
        lay_cfg.hud_size = g_live.size.load();
        lay_cfg.hud_x = g_live.x.load();
        lay_cfg.hud_y = g_live.y.load();
        lay_cfg.hud_widget_scale = s.live_hud_widget_scale.load();
        lay_cfg.hud_speed_x = s.live_hud_speed_x.load();
        lay_cfg.hud_speed_y = s.live_hud_speed_y.load();
        lay_cfg.hud_speed_unit_x = s.live_hud_speed_unit_x.load();
        lay_cfg.hud_speed_unit_y = s.live_hud_speed_unit_y.load();
        lay_cfg.hud_shift_light_x = s.live_hud_shift_light_x.load();
        lay_cfg.hud_shift_light_y = s.live_hud_shift_light_y.load();
        lay_cfg.hud_pedals_x = s.live_hud_pedals_x.load();
        lay_cfg.hud_pedals_y = s.live_hud_pedals_y.load();
        lay_cfg.hud_badges_x = s.live_hud_badges_x.load();
        lay_cfg.hud_badges_y = s.live_hud_badges_y.load();
        lay_cfg.hud_telemetry_x = s.live_hud_telemetry_x.load();
        lay_cfg.hud_telemetry_y = s.live_hud_telemetry_y.load();
        lay_cfg.hud_boost_x = s.live_hud_boost_x.load();
        lay_cfg.hud_boost_y = s.live_hud_boost_y.load();
        lay_cfg.hud_fuel_x = s.live_hud_fuel_x.load();
        lay_cfg.hud_fuel_y = s.live_hud_fuel_y.load();
        lay_cfg.hud_sensors_x = s.live_hud_sensors_x.load();
        lay_cfg.hud_sensors_y = s.live_hud_sensors_y.load();
        lay_cfg.hud_drift_x = s.live_hud_drift_x.load();
        lay_cfg.hud_drift_y = s.live_hud_drift_y.load();
        lay_cfg.hud_gforce_x = s.live_hud_gforce_x.load();
        lay_cfg.hud_gforce_y = s.live_hud_gforce_y.load();
        lay_cfg.hud_drag_x = s.live_hud_drag_x.load();
        lay_cfg.hud_drag_y = s.live_hud_drag_y.load();
        lay_cfg.hud_gear_only_x = s.live_hud_gear_only_x.load();
        lay_cfg.hud_gear_only_y = s.live_hud_gear_only_y.load();
        lay_cfg.hud_core_scale = s.live_hud_core_scale.load();
        lay_cfg.hud_speed_scale = s.live_hud_speed_scale.load();
        lay_cfg.hud_speed_unit_scale = s.live_hud_speed_unit_scale.load();
        lay_cfg.hud_shift_light_scale = s.live_hud_shift_light_scale.load();
        lay_cfg.hud_pedals_scale = s.live_hud_pedals_scale.load();
        lay_cfg.hud_badges_scale = s.live_hud_badges_scale.load();
        lay_cfg.hud_boost_scale = s.live_hud_boost_scale.load();
        lay_cfg.hud_fuel_scale = s.live_hud_fuel_scale.load();
        lay_cfg.hud_sensors_scale = s.live_hud_sensors_scale.load();
        lay_cfg.hud_drift_scale = s.live_hud_drift_scale.load();
        lay_cfg.hud_gforce_scale = s.live_hud_gforce_scale.load();
        lay_cfg.hud_drag_scale = s.live_hud_drag_scale.load();
        lay_cfg.hud_gear_only_scale = s.live_hud_gear_only_scale.load();
        cached_lay = compute_hud_layout(vw, vh, lay_cfg, show_boost, show_fuel, show_sensors, show_drift, show_gforce,
                                        show_drag, show_speed, show_pedals);
        lay_valid = true;
        lay_gen = cfg_gen;
        lay_vw = vw;
        lay_vh = vh;
        lay_mask = vis_mask;
        lay_theme = style.theme;
    }
    const HudLayout& lay = cached_lay;
    if (!(lay.unit > 0.0f)) return;

    const Painter p{d, lay.core.x, lay.core.y, lay.core.w, Painter::prepare_fonts(d, style.font)};
    if (mode == GaugeMode::GearOnly) {
        draw_gear_only(p, lay.gear_only, gear_sv, ring);
    } else {
        WidgetSample w{};
        w.show_shift_light = s.live_hud_shift_light.load(kRelaxed);
        w.launch_staged = s.launch_staged.load(kRelaxed);
        w.launch_ready = s.launch_ready.load(kRelaxed);
        w.show_pedals = s.live_hud_pedal_bars.load(kRelaxed);
        w.gas = s.effective_driver_gas();
        w.brake = s.driver_brake();
        w.clutch = s.clutch.load(kRelaxed) ? 1.0f : 0.0f;
        if (w.launch_staged) w.append_badge(w.launch_ready ? "LC READY" : "LAUNCH");
        if (s.burnout_active.load(kRelaxed)) w.append_badge("BURNOUT");
        if (s.tcs_active.load(kRelaxed)) w.append_badge("TCS");
        if (s.esc_active.load(kRelaxed)) w.append_badge("ESC");
        if (s.yield_gear_lock.load(kRelaxed)) w.append_badge("PSP");
        if (s.abs_active.load(kRelaxed)) {
            w.append_badge(s.abs_cbc_active.load(kRelaxed) ? "ABS-CBC" : "ABS");
        }
        if (s.brake_fade_active.load(kRelaxed)) {
            w.append_badge("BRK FADE");
        } else if (s.brake_hot_active.load(kRelaxed)) {
            w.append_badge("BRK HOT");
        }
        if (s.jake_active.load(kRelaxed)) w.append_badge("JAKE");
        if (s.kb_soft_active.load(kRelaxed)) w.append_badge("SOFT");
        if (s.temp_manual_gear.load(kRelaxed) > 0) w.append_badge("D-MAN");
        const auto tmode = static_cast<TruckMode>(s.live_truck_range_splitter.load(kRelaxed));
        if (tmode == TruckMode::Always || (tmode == TruckMode::Auto && s.is_heavy_truck.load(kRelaxed))) {
            const bool lo = s.truck_low_range.load(kRelaxed);
            const bool hi_split = s.truck_split_hi.load(kRelaxed);
            w.append_badge(lo ? (hi_split ? "LO+" : "LO") : (hi_split ? "HI+" : "HI"));
        }
        w.show_boost = show_boost;
        w.boost_psi = s.boost_psi.load();
        w.show_fuel = show_fuel;
        const float fcap = s.fuel_capacity.load();
        w.fuel_pct = (fcap > 0.0f) ? (s.fuel_level.load() / fcap * 100.0f) : 0.0f;
        w.fuel_warn_pct = s.live_hud_fuel_warn_pct.load();
        w.shift_pre_rpm = s.shift_light_pre_rpm.load();
        w.shift_start_rpm = s.shift_light_start_rpm.load();
        w.shift_opt_rpm = s.shift_light_opt_rpm.load();
        w.limiter_cutting = s.limiter_cutting.load(kRelaxed);
        w.in_top_gear = s.in_top_gear.load(kRelaxed);
        w.now_ms = now_t;
        w.show_sensors = show_sensors;
        w.use_fahrenheit = s.live_temp_unit.load(kRelaxed) == static_cast<std::uint8_t>(TempUnit::Fahrenheit);
        w.power_unit = static_cast<PowerUnit>(std::min<std::uint8_t>(s.live_power_unit.load(kRelaxed), 1u));
        w.coolant_c = s.coolant_temp_c.load();
        w.oil_c = s.oil_temp_c.load();
        w.outside_c = s.outside_temp_c.load();
        w.battery_v = s.battery_volts.load();
        w.load_pct = s.engine_load_pct.load();
        w.brake_temp_c = s.brake_peak_temp_c.load(kRelaxed);
        w.brake_hot = s.brake_hot_active.load(kRelaxed);
        w.brake_fade = s.brake_fade_active.load(kRelaxed);
        w.engine_health_pct = s.engine_health_pct.load(kRelaxed);
        w.engine_torque_nm = s.engine_torque_nm.load();
        w.engine_hp = s.engine_hp.load();
        w.wheel_slip_pct = s.tire_slip_pct.load();
        w.show_drift = show_drift;
        w.drift_angle_deg = s.drift_angle_deg.load();
        w.drift_timer_sec = s.drift_timer_sec.load();
        w.show_gforce = show_gforce;
        w.g_lat = s.g_lat.load();
        w.g_lon = s.g_lon.load();
        w.show_drag = show_drag;
        w.drag_armed = s.drag_armed.load(kRelaxed);
        w.drag_running = s.drag_running.load(kRelaxed);
        w.drag_0_60 = s.drag_0_60_sec.load();
        w.drag_0_100 = s.drag_0_100_sec.load();
        w.drag_qmile = s.drag_qmile_sec.load();
        w.drag_qmile_trap_ms = s.drag_qmile_trap.load();
        w.drag_brake_m = s.drag_brake_m.load();

        draw_dial_themed(p, lay, dial, g_rpm_shown, gear_sv, ring, g_speed_shown, units, show_speed, style);
        draw_telemetry_widgets(p, lay, w, top_rpm, g_rpm_shown, unit_of_speed, style);
    }
}

bool ini_written(FILETIME& out) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(g_ini.c_str(), GetFileExInfoStandard, &a)) return false;
    out = a.ftLastWriteTime;
    return true;
}

// Twice a second: if the ini was saved since, apply its gauge settings. Other
// settings stay as they were loaded (they are read without locks elsewhere).
void VISE_CALL ini_watch(void* /*user*/, double dt) {
    g_since_check += dt;
    if (g_since_check < 0.5) return;
    g_since_check = 0;
    FILETIME written{};
    if (!ini_written(written)) return;
    {
        std::lock_guard<std::mutex> lock(g_ini_mu);
        if (CompareFileTime(&written, &g_ini_written) == 0) return;
    }
    const auto text = read_text_file(g_ini);
    if (!text || text->empty()) return;  // being saved: try again next time
    {
        std::lock_guard<std::mutex> lock(g_ini_mu);
        if (CompareFileTime(&written, &g_ini_written) == 0) return;
        g_ini_written = written;
    }
    const ConfigResult r = parse_config(*text);
    for (const auto& w : r.warnings) MT_WARN("ini: %s", w.c_str());
    g_live.set(r.config);
    set_config(r.config);
    shared().gauge_ready.store(vise_handle_valid(g_hud) && r.config.hud, kRelaxed);
    MT_INFO(
        "hud: ini reloaded: size %.0f, x %.1f%%, y %.1f%%, %s, creep=%d(%.2fx), cut=%d(%ums), armed_clutch=%d, "
        "stall=%d, dmg=%d(%.2fx), over_rev=%.2f, log=%d",
        static_cast<double>(r.config.hud_size), static_cast<double>(r.config.hud_x),
        static_cast<double>(r.config.hud_y), r.config.speed_unit == SpeedUnit::Mph ? "mph" : "km/h",
        r.config.idle_creep ? 1 : 0, static_cast<double>(r.config.creep_strength), r.config.shift_throttle_cut ? 1 : 0,
        static_cast<unsigned>(r.config.shift_throttle_cut_ms), r.config.auto_clutch_when_armed ? 1 : 0,
        r.config.stall_engine ? 1 : 0, r.config.engine_damage ? 1 : 0,
        static_cast<double>(r.config.engine_damage_scale), static_cast<double>(r.config.over_rev_limit),
        r.config.log ? 1 : 0);
}

// Copies standard Windows fonts into scripts\NativeTransmission\ unless already present
// (so players can customize gauge.ttf or switch presets live).
bool place_font(const std::filesystem::path& scripts) {
    namespace fs = std::filesystem;
    std::error_code ec;
    wchar_t windir[MAX_PATH]{};
    const UINT n = GetWindowsDirectoryW(windir, MAX_PATH);
    const fs::path fonts_dir = fs::path(std::wstring_view(windir, n)) / L"Fonts";
    const fs::path out_dir = scripts / L"NativeTransmission";
    fs::create_directories(out_dir, ec);

    struct FontSpec {
        std::size_t idx;
        const wchar_t* dest_name;
        const wchar_t* win_src;
    };
    static constexpr FontSpec kSpecs[4] = {
        {0u, L"gauge.ttf", L"segoeuiz.ttf"},
        {1u, L"font_modern.ttf", L"bahnschrift.ttf"},
        {2u, L"font_digital.ttf", L"consolab.ttf"},
        {3u, L"font_bold.ttf", L"ariblk.ttf"},
    };
    bool any = false;
    for (const auto& sp : kSpecs) {
        const fs::path target = out_dir / sp.dest_name;
        if (fs::exists(target, ec) || (n != 0 && fs::copy_file(fonts_dir / sp.win_src, target, ec))) {
            g_font_staged[sp.idx] = true;
            any = true;
        }
    }
    g_font_staged[4u] = g_font_staged[0u];
    if (!any) {
        MT_INFO("hud: couldn't copy the gauge's font; using VISE's own");
    }
    return any;
}

// Takes the UI bridge for loading fonts and puts the gauge's font in VISE's
// scripts folder (preferring ABI 1.12 host_info scripts_dir / runner_root).
// False: no bridge or no font, VISE's own font.
bool prepare_font(const vise_host_api_v1* host, const std::wstring& plugins_dir) {
    namespace fs = std::filesystem;
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    const auto get = core ? reinterpret_cast<GetUiBridgeFn>(GetProcAddress(core, "vise_core_get_ui_bridge")) : nullptr;
    if (get == nullptr) {
        MT_INFO("hud: no VISE UI bridge; using VISE's own font");
        return false;
    }
    ViseUiBridge b{};
    if (get(&b, sizeof(b)) == 0 || b.size < kUiBridgeNeeded || b.load_font == nullptr || b.push_font == nullptr ||
        b.pop_font == nullptr) {
        MT_INFO("hud: VISE's UI bridge has no fonts; using VISE's own font");
        return false;
    }
    const auto host_info = query_vise_host_info(host);
    fs::path scripts;
    if (host_info && !host_info->scripts_dir.empty()) {
        scripts = host_info->scripts_dir;
    } else {
        const std::vector<fs::path> roots =
            vise_root_candidates(fs::path(plugins_dir), host_info ? &*host_info : nullptr);
        fs::path vise_root = fs::path(plugins_dir).parent_path();
        std::error_code ec;
        for (const auto& cand : roots) {
            if (fs::exists(cand / L"scripts", ec) || fs::exists(cand / L"vise-bundle.json", ec) ||
                fs::exists(cand / L"vise.ini", ec)) {
                vise_root = cand;
                break;
            }
        }
        scripts = vise_root / L"scripts";
    }
    if (!place_font(scripts)) return false;
    g_bridge = b;
    return true;
}

}  // namespace

void hud_install(const vise_host_api_v1* host, bool overlay_draw, const std::wstring& ini_path) {
    if (host == nullptr) return;
    g_host = host;
    g_ini = ini_path;
    g_since_check = 0;
    {
        FILETIME written{};
        const bool ok = ini_written(written);
        std::lock_guard<std::mutex> lock(g_ini_mu);
        g_ini_written = ok ? written : FILETIME{};
    }
    if (!vise_handle_valid(g_watch) && host->register_tick != nullptr) {
        if (host->register_tick(host->ctx, &ini_watch, nullptr, &g_watch) != VISE_OK) g_watch = {};
    }
    if (vise_handle_valid(g_hud)) return;
    if (!overlay_draw || host->register_hud == nullptr) {
        MT_INFO("hud: VISE offers no overlay_draw (enable_overlay = false in vise.ini?); no gauge");
        return;
    }
    const Config cfg = config();
    g_font_ready = prepare_font(host, std::filesystem::path(ini_path).parent_path().wstring());
    g_live.set(cfg);
    for (std::size_t i = 0; i < 5u; ++i) {
        for (int t = 0; t < 3; ++t) {
            g_font_asked[i][t] = false;
            g_fonts[i][t] = 0u;
        }
    }
    g_prev_screen_hidden = false;
    g_last_frame = std::chrono::steady_clock::now();
    if (const vise_status_t st = host->register_hud(host->ctx, &draw, nullptr, &g_hud); st != VISE_OK) {
        MT_WARN("hud: register_hud failed (%s); no gauge", vise_status_name(st));
        g_hud = {};
        return;
    }
    shared().gauge_ready.store(cfg.hud, kRelaxed);
    if (!cfg.hud) {
        MT_INFO("hud: gauge registered (currently off in ini; live hot-reload active)");
    } else {
        MT_INFO("hud: gauge registered (size %.0f px at 1080p, at x %.1f%% y %.1f%%; saving the ini moves it)",
                static_cast<double>(cfg.hud_size), static_cast<double>(cfg.hud_x), static_cast<double>(cfg.hud_y));
    }
}

void hud_apply_live_config(const Config& c) {
    g_live.set(c);
    shared().gauge_ready.store(vise_handle_valid(g_hud) && c.hud, kRelaxed);
}

void hud_draw_layout_preview(const vise_draw_api_v1* d, const Config& cfg, HudLayoutHighlight highlight, float alpha) {
    if (d == nullptr || d->draw_rect == nullptr || d->draw_line == nullptr || d->draw_text == nullptr ||
        d->measure_text == nullptr || alpha <= 0.001f) {
        return;
    }
    const float vw = d->viewport_width, vh = d->viewport_height;
    if (!(vw > 0.0f && vh > 0.0f && std::isfinite(vw) && std::isfinite(vh))) return;

    // Show ALL 12 real HUD components simultaneously so the user can arrange them around each other.
    const HudLayout lay = compute_hud_layout(vw, vh, cfg, true, true, true, true, true, true);
    if (!(lay.unit > 0.0f)) return;

    constexpr float kPreviewTopRpm = 7000.0f;
    constexpr float kPreviewRpm = 4850.0f;
    const DialScale dial = dial_scale(kPreviewTopRpm);
    const SpeedUnit unit_of_speed = cfg.speed_unit;
    const std::string_view units = unit_of_speed == SpeedUnit::Mph ? "MPH" : "KM/H";
    const float preview_speed = unit_of_speed == SpeedUnit::Mph ? 64.0f : 103.0f;

    WidgetSample w{};
    w.show_shift_light = true;
    w.show_pedals = true;
    w.gas = 0.72f;
    w.brake = 0.25f;
    w.clutch = 0.45f;
    // Live preview of the status badge strip whenever HUD & Gauges or HUD Layout is open.
    w.append_badge("ABS-CBC");
    w.append_badge("TCS");
    w.append_badge("LC READY");
    w.show_boost = true;
    w.boost_psi = 11.4f;
    w.show_fuel = true;
    w.fuel_pct = 68.0f;
    w.fuel_warn_pct = cfg.hud_fuel_warn_pct;
    w.shift_pre_rpm = 5400.0f;
    w.shift_start_rpm = 6200.0f;
    w.shift_opt_rpm = 6800.0f;
    w.show_sensors = true;
    w.use_fahrenheit = (cfg.temp_unit == TempUnit::Fahrenheit);
    w.power_unit = cfg.power_unit;
    w.coolant_c = 92.0f;
    w.outside_c = 24.0f;
    w.battery_v = 14.1f;
    w.load_pct = 58.0f;
    w.brake_temp_c = 340.0f;
    w.engine_health_pct = 96.0f;
    w.engine_torque_nm = 540.0f;
    w.engine_hp = 412.0f;
    w.wheel_slip_pct = 8.0f;
    w.show_drift = true;
    w.drift_angle_deg = 18.0f;
    w.drift_timer_sec = 2.4f;
    w.show_gforce = true;
    w.g_lat = 0.45f;
    w.g_lon = 0.30f;
    w.show_drag = true;
    w.drag_0_60 = 3.42f;
    w.drag_0_100 = 7.81f;
    w.drag_qmile = 11.45f;
    w.drag_qmile_trap_ms = 55.4f;  // ~124 mph

    HudStyle style = hud_style_from_config(cfg);
    if (highlight == HudLayoutHighlight::Badges) style.show_badges = true;
    const Painter p{d, lay.core.x, lay.core.y, lay.core.w, Painter::prepare_fonts(d, style.font)};

    // Show the in-game minimap footprint behind both Full and Minimal (Gear-Only) previews
    // so players immediately see whether any element overlaps the radar.
    draw_minimap_guide(p, vw, vh, alpha);

    if (highlight == HudLayoutHighlight::GearOnly) {
        // Minimal (Gear-Only) preview: hide every other HUD widget so players see the exact
        // standalone gear ring they get in Gear-Only mode.
        draw_gear_only(p, lay.gear_only, "3", kGreen);
    } else {
        draw_dial_themed(p, lay, dial, kPreviewRpm, "3", kGreen, preview_speed, units, cfg.hud_speedometer, style);
        draw_telemetry_widgets(p, lay, w, kPreviewTopRpm, kPreviewRpm, unit_of_speed, style);
    }

    // Draw a crisp pink selection ring around whichever real element is currently being positioned.
    if (d->draw_rect_outline != nullptr && highlight != HudLayoutHighlight::None) {
        const auto draw_ring = [&](const HudRect& hr) {
            if (hr.w > 0.0f && hr.h > 0.0f) {
                constexpr float kPad = 4.0f;
                d->draw_rect_outline(d->ctx, hr.x - kPad, hr.y - kPad, hr.w + kPad * 2.0f, hr.h + kPad * 2.0f, kPink.r,
                                     kPink.g, kPink.b, 0.98f * alpha, 6.0f, 2.5f);
            }
        };
        if (highlight == HudLayoutHighlight::TelemetryWidgets) {
            draw_ring(lay.boost);
            draw_ring(lay.fuel);
            draw_ring(lay.sensors);
            draw_ring(lay.drift);
            draw_ring(lay.gforce);
            draw_ring(lay.drag);
        } else {
            HudRect hr{};
            switch (highlight) {
                case HudLayoutHighlight::Core:
                    hr = core_group_bounds(lay, cfg);
                    break;
                case HudLayoutHighlight::CoreDial:
                    hr = lay.core;
                    break;
                case HudLayoutHighlight::Speed:
                    hr = lay.speed;
                    break;
                case HudLayoutHighlight::SpeedUnit:
                    hr = lay.speed_unit;
                    break;
                case HudLayoutHighlight::ShiftLight:
                    hr = lay.shift_light;
                    break;
                case HudLayoutHighlight::Pedals:
                    hr = lay.pedals;
                    break;
                case HudLayoutHighlight::Badges:
                    hr = lay.badges;
                    break;
                case HudLayoutHighlight::Boost:
                    hr = lay.boost;
                    break;
                case HudLayoutHighlight::Fuel:
                    hr = lay.fuel;
                    break;
                case HudLayoutHighlight::Sensors:
                    hr = lay.sensors;
                    break;
                case HudLayoutHighlight::Drift:
                    hr = lay.drift;
                    break;
                case HudLayoutHighlight::Gforce:
                    hr = lay.gforce;
                    break;
                case HudLayoutHighlight::Drag:
                    hr = lay.drag;
                    break;
                case HudLayoutHighlight::GearOnly:
                    hr = lay.gear_only;
                    break;
                default:
                    break;
            }
            draw_ring(hr);
        }
    }
}

void hud_mark_ini_synced() {
    FILETIME written{};
    if (ini_written(written)) {
        std::lock_guard<std::mutex> lock(g_ini_mu);
        g_ini_written = written;
    }
}

PromptPlace hud_prompt_place() {
    return {g_view_w.load(), g_view_h.load(), kDefaultPromptX, kDefaultPromptY};
}

void hud_shutdown(const vise_host_api_v1* host) {
    shared().gauge_ready.store(false, kRelaxed);
    shared().gauge_prompt.store(false, kRelaxed);
    shared().mode_switch_prompt.store(false, kRelaxed);
    if (vise_handle_valid(g_watch) && host != nullptr && host->unregister_tick != nullptr) {
        host->unregister_tick(host->ctx, g_watch);
    }
    g_watch = {};
    if (vise_handle_valid(g_hud) && host != nullptr && host->unregister_hud != nullptr) {
        host->unregister_hud(host->ctx, g_hud);
    }
    g_hud = {};
    if (g_nq_closing_event != nullptr) {
        CloseHandle(g_nq_closing_event);
        g_nq_closing_event = nullptr;
    }
    g_nq_probe_ms = 0;
    g_prev_screen_hidden = false;
    g_font_ready = false;
}

}  // namespace mt::plugin
