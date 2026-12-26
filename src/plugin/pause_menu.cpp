#include "plugin/pause_menu.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "core/hud_layout.hpp"
#include "core/pause_menu_logic.hpp"
#include "plugin/button_icons.hpp"
#include "plugin/host_log.hpp"
#include "plugin/hud.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/sony_hid.hpp"
#include "plugin/vise_ui_bridge.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

constexpr float kFadeInSec = 0.16f;
constexpr float kFadeOutSec = 0.16f;
constexpr float kBackReleaseSettleSec = 0.08f;
constexpr float kBackReleaseMaxWaitSec = 0.65f;
constexpr std::uint64_t kPauseTickStaleMs = 120;

// VISE text weights (ABI 1.8) & gradient directions (ABI 1.10).
constexpr std::int32_t kWeightRegular = VISE_TEXT_WEIGHT_REGULAR;
constexpr std::int32_t kWeightBold = VISE_TEXT_WEIGHT_BOLD;
constexpr std::int32_t kGradHorizontal = 0;
constexpr std::int32_t kGradVertical = 1;

const vise_host_api_v1* g_host = nullptr;
std::wstring g_ini_path;
bool g_overlay_draw = false;
bool g_has_pause_cap = false;

vise_handle_t g_pause_entry{};
vise_handle_t g_hud{};
vise_handle_t g_key{};
vise_handle_t g_tick{};

std::mutex g_mu;
PauseMenuState g_state;
std::atomic<bool> g_open{false};
std::atomic<bool> g_visible{false};
std::atomic<bool> g_input_is_gamepad{false};
std::atomic<std::uint8_t> g_gamepad_kind{0};  // 0 = Xbox, 1 = PlayStation, 2 = Nintendo
std::atomic<bool> g_input_device_init{false};
std::atomic<std::uint64_t> g_last_tick_ms{0};

std::uint64_t monotonic_ms() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());
}

bool is_gameplay_paused() {
    const std::uint64_t last = g_last_tick_ms.load(std::memory_order_relaxed);
    if (last == 0) return true;
    const std::uint64_t now = monotonic_ms();
    return now >= last && (now - last) >= kPauseTickStaleMs;
}

enum class AnimKind : std::uint8_t { Hidden, FadingIn, FadingOut };
struct AnimState {
    AnimKind kind = AnimKind::Hidden;
    TimePoint started{};
    bool back_released = false;
    TimePoint back_released_at{};
    PauseMenuState snapshot{};
} g_anim;

// ---- Gamepad / Keyboard / Mouse pollers (render thread, while paused) --------

constexpr std::uint16_t kPadUp = 0x0001;
constexpr std::uint16_t kPadDown = 0x0002;
constexpr std::uint16_t kPadLeft = 0x0004;
constexpr std::uint16_t kPadRight = 0x0008;
constexpr std::uint16_t kPadLB = 0x0100;
constexpr std::uint16_t kPadRB = 0x0200;
constexpr std::uint16_t kPadA = 0x1000;
constexpr std::uint16_t kPadB = 0x2000;
constexpr std::uint16_t kPadX = 0x4000;
constexpr std::uint16_t kPadY = 0x8000;
constexpr std::int16_t kStickDeadzone = 16000;

struct XInputGamepad {
    std::uint16_t buttons;
    std::uint8_t left_trigger;
    std::uint8_t right_trigger;
    std::int16_t thumb_lx;
    std::int16_t thumb_ly;
    std::int16_t thumb_rx;
    std::int16_t thumb_ry;
};
struct XInputState {
    std::uint32_t packet_number;
    XInputGamepad gamepad;
};
using XInputGetStateFn = std::uint32_t(WINAPI*)(std::uint32_t, XInputState*);

struct Sdl3PadApi {
    std::uint32_t* (*get_gamepads)(int*);
    void* (*get_gamepad_from_id)(std::uint32_t);
    bool (*get_button)(void*, int);
    std::int16_t (*get_axis)(void*, int);
    int (*get_type)(void*);
    void (*sdl_free)(void*);
    bool ready = false;
};

Sdl3PadApi resolve_sdl3_pad() {
    static Sdl3PadApi api = [] {
        Sdl3PadApi a{};
        HMODULE h = GetModuleHandleW(L"SDL3.dll");
        if (!h) return a;
        a.get_gamepads = reinterpret_cast<decltype(a.get_gamepads)>(GetProcAddress(h, "SDL_GetGamepads"));
        a.get_gamepad_from_id =
            reinterpret_cast<decltype(a.get_gamepad_from_id)>(GetProcAddress(h, "SDL_GetGamepadFromID"));
        a.get_button = reinterpret_cast<decltype(a.get_button)>(GetProcAddress(h, "SDL_GetGamepadButton"));
        a.get_axis = reinterpret_cast<decltype(a.get_axis)>(GetProcAddress(h, "SDL_GetGamepadAxis"));
        a.get_type = reinterpret_cast<decltype(a.get_type)>(GetProcAddress(h, "SDL_GetGamepadType"));
        a.sdl_free = reinterpret_cast<decltype(a.sdl_free)>(GetProcAddress(h, "SDL_free"));
        a.ready = a.get_gamepads && a.get_gamepad_from_id && a.get_button && a.get_axis && a.sdl_free;
        return a;
    }();
    return api;
}

std::uint8_t classify_sdl3_gamepad_type(int sdl_type) {
    // SDL_GamepadType: 4=PS3, 5=PS4, 6=PS5; 7=Switch Pro, 8/9/10=Joy-Con.
    if (sdl_type == 4 || sdl_type == 5 || sdl_type == 6) return 1;
    if (sdl_type == 7 || sdl_type == 8 || sdl_type == 9 || sdl_type == 10) return 2;
    return 0;
}

XInputGetStateFn resolve_xinput() {
    static XInputGetStateFn fn = []() -> XInputGetStateFn {
        for (const wchar_t* dll : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
            HMODULE h = GetModuleHandleW(dll);
            if (!h) h = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!h) continue;
            if (auto* p = reinterpret_cast<XInputGetStateFn>(GetProcAddress(h, "XInputGetState"))) return p;
        }
        return nullptr;
    }();
    return fn;
}

std::atomic<std::uint32_t> g_last_sdl_active_id{0};

std::uint16_t poll_sdl3_mask(bool& any_connected) {
    const Sdl3PadApi api = resolve_sdl3_pad();
    if (!api.ready) return 0;
    int count = 0;
    std::uint32_t* ids = api.get_gamepads(&count);
    if (!ids || count <= 0) {
        if (ids) api.sdl_free(ids);
        return 0;
    }
    std::uint16_t mask = 0;
    const std::uint32_t last_active = g_last_sdl_active_id.load(std::memory_order_relaxed);
    std::optional<std::uint8_t> fallback_kind;
    for (int i = 0; i < count; ++i) {
        // Read only pads already opened by the host (never open/close SDL handles on DX12 Present).
        void* pad = api.get_gamepad_from_id(ids[i]);
        if (!pad) continue;
        any_connected = true;
        std::uint16_t pad_mask = 0;
        if (api.get_button(pad, 0)) pad_mask |= kPadA;
        if (api.get_button(pad, 1)) pad_mask |= kPadB;
        if (api.get_button(pad, 2)) pad_mask |= kPadX;
        if (api.get_button(pad, 3)) pad_mask |= kPadY;
        if (api.get_button(pad, 9)) pad_mask |= kPadLB;
        if (api.get_button(pad, 10)) pad_mask |= kPadRB;
        if (api.get_button(pad, 11)) pad_mask |= kPadUp;
        if (api.get_button(pad, 12)) pad_mask |= kPadDown;
        if (api.get_button(pad, 13)) pad_mask |= kPadLeft;
        if (api.get_button(pad, 14)) pad_mask |= kPadRight;
        const std::int16_t lx = api.get_axis(pad, 0);
        const std::int16_t ly = api.get_axis(pad, 1);
        if (ly < -kStickDeadzone)
            pad_mask |= kPadUp;
        else if (ly > kStickDeadzone)
            pad_mask |= kPadDown;
        if (lx < -kStickDeadzone)
            pad_mask |= kPadLeft;
        else if (lx > kStickDeadzone)
            pad_mask |= kPadRight;
        if (api.get_type) {
            const std::uint8_t k = classify_sdl3_gamepad_type(api.get_type(pad));
            if (pad_mask != 0) {
                g_last_sdl_active_id.store(ids[i], std::memory_order_relaxed);
                g_gamepad_kind.store(k, std::memory_order_relaxed);
            } else if (ids[i] == last_active || !fallback_kind) {
                fallback_kind = k;
            }
        }
        mask |= pad_mask;
    }
    if (mask == 0 && fallback_kind) {
        g_gamepad_kind.store(*fallback_kind, std::memory_order_relaxed);
    }
    api.sdl_free(ids);
    return mask;
}

constexpr std::uint64_t kXInputEmptyRetryMs = 2000u;
std::array<std::atomic<std::uint64_t>, 4> g_xinput_next_probe_ms{};

std::uint16_t poll_xinput_mask(bool& any_connected) {
    auto fn = resolve_xinput();
    if (!fn) return 0;
    const std::uint64_t now = monotonic_ms();
    std::uint16_t mask = 0;
    for (std::uint32_t u = 0; u < 4; ++u) {
        const std::uint64_t next = g_xinput_next_probe_ms[u].load(std::memory_order_relaxed);
        if (next != 0 && now < next) continue;
        XInputState st{};
        if (fn(u, &st) != 0) {
            g_xinput_next_probe_ms[u].store(now + kXInputEmptyRetryMs, std::memory_order_relaxed);
            continue;
        }
        g_xinput_next_probe_ms[u].store(0, std::memory_order_relaxed);
        any_connected = true;
        mask |= st.gamepad.buttons &
                (kPadUp | kPadDown | kPadLeft | kPadRight | kPadLB | kPadRB | kPadA | kPadB | kPadX | kPadY);
        if (st.gamepad.thumb_ly > kStickDeadzone)
            mask |= kPadUp;
        else if (st.gamepad.thumb_ly < -kStickDeadzone)
            mask |= kPadDown;
        if (st.gamepad.thumb_lx < -kStickDeadzone)
            mask |= kPadLeft;
        else if (st.gamepad.thumb_lx > kStickDeadzone)
            mask |= kPadRight;
    }
    return mask;
}

std::uint16_t poll_gameinput_mask(bool& any_connected) {
    const SharedState& s = shared();
    const std::uint64_t seen = s.gi_pause_seen_ms.load(std::memory_order_relaxed);
    if (seen == 0) return 0;
    const std::uint64_t now = now_ms();
    if (now < seen || (now - seen) > 500u) return 0;
    any_connected = true;
    return s.gi_pause_mask.load(std::memory_order_relaxed);
}

constexpr std::array<std::uint32_t, 16> kPolledVks = {
    VK_UP, 'W', VK_DOWN, 'S', VK_LEFT, 'A', VK_RIGHT, 'D', 'Q', 'E', 'X', 'R', VK_RETURN, VK_SPACE, VK_ESCAPE, VK_BACK};

std::atomic<std::uintptr_t> g_opened_fg{0};
std::atomic<std::uint64_t> g_last_kb_mouse_ms{0};
constexpr std::uint64_t kKbMouseGiHoldoffMs = 250u;

bool is_overlay_ex_style(DWORD ex_style) {
    constexpr DWORD kOverlayMask = WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    return (ex_style & kOverlayMask) != 0u;
}

bool modal_input_focus_allowed() {
    if (foreground_own_window() != nullptr) return true;
    HWND fg = GetForegroundWindow();
    const bool fg_is_overlay =
        fg != nullptr && is_overlay_ex_style(static_cast<DWORD>(GetWindowLongW(fg, GWL_EXSTYLE)));
    const bool visible = game_window_visible_unminimized();
    return is_menu_input_focused(false, reinterpret_cast<std::uintptr_t>(fg),
                                 g_opened_fg.load(std::memory_order_relaxed), fg_is_overlay, visible);
}

std::uintptr_t capture_open_external_fg() {
    if (foreground_own_window() != nullptr || !game_window_visible_unminimized()) return 0u;
    return reinterpret_cast<std::uintptr_t>(GetForegroundWindow());
}

void note_kb_mouse_activity() {
    g_last_kb_mouse_ms.store(monotonic_ms(), std::memory_order_relaxed);
}

bool any_tracked_key_or_modifier_down() {
    if ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0 || (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) return true;
    for (std::uint32_t vk : kPolledVks) {
        if ((GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0) return true;
    }
    return false;
}

bool kb_mouse_holdoff_active() {
    if (any_tracked_key_or_modifier_down()) {
        note_kb_mouse_activity();
        return true;
    }
    const std::uint64_t last = g_last_kb_mouse_ms.load(std::memory_order_relaxed);
    if (last == 0u) return false;
    const std::uint64_t now = monotonic_ms();
    return now >= last && (now - last) < kKbMouseGiHoldoffMs;
}

bool is_back_input_held() {
    if (!modal_input_focus_allowed()) return false;
    bool sdl_connected = false;
    bool xi_connected = false;
    const std::uint16_t sdl_mask = poll_sdl3_mask(sdl_connected);
    const std::uint16_t xi_mask = poll_xinput_mask(xi_connected);
    const auto [sony_mask, sony_connected] = sony_hid::buttons();
    const bool physical_active = (sdl_mask | xi_mask | sony_mask) != 0u;
    const bool kb_holdoff = kb_mouse_holdoff_active();
    bool raw_gi_connected = false;
    const std::uint16_t raw_gi_mask = (!physical_active && !kb_holdoff) ? poll_gameinput_mask(raw_gi_connected) : 0u;
    const auto [gi_mask, gi_connected] =
        filter_gameinput_fallback(physical_active, kb_holdoff, raw_gi_mask, raw_gi_connected);
    (void)gi_connected;
    const std::uint16_t pad_mask = sdl_mask | xi_mask | gi_mask | sony_mask;
    if ((pad_mask & kPadB) != 0) return true;
    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0) return true;
    if ((GetAsyncKeyState(VK_BACK) & 0x8000) != 0) return true;
    return false;
}

std::optional<PauseAction> action_from_dir(std::uint16_t dir) {
    if (dir & kPadUp) return PauseAction{PauseActionKind::Up, false};
    if (dir & kPadDown) return PauseAction{PauseActionKind::Down, false};
    if (dir & kPadLeft) return PauseAction{PauseActionKind::Left, false};
    if (dir & kPadRight) return PauseAction{PauseActionKind::Right, false};
    return std::nullopt;
}

struct PadPoller {
    std::uint16_t prev_mask = 0;
    bool was_focused = true;
    std::uint16_t repeat_dir = 0;
    bool has_repeat = false;
    TimePoint next_repeat{};

    void reset_on_open() {
        prev_mask = kPadA | kPadB;
        was_focused = modal_input_focus_allowed();
        repeat_dir = 0;
        has_repeat = false;
    }

