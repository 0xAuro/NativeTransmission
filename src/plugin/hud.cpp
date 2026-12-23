#include "plugin/hud.hpp"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <string_view>

#include "core/hud.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_ui_bridge.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

constexpr auto kRelaxed = std::memory_order_relaxed;
constexpr float kPi = 3.14159265f;

vise_handle_t g_hud{};
vise_handle_t g_watch{};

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

// The ini watch (script tick only).
std::wstring g_ini;
FILETIME g_ini_written{};
double g_since_check = 0;

// The gauge's font, Segoe UI Bold Italic from Windows, copied into VISE's
// scripts folder (VISE loads fonts only from there), rasterised at kFontPx and
// drawn scaled down. A file already there is kept, so a player may put another
// font in its place. Without it, ImGui's own small font, scaled up.
constexpr std::string_view kFontRelative = "NativeTransmission/gauge.ttf";
constexpr float kFontPx = 96.0f;
ViseUiBridge g_bridge{};
bool g_font_ready = false;      // the bridge is there and the font file is in place
bool g_font_asked = false;      // overlay thread only
std::uint32_t g_font = 0;       // overlay thread only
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
constexpr Rgba kBlack{0.0f, 0.0f, 0.0f, 1.0f};


// Drawing in dial units: (0, 0) is the dial box's top-left, 1 is the dial's
// size, the dial's centre is (0.5, 0.5) (larp-gauge's coordinates).
struct Painter {
    const vise_draw_api_v1* d;
    float left, top, unit;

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
    // An arc between two shares of the dial, as short lines.
    void arc(float radius, float from, float to, Rgba c, float thickness) const {
        const float a0 = dial_angle_deg(from), a1 = dial_angle_deg(to);
        const int n = static_cast<int>(std::ceil(std::fabs(a1 - a0) / 3.0f));
        for (int i = 0; i < n; ++i) {
            const float s0 = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(n);
            const float s1 = a0 + (a1 - a0) * static_cast<float>(i + 1) / static_cast<float>(n);
            line(px(s0, radius), py(s0, radius), px(s1, radius), py(s1, radius), c, thickness);
        }
    }
    // Text `height` dial units tall (the font's line height), placed by its
    // centre, or by its right edge and top when `right_top` is set.
    void text(std::string_view s, float u, float v, float height, Rgba c, bool right_top = false) const {
        float w = 0.0f, h = 0.0f;
        d->measure_text(d->ctx, sv("0"), 1.0f, &w, &h);
        if (!(h > 0.0f) || !std::isfinite(h)) return;
        const float scale = height * unit / h;
        d->measure_text(d->ctx, sv(s), scale, &w, &h);
        const float tx = right_top ? x(u) - w : x(u) - w * 0.5f;
        const float ty = right_top ? y(v) : y(v) - h * 0.5f;
        d->draw_text(d->ctx, tx, ty, sv(s), scale, c.r, c.g, c.b, c.a, VISE_TEXT_ALIGN_LEFT);
    }
};

