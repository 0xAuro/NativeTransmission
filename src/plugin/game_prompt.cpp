#include "plugin/game_prompt.hpp"

#include <windows.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <vise/game_ui.hpp>

#include "core/game_facts.hpp"
#include "core/game_text.hpp"
#include "core/hud.hpp"
#include "core/pad.hpp"
#include "plugin/host_log.hpp"
#include "plugin/hud.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

constexpr auto kRelaxed = std::memory_order_relaxed;
using GetGameUiFn = int(VISE_CALL*)(void* out_api, std::uint32_t api_size);

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{};
vise_gameui_api_v1 g_ui{};

// The atlas, copied once it is ready (script thread only).
enum class Atlas { Asking, Ready, Never };
Atlas g_state = Atlas::Asking;
double g_wait = 0.0;  // seconds until the next ask
std::uint64_t g_key = 0;
std::uint32_t g_texture = 0;
float g_atlas_w = 0, g_atlas_h = 0;
AtlasFont g_font;
AtlasRect g_button{}, g_button_a{};

float g_alpha = 0.0f;
std::int32_t g_last_frame = -1;
int g_skipped = 0;  // prompt frames VISE ticked past (logged once at 30)

constexpr std::string_view kWord = "CAR GAUGE";

bool find_icon(const vise_gameui_atlas& a, std::string_view name, AtlasRect& out) {
    for (std::uint32_t i = 0; i < a.icon_count; ++i) {
        const auto& r = a.icons[i];
        if (r.name != nullptr && name == r.name) {
            out = {r.x, r.y, r.w, r.h};
            return true;
        }
    }
    return false;
}

// Takes what the prompt needs from the atlas. False: it lacks something.
bool take(const vise_gameui_atlas& a, std::string& why) {
    if (a.width == 0 || a.height == 0 || a.font_count == 0 || a.fonts == nullptr || a.icons == nullptr) {
        why = "an empty atlas";
        return false;
    }
    std::vector<AtlasFont> fonts;
    for (std::uint32_t i = 0; i < a.font_count; ++i) {
        const auto& f = a.fonts[i];
        AtlasFont c;
        c.face = f.face != nullptr ? f.face : "plain";
        c.size = f.size;
        c.line = f.line;
        c.pad = f.pad;
        c.cap_top = f.cap_top;
        c.cap = f.cap;
        if (f.glyphs != nullptr) {
            c.glyphs.reserve(f.glyph_count);
            for (std::uint32_t g = 0; g < f.glyph_count; ++g) {
                const auto& s = f.glyphs[g];
                c.glyphs.push_back({s.code, s.x, s.y, s.w, s.h, s.xoff, s.advance});
            }
        }
        fonts.push_back(std::move(c));
    }
    // The hints' face, drawn big enough for 19 px capitals on a 4K screen.
    const int pick = pick_font(fonts, "heavy", kPromptCaps * 2.0f / 0.7f);
    if (pick < 0) {
        why = "no font";
        return false;
    }
    const std::string icon = atlas_button_icon(button_name(config().gauge_toggle));
    if (!find_icon(a, icon, g_button) || !find_icon(a, "btn_a", g_button_a)) {
        why = "no " + icon + " picture";
        return false;
    }
    g_font = std::move(fonts[static_cast<std::size_t>(pick)]);
    g_key = a.key;
    g_texture = a.texture_hash;
    g_atlas_w = static_cast<float>(a.width);
    g_atlas_h = static_cast<float>(a.height);
    return true;
}

void ask_for_atlas(double dt) {
    g_wait -= dt;
    if (g_wait > 0.0) return;
    g_wait = 1.0;
    const vise_gameui_atlas* atlas = nullptr;
    const char* reason = nullptr;
    const vise_status_t st = g_ui.game_atlas(g_ui.ctx, &atlas, &reason);
    if (st == VISE_OK && atlas == nullptr) return;  // building
    if (st == VISE_ERR_NOT_FOUND) {                  // an archive isn't open yet: VISE tries again later
        g_wait = 11.0;
        return;
    }
    if (st == VISE_ERR_UNAVAILABLE) return;
    std::string why;
    if (st == VISE_OK && take(*atlas, why)) {
        g_state = Atlas::Ready;
        MT_INFO("hud: the gauge button's prompt is drawn in the game's own font and button (VISE game atlas)");
        return;
    }
    g_state = Atlas::Never;
    MT_INFO("hud: no game atlas (%s); no gauge button prompt",
            st != VISE_OK ? (reason != nullptr ? reason : vise_status_name(st)) : why.c_str());
}

bool call(std::uint64_t hash, vise_native_ctx_v1& c) { return call_native(g_host, hash, c); }

std::uint64_t f32(float v) { return std::bit_cast<std::uint32_t>(v); }
std::uint64_t i32(float v) {
    const auto n = static_cast<std::int32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    return static_cast<std::uint32_t>(n);
}