    std::optional<PauseAction> poll() {
        if (!modal_input_focus_allowed()) {
            was_focused = false;
            repeat_dir = 0;
            has_repeat = false;
            return std::nullopt;
        }
        bool sdl_connected = false;
        bool xi_connected = false;
        const std::uint16_t sdl_mask = poll_sdl3_mask(sdl_connected);
        const std::uint16_t xi_mask = poll_xinput_mask(xi_connected);
        const auto [sony_mask, sony_connected] = sony_hid::buttons();
        const bool physical_active = (sdl_mask | xi_mask | sony_mask) != 0u;
        const bool kb_holdoff = kb_mouse_holdoff_active();
        bool raw_gi_connected = false;
        const std::uint16_t raw_gi_mask =
            (!physical_active && !kb_holdoff) ? poll_gameinput_mask(raw_gi_connected) : 0u;
        const auto [gi_mask, gi_connected] =
            filter_gameinput_fallback(physical_active, kb_holdoff, raw_gi_mask, raw_gi_connected);
        (void)gi_connected;
        if (sony_mask != 0 || (sony_connected && !sdl_connected && !xi_connected)) {
            g_gamepad_kind.store(1, std::memory_order_relaxed);
        } else if ((xi_mask != 0 || gi_mask != 0) && sdl_mask == 0 && !sony_connected) {
            g_gamepad_kind.store(0, std::memory_order_relaxed);
        }
        const std::uint16_t mask = sdl_mask | xi_mask | gi_mask | sony_mask;
        if (!was_focused) {
            was_focused = true;
            prev_mask = mask;
            return std::nullopt;
        }
        const std::uint16_t pressed = static_cast<std::uint16_t>(mask & ~prev_mask);
        prev_mask = mask;

        if (pressed & kPadB) {
            repeat_dir = 0;
            has_repeat = false;
            return PauseAction{PauseActionKind::Back, false};
        }
        if (pressed & kPadX) return PauseAction{PauseActionKind::HudPositions, false};
        if (pressed & kPadY) return PauseAction{PauseActionKind::ResetRow, false};
        if (pressed & kPadA) return PauseAction{PauseActionKind::Accept, false};
        const auto now = Clock::now();
        static TimePoint last_tab_switch{};
        if ((pressed & (kPadLB | kPadRB)) != 0) {
            if (now - last_tab_switch >= std::chrono::milliseconds(180)) {
                last_tab_switch = now;
                return PauseAction{(pressed & kPadLB) ? PauseActionKind::PrevTab : PauseActionKind::NextTab, false};
            }
            return std::nullopt;
        }
        const bool a_held = (mask & kPadA) != 0;
        const std::uint16_t dir_bits = mask & (kPadUp | kPadDown | kPadLeft | kPadRight);
        const std::uint16_t dir_pressed = pressed & (kPadUp | kPadDown | kPadLeft | kPadRight);
        if (dir_pressed != 0) {
            repeat_dir = dir_pressed;
            has_repeat = true;
            next_repeat = now + std::chrono::milliseconds(320);
            auto act = action_from_dir(dir_pressed);
            if (act && a_held && (act->kind == PauseActionKind::Left || act->kind == PauseActionKind::Right)) {
                act->fast = true;
            }
            return act;
        }
        if (has_repeat && repeat_dir != 0 && (dir_bits & repeat_dir) != 0) {
            if (now >= next_repeat) {
                next_repeat = now + std::chrono::milliseconds(65);
                auto act = action_from_dir(repeat_dir);
                if (act && a_held && (act->kind == PauseActionKind::Left || act->kind == PauseActionKind::Right)) {
                    act->fast = true;
                }
                return act;
            }
        } else {
            repeat_dir = 0;
            has_repeat = false;
        }
        return std::nullopt;
    }
} g_pad_poller;

std::optional<PauseAction> action_from_vk(std::uint32_t vk, std::uint32_t mods) {
    if ((mods & (VISE_KEY_MOD_CTRL | VISE_KEY_MOD_ALT)) != 0u) return std::nullopt;
    const bool fast = (mods & VISE_KEY_MOD_SHIFT) != 0;
    switch (vk) {
        case VK_UP:
        case 'W':
            return PauseAction{PauseActionKind::Up, false};
        case VK_DOWN:
        case 'S':
            return PauseAction{PauseActionKind::Down, false};
        case VK_LEFT:
        case 'A':
            return PauseAction{PauseActionKind::Left, fast};
        case VK_RIGHT:
        case 'D':
            return PauseAction{PauseActionKind::Right, fast};
        case 'Q':
            return PauseAction{PauseActionKind::PrevTab, false};
        case 'E':
            return PauseAction{PauseActionKind::NextTab, false};
        case 'X':
            return PauseAction{PauseActionKind::HudPositions, false};
        case 'R':
            return PauseAction{PauseActionKind::ResetRow, false};
        case VK_RETURN:
        case VK_SPACE:
            return PauseAction{PauseActionKind::Accept, false};
        case VK_ESCAPE:
        case VK_BACK:
            return PauseAction{PauseActionKind::Back, false};
        default:
            return std::nullopt;
    }
}

struct KeyPoller {
    std::uint16_t prev_mask = 0;
    bool was_ready = false;
    bool ignoring = false;
    TimePoint ignore_until{};
    std::array<TimePoint, 16> last_polled{};
    std::array<bool, 16> has_polled{};

    struct Sample {
        std::uint16_t mask = 0;
        std::uint32_t mods = 0;
        bool ready = false;
    };

    static Sample sample() {
        if (!modal_input_focus_allowed()) return {0u, 0u, false};
        const bool mods_down =
            (GetAsyncKeyState(VK_MENU) & 0x8000) != 0 || (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        std::uint16_t mask = 0;
        for (std::size_t i = 0; i < kPolledVks.size(); ++i) {
            if ((GetAsyncKeyState(static_cast<int>(kPolledVks[i])) & 0x8000) != 0)
                mask |= static_cast<std::uint16_t>(1u << i);
        }
        std::uint32_t mods = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? VISE_KEY_MOD_SHIFT : 0u;
        if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) mods |= VISE_KEY_MOD_CTRL;
        if ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) mods |= VISE_KEY_MOD_ALT;
        return {mask, mods, !mods_down};
    }

    void reset_on_open() {
        const Sample s = sample();
        prev_mask = s.mask;
        was_ready = s.ready;
        ignoring = true;
        ignore_until = Clock::now() + std::chrono::milliseconds(160);
        has_polled.fill(false);
    }

    bool accept_from_vise(std::uint32_t vk) {
        const auto now = Clock::now();
        for (std::size_t i = 0; i < kPolledVks.size(); ++i) {
            if (kPolledVks[i] == vk) {
                prev_mask |= static_cast<std::uint16_t>(1u << i);
                if (ignoring && now < ignore_until) return false;
                if (has_polled[i] && now - last_polled[i] < std::chrono::milliseconds(80)) return false;
                return true;
            }
        }
        if (ignoring && now < ignore_until) return false;
        return true;
    }

    void poll(std::vector<PauseAction>& out) {
        const Sample s = sample();
        if (!s.ready) {
            prev_mask = s.mask;
            was_ready = false;
            return;
        }
        if (!was_ready) {
            prev_mask = s.mask;
            was_ready = true;
            return;
        }
        const auto now = Clock::now();
        if (ignoring && now < ignore_until) {
            prev_mask = s.mask;
            return;
        }
        ignoring = false;
        const std::uint16_t pressed = static_cast<std::uint16_t>(s.mask & ~prev_mask);
        prev_mask = s.mask;
        for (std::size_t i = 0; i < kPolledVks.size(); ++i) {
            if (pressed & (1u << i)) {
                if (auto act = action_from_vk(kPolledVks[i], s.mods)) {
                    last_polled[i] = now;
                    has_polled[i] = true;
                    out.push_back(*act);
                }
            }
        }
    }
} g_key_poller;

struct MouseTracker {
    float last_x = -1.0f;
    float last_y = -1.0f;
    bool prev_down = false;
    int dragging_row = -1;

    void reset_on_open() {
        prev_down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        dragging_row = -1;
        last_x = -1.0f;
        last_y = -1.0f;
    }

    struct Sample {
        float x = 0, y = 0;
        bool just_pressed = false;
        bool down = false;
        bool moved = false;
    };

    std::optional<Sample> query(float vw, float vh) {
        auto reset_lost_focus = [&]() -> std::optional<Sample> {
            prev_down = false;
            dragging_row = -1;
            return std::nullopt;
        };
        if (!modal_input_focus_allowed() && !game_input_focus_allowed()) return reset_lost_focus();
        HWND target = foreground_own_window();
        if (!target) target = find_game_window();
        if (!target) return reset_lost_focus();
        POINT pt{};
        if (!GetCursorPos(&pt) || !ScreenToClient(target, &pt)) return reset_lost_focus();
        RECT rc{};
        if (!GetClientRect(target, &rc)) return reset_lost_focus();
        const float cw = static_cast<float>(rc.right - rc.left);
        const float ch = static_cast<float>(rc.bottom - rc.top);
        if (!(cw > 0.0f && ch > 0.0f)) return std::nullopt;
        const float mx = static_cast<float>(pt.x) * (vw / cw);
        const float my = static_cast<float>(pt.y) * (vh / ch);
        const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool just_pressed = down && !prev_down;
        const bool moved = (last_x >= 0.0f) && (std::fabs(mx - last_x) > 1.5f || std::fabs(my - last_y) > 1.5f);
        if (just_pressed || moved) note_kb_mouse_activity();
        last_x = mx;
        last_y = my;
        prev_down = down;
        if (!down) dragging_row = -1;
        return Sample{mx, my, just_pressed, down, moved};
    }
} g_mouse;

// ---- Config persistence & live application (background writer, never on Present) ----

constexpr std::uint64_t kIniFlushDebounceMs = 300u;
std::mutex g_ini_writer_mu;
std::condition_variable g_ini_writer_cv;
bool g_ini_writer_dirty = false;
bool g_ini_writer_stop = false;
TimePoint g_ini_writer_due{};
PauseMenuState g_ini_writer_state{};
std::thread g_ini_writer_thread;
std::atomic<bool> g_need_icon_release{false};

void write_pause_state_to_ini_file(const PauseMenuState& st) {
    if (g_ini_path.empty()) return;
    const auto existing = read_text_file(g_ini_path);
    const std::string next =
        update_ini_from_pause_state(existing ? std::string_view(*existing) : std::string_view{}, st);
    const std::wstring tmp_path = g_ini_path + L".tmp." + std::to_wstring(GetCurrentThreadId());
    bool wrote = false;
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (out) {
            out.write(next.data(), static_cast<std::streamsize>(next.size()));
            out.flush();
            wrote = out.good();
        }
    }
    if (wrote &&
        MoveFileExW(tmp_path.c_str(), g_ini_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        hud_mark_ini_synced();
        return;
    }
    DeleteFileW(tmp_path.c_str());
    std::ofstream direct(g_ini_path, std::ios::binary | std::ios::trunc);
    if (direct) {
        direct.write(next.data(), static_cast<std::streamsize>(next.size()));
        direct.close();
        hud_mark_ini_synced();
    }
}

void ini_writer_loop() {
    while (true) {
        PauseMenuState snapshot{};
        {
            std::unique_lock<std::mutex> lock(g_ini_writer_mu);
            g_ini_writer_cv.wait(lock, [] { return g_ini_writer_stop || g_ini_writer_dirty; });
            while (!g_ini_writer_stop && g_ini_writer_dirty) {
                const auto now = Clock::now();
                if (now >= g_ini_writer_due) break;
                g_ini_writer_cv.wait_until(lock, g_ini_writer_due);
            }
            if (!g_ini_writer_dirty) {
                if (g_ini_writer_stop) break;
                continue;
            }
            snapshot = g_ini_writer_state;
            g_ini_writer_dirty = false;
        }
        write_pause_state_to_ini_file(snapshot);
    }
}

void start_ini_writer() {
    std::lock_guard<std::mutex> lock(g_ini_writer_mu);
    if (!g_ini_writer_thread.joinable()) {
        g_ini_writer_stop = false;
        g_ini_writer_thread = std::thread(ini_writer_loop);
    }
}

void request_ini_flush_now() {
    {
        std::lock_guard<std::mutex> lock(g_ini_writer_mu);
        if (!g_ini_writer_dirty) return;
        g_ini_writer_due = Clock::now();
    }
    g_ini_writer_cv.notify_one();
}

void stop_ini_writer() {
    std::thread worker;
    {
        std::lock_guard<std::mutex> lock(g_ini_writer_mu);
        g_ini_writer_stop = true;
        worker = std::move(g_ini_writer_thread);
    }
    g_ini_writer_cv.notify_all();
    if (worker.joinable()) worker.join();
    // Flush any state queued if the thread was never started.
    PauseMenuState tail{};
    bool has_tail = false;
    {
        std::lock_guard<std::mutex> lock(g_ini_writer_mu);
        if (g_ini_writer_dirty) {
            tail = g_ini_writer_state;
            g_ini_writer_dirty = false;
            has_tail = true;
        }
        g_ini_writer_stop = false;
    }
    if (has_tail) write_pause_state_to_ini_file(tail);
}

// Applies dirty changes live to atomics immediately and schedules a debounced background INI write.
// Must be called with `g_mu` held.
void flush_state_to_live_and_schedule_ini(PauseMenuState& st) {
    if (!st.dirty) return;
    st.dirty = false;

    Config updated = config();
    const GaugeMode prev_hud_start = updated.hud_start_mode;
    st.apply_to(updated);
    hud_apply_live_config(updated);
    set_config(updated);
    if (updated.input != InputMode::Gamepad) {
        shared().input_ready.store(true, std::memory_order_release);
    }
    if (updated.hud_start_mode != prev_hud_start) {
        shared().gauge_mode.store(static_cast<std::int8_t>(updated.hud_start_mode), std::memory_order_relaxed);
    }

    {
        std::lock_guard<std::mutex> lock(g_ini_writer_mu);
        g_ini_writer_state = st;
        g_ini_writer_due = Clock::now() + std::chrono::milliseconds(kIniFlushDebounceMs);
        g_ini_writer_dirty = true;
    }
    g_ini_writer_cv.notify_one();
}

void sync_pause_entry();

void release_pause_page_to_host(bool restore_focus) {
    if (!g_host || !vise_handle_valid(g_pause_entry)) return;
    if (g_host->set_pause_page_active) g_host->set_pause_page_active(g_host->ctx, g_pause_entry, 0);
    if (restore_focus && g_host->return_to_pause_entry) g_host->return_to_pause_entry(g_host->ctx, g_pause_entry);
}

void close_pause_page_now(bool restore_focus) {
    request_ini_flush_now();
    g_open.store(false, std::memory_order_release);
    g_visible.store(false, std::memory_order_release);
    g_need_icon_release.store(true, std::memory_order_release);
    shared().pause_menu_open.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(g_mu);
        g_state.close();
        g_anim.kind = AnimKind::Hidden;
        g_anim.back_released = false;
    }
    release_pause_page_to_host(restore_focus);
}

// ---- Native two-column Settings drawing helpers ------------------------------

float g_scroll_y = 0.0f;

float ease_out_cubic(float t) {
    const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - u * u * u;
}

bool has_abi_110(const vise_draw_api_v1* d) {
    constexpr std::size_t kMinSize = offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(void*);
    return d->size >= kMinSize;
}

bool try_draw_gradient(const vise_draw_api_v1* d, float x, float y, float w, float h, float r0, float g0, float b0,
                       float a0, float r1, float g1, float b1, float a1, std::int32_t dir) {
    if (has_abi_110(d) && d->draw_rect_gradient != nullptr) {
        d->draw_rect_gradient(d->ctx, x, y, w, h, r0, g0, b0, a0, r1, g1, b1, a1, dir);
        return true;
    }
    return false;
}

void draw_crisp_text(const vise_draw_api_v1* d, float x, float y, std::string_view text, float size_px,
                     std::int32_t weight, float r, float g, float b, float a, std::int32_t align) {
    const float sx = std::round(x);
    const float sy = std::round(y);
    constexpr std::size_t kMinSize = offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*);
    if (d->size >= kMinSize && d->draw_text_px != nullptr) {
        d->draw_text_px(d->ctx, sx, sy, sv(text), std::round(size_px), weight, r, g, b, a, align);
        return;
    }
    d->draw_text(d->ctx, sx, sy, sv(text), size_px / 18.0f, r, g, b, a, align);
}

void draw_pause_backdrop(const vise_draw_api_v1* d, float alpha) {
    const float vw = d->viewport_width;
    const float vh = d->viewport_height;
    // Authentic native warm magenta-plum -> deep plum vertical gradient.
    constexpr float r0 = 0.486f, g0 = 0.255f, b0 = 0.467f;  // #7C4177
    constexpr float r1 = 0.298f, g1 = 0.149f, b1 = 0.341f;  // #4C2657
    if (try_draw_gradient(d, 0.0f, 0.0f, vw, vh, r0, g0, b0, alpha, r1, g1, b1, alpha, kGradVertical)) return;
    constexpr int kBands = 128;
    for (int i = 0; i < kBands; ++i) {
        const float y0 = std::round(static_cast<float>(i) * vh / static_cast<float>(kBands));
        const float y1 = std::round(static_cast<float>(i + 1) * vh / static_cast<float>(kBands));
        if (y1 <= y0) continue;
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(kBands);
        d->draw_rect(d->ctx, 0.0f, y0, vw, y1 - y0, r0 + (r1 - r0) * t, g0 + (g1 - g0) * t, b0 + (b1 - b0) * t, alpha,
                     0.0f);
    }
}