// The dial, after larp-gauge's gauge.hlsl (sizes in dial units).
void draw_dial(const Painter& p, const DialScale& dial, float rpm, std::string_view gear, Rgba ring_color,
               float speed, std::string_view units) {
    constexpr float R = 0.47f;
    const float top_rpm = static_cast<float>(dial.top_k) * 1000.0f;

    p.disc(R + 0.01f, kBlack.with(0.26f));
    p.arc(R, 0.0f, 1.0f, kWhite.with(0.45f), 0.005f);
    p.arc(R - 0.015f, dial.red_from, 1.0f, kRed.with(0.9f), 0.022f);

    // Ticks every 200 rpm, long ones every 1,000.
    const int ticks = dial.top_k * 5;
    for (int m = 0; m <= ticks; ++m) {
        const float share = static_cast<float>(m) / static_cast<float>(ticks);
        const bool major = m % 5 == 0;
        const float deg = dial_angle_deg(share);
        const float inner = major ? R - 0.065f : R - 0.028f;
        const Rgba c = (share >= dial.red_from ? kRed : kWhite).with(major ? 0.9f : 0.5f);
        p.line(p.px(deg, inner), p.py(deg, inner), p.px(deg, R - 0.004f), p.py(deg, R - 0.004f), c,
               major ? 0.009f : 0.0048f);
    }
    // Thousands.
    for (int k = 0; k <= dial.top_k; ++k) {
        const float share = static_cast<float>(k) / static_cast<float>(dial.top_k);
        const float deg = dial_angle_deg(share);
        char digits[4];
        const int n = std::snprintf(digits, sizeof(digits), "%d", k);
        if (n > 0)
            p.text(std::string_view(digits, static_cast<std::size_t>(n)), 0.5f + std::sin(deg * kPi / 180.0f) * (R - 0.115f),
                   0.5f - std::cos(deg * kPi / 180.0f) * (R - 0.115f), 0.075f,
                   (share >= dial.red_from ? kRed : kWhite).with(0.85f));
    }

    // The needle: a soft glow and a line thinning toward its tip.
    const float deg = dial_angle_deg(rpm / top_rpm);
    const float from = 0.085f, mid = (0.085f + R - 0.02f) * 0.5f, to = R - 0.02f;
    p.line(p.px(deg, from), p.py(deg, from), p.px(deg, to), p.py(deg, to), kWhite.with(0.22f), 0.027f);
    p.line(p.px(deg, from), p.py(deg, from), p.px(deg, mid), p.py(deg, mid), kWhite.with(0.97f), 0.012f);
    p.line(p.px(deg, mid), p.py(deg, mid), p.px(deg, to), p.py(deg, to), kWhite.with(0.97f), 0.007f);

    // The gear in a ring at the centre.
    p.disc(0.072f, kBlack.with(0.55f));
    p.ring(0.072f, ring_color.with(0.95f), 0.012f);
    p.text(gear, 0.5f, 0.5f, 0.10f, ring_color);

    // The speed, large, at the bottom right, with a shadow; the unit above it.
    char line[16];
    const int n = std::snprintf(line, sizeof(line), "%d", static_cast<int>(std::lround(speed)));
    if (n > 0) {
        const std::string_view s(line, static_cast<std::size_t>(n));
        p.text(s, 1.17f + 0.006f, 0.77f + 0.008f, 0.28f, kBlack.with(0.45f), true);
        p.text(s, 1.17f, 0.77f, 0.28f, kWhite, true);
    }
    p.text(units, 1.175f, 0.70f, 0.059f, kRed.with(0.95f), true);
}

void draw_gear_only(const Painter& p, std::string_view gear, Rgba ring_color) {
    p.disc(0.11f, kBlack.with(0.55f));
    p.ring(0.11f, ring_color.with(0.95f), 0.016f);
    p.text(gear, 0.5f, 0.5f, 0.15f, ring_color);
}