// One sprite on a vw x vh screen. False: the call failed.
bool draw(const Sprite& s, float vw, float vh) {
    vise_native_ctx_v1 c{};
    c.arg_count = 15;
    c.args[0] = g_key;
    c.args[1] = g_texture;
    c.args[2] = f32((s.x + s.w * 0.5f) / vw);
    c.args[3] = f32((s.y + s.h * 0.5f) / vh);
    c.args[4] = f32(s.w / vw);
    c.args[5] = f32(s.h / vh);
    c.args[6] = f32(0.0f);
    c.args[7] = i32(s.r);
    c.args[8] = i32(s.g);
    c.args[9] = i32(s.b);
    c.args[10] = i32(s.a);
    c.args[11] = f32(s.u1);
    c.args[12] = f32(s.v1);
    c.args[13] = f32(s.u2);
    c.args[14] = f32(s.v2);
    return call(game::native::kDrawScriptSpriteWithUv, c);
}

void VISE_CALL tick(void* /*user*/, double dt) {
    if (g_state == Atlas::Asking) ask_for_atlas(dt);
    if (g_state != Atlas::Ready) return;

    const SharedState& s = shared();
    const bool want = s.gauge_prompt.load(kRelaxed) && !s.screen_hidden.load(kRelaxed);
    g_alpha = ease_toward(g_alpha, want ? 1.0f : 0.0f, static_cast<float>(std::min(dt, 0.1)), 22.0f);
    if (g_alpha < 0.02f) {
        g_last_frame = -1;
        return;
    }

    // A sprite lasts one game frame: once per frame (VISE may tick twice in
    // one). VISE ticks at most tick_hz times a second (vise.ini), so above that
    // frame rate some frames get no prompt: it flickers. Say so once.
    vise_native_ctx_v1 fc{};
    if (call(game::native::kGetFrameCount, fc) && fc.return_count >= 1) {
        const auto frame = static_cast<std::int32_t>(static_cast<std::uint32_t>(fc.returns[0]));
        if (frame == g_last_frame) return;
        if (g_last_frame >= 0 && frame - g_last_frame > 1 && ++g_skipped == 30)
            MT_INFO("hud: VISE's script ticks skip game frames, so the gauge button's prompt flickers; "
                    "tick_hz = 240 in vise.ini (the game's frame rate or more) draws it every frame");
        g_last_frame = frame;
    }

    PromptPlace place = hud_prompt_place();
    if (!(place.vw > 0.0f && place.vh > 0.0f)) place.vw = 1920.0f, place.vh = 1080.0f;
    // NativeFirstPerson adds a 4th row (FIRST PERSON) to the hold-DOWN camera column,
    // shifting CINEMATIC up by one prompt pitch. Auto-offset when using the default prompt_y.
    constexpr float kDefaultPromptY = 86.4f;
    if (std::fabs(place.y_pct - kDefaultPromptY) < 0.05f &&
        GetModuleHandleW(L"NativeFirstPerson.asi") != nullptr) {
        place.y_pct -= (kPromptPitch / 1080.0f) * 100.0f;
    }
    const PromptRow row = prompt_row(place.vw, place.vh, place.x_pct, place.y_pct);
    const auto sprites = prompt_sprites(g_font, g_button, g_button_a, g_atlas_w, g_atlas_h, row, kWord, g_alpha);
    for (const Sprite& sp : sprites) {
        if (!draw(sp, place.vw, place.vh)) {
            // The game refused the call: no prompt for this session.
            g_state = Atlas::Never;
            MT_WARN("hud: the game's sprite call failed; no gauge button prompt from now on");
            return;
        }
    }
}

}  // namespace

void game_prompt_install(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick) || !shared().gauge_ready.load(kRelaxed) || config().gauge_toggle == 0) return;
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    const auto get = core ? reinterpret_cast<GetGameUiFn>(GetProcAddress(core, "vise_core_get_gameui_api")) : nullptr;
    vise_gameui_api_v1 ui{};
    constexpr std::size_t kNeeded = offsetof(vise_gameui_api_v1, game_atlas) + sizeof(ui.game_atlas);
    if (get == nullptr || get(&ui, sizeof(ui)) == 0 || ui.size < kNeeded || ui.version != VISE_GAMEUI_API_VERSION ||
        ui.game_atlas == nullptr) {
        MT_INFO("hud: VISE has no game UI table with the game atlas; no gauge button prompt");
        return;
    }
    g_host = host;
    g_ui = ui;
    g_state = Atlas::Asking;
    g_wait = 0.0;
    g_alpha = 0.0f;
    g_last_frame = -1;
    g_skipped = 0;
    if (host->register_tick(host->ctx, &tick, nullptr, &g_tick) != VISE_OK) {
        g_tick = {};
        MT_WARN("hud: register_tick failed; no gauge button prompt");
    }
}

void game_prompt_shutdown(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    g_tick = {};
    g_state = Atlas::Asking;
}

}  // namespace mt::plugin