void draw_selected_row_bar(const vise_draw_api_v1* d, float x, float y, float w, float h, float alpha) {
    const float sy = std::round(y);
    const float sh = std::round(h);
    const float solid_w = std::round(w * 0.32f);
    const float fade_x = std::round(x) + solid_w;
    const float fade_w = std::max(0.0f, w - solid_w);
    if (fade_w > 0.0f && try_draw_gradient(d, fade_x, sy, fade_w, sh, 0.99f, 0.98f, 1.0f, 0.98f * alpha, 0.80f, 0.74f,
                                           0.84f, 0.28f * alpha, kGradHorizontal)) {
        d->draw_rect(d->ctx, std::round(x), sy, solid_w, sh, 0.99f, 0.98f, 1.0f, 0.98f * alpha, 0.0f);
        return;
    }
    constexpr int kSegs = 48;
    for (int i = 0; i < kSegs; ++i) {
        const float sx = std::round(x + static_cast<float>(i) * w / static_cast<float>(kSegs));
        const float nx = std::round(x + static_cast<float>(i + 1) * w / static_cast<float>(kSegs));
        if (nx <= sx) continue;
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(kSegs);
        const float fade = std::clamp((t - 0.32f) / 0.68f, 0.0f, 1.0f);
        d->draw_rect(d->ctx, sx, sy, nx - sx, sh, 0.99f - fade * 0.19f, 0.98f - fade * 0.24f, 1.0f - fade * 0.16f,
                     (0.98f - fade * 0.70f) * alpha, 0.0f);
    }
}

void draw_fading_rule(const vise_draw_api_v1* d, float x, float y, float w, float h, float r, float g, float b,
                      float max_alpha) {
    const float sy = std::round(y);
    const float sh = std::round(std::max(1.0f, h));
    if (try_draw_gradient(d, std::round(x), sy, std::round(w), sh, r, g, b, max_alpha, r, g, b, 0.0f, kGradHorizontal))
        return;
    constexpr int kSegs = 24;
    const float seg_w = w / static_cast<float>(kSegs);
    for (int i = 0; i < kSegs; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(kSegs);
        const float a = max_alpha * (1.0f - t) * (1.0f - t * 0.35f);
        if (a <= 0.002f) continue;
        const float sx = std::round(x + static_cast<float>(i) * seg_w);
        const float nx = std::round(x + static_cast<float>(i + 1) * seg_w);
        d->draw_rect(d->ctx, sx, sy, std::max(1.0f, nx - sx), sh, r, g, b, a, 0.0f);
    }
}

void draw_toggle_pill(const vise_draw_api_v1* d, float right_x, float ry, float row_h, bool on, bool selected, float s,
                      float alpha) {
    const float pill_w = std::round(48.0f * s);
    const float pill_h = std::round(24.0f * s);
    const float pill_x = std::round(right_x - pill_w);
    const float pill_y = std::round(ry + (row_h - pill_h) * 0.5f);
    const float pill_r = pill_h * 0.5f;

    if (on) {
        d->draw_rect(d->ctx, pill_x, pill_y, pill_w, pill_h, 0.937f, 0.459f, 0.663f, 0.96f * alpha, pill_r);
        if (d->draw_rect_outline) {
            d->draw_rect_outline(d->ctx, pill_x, pill_y, pill_w, pill_h, selected ? 0.16f : 1.0f,
                                 selected ? 0.11f : 0.94f, selected ? 0.22f : 0.98f, (selected ? 0.55f : 0.55f) * alpha,
                                 pill_r, std::max(1.0f, 1.2f * s));
        }
    } else {
        const float bg_r = selected ? 0.48f : 0.31f;
        const float bg_g = selected ? 0.42f : 0.22f;
        const float bg_b = selected ? 0.52f : 0.36f;
        d->draw_rect(d->ctx, pill_x, pill_y, pill_w, pill_h, bg_r, bg_g, bg_b, 0.65f * alpha, pill_r);
        if (d->draw_rect_outline) {
            d->draw_rect_outline(d->ctx, pill_x, pill_y, pill_w, pill_h, selected ? 0.18f : 0.92f,
                                 selected ? 0.14f : 0.88f, selected ? 0.24f : 0.96f, (selected ? 0.65f : 0.52f) * alpha,
                                 pill_r, std::max(1.0f, 1.2f * s));
        }
    }

    const float knob_d = std::round(18.0f * s);
    const float knob_pad = std::round((pill_h - knob_d) * 0.5f);
    const float knob_x = on ? (pill_x + pill_w - knob_d - knob_pad) : (pill_x + knob_pad);
    const float knob_y = pill_y + knob_pad;
    d->draw_rect(d->ctx, knob_x, knob_y, knob_d, knob_d, 0.99f, 0.98f, 1.0f, alpha, knob_d * 0.5f);
    if (d->draw_rect_outline) {
        d->draw_rect_outline(d->ctx, knob_x, knob_y, knob_d, knob_d, 0.16f, 0.12f, 0.20f, 0.35f * alpha, knob_d * 0.5f,
                             1.0f);
    }
}

void draw_badge_glyph(const vise_draw_api_v1* d, float cx, float cy, float cap_h, std::string_view keycap,
                      bool is_circle_badge, bool ps_symbols, float kr, float kg, float kb, float s, float alpha) {
    if (is_circle_badge && ps_symbols) {
        if (keycap == "O" && d->draw_rect_outline) {
            const float rad = std::round(cap_h * 0.28f);
            d->draw_rect_outline(d->ctx, std::round(cx - rad), std::round(cy - rad), rad * 2.0f, rad * 2.0f, kr, kg, kb,
                                 alpha, rad, std::max(1.5f, 2.0f * s));
            return;
        }
        if (keycap == "SQ" && d->draw_rect_outline) {
            const float half = std::round(cap_h * 0.24f);
            d->draw_rect_outline(d->ctx, std::round(cx - half), std::round(cy - half), half * 2.0f, half * 2.0f, kr, kg,
                                 kb, alpha, 1.0f, std::max(1.5f, 2.0f * s));
            return;
        }
        if (keycap == "X" && d->draw_line) {
            const float arm = std::round(cap_h * 0.24f);
            const float lw = std::max(1.5f, 2.0f * s);
            d->draw_line(d->ctx, cx - arm, cy - arm, cx + arm, cy + arm, kr, kg, kb, alpha, lw);
            d->draw_line(d->ctx, cx + arm, cy - arm, cx - arm, cy + arm, kr, kg, kb, alpha, lw);
            return;
        }
        if (keycap == "TRI" && d->draw_line) {
            const float r = std::round(cap_h * 0.27f);
            const float lw = std::max(1.5f, 2.0f * s);
            const float top_y = cy - r;
            const float bot_y = cy + r * 0.82f;
            const float half_w = r * 0.96f;
            d->draw_line(d->ctx, cx, top_y, cx + half_w, bot_y, kr, kg, kb, alpha, lw);
            d->draw_line(d->ctx, cx + half_w, bot_y, cx - half_w, bot_y, kr, kg, kb, alpha, lw);
            d->draw_line(d->ctx, cx - half_w, bot_y, cx, top_y, kr, kg, kb, alpha, lw);
            return;
        }
    }
    const std::string_view display = (keycap == "DPAD_LR") ? "D-L/R" : (keycap == "DPAD_DOWN" ? "D-Down" : keycap);
    const float cap_text_size = (is_circle_badge ? 13.5f : 12.5f) * s;
    draw_crisp_text(d, cx, cy - cap_text_size * 0.5f - 0.5f * s, display, cap_text_size, kWeightBold, kr, kg, kb, alpha,
                    VISE_TEXT_ALIGN_CENTER);
}

float measure_crisp_text_w(const vise_draw_api_v1* d, std::string_view text, float size_px, std::int32_t weight) {
    if (text.empty()) return 0.0f;
    constexpr std::size_t kMinSize = offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*);
    if (d->size >= kMinSize && d->measure_text_px != nullptr) {
        float w = 0.0f, h = 0.0f;
        d->measure_text_px(d->ctx, sv(text), std::round(size_px), weight, &w, &h);
        if (w > 0.0f) return w;
    }
    return static_cast<float>(text.size()) * size_px * 0.52f;
}

std::optional<icons::IconId> icon_for_single(std::string_view keycap, bool is_pad, std::uint8_t gk) {
    using icons::IconId;
    if (!is_pad) {
        if (keycap.size() == 1u) {
            const char c = keycap[0];
            if (c >= 'A' && c <= 'Z') {
                return static_cast<IconId>(static_cast<std::size_t>(IconId::KeyA) + static_cast<std::size_t>(c - 'A'));
            }
            if (c >= '0' && c <= '9') {
                return static_cast<IconId>(static_cast<std::size_t>(IconId::Key0) + static_cast<std::size_t>(c - '0'));
            }
            switch (c) {
                case '[':
                    return IconId::KeyLBracket;
                case ']':
                    return IconId::KeyRBracket;
                case '-':
                    return IconId::KeyMinus;
                case '+':
                    return IconId::KeyPlus;
                case '=':
                    return IconId::KeyEquals;
                case '\\':
                    return IconId::KeyBackslash;
                case '\'':
                    return IconId::KeyApostrophe;
                case ',':
                    return IconId::KeyComma;
                case '.':
                    return IconId::KeyPeriod;
                case '/':
                    return IconId::KeySlash;
                case '`':
                    return IconId::KeyTilde;
                default:
                    break;
            }
        }
        if (keycap.size() >= 2u && keycap.size() <= 3u && keycap[0] == 'F') {
            int fnum = 0;
            bool digits = true;
            for (std::size_t i = 1; i < keycap.size(); ++i) {
                if (keycap[i] < '0' || keycap[i] > '9') {
                    digits = false;
                    break;
                }
                fnum = fnum * 10 + (keycap[i] - '0');
            }
            if (digits && fnum >= 1 && fnum <= 12) {
                return static_cast<IconId>(static_cast<std::size_t>(IconId::KeyF1) +
                                           static_cast<std::size_t>(fnum - 1));
            }
        }
        if (keycap.size() == 4u && keycap.substr(0, 3) == "Num" && keycap[3] >= '0' && keycap[3] <= '9') {
            return static_cast<IconId>(static_cast<std::size_t>(IconId::Key0) +
                                       static_cast<std::size_t>(keycap[3] - '0'));
        }
        if (keycap == "Num+") return IconId::KeyPlus;
        if (keycap == "Num-") return IconId::KeyMinus;
        if (keycap == "Esc") return IconId::KeyEsc;
        if (keycap == "Enter") return IconId::KeyEnter;
        if (keycap == "Shift") return IconId::KeyShift;
        if (keycap == "Tab") return IconId::KeyTab;
        if (keycap == "Back") return IconId::KeyBack;
        if (keycap == "Space") return IconId::KeySpace;
        if (keycap == "Arrows") return IconId::KeyArrows;
        if (keycap == "DPAD_LR") return IconId::KeyArrowsLr;
        if (keycap == "Up") return IconId::KeyUp;
        if (keycap == "Down") return IconId::KeyDown;
        if (keycap == "Left") return IconId::KeyLeft;
        if (keycap == "Right") return IconId::KeyRight;
        if (keycap == "PgUp") return IconId::KeyPgUp;
        if (keycap == "PgDn") return IconId::KeyPgDn;
        if (keycap == "Home") return IconId::KeyHome;
        if (keycap == "End") return IconId::KeyEnd;
        if (keycap == "Ins") return IconId::KeyIns;
        if (keycap == "Del") return IconId::KeyDel;
        if (keycap == "Mouse1") return IconId::MouseLeft;
        if (keycap == "Mouse2") return IconId::MouseRight;
        if (keycap == "Mouse3") return IconId::MouseMiddle;
        if (keycap == "Mouse4") return IconId::Mouse4;
        if (keycap == "Mouse5") return IconId::Mouse5;
        return std::nullopt;
    }
    if (gk == 1) {  // PlayStation
        if (keycap == "X") return IconId::PsCross;
        if (keycap == "O") return IconId::PsCircle;
        if (keycap == "SQ") return IconId::PsSquare;
        if (keycap == "TRI") return IconId::PsTriangle;
        if (keycap == "L1") return IconId::PsL1;
        if (keycap == "R1") return IconId::PsR1;
        if (keycap == "L2") return IconId::PsL2;
        if (keycap == "R2") return IconId::PsR2;
        if (keycap == "L3") return IconId::PsL3;
        if (keycap == "R3") return IconId::PsR3;
        if (keycap == "D-Up" || keycap == "UP") return IconId::PsDpadUp;
        if (keycap == "DPAD_DOWN" || keycap == "D-Down" || keycap == "DOWN") return IconId::PsDpadDown;
        if (keycap == "D-Left" || keycap == "LEFT") return IconId::PsDpadLeft;
        if (keycap == "D-Right" || keycap == "RIGHT") return IconId::PsDpadRight;
        if (keycap == "DPAD_LR") return IconId::PsDpadLr;
        if (keycap == "Share") return IconId::PsShare;
        if (keycap == "Options") return IconId::PsOptions;
    } else if (gk == 2) {  // Nintendo Switch
        if (keycap == "A") return IconId::SwitchA;
        if (keycap == "B") return IconId::SwitchB;
        if (keycap == "X") return IconId::SwitchX;
        if (keycap == "Y") return IconId::SwitchY;
        if (keycap == "L") return IconId::SwitchL;
        if (keycap == "R") return IconId::SwitchR;
        if (keycap == "ZL") return IconId::SwitchZl;
        if (keycap == "ZR") return IconId::SwitchZr;
        if (keycap == "L3" || keycap == "LS") return IconId::SwitchLs;
        if (keycap == "R3" || keycap == "RS") return IconId::SwitchRs;
        if (keycap == "D-Up" || keycap == "UP") return IconId::SwitchDpadUp;
        if (keycap == "DPAD_DOWN" || keycap == "D-Down" || keycap == "DOWN") return IconId::SwitchDpadDown;
        if (keycap == "D-Left" || keycap == "LEFT") return IconId::SwitchDpadLeft;
        if (keycap == "D-Right" || keycap == "RIGHT") return IconId::SwitchDpadRight;
        if (keycap == "DPAD_LR") return IconId::SwitchDpadLr;
        if (keycap == "-") return IconId::SwitchMinus;
        if (keycap == "+") return IconId::SwitchPlus;
    } else {  // Xbox
        if (keycap == "A") return IconId::XboxA;
        if (keycap == "B") return IconId::XboxB;
        if (keycap == "X") return IconId::XboxX;
        if (keycap == "Y") return IconId::XboxY;
        if (keycap == "LB") return IconId::XboxLb;
        if (keycap == "RB") return IconId::XboxRb;
        if (keycap == "LT") return IconId::XboxLt;
        if (keycap == "RT") return IconId::XboxRt;
        if (keycap == "L3" || keycap == "LS") return IconId::XboxLs;
        if (keycap == "R3" || keycap == "RS") return IconId::XboxRs;
        if (keycap == "D-Up" || keycap == "UP") return IconId::XboxDpadUp;
        if (keycap == "DPAD_DOWN" || keycap == "D-Down" || keycap == "DOWN") return IconId::XboxDpadDown;
        if (keycap == "D-Left" || keycap == "LEFT") return IconId::XboxDpadLeft;
        if (keycap == "D-Right" || keycap == "RIGHT") return IconId::XboxDpadRight;
        if (keycap == "DPAD_LR") return IconId::XboxDpadLr;
        if (keycap == "View") return IconId::XboxView;
        if (keycap == "Menu") return IconId::XboxMenu;
    }
    return std::nullopt;
}

// Draws a crisp 4-arm D-Pad cross with the specified arm (0=Up, 1=Down, 2=Left, 3=Right) highlighted.
void draw_dpad_dir_icon(const vise_draw_api_v1* d, float x, float y, float sz, int dir, float r, float g, float b,
                        float alpha) {
    const float arm_w = std::max(3.0f, std::round(sz * 0.30f));
    const float arm_l = std::max(4.0f, std::round(sz * 0.34f));
    const float cx = std::round(x + sz * 0.5f);
    const float cy = std::round(y + sz * 0.5f);
    const float dim_a = 0.28f * alpha;
    const float hi_a = 0.98f * alpha;
    // Center hub
    d->draw_rect(d->ctx, cx - arm_w * 0.5f, cy - arm_w * 0.5f, arm_w, arm_w, r, g, b, 0.38f * alpha, 1.0f);
    // Up (0)
    d->draw_rect(d->ctx, cx - arm_w * 0.5f, cy - arm_w * 0.5f - arm_l, arm_w, arm_l, r, g, b, dir == 0 ? hi_a : dim_a,
                 1.5f);
    // Down (1)
    d->draw_rect(d->ctx, cx - arm_w * 0.5f, cy + arm_w * 0.5f, arm_w, arm_l, r, g, b, dir == 1 ? hi_a : dim_a, 1.5f);
    // Left (2)
    d->draw_rect(d->ctx, cx - arm_w * 0.5f - arm_l, cy - arm_w * 0.5f, arm_l, arm_w, r, g, b, dir == 2 ? hi_a : dim_a,
                 1.5f);
    // Right (3)
    d->draw_rect(d->ctx, cx + arm_w * 0.5f, cy - arm_w * 0.5f, arm_l, arm_w, r, g, b, dir == 3 ? hi_a : dim_a, 1.5f);
}