void VISE_CALL draw(void* /*user*/, const vise_draw_api_v1* d) {
    if (d == nullptr || d->size < sizeof(vise_draw_api_v1) || d->draw_rect == nullptr || d->draw_line == nullptr ||
        d->draw_text == nullptr || d->measure_text == nullptr)
        return;
    const float vw = d->viewport_width, vh = d->viewport_height;
    if (!(vw > 0.0f && vh > 0.0f && std::isfinite(vw) && std::isfinite(vh))) return;
    g_view_w.store(vw);
    g_view_h.store(vh);

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - g_last_frame).count();
    g_last_frame = now;

    if (g_font_ready && !g_font_asked) {
        g_font_asked = true;  // once: VISE builds it for a later frame
        g_font = g_bridge.load_font(g_bridge.ctx, kFontRelative.data(), kFontPx);
        if (g_font == 0) MT_WARN("hud: VISE wouldn't load %s; using its own font", kFontRelative.data());
    }

    const SharedState& s = shared();
    const std::uint64_t now_t = now_ms();
    const bool screen_hidden = s.screen_hidden.load(kRelaxed);
    const bool screen_unhid = g_prev_screen_hidden && !screen_hidden;
    g_prev_screen_hidden = screen_hidden;
    const bool hidden = screen_hidden || native_quit_closing(now_t, screen_unhid);

    const GaugeMode mode = s.current_gauge_mode();
    // Require confirmed InVehicle::Yes so the gauge never appears at startup, on title screens,
    // or on foot. Show immediately on entering a car (without waiting for gearbox_hook to lock
    // on after engine crank) with a small grace window to prevent flicker during brief hitches.
    static std::uint64_t last_shown_ms = 0;
    const bool in_car_confirmed = s.vehicle() == InVehicle::Yes;
    const bool probe_fresh = s.hud_probe_fresh(now_t);
    const bool live_show = in_car_confirmed && probe_fresh && !hidden && mode != GaugeMode::Off;
    if (!in_car_confirmed || !probe_fresh || hidden || mode == GaugeMode::Off) {
        last_shown_ms = 0;
    } else if (live_show) {
        last_shown_ms = now_t;
    }
    const bool show_with_grace =
        live_show || (in_car_confirmed && mode != GaugeMode::Off && !hidden &&
                      last_shown_ms != 0 && now_t >= last_shown_ms && (now_t - last_shown_ms) < 400);
    if (!show_with_grace) {
        g_rpm_shown = g_speed_shown = std::numeric_limits<float>::quiet_NaN();
        return;
    }

    const float top_rpm = s.top_rpm.load();
    const DialScale dial = dial_scale(top_rpm);
    g_rpm_shown = ease_toward(g_rpm_shown, s.rpm.load(), dt, 18.0f);
    const SpeedUnit unit_of_speed = g_live.mph.load(kRelaxed) ? SpeedUnit::Mph : SpeedUnit::Kmh;
    float speed = speed_in(unit_of_speed, s.road_speed.load());
    if (!std::isfinite(speed) || speed < 0.0f) speed = 0.0f;
    g_speed_shown = ease_toward(g_speed_shown, speed, dt, 10.0f);

    const bool manual = s.input_ready.load(kRelaxed) && s.manual.load(kRelaxed);
    std::int32_t display_gear = s.gear.load(kRelaxed);
    if (!manual && !s.driving(now_t) && display_gear == 0) {
        display_gear = 1;
    }
    const Rgba ring = !manual ? kWhite
                              : (s.parked.load(kRelaxed) || s.stalled.load(kRelaxed)) ? kRed
                              : s.clutch.load(kRelaxed) ? kYellow
                                                        : kGreen;
    const std::string_view units = unit_of_speed == SpeedUnit::Mph ? "MPH" : "KM/H";

    const GaugeBox box = gauge_box(vw, vh, g_live.size.load(), g_live.x.load(), g_live.y.load());
    if (!(box.unit > 0.0f)) return;
    const Painter p{d, box.left, box.top, box.unit};

    const bool font = g_font != 0 && g_bridge.push_font(g_bridge.ctx, g_font) != 0;
    if (mode == GaugeMode::GearOnly) {
        draw_gear_only(p, gear_label(display_gear), ring);
    } else {
        draw_dial(p, dial, g_rpm_shown, gear_label(display_gear), ring, g_speed_shown, units);
    }
    if (font) g_bridge.pop_font(g_bridge.ctx);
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
    if (!ini_written(written) || CompareFileTime(&written, &g_ini_written) == 0) return;
    const auto text = read_text_file(g_ini);
    if (!text || text->empty()) return;  // being saved: try again next time
    g_ini_written = written;
    const ConfigResult r = parse_config(*text);
    for (const auto& w : r.warnings) MT_WARN("ini: %s", w.c_str());
    g_live.set(r.config);
    set_config(r.config);
    SharedState& s = shared();
    s.live_pause_menu.store(r.config.pause_menu, kRelaxed);
    s.live_idle_creep.store(r.config.idle_creep, kRelaxed);
    s.live_creep_strength.store(r.config.creep_strength);
    s.live_shift_throttle_cut.store(r.config.shift_throttle_cut, kRelaxed);
    s.live_shift_throttle_cut_ms.store(r.config.shift_throttle_cut_ms, kRelaxed);
    s.live_auto_clutch_when_armed.store(r.config.auto_clutch_when_armed, kRelaxed);
    s.live_stall_engine.store(r.config.stall_engine, kRelaxed);
    s.live_engine_damage.store(r.config.engine_damage, kRelaxed);
    s.live_engine_damage_scale.store(r.config.engine_damage_scale);
    s.live_over_rev_limit.store(r.config.over_rev_limit);
    s.live_log.store(r.config.log, kRelaxed);
    MT_INFO("hud: ini reloaded: size %.0f, x %.1f%%, y %.1f%%, %s, creep=%d(%.2fx), cut=%d(%ums), armed_clutch=%d, "
            "stall=%d, dmg=%d(%.2fx), over_rev=%.2f, log=%d",
            static_cast<double>(r.config.hud_size), static_cast<double>(r.config.hud_x),
            static_cast<double>(r.config.hud_y), r.config.speed_unit == SpeedUnit::Mph ? "mph" : "km/h",
            r.config.idle_creep ? 1 : 0, static_cast<double>(r.config.creep_strength),
            r.config.shift_throttle_cut ? 1 : 0, static_cast<unsigned>(r.config.shift_throttle_cut_ms),
            r.config.auto_clutch_when_armed ? 1 : 0,
            r.config.stall_engine ? 1 : 0, r.config.engine_damage ? 1 : 0,
            static_cast<double>(r.config.engine_damage_scale), static_cast<double>(r.config.over_rev_limit),
            r.config.log ? 1 : 0);
}

