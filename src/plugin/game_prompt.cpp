#include "plugin/game_prompt.hpp"

// clang-format off
#include <windows.h>
#include <tlhelp32.h>
// clang-format on

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <vise.hpp>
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
AtlasRect g_button{}, g_button_a{}, g_button_rs{};
bool g_has_button_rs = false;
std::vector<std::pair<std::string, AtlasRect>> g_atlas_icons;
std::uint32_t g_cached_cfg_gen = 0;
std::uint32_t g_cached_gauge_toggle = 0;
std::uint32_t g_cached_mode_switch = 0;
bool g_cached_gauge_init = false;

bool is_nfp_module_loaded() {
    if (GetModuleHandleW(L"NativeFirstPerson.asi") != nullptr) return true;
    // Detect VISE .vise-hot shadow copies (e.g. NativeFirstPerson.<hash>.asi).
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    bool found = false;
    if (Module32FirstW(snap, &me)) {
        do {
            std::wstring lower(me.szModule);
            for (wchar_t& ch : lower) ch = static_cast<wchar_t>(std::towlower(ch));
            if (lower.find(L"nativefirstperson") != std::wstring::npos) {
                found = true;
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return found;
}

bool bytes_match_prompt(const void* at, const void* expected, std::size_t len) {
    __try {
        return std::memcmp(at, expected, len) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool text_prompt_hide(std::int32_t& handle);

float g_alpha = 0.0f;
double g_show_delay = 0.0;
double g_hide_hold = 0.0;
bool g_shown = false;
bool g_latched_atlas_gauge = false;
bool g_latched_atlas_mode = false;
int g_latched_extra_rows = 0;
std::int32_t g_last_frame = -1;
int g_skipped = 0;  // prompt frames VISE ticked past (logged once at 30)

constexpr const char* kWordZ = "CAR GAUGE";
constexpr std::string_view kWord = kWordZ;
constexpr const char* kModeWordZ = "TOGGLE TRANSMISSION";
constexpr std::string_view kModeWord = kModeWordZ;

// ---- Native UI prompt (Tier 1: HUD::UI_PROMPT_SET_TEXT + VISE text_key) ------
// Registers prompts using verified HUD::_UI_PROMPT_* natives paired with
// VISE's text_key() label hook. Because HUD::UI_PROMPT_SET_TEXT acquires the
// title's own UI lock internally, this works universally on every host runtime
// -- including hosts that patch 0x4B40 with a TTAS spinlock (where VISE's own
// prompt_show_for / game_atlas reject 0x4B40's prologue). Zero hardcoded RVAs.
//
// Tier 2 fallback: VISE GameUI prompt_show_for() (when game_ui_text = false).
// Tier 3 fallback: VISE game_atlas sprite renderer (e.g. non-ABXY/bumper bindings).
struct PromptSlot {
    const char* label = "";
    std::int32_t text_handle = 0;
    std::uint32_t text_action = 0;
    std::uint32_t text_hash = 0;
    bool text_logged = false;
    std::uint32_t native_id = 0;
    std::uint32_t native_action = 0;
    bool native_logged = false;
};

PromptSlot g_gauge_slot{kWordZ};
PromptSlot g_mode_slot{kModeWordZ};
bool g_has_text_key_api = false;
bool g_text_prompt_failed = false;

bool g_has_native_prompt_api = false;
bool g_native_failed = false;
bool g_has_game_atlas_api = false;

std::uint32_t control_action_for_button(std::uint32_t btn) {
    switch (btn) {
        case button::kA:
            return game::kInputContextA;
        case button::kB:
            return game::kInputContextB;
        case button::kX:
            return game::kInputContextX;
        case button::kY:
            return game::kInputContextY;
        case button::kRS:
            return game::kInputLookBehind;
        default:
            return 0u;
    }
}

bool call_prompt_u32(std::uint64_t hash, std::int32_t handle) {
    vise_native_ctx_v1 c{};
    c.arg_count = 1;
    c.args[0] = static_cast<std::uint32_t>(handle);
    return call_native(g_host, hash, c);
}

bool call_prompt_u32_u32(std::uint64_t hash, std::int32_t handle, std::uint32_t value) {
    vise_native_ctx_v1 c{};
    c.arg_count = 2;
    c.args[0] = static_cast<std::uint32_t>(handle);
    c.args[1] = value;
    return call_native(g_host, hash, c);
}

bool text_prompt_hide(std::int32_t& handle) {
    if (handle == 0) return true;
    const bool ok = call_prompt_u32(game::native::kUiPromptDelete, handle);
    handle = 0;
    return ok;
}

bool text_prompt_is_valid(std::int32_t handle) {
    if (handle == 0) return false;
    vise_native_ctx_v1 c{};
    c.arg_count = 1;
    c.args[0] = static_cast<std::uint32_t>(handle);
    return call_native(g_host, game::native::kUiPromptIsValid, c) && c.return_count >= 1 && c.returns[0] != 0u;
}

// Returns true when Tier 1 handled this tick (prompt active, hidden, or waiting
// for script thread readiness); returns false to fall through to Tier 2/3.
bool step_text_key_prompt(PromptSlot& slot, bool want, std::uint32_t action, std::uint32_t btn,
                          bool low_priority = false) {
    if (!g_has_text_key_api || g_text_prompt_failed || action == 0u) {
        text_prompt_hide(slot.text_handle);
        slot.text_action = 0u;
        return false;
    }
    if (!want) {
        text_prompt_hide(slot.text_handle);
        slot.text_action = 0u;
        return true;
    }
    if (slot.text_hash == 0u) {
        std::uint32_t h = 0u;
        const vise_status_t st = g_ui.text_key(g_ui.ctx, slot.label, &h);
        if (st == VISE_OK && h != 0u) {
            slot.text_hash = h;
        } else if (st == VISE_ERR_UNAVAILABLE) {
            return true;
        } else {
            g_text_prompt_failed = true;
            MT_WARN("hud: VISE GameUI text_key failed (%s); falling back to prompt_show_for", vise_status_name(st));
            return false;
        }
    }
    if (slot.text_handle != 0 && (slot.text_action != action || !text_prompt_is_valid(slot.text_handle))) {
        text_prompt_hide(slot.text_handle);
        slot.text_action = 0u;
    }
    if (slot.text_handle != 0) return true;

    vise_native_ctx_v1 begin{};
    if (!call_native(g_host, game::native::kUiPromptRegisterBegin, begin) || begin.return_count < 1) {
        return true;  // natives not live yet; retry next tick
    }
    const auto handle = static_cast<std::int32_t>(static_cast<std::uint32_t>(begin.returns[0]));
    if (handle == 0) return true;

    bool ok = call_prompt_u32_u32(game::native::kUiPromptSetType, handle, 7u) &&
              call_prompt_u32_u32(game::native::kUiPromptSetType, handle, 17u) &&
              call_prompt_u32_u32(game::native::kUiPromptSetControlAction, handle, action) &&
              call_prompt_u32_u32(game::native::kUiPromptSetStandardMode, handle, 0u) &&
              call_prompt_u32_u32(game::native::kUiPromptSetText, handle, slot.text_hash);
    if (ok && low_priority) {
        // Priority 0 (PP_Low): automatically yields to higher-priority world/marker prompts on the same button.
        (void)call_prompt_u32_u32(game::native::kUiPromptSetPriority, handle, 0u);
    }
    ok = ok && call_prompt_u32(game::native::kUiPromptEndRegistration, handle);
    if (!ok) {
        std::int32_t tmp = handle;
        text_prompt_hide(tmp);
        g_text_prompt_failed = true;
        MT_WARN("hud: native UI_PROMPT_SET_TEXT registration failed; falling back to prompt_show_for");
        return false;
    }
    slot.text_handle = handle;
    slot.text_action = action;
    if (!slot.text_logged) {
        slot.text_logged = true;
        MT_INFO("hud: registered native UI prompt \"%s\" via UI_PROMPT_SET_TEXT + VISE text_key (%s)", slot.label,
                std::string(button_name(btn)).c_str());
    }
    return true;
}

void native_prompt_hide(std::uint32_t& id) {
    if (id == 0u) return;
    if (g_has_native_prompt_api && g_ui.prompt_hide != nullptr) {
        (void)g_ui.prompt_hide(g_ui.ctx, id);
    }
    id = 0u;
}

bool native_prompt_is_shown(std::uint32_t id) {
    if (id == 0u || !g_has_native_prompt_api || g_ui.prompt_shown == nullptr) return false;
    std::int32_t shown = 0;
    return g_ui.prompt_shown(g_ui.ctx, id, &shown) == VISE_OK && shown != 0;
}

bool step_native_prompt(PromptSlot& slot, bool want, std::uint32_t action, std::uint32_t btn,
                        bool low_priority = false) {
    if (step_text_key_prompt(slot, want, action, btn, low_priority)) {
        if (slot.native_id != 0u) {
            native_prompt_hide(slot.native_id);
            slot.native_action = 0u;
        }
        return true;
    }
    if (g_has_native_prompt_api && !g_native_failed && action != 0u) {
        if (!want) {
            native_prompt_hide(slot.native_id);
            slot.native_action = 0u;
            return true;
        }
        if (slot.native_id != 0u && (slot.native_action != action || !native_prompt_is_shown(slot.native_id))) {
            native_prompt_hide(slot.native_id);
            slot.native_action = 0u;
        }
        if (slot.native_id == 0u) {
            std::uint32_t created = 0u;
            const vise_status_t st = g_ui.prompt_show_for(g_ui.ctx, slot.label, action, &created);
            if (st == VISE_OK && created != 0u) {
                slot.native_id = created;
                slot.native_action = action;
                if (!slot.native_logged) {
                    slot.native_logged = true;
                    MT_INFO("hud: registered native UI prompt \"%s\" via VISE GameUI (%s)", slot.label,
                            std::string(button_name(btn)).c_str());
                }
                return true;
            }
            if (st == VISE_ERR_UNAVAILABLE) {
                return true;
            }
            g_native_failed = true;
            MT_WARN("hud: VISE GameUI prompt_show_for failed (%s); falling back to game atlas", vise_status_name(st));
        } else {
            return true;
        }
    } else if (slot.native_id != 0u) {
        native_prompt_hide(slot.native_id);
        slot.native_action = 0u;
    }
    return false;
}

void hide_prompt_slot(PromptSlot& slot) {
    text_prompt_hide(slot.text_handle);
    slot.text_action = 0u;
    native_prompt_hide(slot.native_id);
    slot.native_action = 0u;
}

void shutdown_prompt_slot(PromptSlot& slot) {
    const bool prompt_hidden = text_prompt_hide(slot.text_handle);
    slot.text_action = 0u;
    if (prompt_hidden && slot.text_hash != 0u && g_has_text_key_api && g_ui.text_key_release != nullptr) {
        (void)g_ui.text_key_release(g_ui.ctx, slot.text_hash);
    }
    slot.text_hash = 0u;
    slot.text_logged = false;
    native_prompt_hide(slot.native_id);
    slot.native_action = 0u;
    slot.native_logged = false;
}

// ---- Read-only observer on prompt_mgr::register_prompt (dynamic row offset) --
// Tracks unique prompt hashes registered on the live prompt manager while the
// player holds hands_off (DOWN) in a car, so CAR GAUGE stacks above whatever is
// actually registered (e.g. NativeFirstPerson's 0x5596A781) with zero hook conflict.
using RegisterPromptFn = std::uint64_t(void* mgr, std::uint32_t hash, void* ctx);
RegisterPromptFn* g_reg_prompt_orig = nullptr;
vise_handle_t g_reg_prompt_hook{};
std::atomic<std::uintptr_t> g_prompt_mgr_global{0};

constexpr std::size_t kMaxSeenPrompts = 64;
constexpr std::uint64_t kPromptWindowMs = 250;
constexpr std::uint64_t kBaselineWindowMs = 500;
struct SeenPrompt {
    std::atomic<std::uint32_t> hash{0};
    std::atomic<std::uint64_t> seen_ms{0};
    std::atomic<std::uint64_t> baseline_ms{0};
};
std::array<SeenPrompt, kMaxSeenPrompts> g_seen_prompts{};
std::atomic<std::uint32_t> g_last_logged_mask{0};
std::atomic<std::uint64_t> g_fp_prompt_seen_ms{0};
bool g_has_prompt_stack_api = false;
bool g_observer_initialized = false;

bool ptr_ok(std::uintptr_t at) {
    return at >= 0x10000 && (at >> 47) == 0;
}

bool read_ptr_safe(std::uintptr_t addr, std::uintptr_t& out) {
    __try {
        out = *reinterpret_cast<const std::uintptr_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = 0;
        return false;
    }
}

std::uint64_t register_prompt_detour(void* mgr, std::uint32_t hash, void* ctx) {
    const std::uint64_t ret = g_reg_prompt_orig(mgr, hash, ctx);
    if (hash == 0) return ret;

    const std::uintptr_t global_addr = g_prompt_mgr_global.load(kRelaxed);
    if (global_addr != 0) {
        std::uintptr_t expected_mgr = 0;
        if (read_ptr_safe(global_addr, expected_mgr) && ptr_ok(expected_mgr) &&
            reinterpret_cast<std::uintptr_t>(mgr) != expected_mgr) {
            return ret;
        }
    }

    const std::uint64_t now = now_ms();
    const bool menu_open = shared().hands_off_held.load(kRelaxed);
    if (hash == game::kNativeFpPromptHash) {
        g_fp_prompt_seen_ms.store(now, kRelaxed);
    }

    // Pass 1: refresh existing entry if this hash is already tracked.
    for (auto& slot : g_seen_prompts) {
        if (slot.hash.load(kRelaxed) == hash) {
            slot.seen_ms.store(now, kRelaxed);
            if (!menu_open) slot.baseline_ms.store(now, kRelaxed);
            return ret;
        }
    }
    // Pass 2: claim the first empty or expired slot.
    for (auto& slot : g_seen_prompts) {
        std::uint32_t existing = slot.hash.load(kRelaxed);
        const std::uint64_t prev_ts = slot.seen_ms.load(kRelaxed);
        const std::uint64_t age = now >= prev_ts ? (now - prev_ts) : 0;
        if (existing == 0 || age > 2000) {
            if (slot.hash.compare_exchange_strong(existing, hash, kRelaxed)) {
                slot.baseline_ms.store(menu_open ? 0 : now, kRelaxed);
                slot.seen_ms.store(now, kRelaxed);
                return ret;
            }
        }
    }
    return ret;
}

void ensure_atlas_prompt_observer() {
    if (g_observer_initialized || !g_has_game_atlas_api || g_host == nullptr) return;
    g_observer_initialized = true;

    constexpr std::size_t kPromptStackNeeded =
        offsetof(vise_gameui_api_v1, prompt_stack_snapshot) + sizeof(vise_gameui_api_v1::prompt_stack_snapshot);
    g_has_prompt_stack_api = g_ui.size >= kPromptStackNeeded && g_ui.prompt_stack_snapshot != nullptr;
    if (g_has_prompt_stack_api) {
        vise_gameui_prompt_stack_v1 probe{};
        probe.size = sizeof(probe);
        const vise_status_t st =
            g_ui.prompt_stack_snapshot(g_ui.ctx, static_cast<std::uint32_t>(kPromptWindowMs), &probe);
        if (st == VISE_OK) {
            MT_INFO("hud: using VISE v0.9.5+ prompt_stack_snapshot() for camera-menu prompts");
            return;
        }
        g_has_prompt_stack_api = false;
        MT_INFO("hud: prompt_stack_snapshot() unavailable (%s); installing register_prompt observer fallback",
                vise_status_name(st));
    }

    vise_target_image_info_v1 img{};
    img.size = sizeof(img);
    if (g_host->target_image != nullptr && g_host->target_image(g_host->ctx, &img) == VISE_OK &&
        img.base_address != 0 && img.image_size != 0) {
        const auto base = static_cast<std::uintptr_t>(img.base_address);
        const auto image_size = static_cast<std::size_t>(img.image_size);
        const PeTextRange text = pe_find_text_section(base, image_size);
        static constexpr std::array<std::uint8_t, 12> kRegPromptPrologue = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54,
                                                                            0x56, 0x57, 0x55, 0x53, 0x48, 0x83};
        if (data_rva_readable(base, image_size, game::kPromptMgrGlobalRva, sizeof(std::uintptr_t))) {
            g_prompt_mgr_global.store(static_cast<std::uintptr_t>(base + game::kPromptMgrGlobalRva), kRelaxed);
        }
        const auto* target = reinterpret_cast<const void*>(base + game::kRegisterPromptRva);
        const vise::Host api(g_host);
        if (code_rva_in_text(base, text, game::kRegisterPromptRva, kRegPromptPrologue.size()) &&
            bytes_match_prompt(target, kRegPromptPrologue.data(), kRegPromptPrologue.size()) &&
            api.register_hook<RegisterPromptFn>(game::kRegisterPromptRva, &register_prompt_detour, &g_reg_prompt_orig,
                                                &g_reg_prompt_hook) == VISE_OK) {
            MT_INFO("hud: dynamic camera-menu prompt observer installed (prompt_mgr + register_prompt)");
        } else {
            g_reg_prompt_hook = {};
            MT_INFO("hud: register_prompt observer unavailable; using module-presence fallback");
        }
    }
}

bool is_waypoint_active() {
    vise_native_ctx_v1 c{};
    if (!call_native(g_host, game::native::kIsWaypointActive, c) || c.return_count < 1) return false;
    return static_cast<std::uint32_t>(c.returns[0]) != 0;
}

int observed_extra_prompt_rows(std::uint64_t now, bool log_changes) {
    const int waypoint_row = is_waypoint_active() ? 1 : 0;
    // Prefer VISE v0.9.5+ read-only prompt_stack_snapshot() when it returns live data,
    // falling back to our own register_prompt observer when VISE returns NOT_SUPPORTED.
    // Default prompt_y (86.4%) sits at row 4 (above MARKERS + 2 observed prompts such as
    // CAMERA + CINEMATIC or CAMERA + FIRST PERSON). Adding waypoint_row (REMOVE DESTINATION
    // via MAP::IS_WAYPOINT_ACTIVE) gives extra = clamp(count + waypoint_row - 2, -1, 4).
    if (g_has_prompt_stack_api && g_ui.prompt_stack_snapshot != nullptr) {
        vise_gameui_prompt_stack_v1 stack{};
        stack.size = sizeof(stack);
        const vise_status_t st =
            g_ui.prompt_stack_snapshot(g_ui.ctx, static_cast<std::uint32_t>(kPromptWindowMs), &stack);
        if (st == VISE_OK && stack.count > 0) {
            const std::uint32_t n = std::min<std::uint32_t>(stack.count, 16u);
            const int count = static_cast<int>(n);
            bool saw_fp = false;
            std::uint32_t mask_hash = 0;
            for (std::uint32_t i = 0; i < n; ++i) {
                const std::uint32_t h = stack.hashes[i];
                mask_hash ^= h;
                if (h == game::kNativeFpPromptHash) saw_fp = true;
            }
            const int extra = std::clamp(count + waypoint_row - 2, -1, 4);
            if (log_changes) {
                const std::uint32_t prev = g_last_logged_mask.exchange(mask_hash, kRelaxed);
                if (prev != mask_hash) {
                    MT_INFO(
                        "hud: prompt_stack_snapshot observed %d active prompt(s) (native_fp=%d, waypoint=%d, "
                        "extra_rows=%d)",
                        count, saw_fp ? 1 : 0, waypoint_row, extra);
                }
            }
            return extra;
        }
    }

    // Count only prompts that appeared while hands_off (DOWN) is held and were NOT
    // continuously registered in the background baseline before DOWN was pressed.
    const std::uint64_t since = shared().hands_off_since_ms.load(kRelaxed);
    int count = 0;
    bool saw_fp = false;
    std::uint32_t mask_hash = 0;
    for (auto& slot : g_seen_prompts) {
        const std::uint32_t h = slot.hash.load(kRelaxed);
        const std::uint64_t ts = slot.seen_ms.load(kRelaxed);
        if (h == 0 || now < ts || (now - ts) > kPromptWindowMs) continue;
        const std::uint64_t base_ts = slot.baseline_ms.load(kRelaxed);
        if (base_ts != 0 && since != 0 && base_ts <= since && (since - base_ts) <= kBaselineWindowMs) continue;
        ++count;
        mask_hash ^= h;
        if (h == game::kNativeFpPromptHash) saw_fp = true;
    }
    if (count > 0) {
        const int extra = std::clamp(count + waypoint_row - 2, -1, 4);
        if (log_changes) {
            const std::uint32_t prev = g_last_logged_mask.exchange(mask_hash, kRelaxed);
            if (prev != mask_hash) {
                MT_INFO("hud: observed %d active camera-menu prompt(s) (native_fp=%d, waypoint=%d, extra_rows=%d)",
                        count, saw_fp ? 1 : 0, waypoint_row, extra);
            }
        }
        return extra;
    }
    // Fallback before the first hold-DOWN cycle if NativeFirstPerson is loaded.
    static bool nfp_checked = false;
    static bool nfp_present = false;
    if (!nfp_checked) {
        nfp_checked = true;
        nfp_present = is_nfp_module_loaded();
    }
    const int base_extra = nfp_present ? 1 : 0;
    return std::clamp(base_extra + waypoint_row, -1, 4);
}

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
    g_atlas_icons.clear();
    g_atlas_icons.reserve(a.icon_count);
    for (std::uint32_t i = 0; i < a.icon_count; ++i) {
        const auto& r = a.icons[i];
        if (r.name != nullptr) {
            g_atlas_icons.emplace_back(r.name, AtlasRect{r.x, r.y, r.w, r.h});
        }
    }
    const std::string icon = atlas_button_icon(button_name(g_cached_gauge_toggle));
    if (!find_icon(a, icon, g_button) || !find_icon(a, "btn_a", g_button_a)) {
        why = "no " + icon + " picture";
        return false;
    }
    g_has_button_rs = find_icon(a, atlas_button_icon(button_name(button::kRS)), g_button_rs);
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
    if (st == VISE_ERR_NOT_FOUND) {                 // an archive isn't open yet: VISE tries again later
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

bool call(std::uint64_t hash, vise_native_ctx_v1& c) {
    return call_native(g_host, hash, c);
}

std::uint64_t f32(float v) {
    return std::bit_cast<std::uint32_t>(v);
}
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
    const SharedState& s = shared();
    const std::uint32_t gen = s.config_gen.load(std::memory_order_acquire);
    if (!g_cached_gauge_init || gen != g_cached_cfg_gen) {
        g_cached_gauge_init = true;
        g_cached_cfg_gen = gen;
        const std::uint32_t next_mode = config().hands_off_mode_switch;
        if (next_mode != g_cached_mode_switch) {
            g_cached_mode_switch = next_mode;
            if (g_state == Atlas::Ready) {
                g_has_button_rs = false;
                if (next_mode != 0u) {
                    const std::string icon = atlas_button_icon(button_name(next_mode));
                    for (const auto& [name, rect] : g_atlas_icons) {
                        if (name == icon) {
                            g_button_rs = rect;
                            g_has_button_rs = true;
                            break;
                        }
                    }
                }
            }
        }
        const std::uint32_t next_btn = config().gauge_toggle;
        if (next_btn != g_cached_gauge_toggle) {
            g_cached_gauge_toggle = next_btn;
            if (g_state == Atlas::Ready && next_btn != 0u) {
                const std::string icon = atlas_button_icon(button_name(next_btn));
                for (const auto& [name, rect] : g_atlas_icons) {
                    if (name == icon) {
                        g_button = rect;
                        break;
                    }
                }
            }
        }
    }

    const bool in_car_visible = s.vehicle() == InVehicle::Yes && !s.screen_hidden.load(kRelaxed);
    const bool active_gauge = s.gauge_ready.load(kRelaxed) && g_cached_gauge_toggle != 0u;
    const bool want_gauge = active_gauge && s.gauge_prompt.load(kRelaxed) && in_car_visible;
    const std::uint32_t gauge_action = active_gauge ? control_action_for_button(g_cached_gauge_toggle) : 0u;

    const bool active_mode = g_cached_mode_switch != 0u;
    const bool want_mode = active_mode && s.mode_switch_prompt.load(kRelaxed) && in_car_visible;
    const std::uint32_t mode_action = active_mode ? control_action_for_button(g_cached_mode_switch) : 0u;

    // Register CAR GAUGE first, then TOGGLE TRANSMISSION (low priority so any
    // world/marker prompt using the same button automatically hides it and takes priority).
    const bool gauge_native = active_gauge
                                  ? step_native_prompt(g_gauge_slot, want_gauge, gauge_action, g_cached_gauge_toggle)
                                  : (hide_prompt_slot(g_gauge_slot), true);
    const bool mode_native = active_mode
                                 ? step_native_prompt(g_mode_slot, want_mode, mode_action, g_cached_mode_switch, true)
                                 : (hide_prompt_slot(g_mode_slot), true);
    if (gauge_native && mode_native) return;

    const bool need_atlas_gauge = active_gauge && !gauge_native && want_gauge;
    const bool need_atlas_mode = active_mode && !mode_native && want_mode && g_has_button_rs;
    const bool want_atlas = need_atlas_gauge || need_atlas_mode;
    if (!g_has_game_atlas_api) return;
    ensure_atlas_prompt_observer();
    if (g_state == Atlas::Asking) ask_for_atlas(dt);
    if (g_state != Atlas::Ready) return;

    const double step = std::min(std::max(dt, 0.0), 0.1);
    // Match native camera-menu rows measured frame-by-frame at 60fps:
    // snap to 1.0 ~33ms after opening, hold at 1.0 for ~115ms after releasing DOWN, then snap off.
    if (want_atlas) {
        g_latched_atlas_gauge = need_atlas_gauge;
        g_latched_atlas_mode = need_atlas_mode;
        g_hide_hold = 0.0;
        if (!g_shown) {
            g_show_delay += step;
            if (g_show_delay >= 0.033) g_shown = true;
        }
    } else {
        g_show_delay = 0.0;
        if (g_shown) {
            g_hide_hold += step;
            if (g_hide_hold >= 0.115) g_shown = false;
        }
    }
    g_alpha = g_shown ? 1.0f : 0.0f;
    if (!g_shown) {
        g_last_frame = -1;
        return;
    }

    PromptPlace place = hud_prompt_place();
    if (!(place.vw > 0.0f && place.vh > 0.0f)) place.vw = 1920.0f, place.vh = 1080.0f;

    // Dynamically shift above extra prompts registered on prompt_mgr (CAMERA, FIRST PERSON,
    // CINEMATIC) plus REMOVE DESTINATION (MAP::IS_WAYPOINT_ACTIVE). Freeze the latched row
    // offset while fading out after releasing DOWN so the prompt never jumps mid-fade.
    if (std::fabs(place.y_pct - kDefaultPromptY) < 0.05f) {
        if (want_atlas) {
            g_latched_extra_rows = observed_extra_prompt_rows(now_ms(), s.live_log.load(kRelaxed));
        }
        if (g_latched_extra_rows != 0) {
            place.y_pct -= static_cast<float>(g_latched_extra_rows) * (kPromptPitch / 1080.0f) * 100.0f;
        }
    }

    // A sprite lasts one game frame: once per frame (VISE may tick twice in
    // one). VISE ticks at most tick_hz times a second (vise.ini), so above that
    // frame rate some frames get no prompt: it flickers. Say so once.
    vise_native_ctx_v1 fc{};
    if (call(game::native::kGetFrameCount, fc) && fc.return_count >= 1) {
        const auto frame = static_cast<std::int32_t>(static_cast<std::uint32_t>(fc.returns[0]));
        if (frame == g_last_frame) return;
        if (g_last_frame >= 0 && frame - g_last_frame > 1 && ++g_skipped == 30)
            MT_INFO(
                "hud: VISE's script ticks skip game frames, so the gauge button's prompt flickers; "
                "tick_hz = 240 in vise.ini (the game's frame rate or more) draws it every frame");
        g_last_frame = frame;
    }

    const float row_step_pct = (kPromptPitch / 1080.0f) * 100.0f;
    float next_y_pct = place.y_pct;
    if (g_latched_atlas_gauge) {
        const PromptRow row = prompt_row(place.vw, place.vh, place.x_pct, next_y_pct);
        const auto sprites = prompt_sprites(g_font, g_button, g_button_a, g_atlas_w, g_atlas_h, row, kWord, g_alpha);
        for (const Sprite& sp : sprites) {
            if (!draw(sp, place.vw, place.vh)) {
                g_state = Atlas::Never;
                MT_WARN("hud: the game's sprite call failed; gauge button prompt off");
                return;
            }
        }
        next_y_pct -= row_step_pct;
    }
    if (g_latched_atlas_mode && g_has_button_rs) {
        const PromptRow row = prompt_row(place.vw, place.vh, place.x_pct, next_y_pct);
        const auto sprites =
            prompt_sprites(g_font, g_button_rs, g_button_a, g_atlas_w, g_atlas_h, row, kModeWord, g_alpha);
        for (const Sprite& sp : sprites) {
            if (!draw(sp, place.vw, place.vh)) {
                g_state = Atlas::Never;
                MT_WARN("hud: the game's sprite call failed; gauge button prompt off");
                return;
            }
        }
    }
}

}  // namespace

void game_prompt_install(const vise_host_api_v1* host) {
    if (host == nullptr || vise_handle_valid(g_tick)) return;

    g_cached_cfg_gen = shared().config_gen.load(std::memory_order_acquire);
    g_cached_gauge_toggle = config().gauge_toggle;
    g_cached_mode_switch = config().hands_off_mode_switch;
    g_cached_gauge_init = true;
    g_atlas_icons.clear();
    g_has_button_rs = false;

    g_gauge_slot = PromptSlot{kWordZ};
    g_mode_slot = PromptSlot{kModeWordZ};
    g_has_text_key_api = false;
    g_text_prompt_failed = false;
    g_has_native_prompt_api = false;
    g_native_failed = false;
    g_has_game_atlas_api = false;

    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    const auto get = core ? reinterpret_cast<GetGameUiFn>(GetProcAddress(core, "vise_core_get_gameui_api")) : nullptr;
    constexpr std::size_t kAtlasNeeded =
        offsetof(vise_gameui_api_v1, game_atlas) + sizeof(vise_gameui_api_v1::game_atlas);
    constexpr std::size_t kTextKeyNeeded =
        offsetof(vise_gameui_api_v1, text_key_release) + sizeof(vise_gameui_api_v1::text_key_release);
    constexpr std::size_t kPromptNeeded =
        offsetof(vise_gameui_api_v1, prompt_shown) + sizeof(vise_gameui_api_v1::prompt_shown);
    vise_gameui_api_v1 ui{};
    if (get != nullptr && get(&ui, static_cast<std::uint32_t>(sizeof(ui))) != 0) {
        ui.size = std::min<std::uint32_t>(ui.size, static_cast<std::uint32_t>(sizeof(ui)));
        if (ui.version == VISE_GAMEUI_API_VERSION && ui.ctx != nullptr) {
            g_has_game_atlas_api = ui.size >= kAtlasNeeded && ui.game_atlas != nullptr;
            g_has_text_key_api = ui.size >= kTextKeyNeeded && ui.text_key != nullptr && ui.text_key_release != nullptr;
            g_has_native_prompt_api = ui.size >= kPromptNeeded && ui.prompt_show_for != nullptr &&
                                      ui.prompt_hide != nullptr && ui.prompt_shown != nullptr;
        }
    }
    if (!g_has_text_key_api && !g_has_native_prompt_api && !g_has_game_atlas_api) {
        MT_INFO("hud: neither VISE GameUI prompt nor game atlas is available; no gauge button prompt");
        return;
    }
    if (g_has_text_key_api) {
        MT_INFO("hud: using HUD::UI_PROMPT_SET_TEXT + VISE text_key() for gauge toggle prompt");
    } else if (g_has_native_prompt_api) {
        MT_INFO("hud: using VISE GameUI prompt_show_for() for gauge toggle prompt");
    }

    g_host = host;
    g_ui = ui;
    g_state = Atlas::Asking;
    g_wait = 0.0;
    g_alpha = 0.0f;
    g_show_delay = 0.0;
    g_hide_hold = 0.0;
    g_shown = false;
    g_latched_atlas_gauge = false;
    g_latched_atlas_mode = false;
    g_latched_extra_rows = 0;
    g_last_frame = -1;
    g_skipped = 0;
    g_observer_initialized = false;
    if (host->register_tick(host->ctx, &tick, nullptr, &g_tick) != VISE_OK) {
        g_tick = {};
        MT_WARN("hud: register_tick failed; no gauge button prompt");
        return;
    }

    // Only install the fallback prompt observer at startup when VISE GameUI native prompts
    // cannot handle the configured gauge_toggle button; otherwise defer hooking
    // register_prompt unless prompt_show_for fails at runtime.
    if (g_cached_gauge_toggle != 0u &&
        ((!g_has_text_key_api && !g_has_native_prompt_api) || control_action_for_button(g_cached_gauge_toggle) == 0u)) {
        ensure_atlas_prompt_observer();
    }
}

void game_prompt_shutdown(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_reg_prompt_hook) && host != nullptr && host->unregister_hook != nullptr) {
        if (const vise_status_t st = host->unregister_hook(host->ctx, g_reg_prompt_hook); st != VISE_OK) {
            MT_WARN("hud: register_prompt unregister_hook returned %s", vise_status_name(st));
        }
    }
    g_reg_prompt_hook = {};
    // Keep g_reg_prompt_orig non-null so any in-flight trampoline call cannot jump to 0x0.
    g_has_prompt_stack_api = false;
    g_observer_initialized = false;
    g_prompt_mgr_global.store(0, kRelaxed);
    g_fp_prompt_seen_ms.store(0, kRelaxed);
    g_last_logged_mask.store(0, kRelaxed);
    for (auto& slot : g_seen_prompts) {
        slot.hash.store(0, kRelaxed);
        slot.seen_ms.store(0, kRelaxed);
        slot.baseline_ms.store(0, kRelaxed);
    }
    if (vise_handle_valid(g_tick) && host != nullptr && host->unregister_tick != nullptr) {
        host->unregister_tick(host->ctx, g_tick);
    }
    g_tick = {};
    shutdown_prompt_slot(g_gauge_slot);
    shutdown_prompt_slot(g_mode_slot);
    g_atlas_icons.clear();
    g_has_button_rs = false;
    g_cached_gauge_init = false;
    g_cached_mode_switch = false;
    g_has_text_key_api = false;
    g_text_prompt_failed = false;
    g_has_native_prompt_api = false;
    g_native_failed = false;
    g_has_game_atlas_api = false;
    g_show_delay = 0.0;
    g_hide_hold = 0.0;
    g_shown = false;
    g_latched_atlas_gauge = false;
    g_latched_atlas_mode = false;
    g_latched_extra_rows = 0;
    g_state = Atlas::Asking;
    g_host = nullptr;
}

}  // namespace mt::plugin