int dpad_dir_from_keycap(std::string_view keycap) {
    if (keycap == "D-Up" || keycap == "UP") return 0;
    if (keycap == "DPAD_DOWN" || keycap == "D-Down" || keycap == "DOWN") return 1;
    if (keycap == "D-Left" || keycap == "LEFT") return 2;
    if (keycap == "D-Right" || keycap == "RIGHT") return 3;
    return -1;
}

float draw_inline_badge(const vise_draw_api_v1* d, float x, float line_y, float text_size, std::string_view keycap,
                        bool is_circle_badge, bool ps_symbols, bool is_pad, std::uint8_t gk, float s, float alpha) {
    if (is_pad && (keycap == "LB / RB" || keycap == "L1 / R1" || keycap == "L / R")) {
        const auto left_ic = gk == 1 ? icons::IconId::PsL1 : (gk == 2 ? icons::IconId::SwitchL : icons::IconId::XboxLb);
        const auto right_ic =
            gk == 1 ? icons::IconId::PsR1 : (gk == 2 ? icons::IconId::SwitchR : icons::IconId::XboxRb);
        const float icon_sz = std::round(24.0f * s);
        const float gap = std::round(3.0f * s);
        const float icon_y = std::round(line_y + (text_size - icon_sz) * 0.5f + 0.5f * s);
        if (icons::draw_icon(d, left_ic, x, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, 0.96f * alpha) &&
            icons::draw_icon(d, right_ic, x + icon_sz + gap, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, 0.96f * alpha)) {
            return icon_sz * 2.0f + gap;
        }
    }
    if (auto icon = icon_for_single(keycap, is_pad, gk)) {
        const float icon_sz = std::round(24.0f * s);
        const float icon_y = std::round(line_y + (text_size - icon_sz) * 0.5f + 0.5f * s);
        if (icons::draw_icon(d, *icon, x, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, 0.96f * alpha)) {
            return icon_sz;
        }
    }
    if (is_pad) {
        if (const int ddir = dpad_dir_from_keycap(keycap); ddir >= 0) {
            const float icon_sz = std::round(22.0f * s);
            const float icon_y = std::round(line_y + (text_size - icon_sz) * 0.5f + 0.5f * s);
            draw_dpad_dir_icon(d, x, icon_y, icon_sz, ddir, 0.98f, 0.97f, 1.0f, alpha);
            return icon_sz;
        }
    }
    const std::string_view fallback_cap = (keycap == "DPAD_LR") ? "D-L/R" : (keycap == "DPAD_DOWN" ? "D-Down" : keycap);
    const float cap_h = std::round(21.0f * s);
    const float pad_x = is_circle_badge ? 0.0f : std::round(7.0f * s);
    const float text_w = measure_crisp_text_w(d, fallback_cap, 12.5f * s, kWeightBold);
    const float cap_w = is_circle_badge ? cap_h : std::max(cap_h, std::round(text_w + pad_x * 2.0f));
    const float cap_y = std::round(line_y + (text_size - cap_h) * 0.5f + 0.5f * s);
    const float radius = is_circle_badge ? cap_h * 0.5f : 4.0f * s;

    if (is_circle_badge) {
        d->draw_rect(d->ctx, std::round(x), cap_y, cap_w, cap_h, 0.98f, 0.97f, 1.0f, 0.96f * alpha, radius);
    } else if (d->draw_rect_outline) {
        d->draw_rect_outline(d->ctx, std::round(x), cap_y, cap_w, cap_h, 0.96f, 0.95f, 0.99f, 0.80f * alpha, radius,
                             std::max(1.0f, 1.2f * s));
    }
    const float kr = is_circle_badge ? 0.10f : 0.96f;
    const float kg = is_circle_badge ? 0.08f : 0.96f;
    const float kb = is_circle_badge ? 0.14f : 0.99f;
    draw_badge_glyph(d, x + cap_w * 0.5f, cap_y + cap_h * 0.5f, cap_h, fallback_cap, is_circle_badge, ps_symbols, kr,
                     kg, kb, s, alpha);
    return cap_w;
}

struct InlineToken {
    std::string keycap;
    bool circle;
    bool ps;
    bool is_pad;
};

InlineToken pad_badge_for_button(std::uint32_t bit, std::uint8_t gk) {
    const bool is_ps = gk == 1;
    const bool is_nin = gk == 2;
    switch (bit) {
        case button::kA:
            return {is_ps ? "X" : (is_nin ? "B" : "A"), true, is_ps, true};
        case button::kB:
            return {is_ps ? "O" : (is_nin ? "A" : "B"), true, is_ps, true};
        case button::kX:
            return {is_ps ? "SQ" : (is_nin ? "Y" : "X"), true, is_ps, true};
        case button::kY:
            return {is_ps ? "TRI" : (is_nin ? "X" : "Y"), true, is_ps, true};
        case button::kLB:
            return {is_ps ? "L1" : (is_nin ? "L" : "LB"), false, false, true};
        case button::kRB:
            return {is_ps ? "R1" : (is_nin ? "R" : "RB"), false, false, true};
        case button::kLS:
            return {"L3", true, false, true};
        case button::kRS:
            return {"R3", true, false, true};
        case button::kDown:
            return {"DPAD_DOWN", false, false, true};
        case button::kUp:
            return {"D-Up", false, false, true};
        case button::kLeft:
            return {"D-Left", false, false, true};
        case button::kRight:
            return {"D-Right", false, false, true};
        case button::kView:
            return {is_ps ? "Share" : (is_nin ? "-" : "View"), false, false, true};
        case button::kMenu:
            return {is_ps ? "Options" : (is_nin ? "+" : "Menu"), false, false, true};
        default:
            return {bit != 0 ? std::string(button_name(bit)) : "Off", false, false, true};
    }
}

InlineToken key_badge_for_vk(std::uint8_t vk) {
    return {vk != 0 ? key_name(vk) : "Off", false, false, false};
}

InlineToken resolve_inline_token(std::string_view tok, bool is_pad, std::uint8_t gk, const Config& cfg) {
    const bool is_ps = is_pad && gk == 1;
    const bool is_nin = is_pad && gk == 2;
    if (tok == "accept") {
        if (!is_pad) return {"Enter", false, false, false};
        return {is_ps ? "X" : (is_nin ? "B" : "A"), true, is_ps, true};
    }
    if (tok == "back") {
        if (!is_pad) return {"Esc", false, false, false};
        return {is_ps ? "O" : (is_nin ? "A" : "B"), true, is_ps, true};
    }
    if (tok == "pos_key") {
        if (!is_pad) return {"X", false, false, false};
        return {is_ps ? "SQ" : (is_nin ? "Y" : "X"), true, is_ps, true};
    }
    if (tok == "shift_up") return pad_badge_for_button(cfg.shift_up, gk);
    if (tok == "shift_down") return pad_badge_for_button(cfg.shift_down, gk);
    if (tok == "pad_clutch") return pad_badge_for_button(cfg.clutch, gk);
    if (tok == "hands_off") return pad_badge_for_button(cfg.hands_off, gk);
    if (tok == "gauge_pad") return pad_badge_for_button(cfg.gauge_toggle, gk);
    if (tok == "dpad_down") return {"DPAD_DOWN", false, false, true};
    if (tok == "key_up") return key_badge_for_vk(cfg.keys.up);
    if (tok == "key_down") return key_badge_for_vk(cfg.keys.down);
    if (tok == "key_park") return key_badge_for_vk(cfg.keys.park);
    if (tok == "key_clutch") return key_badge_for_vk(cfg.keys.clutch);
    if (tok == "key_toggle") return key_badge_for_vk(cfg.keys.toggle);
    if (tok == "key_gauge") return key_badge_for_vk(cfg.keys.gauge);
    if (tok == "key_w") return {"W", false, false, false};
    if (tok == "key_n") return {"N", false, false, false};
    if (tok == "key_l") return {"L", false, false, false};
    if (tok == "key_k") return {"K", false, false, false};
    if (tok == "active_shift_up") {
        return is_pad ? pad_badge_for_button(cfg.shift_up, gk) : key_badge_for_vk(cfg.keys.up);
    }
    if (tok == "active_shift_down") {
        return is_pad ? pad_badge_for_button(cfg.shift_down, gk) : key_badge_for_vk(cfg.keys.down);
    }
    if (tok == "clutch") {
        return is_pad ? pad_badge_for_button(cfg.clutch, gk) : key_badge_for_vk(cfg.keys.clutch);
    }
    if (tok == "throttle") {
        if (!is_pad) return {"W", false, false, false};
        return {is_ps ? "R2" : (is_nin ? "ZR" : "RT"), false, false, true};
    }
    if (tok == "brake") {
        if (!is_pad) return {"S", false, false, false};
        return {is_ps ? "L2" : (is_nin ? "ZL" : "LT"), false, false, true};
    }
    if (tok == "dpad_lr") return {"DPAD_LR", false, false, is_pad};
    if (tok == "fast_step") {
        if (!is_pad) return {"Shift", false, false, false};
        return {is_ps ? "X" : (is_nin ? "B" : "A"), true, is_ps, true};
    }
    return {std::string(tok), false, false, is_pad};
}

// Draws a single description line, rendering any `{token}` markers as crisp inline button icons.
void draw_rich_desc_line(const vise_draw_api_v1* d, float start_x, float y, std::string_view text, float size_px,
                         float r, float g, float b, float a, bool is_pad, std::uint8_t gk, const Config& cfg, float s) {
    float cx = start_x;
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t open = text.find('{', pos);
        if (open == std::string_view::npos) {
            draw_crisp_text(d, cx, y, text.substr(pos), size_px, kWeightRegular, r, g, b, a, VISE_TEXT_ALIGN_LEFT);
            break;
        }
        if (open > pos) {
            const std::string_view chunk = text.substr(pos, open - pos);
            draw_crisp_text(d, cx, y, chunk, size_px, kWeightRegular, r, g, b, a, VISE_TEXT_ALIGN_LEFT);
            cx += measure_crisp_text_w(d, chunk, size_px, kWeightRegular);
        }
        const std::size_t close = text.find('}', open + 1);
        if (close == std::string_view::npos) {
            draw_crisp_text(d, cx, y, text.substr(open), size_px, kWeightRegular, r, g, b, a, VISE_TEXT_ALIGN_LEFT);
            break;
        }
        const std::string_view tok = text.substr(open + 1, close - open - 1);
        const InlineToken badge = resolve_inline_token(tok, is_pad, gk, cfg);
        cx += 2.0f * s;
        cx += draw_inline_badge(d, cx, y, size_px, badge.keycap, badge.circle, badge.ps, badge.is_pad, gk, s, a);
        cx += 2.0f * s;
        pos = close + 1;
    }
}

float draw_footer_prompt(const vise_draw_api_v1* d, float right_x, float y, float h, std::string_view label,
                         std::string_view keycap, float keycap_w, bool is_circle_badge, bool ps_symbols, bool is_pad,
                         std::uint8_t gk, bool hovered, float s, float alpha) {
    const float label_size = 15.0f * s;
    const float label_y = y + (h - label_size) * 0.5f - 0.5f * s;

    // Combo prompt: [A/X/B or Shift] + [D-Pad L/R or Arrows L/R] for slider Fast Step.
    if (keycap == "FAST_STEP_COMBO") {
        const std::string_view mod_key = !is_pad ? "Shift" : (gk == 1 ? "X" : (gk == 2 ? "B" : "A"));
        const auto dir_ic = icon_for_single("DPAD_LR", is_pad, gk);
        const auto mod_ic = icon_for_single(mod_key, is_pad, gk);
        const float icon_sz = std::round(28.0f * s);
        const float icon_y = std::round(y + (h - icon_sz) * 0.5f);
        const float plus_size = 15.0f * s;
        const float plus_w = std::round(14.0f * s);
        const float rx = std::round(right_x - icon_sz);
        const float plus_cx = std::round(rx - plus_w * 0.5f);
        const float lx = std::round(rx - plus_w - icon_sz);
        if (dir_ic && mod_ic && icons::draw_icon(d, *dir_ic, rx, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, 0.96f * alpha) &&
            icons::draw_icon(d, *mod_ic, lx, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, 0.96f * alpha)) {
            draw_crisp_text(d, plus_cx, y + (h - plus_size) * 0.5f - 1.0f * s, "+", plus_size, kWeightBold, 0.98f,
                            0.97f, 1.0f, 0.85f * alpha, VISE_TEXT_ALIGN_CENTER);
            const float label_x = lx - 8.0f * s;
            draw_crisp_text(d, label_x, label_y, label, label_size, kWeightBold, 0.98f, 0.97f, 1.0f,
                            (hovered ? 1.0f : 0.92f) * alpha, VISE_TEXT_ALIGN_RIGHT);
            return label_x - measure_crisp_text_w(d, label, label_size, kWeightBold);
        }
    }

    // Pair of bumper icons (LB / RB, L1 / R1, L / R) when on gamepad.
    if (is_pad && (keycap == "LB / RB" || keycap == "L1 / R1" || keycap == "L / R")) {
        const auto left_ic = gk == 1 ? icons::IconId::PsL1 : (gk == 2 ? icons::IconId::SwitchL : icons::IconId::XboxLb);
        const auto right_ic =
            gk == 1 ? icons::IconId::PsR1 : (gk == 2 ? icons::IconId::SwitchR : icons::IconId::XboxRb);
        const float icon_sz = std::round(28.0f * s);
        const float gap = std::round(4.0f * s);
        const float icon_y = std::round(y + (h - icon_sz) * 0.5f);
        const float rx = std::round(right_x - icon_sz);
        const float lx = std::round(rx - gap - icon_sz);
        if (icons::draw_icon(d, right_ic, rx, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, alpha) &&
            icons::draw_icon(d, left_ic, lx, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, alpha)) {
            const float label_x = lx - 8.0f * s;
            draw_crisp_text(d, label_x, label_y, label, label_size, kWeightBold, 0.98f, 0.97f, 1.0f,
                            (hovered ? 1.0f : 0.92f) * alpha, VISE_TEXT_ALIGN_RIGHT);
            return label_x - measure_crisp_text_w(d, label, label_size, kWeightBold);
        }
    }

    if (auto icon = icon_for_single(keycap, is_pad, gk)) {
        const float icon_sz = std::round(28.0f * s);
        const float icon_x = std::round(right_x - icon_sz);
        const float icon_y = std::round(y + (h - icon_sz) * 0.5f);
        if (icons::draw_icon(d, *icon, icon_x, icon_y, icon_sz, 0.98f, 0.97f, 1.0f, (hovered ? 1.0f : 0.96f) * alpha)) {
            const float label_x = icon_x - 8.0f * s;
            draw_crisp_text(d, label_x, label_y, label, label_size, kWeightBold, 0.98f, 0.97f, 1.0f,
                            (hovered ? 1.0f : 0.92f) * alpha, VISE_TEXT_ALIGN_RIGHT);
            return label_x - measure_crisp_text_w(d, label, label_size, kWeightBold);
        }
    }

    const std::string_view fallback_cap =
        (keycap == "FAST_STEP_COMBO") ? (!is_pad ? "Shift+L/R" : (gk == 1 ? "X+L/R" : (gk == 2 ? "B+L/R" : "A+L/R")))
                                      : ((keycap == "DPAD_LR") ? "D-L/R" : (keycap == "DPAD_DOWN" ? "D-Down" : keycap));
    const float cap_h = std::round(24.0f * s);
    const float cap_w =
        is_circle_badge
            ? cap_h
            : std::max(std::round(keycap_w),
                       std::round(measure_crisp_text_w(d, fallback_cap, 12.5f * s, kWeightBold) + 14.0f * s));
    const float cap_x = std::round(right_x - cap_w);
    const float cap_y = std::round(y + (h - cap_h) * 0.5f);
    const float radius = is_circle_badge ? cap_h * 0.5f : 4.0f * s;
    const float label_x = cap_x - 8.0f * s;

    draw_crisp_text(d, label_x, label_y, label, label_size, kWeightBold, 0.98f, 0.97f, 1.0f,
                    (hovered ? 1.0f : 0.92f) * alpha, VISE_TEXT_ALIGN_RIGHT);
    if (is_circle_badge || hovered) {
        d->draw_rect(d->ctx, cap_x, cap_y, cap_w, cap_h, 0.98f, 0.97f, 1.0f, 0.96f * alpha, radius);
    } else if (d->draw_rect_outline) {
        d->draw_rect_outline(d->ctx, cap_x, cap_y, cap_w, cap_h, 0.96f, 0.95f, 0.99f, 0.80f * alpha, radius,
                             std::max(1.0f, 1.3f * s));
    }
    const bool dark_glyph = is_circle_badge || hovered;
    const float kr = dark_glyph ? 0.10f : 0.96f;
    const float kg = dark_glyph ? 0.08f : 0.96f;
    const float kb = dark_glyph ? 0.14f : 0.99f;
    draw_badge_glyph(d, cap_x + cap_w * 0.5f, cap_y + cap_h * 0.5f, cap_h, fallback_cap, is_circle_badge, ps_symbols,
                     kr, kg, kb, s, alpha);
    return label_x - measure_crisp_text_w(d, label, label_size, kWeightBold);
}