// Copies Segoe UI Bold Italic to scripts\ManualTransmission\gauge.ttf unless a
// file is already there. False: the font isn't there.
bool place_font(const std::filesystem::path& scripts) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target = scripts / L"NativeTransmission" / L"gauge.ttf";
    if (fs::exists(target, ec)) return true;
    wchar_t windir[MAX_PATH]{};
    const UINT n = GetWindowsDirectoryW(windir, MAX_PATH);
    const fs::path source = fs::path(std::wstring_view(windir, n)) / L"Fonts" / L"segoeuiz.ttf";
    fs::create_directories(target.parent_path(), ec);
    if (n == 0 || !fs::copy_file(source, target, ec)) {
        MT_INFO("hud: couldn't copy the gauge's font; using VISE's own");
        return false;
    }
    return true;
}

// Takes the UI bridge for loading fonts and puts the gauge's font in VISE's
// scripts folder. False: no bridge or no font, VISE's own font.
bool prepare_font(const std::wstring& plugins_dir) {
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
    const fs::path scripts = fs::path(plugins_dir).parent_path() / L"scripts";
    if (!place_font(scripts)) return false;
    g_bridge = b;
    return true;
}

}  // namespace

void hud_install(const vise_host_api_v1* host, bool overlay_draw, const std::wstring& ini_path) {
    if (vise_handle_valid(g_hud)) return;
    if (!config().hud) {
        MT_INFO("hud: off in the ini");
        return;
    }
    if (!overlay_draw || host->register_hud == nullptr) {
        MT_INFO("hud: VISE offers no overlay_draw (enable_overlay = false in vise.ini?); no gauge");
        return;
    }
    g_font_ready = prepare_font(std::filesystem::path(ini_path).parent_path().wstring());
    g_live.set(config());
    g_font_asked = false;
    g_font = 0;
    g_prev_screen_hidden = false;
    g_last_frame = std::chrono::steady_clock::now();
    if (const vise_status_t st = host->register_hud(host->ctx, &draw, nullptr, &g_hud); st != VISE_OK) {
        MT_WARN("hud: register_hud failed (%s); no gauge", vise_status_name(st));
        g_hud = {};
        return;
    }
    g_ini = ini_path;
    g_since_check = 0;
    if (!ini_written(g_ini_written)) g_ini_written = {};
    if (host->register_tick(host->ctx, &ini_watch, nullptr, &g_watch) != VISE_OK) g_watch = {};
    shared().gauge_ready.store(true, kRelaxed);
    MT_INFO("hud: gauge registered (size %.0f px at 1080p, at x %.1f%% y %.1f%%; saving the ini moves it)",
            static_cast<double>(config().hud_size), static_cast<double>(config().hud_x),
            static_cast<double>(config().hud_y));
}

void hud_apply_live_config(const Config& c) { g_live.set(c); }

void hud_mark_ini_synced() {
    FILETIME written{};
    if (ini_written(written)) g_ini_written = written;
}

PromptPlace hud_prompt_place() {
    return {g_view_w.load(), g_view_h.load(), kDefaultPromptX, kDefaultPromptY};
}

void hud_shutdown(const vise_host_api_v1* host) {
    shared().gauge_ready.store(false, kRelaxed);
    shared().gauge_prompt.store(false, kRelaxed);
    if (vise_handle_valid(g_watch)) host->unregister_tick(host->ctx, g_watch);
    g_watch = {};
    if (vise_handle_valid(g_hud) && host->unregister_hud != nullptr) host->unregister_hud(host->ctx, g_hud);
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