struct RowLayoutEntry {
    float y_rel = 0.0f;  // Offset from top of scrollable list
    float header_y_rel = -1.0f;
    std::string_view header{};
};

float build_row_layout(const std::vector<PauseRow>& rows, std::vector<RowLayoutEntry>& out, float s, float row_h) {
    out.resize(rows.size());
    const float header_h = 38.0f * s;
    const float section_gap = 24.0f * s;  // Gestalt wider spacing between groups
    float y = 0.0f;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const std::string_view hdr = pause_row_meta(rows[i]).section;
        if (!hdr.empty()) {
            if (i > 0) y += section_gap;
            out[i].header = hdr;
            out[i].header_y_rel = y;
            y += header_h;
        } else {
            out[i].header = {};
            out[i].header_y_rel = -1.0f;
        }
        out[i].y_rel = y;
        y += row_h;
    }
    return y;
}

// ---- VISE callbacks ----------------------------------------------------------

int32_t VISE_CALL on_pause_select(void* /*user*/, vise_handle_t entry) {
    if (g_host != nullptr && g_host->abi_minor < 9u && !is_gameplay_paused()) return 0;
    shared().pause_menu_open.store(true, std::memory_order_release);
    g_opened_fg.store(capture_open_external_fg(), std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(g_mu);
        g_state.open_with(config());
        g_pad_poller.reset_on_open();
        g_key_poller.reset_on_open();
        g_mouse.reset_on_open();
        g_scroll_y = 0.0f;
        g_anim.kind = AnimKind::FadingIn;
        g_anim.started = Clock::now();
        g_anim.back_released = false;
    }
    const bool open_kb_mouse = modal_input_focus_allowed() && ((GetAsyncKeyState(VK_RETURN) & 0x8000) != 0 ||
                                                               (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0 ||
                                                               (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
    if (open_kb_mouse) note_kb_mouse_activity();
    bool sdl_conn = false;
    bool xi_conn = false;
    const std::uint16_t sdl_mask = poll_sdl3_mask(sdl_conn);
    const std::uint16_t xi_mask = poll_xinput_mask(xi_conn);
    const auto [sony_mask, sony_conn] = sony_hid::buttons();
    const bool physical_active = (sdl_mask | xi_mask | sony_mask) != 0u;
    const bool kb_holdoff = open_kb_mouse || kb_mouse_holdoff_active();
    bool raw_gi_conn = false;
    const std::uint16_t raw_gi_mask = (!physical_active && !kb_holdoff) ? poll_gameinput_mask(raw_gi_conn) : 0u;
    const auto [gi_mask, gi_conn] = filter_gameinput_fallback(physical_active, kb_holdoff, raw_gi_mask, raw_gi_conn);
    const std::uint16_t open_pad_mask = sdl_mask | xi_mask | gi_mask | sony_mask;
    if (sony_mask != 0 || (sony_conn && !sdl_conn && !xi_conn)) {
        g_gamepad_kind.store(1, std::memory_order_relaxed);
    } else if ((xi_conn || gi_conn) && !sdl_conn && !sony_conn) {
        g_gamepad_kind.store(0, std::memory_order_relaxed);
    }
    if (open_kb_mouse) {
        g_input_device_init.store(true, std::memory_order_release);
        g_input_is_gamepad.store(false, std::memory_order_release);
    } else if (open_pad_mask != 0) {
        g_input_device_init.store(true, std::memory_order_release);
        g_input_is_gamepad.store(true, std::memory_order_release);
    } else if (!g_input_device_init.exchange(true, std::memory_order_acq_rel)) {
        g_input_is_gamepad.store(sdl_conn || xi_conn || gi_conn || sony_conn, std::memory_order_release);
    }
    g_visible.store(true, std::memory_order_release);
    g_open.store(true, std::memory_order_release);
    if (g_host && g_host->set_pause_page_active) {
        g_host->set_pause_page_active(g_host->ctx, entry, 1);
    }
    return 1;
}

int32_t VISE_CALL on_pause_command(void* /*user*/, vise_handle_t /*entry*/, const vise_pause_command_v1* /*cmd*/) {
    return g_visible.load(std::memory_order_acquire) ? 1 : 0;
}

void VISE_CALL on_key(void* /*user*/, uint32_t vk_code, int32_t down, uint32_t modifiers) {
    if (down == 0 || !g_open.load(std::memory_order_acquire)) return;
    note_kb_mouse_activity();
    if ((modifiers & (VISE_KEY_MOD_CTRL | VISE_KEY_MOD_ALT)) != 0u) return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_key_poller.accept_from_vise(vk_code)) return;
    g_input_is_gamepad.store(false, std::memory_order_release);
    if (auto act = action_from_vk(vk_code, modifiers)) {
        g_state.apply(*act);
        flush_state_to_live_and_schedule_ini(g_state);
    }
}

void VISE_CALL draw_pause_page(void* /*user*/, const vise_draw_api_v1* d) {
    if (!g_visible.load(std::memory_order_acquire)) {
        if (g_need_icon_release.exchange(false, std::memory_order_acq_rel) && d != nullptr) {
            icons::release_all(d);
        }
        return;
    }
    constexpr std::size_t kPauseDrawNeeded =
        offsetof(vise_draw_api_v1, draw_text) + sizeof(vise_draw_api_v1::draw_text);
    if (!d || d->size < kPauseDrawNeeded || !d->draw_rect || !d->draw_text) return;
    icons::begin_frame();
    const float vw = d->viewport_width;
    const float vh = d->viewport_height;
    if (!(vw > 0.0f && vh > 0.0f && std::isfinite(vw) && std::isfinite(vh))) return;

    const float s = std::clamp(vh / 1080.0f, 0.75f, 2.0f);

    // Native full-screen two-column Settings geometry (matched to 1080p native layout).
    const float margin_x = 34.0f * s;
    const float left_x = margin_x;
    const float left_w = std::clamp(vw * 0.485f, 520.0f * s, 932.0f * s);
    const float scrollbar_x = left_x + left_w + 14.0f * s;
    const float right_x = left_x + left_w + std::clamp(vw * 0.105f, 84.0f * s, 210.0f * s);
    const float right_w = std::max(220.0f * s, vw - right_x - margin_x);

    const float list_top = 152.0f * s;
    const float list_bottom = vh - 150.0f * s;
    const float list_h = std::max(120.0f * s, list_bottom - list_top);
    const float row_h = 54.0f * s;

    const float tab_bar_y = 66.0f * s;
    const float tab_h = 30.0f * s;
    const float tab_pad_x = 34.0f * s;  // space for LB / Q badge on left
    const float tab_gap = 8.0f * s;
    const float tab_w = std::clamp((left_w - tab_pad_x * 2.0f - tab_gap * 4.0f) / static_cast<float>(kPauseTabCount),
                                   90.0f * s, 170.0f * s);
    const float tabs_start_x = left_x + tab_pad_x;

    std::vector<PauseRow> rows;
    std::vector<RowLayoutEntry> layout;
    float content_h = 0.0f;
    float max_scroll = 0.0f;

    const float val_col_w = 88.0f * s;
    const float track_w = std::clamp(left_w * 0.21f, 155.0f * s, 200.0f * s);
    const float track_x = left_x + left_w - val_col_w - track_w;

    // Native selector geometry: "<  >" grouped on right, "i / N" to their left, value to the left of index.
    const float row_right_x = left_x + left_w - 22.0f * s;
    const float chev_right_x = row_right_x;
    const float chev_left_x = row_right_x - 32.0f * s;
    const float chev_mid_x = 0.5f * (chev_left_x + chev_right_x);

    const float footer_h = 34.0f * s;
    const float footer_y = vh - 52.0f * s;
    const float back_right_x = vw - margin_x;
    const float back_hit_w = 136.0f * s;
    const float back_hit_x = back_right_x - back_hit_w;

    bool back_hovered = false;
    PauseMenuState st{};
    float alpha = 0.0f;
    float y_offset = 0.0f;
    float scroll_y = 0.0f;
    bool finish_fade_out = false;

    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (g_open.load(std::memory_order_acquire)) {
            g_state.view_w = vw;
            g_state.view_h = vh;
            const std::size_t prev_tab = g_state.active_tab;
            const bool prev_layout = g_state.hud_layout_mode;
            if (auto pad_act = g_pad_poller.poll()) {
                g_input_is_gamepad.store(true, std::memory_order_release);
                g_state.apply(*pad_act);
            }
            std::vector<PauseAction> key_acts;
            g_key_poller.poll(key_acts);
            if (!key_acts.empty()) {
                g_input_is_gamepad.store(false, std::memory_order_release);
                for (const auto& act : key_acts) g_state.apply(act);
            }
            if (g_state.active_tab != prev_tab || g_state.hud_layout_mode != prev_layout) {
                g_scroll_y = 0.0f;
                g_mouse.dragging_row = -1;
            }

            rows = g_state.visible_rows();
            content_h = build_row_layout(rows, layout, s, row_h);
            max_scroll = std::max(0.0f, content_h - list_h);
            if (!rows.empty() && g_state.selected >= rows.size()) g_state.selected = rows.size() - 1;

            // Keep selected row smoothly inside the visible scroll window.
            if (!layout.empty()) {
                const float sel_top =
                    layout[g_state.selected].y_rel - (!layout[g_state.selected].header.empty() ? 38.0f * s : 0.0f);
                const float sel_bot = layout[g_state.selected].y_rel + row_h;
                float target_scroll = g_scroll_y;
                if (sel_top < target_scroll) target_scroll = sel_top;
                if (sel_bot > target_scroll + list_h) target_scroll = sel_bot - list_h;
                target_scroll = std::clamp(target_scroll, 0.0f, max_scroll);
                g_scroll_y += (target_scroll - g_scroll_y) * 0.35f;
                if (std::fabs(target_scroll - g_scroll_y) < 0.5f) g_scroll_y = target_scroll;
            }
            scroll_y = g_scroll_y;

            if (auto m = g_mouse.query(vw, vh)) {
                if (m->moved || m->just_pressed) g_input_is_gamepad.store(false, std::memory_order_release);
                back_hovered =
                    m->x >= back_hit_x && m->x <= back_right_x && m->y >= footer_y && m->y <= footer_y + footer_h;
                if (g_mouse.dragging_row >= 0 && static_cast<std::size_t>(g_mouse.dragging_row) < rows.size()) {
                    if (m->down) {
                        const float frac = std::clamp((m->x - track_x) / track_w, 0.0f, 1.0f);
                        g_state.selected = static_cast<std::size_t>(g_mouse.dragging_row);
                        g_state.set_slider_fraction(rows[g_state.selected], frac);
                    }
                } else if (m->just_pressed && back_hovered) {
                    g_state.apply(PauseAction{PauseActionKind::Back, false});
                } else if (m->just_pressed && m->y >= tab_bar_y - 4.0f * s && m->y <= tab_bar_y + tab_h + 6.0f * s) {
                    for (std::size_t t = 0; t < kPauseTabCount; ++t) {
                        const float tx = tabs_start_x + static_cast<float>(t) * (tab_w + tab_gap);
                        if (m->x >= tx && m->x <= tx + tab_w) {
                            g_state.select_tab(t);
                            g_scroll_y = 0.0f;
                            rows = g_state.visible_rows();
                            content_h = build_row_layout(rows, layout, s, row_h);
                            max_scroll = std::max(0.0f, content_h - list_h);
                            break;
                        }
                    }
                } else if ((m->moved || m->just_pressed) && m->y >= list_top && m->y <= list_bottom) {
                    for (std::size_t idx = 0; idx < rows.size(); ++idx) {
                        const float ry = list_top + layout[idx].y_rel - scroll_y;
                        if (m->x >= left_x && m->x <= left_x + left_w && m->y >= ry && m->y <= ry + row_h) {
                            g_state.selected = idx;
                            if (m->just_pressed) {
                                const PauseRowMeta meta = pause_row_meta(rows[idx]);
                                if (meta.is_slider) {
                                    if (m->x >= track_x - 16.0f * s && m->x <= track_x + track_w + 16.0f * s) {
                                        g_mouse.dragging_row = static_cast<int>(idx);
                                        const float frac = std::clamp((m->x - track_x) / track_w, 0.0f, 1.0f);
                                        g_state.set_slider_fraction(rows[idx], frac);
                                    }
                                } else if (meta.is_selector) {
                                    const bool clicked_left = m->x >= chev_left_x - 24.0f * s && m->x < chev_mid_x;
                                    g_state.apply(PauseAction{
                                        clicked_left ? PauseActionKind::Left : PauseActionKind::Right, false});
                                } else {
                                    g_state.apply(PauseAction{PauseActionKind::Accept, false});
                                }
                                rows = g_state.visible_rows();
                                content_h = build_row_layout(rows, layout, s, row_h);
                                max_scroll = std::max(0.0f, content_h - list_h);
                            }
                            break;
                        }
                    }
                }
            }
            flush_state_to_live_and_schedule_ini(g_state);
            st = g_state;
            if (g_state.close_requested) {
                g_state.close();
                g_open.store(false, std::memory_order_release);
                g_anim.kind = AnimKind::FadingOut;
                g_anim.started = Clock::now();
                g_anim.back_released = !is_back_input_held();
                g_anim.back_released_at = g_anim.started;
                g_anim.snapshot = st;
                alpha = 1.0f;
                y_offset = 0.0f;
            } else {
                const float elapsed = std::chrono::duration<float>(Clock::now() - g_anim.started).count();
                const float t = g_anim.kind == AnimKind::FadingIn ? ease_out_cubic(elapsed / kFadeInSec) : 1.0f;
                alpha = t;
                y_offset = (1.0f - t) * 8.0f * s;
            }
        } else if (g_anim.kind == AnimKind::FadingOut) {
            scroll_y = g_scroll_y;
            const auto now = Clock::now();
            const float elapsed = std::chrono::duration<float>(now - g_anim.started).count();
            const bool back_held = is_back_input_held();
            if (back_held) {
                g_anim.back_released = false;
            } else if (!g_anim.back_released) {
                g_anim.back_released = true;
                g_anim.back_released_at = now;
            }
            const float since_release =
                g_anim.back_released ? std::chrono::duration<float>(now - g_anim.back_released_at).count() : 0.0f;
            const bool input_settled =
                (g_anim.back_released && since_release >= kBackReleaseSettleSec) || elapsed >= kBackReleaseMaxWaitSec;
            const float p = elapsed / kFadeOutSec;
            if (p >= 1.0f && input_settled) {
                g_anim.kind = AnimKind::Hidden;
                g_visible.store(false, std::memory_order_release);
                finish_fade_out = true;
            } else if (p >= 1.0f) {
                // Fade-out visually complete; hold pause-page ownership until Back/Esc is released and settled
                // so the release/repeat edge cannot leak through and exit the entire Pause Menu.
                alpha = 0.0f;
            } else {
                st = g_anim.snapshot;
                rows = st.visible_rows();
                content_h = build_row_layout(rows, layout, s, row_h);
                max_scroll = std::max(0.0f, content_h - list_h);
                const float t = 1.0f - ease_out_cubic(p);
                alpha = t;
                y_offset = (1.0f - t) * 6.0f * s;
            }
        } else {
            g_visible.store(false, std::memory_order_release);
            return;
        }
    }

    if (finish_fade_out) {
        request_ini_flush_now();
        icons::release_all(d);
        g_need_icon_release.store(false, std::memory_order_release);
        shared().pause_menu_open.store(false, std::memory_order_release);
        release_pause_page_to_host(true);
        if (!shared().live_pause_menu.load(std::memory_order_relaxed)) {
            sync_pause_entry();
        }
        return;
    }
    if (!g_open.load(std::memory_order_acquire)) {
        request_ini_flush_now();
    }
    if (alpha <= 0.001f) return;

    // 1. Full-screen native Settings backdrop (translucent during HUD Layout preview so positions are obvious)
    draw_pause_backdrop(d, st.hud_layout_mode ? (0.72f * alpha) : alpha);

    // 2. Top-left native header & 5-tab bar (LB / RB on gamepad, Q / E on keyboard)
    const bool is_pad = g_input_is_gamepad.load(std::memory_order_acquire);
    const std::uint8_t gk_tab = g_gamepad_kind.load(std::memory_order_relaxed);
    draw_crisp_text(d, left_x, 24.0f * s + y_offset * 0.4f,
                    st.hud_layout_mode ? "HUD LAYOUT & POSITIONS" : "NATIVE TRANSMISSION", 25.0f * s, kWeightBold,
                    0.98f, 0.97f, 1.0f, alpha, VISE_TEXT_ALIGN_LEFT);
    if (st.hud_layout_mode) {
        char res_buf[48];
        std::snprintf(res_buf, sizeof(res_buf), "%d x %d px", static_cast<int>(std::lround(vw)),
                      static_cast<int>(std::lround(vh)));
        draw_crisp_text(d, left_x + left_w, 29.0f * s + y_offset * 0.4f, res_buf, 14.5f * s, kWeightRegular, 0.92f,
                        0.86f, 0.96f, 0.80f * alpha, VISE_TEXT_ALIGN_RIGHT);
    } else {
        draw_crisp_text(d, left_x + left_w, 29.0f * s + y_offset * 0.4f, "v" MT_VERSION, 14.5f * s, kWeightRegular,
                        0.92f, 0.86f, 0.96f, 0.72f * alpha, VISE_TEXT_ALIGN_RIGHT);
    }

    const float tab_y = std::round(tab_bar_y + y_offset * 0.4f);
    const float bumper_sz = std::round(26.0f * s);
    const float bumper_y = std::round(tab_y + (tab_h - bumper_sz) * 0.5f);
    const float next_hint_x = tabs_start_x + static_cast<float>(kPauseTabCount) * (tab_w + tab_gap) + 4.0f * s;
    if (is_pad) {
        const auto lb_ic =
            gk_tab == 1 ? icons::IconId::PsL1 : (gk_tab == 2 ? icons::IconId::SwitchL : icons::IconId::XboxLb);
        const auto rb_ic =
            gk_tab == 1 ? icons::IconId::PsR1 : (gk_tab == 2 ? icons::IconId::SwitchR : icons::IconId::XboxRb);
        if (!icons::draw_icon(d, lb_ic, std::round(left_x + 2.0f * s), bumper_y, bumper_sz, 0.98f, 0.95f, 1.0f,
                              0.95f * alpha)) {
            draw_crisp_text(d, left_x + 14.0f * s, tab_y + (tab_h - 13.5f * s) * 0.5f,
                            gk_tab == 1 ? "L1" : (gk_tab == 2 ? "L" : "LB"), 13.5f * s, kWeightBold, 0.96f, 0.88f,
                            0.98f, 0.85f * alpha, VISE_TEXT_ALIGN_CENTER);
        }
        if (!icons::draw_icon(d, rb_ic, std::round(next_hint_x), bumper_y, bumper_sz, 0.98f, 0.95f, 1.0f,
                              0.95f * alpha)) {
            draw_crisp_text(d, next_hint_x + 12.0f * s, tab_y + (tab_h - 13.5f * s) * 0.5f,
                            gk_tab == 1 ? "R1" : (gk_tab == 2 ? "R" : "RB"), 13.5f * s, kWeightBold, 0.96f, 0.88f,
                            0.98f, 0.85f * alpha, VISE_TEXT_ALIGN_CENTER);
        }
    } else {
        const float cap_sz = std::round(24.0f * s);
        const float cap_y = std::round(tab_y + (tab_h - cap_sz) * 0.5f);
        const float qx = std::round(left_x + 3.0f * s);
        const float ex = std::round(next_hint_x + 1.0f * s);
        if (!icons::draw_icon(d, icons::IconId::KeyQ, qx, cap_y, cap_sz, 0.98f, 0.95f, 1.0f, 0.94f * alpha)) {
            if (d->draw_rect_outline) {
                d->draw_rect_outline(d->ctx, qx, cap_y, cap_sz, cap_sz, 0.96f, 0.92f, 0.99f, 0.78f * alpha, 4.0f * s,
                                     1.2f);
            }
            draw_crisp_text(d, qx + cap_sz * 0.5f, cap_y + (cap_sz - 13.0f * s) * 0.5f - 0.5f * s, "Q", 13.0f * s,
                            kWeightBold, 0.98f, 0.95f, 1.0f, 0.92f * alpha, VISE_TEXT_ALIGN_CENTER);
        }
        if (!icons::draw_icon(d, icons::IconId::KeyE, ex, cap_y, cap_sz, 0.98f, 0.95f, 1.0f, 0.94f * alpha)) {
            if (d->draw_rect_outline) {
                d->draw_rect_outline(d->ctx, ex, cap_y, cap_sz, cap_sz, 0.96f, 0.92f, 0.99f, 0.78f * alpha, 4.0f * s,
                                     1.2f);
            }
            draw_crisp_text(d, ex + cap_sz * 0.5f, cap_y + (cap_sz - 13.0f * s) * 0.5f - 0.5f * s, "E", 13.0f * s,
                            kWeightBold, 0.98f, 0.95f, 1.0f, 0.92f * alpha, VISE_TEXT_ALIGN_CENTER);
        }
    }
    for (std::size_t t = 0; t < kPauseTabCount; ++t) {
        const float tx = std::round(tabs_start_x + static_cast<float>(t) * (tab_w + tab_gap));
        const bool active = (t == st.active_tab);
        if (active) {
            d->draw_rect(d->ctx, tx, tab_y, std::round(tab_w), std::round(tab_h), 0.99f, 0.98f, 1.0f, 0.98f * alpha,
                         0.0f);
            d->draw_rect(d->ctx, tx, tab_y + std::round(tab_h) - std::max(2.0f, std::round(3.0f * s)),
                         std::round(tab_w), std::max(2.0f, std::round(3.0f * s)), 0.933f, 0.467f, 0.659f, alpha, 0.0f);
        } else {
            d->draw_rect(d->ctx, tx, tab_y, std::round(tab_w), std::round(tab_h), 1.0f, 1.0f, 1.0f, 0.08f * alpha,
                         0.0f);
        }
        draw_crisp_text(d, tx + tab_w * 0.5f, tab_y + (tab_h - 13.5f * s) * 0.5f - 0.5f * s,
                        pause_tab_label(static_cast<PauseTab>(t)), 13.5f * s, active ? kWeightBold : kWeightRegular,
                        active ? 0.10f : 0.94f, active ? 0.07f : 0.90f, active ? 0.14f : 0.97f,
                        (active ? 1.0f : 0.78f) * alpha, VISE_TEXT_ALIGN_CENTER);
    }
    draw_fading_rule(d, left_x, tab_y + tab_h + 2.0f, left_w * 1.08f, 1.0f, 1.0f, 1.0f, 1.0f, 0.18f * alpha);

    // 3. Left column: grouped sections + native rows (clipped & smoothly scrolled)
    const bool use_clip = has_abi_110(d) && d->push_clip_rect != nullptr && d->pop_clip_rect != nullptr;
    if (use_clip) {
        d->push_clip_rect(d->ctx, left_x - 4.0f * s, list_top, left_w + 8.0f * s, list_h);
    }

    for (std::size_t idx = 0; idx < rows.size(); ++idx) {
        if (!layout[idx].header.empty()) {
            const float hy = std::round(list_top + layout[idx].header_y_rel - scroll_y + y_offset);
            if (use_clip || (hy + 34.0f * s >= list_top && hy <= list_bottom)) {
                draw_crisp_text(d, left_x, hy + 6.0f * s, layout[idx].header, 20.5f * s, kWeightBold, 0.98f, 0.97f,
                                1.0f, 0.96f * alpha, VISE_TEXT_ALIGN_LEFT);
            }
        }

        const float ry = std::round(list_top + layout[idx].y_rel - scroll_y + y_offset);
        if (!use_clip && (ry + row_h < list_top || ry > list_bottom)) continue;

        const bool selected = st.selected == idx;
        const PauseRow row_enum = rows[idx];
        const PauseRowMeta meta = pause_row_meta(row_enum);

        if (selected) draw_selected_row_bar(d, left_x, ry, left_w, row_h, alpha);

        // Subtle horizontal divider under each row
        d->draw_rect(d->ctx, std::round(left_x), std::round(ry + row_h - 1.0f), std::round(left_w), 1.0f, 1.0f, 1.0f,
                     1.0f, 0.13f * alpha, 0.0f);

        const float lr = selected ? 0.10f : 0.95f;
        const float lg = selected ? 0.07f : 0.93f;
        const float lb = selected ? 0.14f : 0.98f;
        const float la = selected ? alpha : (meta.is_nested ? 0.82f : 0.90f) * alpha;
        const float label_size = (meta.is_nested ? 16.8f : 18.0f) * s;
        float label_x = left_x + 18.0f * s;
        if (meta.is_nested) {
            // Subtle vertical pink guide bar indicating a nested progressive-disclosure setting
            const float bar_x = std::round(left_x + 16.0f * s);
            const float bar_w = std::max(2.0f, std::round(2.5f * s));
            d->draw_rect(d->ctx, bar_x, std::round(ry + 8.0f * s), bar_w, std::round(row_h - 16.0f * s),
                         selected ? 0.16f : 0.933f, selected ? 0.10f : 0.467f, selected ? 0.22f : 0.659f,
                         (selected ? 0.55f : 0.78f) * alpha, 1.0f);
            label_x += 16.0f * s;
        }
        draw_crisp_text(d, label_x, ry + (row_h - label_size) * 0.5f - 1.0f * s, meta.label, label_size, kWeightRegular,
                        lr, lg, lb, la, VISE_TEXT_ALIGN_LEFT);

        const std::string val_text = st.value_label(row_enum, is_pad, gk_tab);
        if (meta.is_slider) {
            const float frac = st.slider_fraction(row_enum);
            const float track_h = std::round(8.0f * s);
            const float track_y = std::round(ry + (row_h - track_h) * 0.5f);
            const float tx = std::round(track_x);
            const float tw = std::round(track_w);

            d->draw_rect(d->ctx, tx, track_y, tw, track_h, selected ? 0.52f : 0.42f, selected ? 0.46f : 0.34f,
                         selected ? 0.56f : 0.48f, 0.72f * alpha, 0.0f);
            if (frac > 0.0f) {
                d->draw_rect(d->ctx, tx, track_y, std::round(tw * frac), track_h, 0.933f, 0.467f, 0.659f, 0.96f * alpha,
                             0.0f);
            }
            if (d->draw_rect_outline) {
                d->draw_rect_outline(d->ctx, tx, track_y, tw, track_h, 0.14f, 0.09f, 0.18f, 0.78f * alpha, 0.0f, 1.0f);
            }

            const float thumb_w = std::max(2.0f, std::round(3.0f * s));
            const float thumb_h = std::round(16.0f * s);
            const float thumb_x = std::round(tx + tw * frac - thumb_w * 0.5f);
            const float thumb_y = std::round(ry + (row_h - thumb_h) * 0.5f);
            d->draw_rect(d->ctx, thumb_x, thumb_y, thumb_w, thumb_h, 0.99f, 0.98f, 1.0f, alpha, 0.0f);
            if (d->draw_rect_outline) {
                d->draw_rect_outline(d->ctx, thumb_x, thumb_y, thumb_w, thumb_h, 0.14f, 0.09f, 0.18f, 0.80f * alpha,
                                     0.0f, 1.0f);
            }

            const float val_size = 17.5f * s;
            draw_crisp_text(d, left_x + left_w - val_col_w * 0.5f, ry + (row_h - val_size) * 0.5f - 1.0f * s, val_text,
                            val_size, kWeightRegular, lr, lg, lb, la, VISE_TEXT_ALIGN_CENTER);
        } else if (meta.is_selector) {
            const auto [cur_i, total_n] = st.selector_position(row_enum);
            const float val_size = 17.5f * s;
            const float chev_size = 18.5f * s;
            const float val_y = ry + (row_h - val_size) * 0.5f - 1.0f * s;
            const float chev_y = ry + (row_h - chev_size) * 0.5f - 1.0f * s;

            draw_crisp_text(d, chev_left_x, chev_y, "<", chev_size, kWeightRegular, lr, lg, lb,
                            (selected ? 0.90f : 0.72f) * alpha, VISE_TEXT_ALIGN_CENTER);
            draw_crisp_text(d, chev_right_x, chev_y, ">", chev_size, kWeightRegular, lr, lg, lb,
                            (selected ? 0.90f : 0.72f) * alpha, VISE_TEXT_ALIGN_CENTER);
            const float idx_x = chev_left_x - 24.0f * s;
            float val_right_x = idx_x - 8.0f * s;
            if (total_n > 0) {
                const std::string idx_str = std::to_string(cur_i) + " / " + std::to_string(total_n);
                draw_crisp_text(d, idx_x, val_y, idx_str, 16.5f * s, kWeightRegular, lr, lg, lb,
                                (selected ? 0.78f : 0.62f) * alpha, VISE_TEXT_ALIGN_RIGHT);
                val_right_x = idx_x - 48.0f * s;
            }
            bool draw_val_text = true;
            if (st.is_pad_binding_row(row_enum)) {
                const std::uint32_t bound_btn = st.pad_binding_button(row_enum);
                if (bound_btn != 0u) {
                    const InlineToken tok = pad_badge_for_button(bound_btn, gk_tab);
                    const auto icon_opt = icon_for_single(tok.keycap, true, gk_tab);
                    const float icon_sz = std::round(24.0f * s);
                    const float icon_x = std::round(val_right_x - icon_sz);
                    const float icon_y = std::round(ry + (row_h - icon_sz) * 0.5f);
                    if (icon_opt && icons::draw_icon(d, *icon_opt, icon_x, icon_y, icon_sz, lr, lg, lb,
                                                     (selected ? 0.96f : 0.92f) * alpha)) {
                        val_right_x = icon_x - 8.0f * s;
                    } else if (const int ddir = dpad_dir_from_keycap(tok.keycap); ddir >= 0) {
                        draw_dpad_dir_icon(d, icon_x, icon_y, icon_sz, ddir, lr, lg, lb, alpha);
                        val_right_x = icon_x - 8.0f * s;
                    } else {
                        const float cap_h = std::round(22.0f * s);
                        const float cap_w = tok.circle ? cap_h : std::round(36.0f * s);
                        const float cap_x = std::round(val_right_x - cap_w);
                        const float cap_y = std::round(ry + (row_h - cap_h) * 0.5f);
                        const float radius = tok.circle ? cap_h * 0.5f : 5.0f * s;
                        d->draw_rect(d->ctx, cap_x, cap_y, cap_w, cap_h, selected ? 0.14f : 0.96f,
                                     selected ? 0.10f : 0.95f, selected ? 0.18f : 0.99f, 0.94f * alpha, radius);
                        draw_badge_glyph(d, cap_x + cap_w * 0.5f, cap_y + cap_h * 0.5f, cap_h, tok.keycap, tok.circle,
                                         tok.ps, selected ? 0.98f : 0.10f, selected ? 0.97f : 0.08f,
                                         selected ? 1.0f : 0.14f, s, alpha);
                        val_right_x = cap_x - 8.0f * s;
                    }
                }
            } else if (st.is_key_binding_row(row_enum)) {
                const std::uint8_t bound_vk = st.key_binding_vk(row_enum);
                if (bound_vk != 0u) {
                    const bool is_mouse_btn =
                        bound_vk == key::kMouse3 || bound_vk == key::kMouse4 || bound_vk == key::kMouse5;
                    const InlineToken tok = key_badge_for_vk(bound_vk);
                    const auto icon_opt = icon_for_single(tok.keycap, false, gk_tab);
                    const float icon_sz = std::round((is_mouse_btn ? 24.0f : 26.0f) * s);
                    const float icon_x = std::round(val_right_x - icon_sz);
                    const float icon_y = std::round(ry + (row_h - icon_sz) * 0.5f);
                    if (icon_opt && icons::draw_icon(d, *icon_opt, icon_x, icon_y, icon_sz, lr, lg, lb,
                                                     (selected ? 0.96f : 0.92f) * alpha)) {
                        val_right_x = icon_x - 8.0f * s;
                        if (!is_mouse_btn) draw_val_text = false;
                    } else {
                        const float cap_h = std::round(22.0f * s);
                        const float text_w = measure_crisp_text_w(d, tok.keycap, 12.5f * s, kWeightBold);
                        const float cap_w = std::max(cap_h, std::round(text_w + 14.0f * s));
                        const float cap_x = std::round(val_right_x - cap_w);
                        const float cap_y = std::round(ry + (row_h - cap_h) * 0.5f);
                        d->draw_rect(d->ctx, cap_x, cap_y, cap_w, cap_h, selected ? 0.14f : 0.96f,
                                     selected ? 0.10f : 0.95f, selected ? 0.18f : 0.99f, 0.94f * alpha, 4.0f * s);
                        draw_badge_glyph(d, cap_x + cap_w * 0.5f, cap_y + cap_h * 0.5f, cap_h, tok.keycap, false, false,
                                         selected ? 0.98f : 0.10f, selected ? 0.97f : 0.08f, selected ? 1.0f : 0.14f, s,
                                         alpha);
                        val_right_x = cap_x - 8.0f * s;
                        if (!is_mouse_btn) draw_val_text = false;
                    }
                }
            }
            if (draw_val_text) {
                draw_crisp_text(d, val_right_x, val_y, val_text, val_size, kWeightRegular, lr, lg, lb, la,
                                VISE_TEXT_ALIGN_RIGHT);
            }
        } else if (meta.is_toggle) {
            const bool on = st.toggle_value(row_enum);
            draw_toggle_pill(d, row_right_x, ry, row_h, on, selected, s, alpha);
            const float val_size = 17.5f * s;
            draw_crisp_text(d, row_right_x - 62.0f * s, ry + (row_h - val_size) * 0.5f - 1.0f * s, val_text, val_size,
                            kWeightRegular, lr, lg, lb, la, VISE_TEXT_ALIGN_RIGHT);
        } else {
            const std::uint8_t gk = g_gamepad_kind.load(std::memory_order_relaxed);
            const bool is_ps = is_pad && gk == 1;
            const std::string_view keycap = !is_pad ? "Enter" : (gk == 1 ? "X" : (gk == 2 ? "B" : "A"));
            const float text_size = 16.0f * s;
            const auto icon_opt = icon_for_single(keycap, is_pad, gk);
            const float icon_sz = std::round(25.0f * s);
            const float icon_x = std::round(row_right_x - icon_sz);
            const float icon_y = std::round(ry + (row_h - icon_sz) * 0.5f);
            if (icon_opt && icons::draw_icon(d, *icon_opt, icon_x, icon_y, icon_sz, lr, lg, lb,
                                             (selected ? 0.92f : 0.88f) * alpha)) {
                draw_crisp_text(d, icon_x - 8.0f * s, ry + (row_h - text_size) * 0.5f - 1.0f * s,
                                is_pad ? "Press" : "Click /", text_size, kWeightRegular, lr, lg, lb,
                                (selected ? 0.85f : 0.70f) * alpha, VISE_TEXT_ALIGN_RIGHT);
            } else {
                const float cap_h = std::round(22.0f * s);
                const float cap_w = is_pad ? cap_h : std::round(48.0f * s);
                const float cap_x = std::round(row_right_x - cap_w);
                const float cap_y = std::round(ry + (row_h - cap_h) * 0.5f);
                const float radius = is_pad ? cap_h * 0.5f : 4.0f * s;
                draw_crisp_text(d, cap_x - 8.0f * s, ry + (row_h - text_size) * 0.5f - 1.0f * s,
                                is_pad ? "Press" : "Click /", text_size, kWeightRegular, lr, lg, lb,
                                (selected ? 0.85f : 0.70f) * alpha, VISE_TEXT_ALIGN_RIGHT);
                if (is_pad) {
                    d->draw_rect(d->ctx, cap_x, cap_y, cap_w, cap_h, selected ? 0.14f : 0.98f, selected ? 0.10f : 0.97f,
                                 selected ? 0.18f : 1.0f, 0.95f * alpha, radius);
                    draw_badge_glyph(d, cap_x + cap_w * 0.5f, cap_y + cap_h * 0.5f, cap_h, keycap, true, is_ps,
                                     selected ? 0.98f : 0.10f, selected ? 0.97f : 0.08f, selected ? 1.0f : 0.14f, s,
                                     alpha);
                } else {
                    if (d->draw_rect_outline) {
                        d->draw_rect_outline(d->ctx, cap_x, cap_y, cap_w, cap_h, lr, lg, lb, 0.72f * alpha, radius,
                                             std::max(1.0f, 1.2f * s));
                    }
                    draw_badge_glyph(d, cap_x + cap_w * 0.5f, cap_y + cap_h * 0.5f, cap_h, keycap, false, false, lr, lg,
                                     lb, s, (selected ? 0.90f : 0.82f) * alpha);
                }
            }
        }
    }

    if (use_clip) {
        d->pop_clip_rect(d->ctx);
    }

    // Native thin rounded vertical scrollbar on the right edge of the left column.
    if (max_scroll > 1.0f) {
        const float sb_w = std::max(3.0f, std::round(5.0f * s));
        const float thumb_ratio = std::clamp(list_h / content_h, 0.15f, 1.0f);
        const float sb_thumb_h = std::round(list_h * thumb_ratio);
        const float sb_thumb_y = std::round(list_top + (scroll_y / max_scroll) * (list_h - sb_thumb_h));
        d->draw_rect(d->ctx, std::round(scrollbar_x), sb_thumb_y, sb_w, sb_thumb_h, 1.0f, 1.0f, 1.0f, 0.28f * alpha,
                     sb_w * 0.5f);
    }

    // Bottom-left item index counter (e.g. "1  /  12")
    const float counter_y = list_bottom + 24.0f * s;
    const std::string cur_str = std::to_string(rows.empty() ? 0 : st.selected + 1);
    const std::string total_str = "/  " + std::to_string(rows.size());
    draw_crisp_text(d, left_x, counter_y, cur_str, 17.5f * s, kWeightRegular, 0.98f, 0.97f, 1.0f, alpha,
                    VISE_TEXT_ALIGN_LEFT);
    draw_crisp_text(d, left_x + (st.selected + 1 >= 10 ? 32.0f : 22.0f) * s, counter_y, total_str, 17.5f * s,
                    kWeightRegular, 0.90f, 0.86f, 0.94f, 0.58f * alpha, VISE_TEXT_ALIGN_LEFT);

    // 4. Right column: dynamic native description pane with inline drawn button badges
    const std::uint8_t gk = g_gamepad_kind.load(std::memory_order_relaxed);
    const PauseRow active_row = st.current_row();
    const PauseRowMeta cur_meta = pause_row_meta(active_row);
    const float desc_top = 176.0f * s + y_offset;
    draw_crisp_text(d, right_x, desc_top, cur_meta.title, 21.5f * s, kWeightBold, 0.98f, 0.97f, 1.0f, alpha,
                    VISE_TEXT_ALIGN_LEFT);
    draw_fading_rule(d, right_x, desc_top + 34.0f * s, std::min(right_w, 520.0f * s), 1.5f * s, 0.94f, 0.46f, 0.66f,
                     0.85f * alpha);

    // Substitute input-dependent phrasing and live-bound controls so players always see their active icons.
    const Config cfg = config();
    std::string_view desc1 = cur_meta.desc1;
    std::string_view desc2 = cur_meta.desc2;
    if (is_pixel_stepper_row(active_row)) {
        desc2 = "{dpad_lr} steps 10 px; hold {fast_step} + {dpad_lr} for 50 px fast step.";
    }
    switch (active_row) {
        case PauseRow::StartManual:
            desc2 = is_pad ? "Switch modes anytime with {shift_up} + {shift_down}."
                           : (cfg.keys.toggle != 0 ? "Switch modes anytime with {key_toggle}."
                                                   : "Keyboard toggle key is Off (bind it in Controls).");
            break;
        case PauseRow::RealAutoMode:
            desc1 = is_pad ? "Press {shift_up} + {shift_down} to cycle: Native Auto -> Real Auto (PRND) -> Manual."
                           : (cfg.keys.toggle != 0
                                  ? "Press {key_toggle} to cycle: Native Auto -> Real Auto (PRND) -> Manual."
                                  : "Cycles Native Auto -> Real Auto (PRND) -> Manual (bind toggle in Controls).");
            desc2 =
                is_pad
                    ? "Tap {shift_up} / {shift_down} for R/N/D, hold {shift_down} stopped for Park, {brake} brakes."
                    : (cfg.keys.park != 0
                           ? "Tap {key_up} / {key_down} for R/N/D, {key_park} (or hold {key_down}) for Park, {brake} "
                             "brakes."
                           : "Tap {key_up} / {key_down} for R/N/D, hold {key_down} stopped for Park, {brake} brakes.");
            break;
        case PauseRow::StartGear:
            desc2 =
                is_pad ? "In Neutral (N), rev freely with {throttle} on slopes; tap {shift_up} / {shift_down} to shift."
                       : "In Neutral (N), rev freely with {throttle} and roll on slopes; press {key_n} anytime.";
            break;
        case PauseRow::RequireClutchToShift:
            desc2 = is_pad ? (cfg.clutch != 0 ? "Hold {pad_clutch} while shifting with {shift_up} / {shift_down}."
                                              : "Gamepad clutch is Off (assign a button in Controls).")
                           : (cfg.keys.clutch != 0 ? "Hold {key_clutch} while shifting with {key_up} / {key_down}."
                                                   : "Keyboard clutch is Off (assign a key in Controls).");
            break;
        case PauseRow::LaunchControl:
            desc1 = is_pad ? (cfg.clutch != 0
                                  ? "Hold {brake} (or {pad_clutch}) + {throttle} while stopped to stage 2-step RPM."
                                  : "Hold {brake} + {throttle} while stopped to stage 2-step launch RPM.")
                           : (cfg.keys.clutch != 0
                                  ? "Hold {brake} (or {key_clutch}) + {throttle} while stopped to stage 2-step RPM."
                                  : "Hold {brake} + {throttle} while stopped to stage 2-step launch RPM.");
            break;
        case PauseRow::BurnoutMode:
            desc1 = "Two-Pedal: hold {brake} + {throttle} in gear without reversing. Line-Lock: clamps front wheels.";
            break;
        case PauseRow::TruckRangeSplitter:
            desc1 = "Press {key_l} for Low/High Range (1.55x torque) and {key_k} for Splitter Lo/Hi half-steps.";
            break;
        case PauseRow::PlaneThrottleHold:
            desc2 = is_pad ? "Toggle {shift_up} + {shift_down}; step +/-10% with {shift_up} / {shift_down}; 2x "
                             "{throttle} or {brake} cancels."
                           : (cfg.keys.toggle != 0 ? "Toggle {key_toggle}; step +/-10% with {key_up} / {key_down}; 2x "
                                                     "{throttle} or {brake} cancels."
                                                   : "Bind toggle in Controls; step +/-10% with {key_up} / {key_down}; "
                                                     "2x {throttle} or {brake} cancels.");
            break;
        case PauseRow::PlaneThrottlePreset:
            desc2 =
                is_pad
                    ? "Default 50%. Step live with {shift_up} / {shift_down}. Hold {fast_step} + {dpad_lr} for fast "
                      "step."
                    : "Default 50%. Step live with {key_up} / {key_down}. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::SpeedUnit:
            desc2 = "Use {dpad_lr} to choose. Applies live and saves to INI.";
            break;
        case PauseRow::HudStartMode:
            desc2 = is_pad
                        ? ((cfg.hands_off != 0 && cfg.gauge_toggle != 0)
                               ? "Use {dpad_lr} here. In-game: hold {hands_off} + {gauge_pad}."
                               : "Use {dpad_lr} here. Bind Hands-Off & Gauge Cycle in Controls.")
                        : (cfg.keys.gauge != 0 ? "Use {dpad_lr} here. In-game: press {key_gauge} to cycle."
                                               : "Use {dpad_lr} here. Keyboard gauge key is Off (bind in Controls).");
            break;
        case PauseRow::HudEditPositions:
            desc2 = "Full pixel-accurate X/Y range clamped inside the window. Press {pos_key} or {accept} to open.";
            break;
        case PauseRow::PosResetAll:
            desc2 = is_pad ? "Press {accept} to reset the entire HUD layout immediately."
                           : "Press {accept} or click to reset the entire HUD layout immediately.";
            break;
        case PauseRow::CreepStrength:
            desc2 = "Range 0.2x-2.0x (default 1.0x). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ShiftThrottleCutMs:
            desc2 = "Default 120 ms. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::AutoClutchArmed:
            desc1 = cfg.clutch != 0 ? "Returns the gamepad clutch button ({pad_clutch}) to the game when armed."
                                    : "Gamepad clutch button is Off (assign one in Controls).";
            break;
        case PauseRow::PadShiftUp:
            desc1 = "Tap {shift_up} to shift up. Press {shift_up} + {shift_down} together to toggle Manual / Auto.";
            desc2 = "Use {dpad_lr} to rebind live. Saves automatically to NativeTransmission.ini.";
            break;
        case PauseRow::PadShiftDown:
            desc1 = "Tap {shift_down} to shift down. Hold {shift_down} while stopped for Park (P).";
            desc2 = "Press {shift_up} + {shift_down} together to switch Manual / Auto.";
            break;
        case PauseRow::PadClutch:
            desc1 = cfg.clutch != 0 ? "Hold {pad_clutch} to disengage the clutch in manual mode."
                                    : "Gamepad clutch is currently Off. Use {dpad_lr} to assign a button.";
            desc2 = "Applies immediately without restarting the game.";
            break;
        case PauseRow::PadHandsOff:
            desc1 = cfg.hands_off != 0 ? "Hold {hands_off} to pass shift & clutch buttons through to the game."
                                       : "Hands-Off button is currently Off. Use {dpad_lr} to assign a button.";
            desc2 = (cfg.hands_off != 0 && cfg.gauge_toggle != 0)
                        ? "Also reveals the Gauge Cycle prompt ({hands_off} + {gauge_pad}) while held in a car."
                        : "Also reveals the Gauge Cycle prompt when a Gauge Cycle button is assigned.";
            break;
        case PauseRow::PadGaugeToggle:
            desc1 = (cfg.hands_off != 0 && cfg.gauge_toggle != 0)
                        ? "Hold {hands_off} + press {gauge_pad} in a car to cycle the HUD gauge."
                        : "Use {dpad_lr} to choose a gamepad gauge cycle button (or Off).";
            desc2 = "Applies immediately and saves to NativeTransmission.ini.";
            break;
        case PauseRow::KeyShiftUp:
            desc1 = "Press {key_up} to shift up a gear (supports keyboard & Mouse3/4/5).";
            desc2 = "Use {dpad_lr} to rebind live. Saves automatically to NativeTransmission.ini.";
            break;
        case PauseRow::KeyShiftDown:
            desc1 = "Press {key_down} to shift down. Hold {key_down} while stopped for Park (P).";
            desc2 = "Use {dpad_lr} to rebind live. Saves automatically to NativeTransmission.ini.";
            break;
        case PauseRow::KeyPark:
            desc1 = cfg.keys.park != 0 ? "Press {key_park} while stopped in Manual or Real Auto to toggle Park (P)."
                                       : "Dedicated Park key is Off. Use {dpad_lr} to assign a key.";
            desc2 = "You can also hold {key_down} while stopped to enter Park.";
            break;
        case PauseRow::KeyClutch:
            desc1 = cfg.keys.clutch != 0 ? "Hold {key_clutch} to disengage the clutch on keyboard."
                                         : "Keyboard clutch is Off. Use {dpad_lr} to assign a key.";
            desc2 = "Use {dpad_lr} to rebind live. Applies immediately without restarting.";
            break;
        case PauseRow::KeyToggle:
            desc1 = cfg.keys.toggle != 0 ? "Press {key_toggle} to cycle transmission modes on keyboard."
                                         : "Keyboard mode toggle is Off. Use {dpad_lr} to assign a key.";
            desc2 = "Use {dpad_lr} to rebind live. Also toggles Plane Throttle Hold if enabled.";
            break;
        case PauseRow::KeyGauge:
            desc1 = cfg.keys.gauge != 0 ? "Press {key_gauge} in a car to cycle the HUD gauge: Full -> Gear -> Off."
                                        : "Keyboard gauge key is Off. Use {dpad_lr} to assign a key.";
            desc2 = "Use {dpad_lr} to rebind live. Applies immediately.";
            break;
        case PauseRow::KbSoftThrottle:
            desc1 = "Single {key_w} hold cruises at partial throttle; double-tap {key_w} for 100% full gas.";
            break;
        case PauseRow::KbSoftThrottleCap:
            desc1 = "Throttle applied on a single {key_w} hold before double-tapping {key_w} (20% to 85%).";
            desc2 = "Default 45%. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::StallEngine: {
            const bool has_clutch = is_pad ? (cfg.clutch != 0) : (cfg.keys.clutch != 0);
            desc2 = has_clutch ? "Press {throttle} with {clutch} (or in P/1st) to restart."
                               : "Shift to P or 1st and press {throttle} to restart.";
            break;
        }
        case PauseRow::EngineDamageScale:
            desc2 = "Range 0.1x-5.0x (default 1.0x). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::OverRevLimit:
            desc2 = "Default 1.15x (Off = unrestricted). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::HudSize:
            desc2 = "Scales with display resolution. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ResetDefaults:
            desc2 = is_pad ? "Press {accept} to reset immediately." : "Press {accept} or click to reset immediately.";
            break;
        case PauseRow::AutoTempManual:
            desc1 = is_pad ? "Tap {shift_up} / {shift_down} in Native Auto to temporarily hold a gear (D-MAN)."
                           : "Tap {key_up} / {key_down} in Native Auto to temporarily hold a gear (D-MAN).";
            break;
        case PauseRow::InputModeRow:
            desc2 = "Use {dpad_lr} to switch between Auto, Gamepad, or Keyboard.";
            break;
        case PauseRow::EngineBraking:
            desc2 = "Use {dpad_lr} to choose Off, Normal, or Strong off-throttle braking.";
            break;
        case PauseRow::RevLimiter:
            desc2 = "Use {dpad_lr} to choose Stock, Soft, or Hard bouncing fuel cut.";
            break;
        case PauseRow::ExhaustFlames:
            desc2 = "Use {dpad_lr} to choose Off, Quickshift, or Backfire supplemental flames.";
            break;
        case PauseRow::ExhaustSmoke:
            desc2 = "Use {dpad_lr} to choose Off, Free Rev, or Under Heavy Load smoke.";
            break;
        case PauseRow::TcsMode:
            desc2 = "Use {dpad_lr} to choose Off, Sport, or Full traction control.";
            break;
        case PauseRow::EscMode:
            desc2 = "Use {dpad_lr} to choose Off, Sport, or Full stability control.";
            break;
        case PauseRow::TempUnitRow:
            desc2 = "Use {dpad_lr} to switch between Celsius and Fahrenheit.";
            break;
        case PauseRow::PosSpeedMode:
        case PauseRow::PosSpeedUnitMode:
        case PauseRow::PosShiftLightMode:
        case PauseRow::PosPedalsMode:
        case PauseRow::PosBoostMode:
        case PauseRow::PosFuelMode:
        case PauseRow::PosPreviewMode:
        case PauseRow::PosSensorsMode:
        case PauseRow::PosDriftMode:
        case PauseRow::PosGforceMode:
        case PauseRow::PosDragMode:
            desc2 = "Use {dpad_lr} to switch between Auto and Custom X/Y placement.";
            break;
        case PauseRow::ClutchBite:
            desc2 = "Lower values snap quickly; higher slip smoothly. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::LaunchRpmPct:
            desc2 = "Range 30%-90% (default 55%). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ExhaustPopMin:
            desc2 = "Range 0..Max pops per burst. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ExhaustPopMax:
            desc2 = "Range 1..6 pops per shift. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ExhaustPopIntervalMs:
            desc2 = "Default 110 ms (50-300 ms). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ExhaustPopMinRpm:
            desc2 = "Range 30%-95% of redline. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ExhaustPopChance:
            desc2 = "Default 80% (10%-100%). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::BurbleMaxPops:
            desc2 = "Default 6 (1-12 pops per lift). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::BurbleIntensity:
            desc2 = "Range 10%-100% crackle density. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::BurbleDurationMs:
            desc2 = "Default 1200 ms (200-3000 ms). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::BurbleMinRpmPct:
            desc2 = "Range 20%-85% of redline. Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::BurbleMinSpeedMph:
            desc2 = "Range 0-80 MPH (0 = stationary). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ExhaustFlameScale:
            desc2 = "Default 100% (25%-200%). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::ExhaustFlameIntervalMs:
            desc2 = "Default 320 ms (100-1200 ms). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::HudWidgetScale:
            desc2 = "Range 0.75x-2.00x (default 1.35x). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        case PauseRow::HudFuelWarnPct:
            desc2 = "Range 5%-40% (default 15%). Hold {fast_step} + {dpad_lr} for fast step.";
            break;
        default:
            break;
    }

    draw_rich_desc_line(d, right_x, desc_top + 56.0f * s, desc1, 17.5f * s, 0.96f, 0.94f, 0.98f, 0.94f * alpha, is_pad,
                        gk, cfg, s);
    draw_rich_desc_line(d, right_x, desc_top + 98.0f * s, desc2, 16.5f * s, 0.90f, 0.86f, 0.94f, 0.88f * alpha, is_pad,
                        gk, cfg, s);

    // Live full-screen preview rendering ALL 12 real HUD elements simultaneously
    if (st.hud_layout_mode) {
        HudLayoutHighlight hl = HudLayoutHighlight::None;
        if (active_row == PauseRow::PosCoreX || active_row == PauseRow::PosCoreY)
            hl = HudLayoutHighlight::Core;
        else if (active_row == PauseRow::PosSpeedMode || active_row == PauseRow::PosSpeedX ||
                 active_row == PauseRow::PosSpeedY)
            hl = HudLayoutHighlight::Speed;
        else if (active_row == PauseRow::PosSpeedUnitMode || active_row == PauseRow::PosSpeedUnitX ||
                 active_row == PauseRow::PosSpeedUnitY)
            hl = HudLayoutHighlight::SpeedUnit;
        else if (active_row == PauseRow::PosShiftLightMode || active_row == PauseRow::PosShiftLightX ||
                 active_row == PauseRow::PosShiftLightY)
            hl = HudLayoutHighlight::ShiftLight;
        else if (active_row == PauseRow::PosPedalsMode || active_row == PauseRow::PosPedalsX ||
                 active_row == PauseRow::PosPedalsY)
            hl = HudLayoutHighlight::Pedals;
        else if (active_row == PauseRow::PosBoostMode || active_row == PauseRow::PosBoostX ||
                 active_row == PauseRow::PosBoostY)
            hl = HudLayoutHighlight::Boost;
        else if (active_row == PauseRow::PosFuelMode || active_row == PauseRow::PosFuelX ||
                 active_row == PauseRow::PosFuelY)
            hl = HudLayoutHighlight::Fuel;
        else if (active_row == PauseRow::PosPreviewMode || active_row == PauseRow::PosPreviewX ||
                 active_row == PauseRow::PosPreviewY)
            hl = HudLayoutHighlight::Preview;
        else if (active_row == PauseRow::PosSensorsMode || active_row == PauseRow::PosSensorsX ||
                 active_row == PauseRow::PosSensorsY)
            hl = HudLayoutHighlight::Sensors;
        else if (active_row == PauseRow::PosDriftMode || active_row == PauseRow::PosDriftX ||
                 active_row == PauseRow::PosDriftY)
            hl = HudLayoutHighlight::Drift;
        else if (active_row == PauseRow::PosGforceMode || active_row == PauseRow::PosGforceX ||
                 active_row == PauseRow::PosGforceY)
            hl = HudLayoutHighlight::Gforce;
        else if (active_row == PauseRow::PosDragMode || active_row == PauseRow::PosDragX ||
                 active_row == PauseRow::PosDragY)
            hl = HudLayoutHighlight::Drag;
        hud_draw_layout_preview(d, st.cfg, hl, alpha);
    }

    // 5. Bottom-right adaptive native prompt bar (auto-detects Xbox / PlayStation / Nintendo / Keyboard)
    const bool on_adjust_row = cur_meta.is_slider || cur_meta.is_selector;
    const bool is_pixel_stepper = is_pixel_stepper_row(active_row);
    const std::string_view back_key = !is_pad ? "Esc" : (gk == 1 ? "O" : (gk == 2 ? "A" : "B"));
    const float back_w = (is_pad ? 24.0f : 44.0f) * s;
    const std::string_view adj_key =
        on_adjust_row ? "DPAD_LR" : (!is_pad ? "Enter" : (gk == 1 ? "X" : (gk == 2 ? "B" : "A")));
    const float adj_w = (on_adjust_row ? 46.0f : (is_pad ? 24.0f : 50.0f)) * s;
    const std::string_view adj_label = on_adjust_row ? "ADJUST" : "SELECT";
    const bool adj_circle = !on_adjust_row && is_pad;

    const float back_left = draw_footer_prompt(d, back_right_x, footer_y, footer_h, "BACK", back_key, back_w, is_pad,
                                               is_pad && gk == 1, is_pad, gk, back_hovered, s, alpha);
    float next_left = draw_footer_prompt(d, back_left - 22.0f * s, footer_y, footer_h, adj_label, adj_key, adj_w,
                                         adj_circle, adj_circle && gk == 1, is_pad, gk, false, s, alpha);
    if (cur_meta.is_slider || is_pixel_stepper) {
        next_left = draw_footer_prompt(d, next_left - 22.0f * s, footer_y, footer_h, "FAST STEP", "FAST_STEP_COMBO",
                                       78.0f * s, false, false, is_pad, gk, false, s, alpha);
    }
    const bool can_reset_row = active_row != PauseRow::ResetDefaults && active_row != PauseRow::HudEditPositions &&
                               active_row != PauseRow::PosResetAll;
    if (can_reset_row) {
        const std::string_view def_key = !is_pad ? "R" : (gk == 1 ? "TRI" : (gk == 2 ? "X" : "Y"));
        next_left =
            draw_footer_prompt(d, next_left - 22.0f * s, footer_y, footer_h, "DEFAULT", def_key,
                               (is_pad ? 24.0f : 26.0f) * s, is_pad, is_pad && gk == 1, is_pad, gk, false, s, alpha);
    }
    if (!st.hud_layout_mode && st.active_tab == static_cast<std::size_t>(PauseTab::HudGauges)) {
        const std::string_view pos_key = !is_pad ? "X" : (gk == 1 ? "SQ" : (gk == 2 ? "Y" : "X"));
        (void)draw_footer_prompt(d, next_left - 22.0f * s, footer_y, footer_h, "POSITIONS", pos_key,
                                 (is_pad ? 24.0f : 26.0f) * s, is_pad, is_pad && gk == 1, is_pad, gk, false, s, alpha);
    }
}

void sync_pause_entry() {
    if (!g_host || !g_overlay_draw || !g_has_pause_cap) return;
    const bool want = shared().live_pause_menu.load(std::memory_order_relaxed);
    if (!want) {
        if (vise_handle_valid(g_pause_entry)) {
            g_open.store(false, std::memory_order_release);
            g_visible.store(false, std::memory_order_release);
            shared().pause_menu_open.store(false, std::memory_order_release);
            if (g_host->unregister_pause_entry) g_host->unregister_pause_entry(g_host->ctx, g_pause_entry);
            g_pause_entry = {};
            MT_INFO("pause menu: unregistered Native Transmission entry");
        }
        return;
    }
    if (vise_handle_valid(g_pause_entry) || !g_host->register_pause_entry) return;

    vise_pause_entry_desc_v1 desc{};
    desc.size = sizeof(desc);
    desc.flags = 0;
    desc.label = sv("Native Transmission");
    desc.on_select = &on_pause_select;
    desc.on_command = &on_pause_command;
    desc.user = nullptr;
    desc.icon_kind = VISE_PAUSE_ICON_DEFAULT;  // Stock Settings gear icon
    desc.icon_index = 0;
    desc.icon_key = 0;

    vise_handle_t h{};
    const vise_status_t st = g_host->register_pause_entry(g_host->ctx, &desc, &h);
    if (st == VISE_OK && vise_handle_valid(h)) {
        g_pause_entry = h;
        MT_INFO("pause menu: registered Native Transmission settings entry");
    }
}

void VISE_CALL sync_tick(void* /*user*/, double /*dt*/) {
    g_last_tick_ms.store(monotonic_ms(), std::memory_order_relaxed);
    if (g_visible.load(std::memory_order_acquire)) {
        // Game unpaused externally: clear pause-page active without trying to re-focus the pause entry.
        close_pause_page_now(false);
    }
    sync_pause_entry();
}

}  // namespace

void pause_menu_install(const vise_host_api_v1* host, bool overlay_draw, const std::wstring& ini_path) {
    if (!host || !overlay_draw || host->register_hud == nullptr || host->register_pause_entry == nullptr) return;
    int32_t has_pause = 0;
    if (host->query_capability(host->ctx, sv("pause_menu"), &has_pause) != VISE_OK || !has_pause) return;

    g_host = host;
    g_ini_path = ini_path;
    g_overlay_draw = overlay_draw;
    g_has_pause_cap = true;
    g_open.store(false, std::memory_order_release);
    g_visible.store(false, std::memory_order_release);
    g_need_icon_release.store(false, std::memory_order_release);
    start_ini_writer();
    sony_hid::start();

    if (host->register_hud(host->ctx, &draw_pause_page, nullptr, &g_hud) != VISE_OK) {
        g_hud = {};
        stop_ini_writer();
        sony_hid::stop();
        g_host = nullptr;
        g_has_pause_cap = false;
        return;
    }
    if (host->register_key != nullptr) {
        if (host->register_key(host->ctx, &on_key, nullptr, &g_key) != VISE_OK) g_key = {};
    }
    if (host->register_tick(host->ctx, &sync_tick, nullptr, &g_tick) != VISE_OK) g_tick = {};
    sync_pause_entry();
}

void pause_menu_shutdown(const vise_host_api_v1* host) {
    g_open.store(false, std::memory_order_release);
    g_visible.store(false, std::memory_order_release);
    g_need_icon_release.store(false, std::memory_order_release);
    shared().pause_menu_open.store(false, std::memory_order_release);
    stop_ini_writer();
    sony_hid::stop();
    if (host) {
        if (vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
        if (vise_handle_valid(g_key) && host->unregister_key) host->unregister_key(host->ctx, g_key);
        if (vise_handle_valid(g_pause_entry) && host->unregister_pause_entry)
            host->unregister_pause_entry(host->ctx, g_pause_entry);
        if (vise_handle_valid(g_hud) && host->unregister_hud) host->unregister_hud(host->ctx, g_hud);
    }
    if (const std::uint32_t cid = icons::current_cid(); cid != 0u) {
        const HMODULE core = GetModuleHandleW(L"vise_core.dll");
        const auto get =
            core ? reinterpret_cast<GetUiBridgeFn>(GetProcAddress(core, "vise_core_get_ui_bridge")) : nullptr;
        ViseUiBridge b{};
        if (get != nullptr && get(&b, sizeof(b)) != 0 && b.size >= kUiBridgeCanvasNeeded &&
            b.destroy_canvas != nullptr) {
            b.destroy_canvas(b.ctx, cid);
        }
    }
    icons::release_all(nullptr);
    g_tick = {};
    g_key = {};
    g_pause_entry = {};
    g_hud = {};
    g_host = nullptr;
    g_has_pause_cap = false;
}

}  // namespace mt::plugin
