#include "plugin/input_engine_pad.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <safetyhook.hpp>

#include "core/game_facts.hpp"
#include "core/pad.hpp"
#include "core/pad_router.hpp"
#include "core/shift_input.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

constexpr auto kRelaxed = std::memory_order_relaxed;
constexpr std::uint64_t kPadQuietMs = 1000;
constexpr float kPadClaimTrigger = 0.12f;

using PadSetButtonFn = void(__fastcall*)(void* pad, std::uint32_t number, std::uint32_t pressed);
using PadSetTriggerFn = void(__fastcall*)(void* pad, std::uint32_t idx, float pull, float rest, float end);

SafetyHookInline g_button_hook;
SafetyHookInline g_trigger_hook;
std::atomic<PadSetButtonFn> g_btn_trampoline{nullptr};
std::atomic<PadSetTriggerFn> g_trg_trampoline{nullptr};
std::uintptr_t g_btn_target_addr = 0;
std::uintptr_t g_trg_target_addr = 0;
std::atomic<bool> g_stopping{false};
std::atomic<std::uint32_t> g_inflight{0};
bool g_hooked = false;

std::atomic<std::uint32_t> g_watched{0};
std::atomic<std::uint32_t> g_hands_off{0};
std::atomic<std::uint32_t> g_seen_gen{0};
ShiftInput g_shift{ShiftKeys{}};
bool g_pad_shifts = false;

PadOwnerTracker g_pad_owner;
std::atomic<bool> g_pad_switched{false};

std::atomic<std::uint32_t> g_raw{0};
std::atomic<std::uint32_t> g_out{0};
std::atomic<std::uint16_t> g_pause_raw{0};
AtomicFloat g_raw_lt;
AtomicFloat g_raw_rt;
std::atomic_flag g_busy = ATOMIC_FLAG_INIT;

struct InflightGuard {
    InflightGuard() noexcept { g_inflight.fetch_add(1u, std::memory_order_acquire); }
    ~InflightGuard() noexcept { g_inflight.fetch_sub(1u, std::memory_order_release); }
    InflightGuard(const InflightGuard&) = delete;
    InflightGuard& operator=(const InflightGuard&) = delete;
};

bool bytes_match_safe(const void* at, const void* expected, std::size_t len) {
    __try {
        return std::memcmp(at, expected, len) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void apply_engine_pad_bindings(const Config& c) {
    g_pad_shifts = c.input == InputMode::Gamepad || c.input == InputMode::Auto;
    const std::uint32_t up = g_pad_shifts ? c.shift_up : 0;
    const std::uint32_t down = g_pad_shifts ? c.shift_down : 0;
    const std::uint32_t clutch = g_pad_shifts ? c.clutch : 0;
    const std::uint32_t gauge = c.gauge_toggle;
    const bool gauge_elsewhere = c.input != InputMode::Gamepad && c.keys.gauge != 0;
    const std::uint32_t mode_switch =
        (g_pad_shifts && c.hands_off_mode_switch != 0u && c.hands_off != 0u && c.hands_off != c.hands_off_mode_switch)
            ? c.hands_off_mode_switch
            : 0u;
    g_shift = ShiftInput(ShiftKeys{up, down, clutch, c.hands_off, gauge, gauge_elsewhere, mode_switch});
    const std::uint32_t talk_watch = (up | down | clutch) != 0u ? button::kUp : 0u;
    g_watched.store(up | down | clutch | c.hands_off | gauge | mode_switch | talk_watch, kRelaxed);
    g_hands_off.store(c.hands_off, kRelaxed);
    g_raw.store(0, kRelaxed);
    g_out.store(0, kRelaxed);
}

// Maps build 1.0.2.1 engine CPad button numbers (2..15) to normalized mt::button bits.
std::uint32_t engine_button_bit(std::uint32_t number) {
    using namespace button;
    switch (number) {
        case 2u:
            return kLB;
        case 3u:
            return kRB;
        case 4u:
            return kY;
        case 5u:
            return kB;
        case 6u:
            return kA;
        case 7u:
            return kX;
        case 8u:
            return kView;
        case 9u:
            return kLS;
        case 10u:
            return kRS;
        case 11u:
            return kMenu;
        case 12u:
            return kUp;
        case 13u:
            return kRight;
        case 14u:
            return kDown;
        case 15u:
            return kLeft;
        default:
            return 0u;
    }
}

std::uint16_t pause_bit_for(std::uint32_t bit) {
    constexpr std::uint32_t kPauseMask = button::kUp | button::kDown | button::kLeft | button::kRight | button::kLB |
                                         button::kRB | button::kA | button::kB | button::kX | button::kY;
    return static_cast<std::uint16_t>(bit & kPauseMask);
}

bool is_player_pad(void* pad, std::uint64_t now, bool active) {
    const PadClaimStatus status = g_pad_owner.claim(reinterpret_cast<std::uintptr_t>(pad), now, active, kPadQuietMs);
    if (status == PadClaimStatus::Rejected) return false;
    if (status == PadClaimStatus::Switched) {
        g_raw.store(0, kRelaxed);
        g_out.store(0, kRelaxed);
        g_pause_raw.store(0, kRelaxed);
        g_raw_lt.store(0.0f);
        g_raw_rt.store(0.0f);
        shared().lt.store(0.0f);
        shared().rt.store(0.0f);
        shared().set_pad_clutch(false);
        g_pad_switched.store(true, std::memory_order_release);
    }
    return true;
}

void call_btn_orig(void* pad, std::uint32_t number, std::uint32_t pressed) noexcept {
    if (const auto orig = g_btn_trampoline.load(std::memory_order_acquire)) {
        orig(pad, number, pressed);
    }
}

void call_trg_orig(void* pad, std::uint32_t idx, float pull, float rest, float end) noexcept {
    if (const auto orig = g_trg_trampoline.load(std::memory_order_acquire)) {
        orig(pad, idx, pull, rest, end);
    }
}

void __fastcall pad_set_button_detour(void* pad, std::uint32_t number, std::uint32_t pressed) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire) || pad == nullptr) {
        call_btn_orig(pad, number, pressed);
        return;
    }

    const std::uint32_t bit = engine_button_bit(number);
    if (bit == 0u) {
        call_btn_orig(pad, number, pressed);
        return;
    }

    const bool down = pressed != 0u;
    const std::uint64_t now = now_ms();
    if (!is_player_pad(pad, now, down)) {
        call_btn_orig(pad, number, pressed);
        return;
    }

    SharedState& s = shared();
    if (const std::uint16_t pb = pause_bit_for(bit); pb != 0u) {
        const std::uint16_t next_pause = down ? static_cast<std::uint16_t>(g_pause_raw.fetch_or(pb, kRelaxed) | pb)
                                              : static_cast<std::uint16_t>(g_pause_raw.fetch_and(~pb, kRelaxed) & ~pb);
        s.gi_pause_mask.store(next_pause, kRelaxed);
        s.gi_pause_seen_ms.store(now, kRelaxed);
    }
    if (s.pause_menu_open.load(kRelaxed)) {
        call_btn_orig(pad, number, pressed);
        return;
    }

    const std::uint32_t gen = s.config_gen.load(std::memory_order_acquire);
    if (gen != g_seen_gen.load(kRelaxed)) {
        if (!g_busy.test_and_set(std::memory_order_acquire)) {
            apply_engine_pad_bindings(config());
            g_seen_gen.store(gen, kRelaxed);
            g_busy.clear(std::memory_order_release);
        }
    }

    const std::uint32_t watched = g_watched.load(kRelaxed);
    const std::uint32_t hands_off_mask = g_hands_off.load(kRelaxed);

    if (bit == button::kA) {
        s.user_handbrake.store(down, kRelaxed);
        if ((watched & button::kA) == 0u) {
            const bool hands_off_held = hands_off_mask != 0u && (g_raw.load(kRelaxed) & hands_off_mask) != 0u;
            if (should_hold_parked_handbrake(s, now, hands_off_held)) {
                call_btn_orig(pad, number, 1u);
                return;
            }
            call_btn_orig(pad, number, pressed);
            return;
        }
    }

    if ((bit & watched) == 0u) {
        call_btn_orig(pad, number, pressed);
        return;
    }

    const std::uint32_t raw = down ? (g_raw.fetch_or(bit, kRelaxed) | bit) : (g_raw.fetch_and(~bit, kRelaxed) & ~bit);
    std::uint32_t out = raw;
    if (!g_busy.test_and_set(std::memory_order_acquire)) {
        if (g_pad_switched.exchange(false, std::memory_order_acquire)) {
            g_shift.reset();
        }
        const bool focused_now = game_input_focus_allowed();
        const PadShiftDispatch dispatch = build_pad_shift_dispatch(s, now);
        ShiftOutput o = g_shift.update(raw, now, dispatch.ctx);
        if (!focused_now) {
            o.shift = 0;
            o.park = false;
            o.toggled = false;
            o.gauge_toggled = false;
        }
        apply_pad_shift_output(s, o, dispatch.in_plane, g_pad_shifts, raw, hands_off_mask, now, focused_now);
        out = o.buttons;
        g_out.store(out, kRelaxed);
        g_busy.clear(std::memory_order_release);
    } else {
        out = g_out.load(kRelaxed);
    }

    const std::uint32_t eff_pressed = ((out & bit) != 0u) ? (pressed != 0u ? pressed : 1u) : 0u;
    call_btn_orig(pad, number, eff_pressed);
}

void __fastcall pad_set_trigger_detour(void* pad, std::uint32_t idx, float pull, float rest, float end) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire) || pad == nullptr || (idx != 0u && idx != 1u)) {
        call_trg_orig(pad, idx, pull, rest, end);
        return;
    }

    SharedState& s = shared();
    const float norm = normalize_unit_trigger(pull);
    const std::uint64_t now = now_ms();
    if (!is_player_pad(pad, now, norm > kPadClaimTrigger)) {
        call_trg_orig(pad, idx, pull, rest, end);
        return;
    }

    // Record live trigger pull even while NT's Pause Menu is open so releasing RT/LT
    // while paused never leaves stuck throttle/brake on unpause.
    if (idx == 0u) {
        g_raw_lt.store(norm);
        s.lt.store(norm);
    } else {
        g_raw_rt.store(norm);
        s.rt.store(norm);
    }

    if (s.pause_menu_open.load(kRelaxed)) {
        call_trg_orig(pad, idx, pull, rest, end);
        return;
    }

    const float raw_lt_f = (idx == 0u) ? norm : g_raw_lt.load();
    const float raw_rt_f = (idx == 1u) ? norm : g_raw_rt.load();
    const auto raw_lt = static_cast<std::int16_t>(raw_lt_f * 32767.0f + 0.5f);
    const auto raw_rt = static_cast<std::int16_t>(raw_rt_f * 32767.0f + 0.5f);
    const PadTriggerResult tr = route_pad_triggers(s, now, raw_lt, raw_rt);
    float eff_pull = pull;
    if (tr.remapped) {
        eff_pull = tr.kb_yield ? 0.0f : static_cast<float>(idx == 0u ? tr.lt : tr.rt) / 32767.0f;
    } else if (idx == 1u) {
        eff_pull = apply_plane_throttle_floor(s, now, eff_pull);
    }

    call_trg_orig(pad, idx, eff_pull, rest, end);
}

void drain_inflight() {
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
}

}  // namespace

InstallResult EnginePadInputSource::install() {
    if (g_hooked) return InstallResult::Installed;
    if (image_base_ == 0 || image_size_ <= game::kPadSetTriggerRva + game::kPadSetTriggerPrologue.size()) {
        return InstallResult::Failed;
    }

    auto* btn_target = reinterpret_cast<void*>(image_base_ + game::kPadSetButtonRva);
    auto* trg_target = reinterpret_cast<void*>(image_base_ + game::kPadSetTriggerRva);
    if (!bytes_match_safe(btn_target, game::kPadSetButtonPrologue.data(), game::kPadSetButtonPrologue.size()) ||
        !bytes_match_safe(trg_target, game::kPadSetTriggerPrologue.data(), game::kPadSetTriggerPrologue.size())) {
        MT_INFO("input: engine CPad setter bytes differ; trying next input source");
        return InstallResult::Failed;
    }

    g_stopping.store(false, std::memory_order_release);
    g_pad_owner.reset();
    g_pad_switched.store(false, kRelaxed);
    g_pause_raw.store(0, kRelaxed);
    g_raw_lt.store(0.0f);
    g_raw_rt.store(0.0f);
    apply_engine_pad_bindings(config());
    g_seen_gen.store(shared().config_gen.load(std::memory_order_acquire), kRelaxed);

    pin_self_module();

    auto btn_res = safetyhook::InlineHook::create(btn_target, reinterpret_cast<void*>(&pad_set_button_detour),
                                                  safetyhook::InlineHook::StartDisabled);
    if (!btn_res) {
        MT_WARN("input: EnginePad button hook failed (err=%d); trying next input source",
                static_cast<int>(btn_res.error().type));
        return InstallResult::Failed;
    }
    auto trg_res = safetyhook::InlineHook::create(trg_target, reinterpret_cast<void*>(&pad_set_trigger_detour),
                                                  safetyhook::InlineHook::StartDisabled);
    if (!trg_res) {
        MT_WARN("input: EnginePad trigger hook failed (err=%d); trying next input source",
                static_cast<int>(trg_res.error().type));
        btn_res->reset();
        return InstallResult::Failed;
    }

    g_btn_trampoline.store(btn_res->original<PadSetButtonFn>(), std::memory_order_release);
    g_trg_trampoline.store(trg_res->original<PadSetTriggerFn>(), std::memory_order_release);
    g_button_hook = std::move(*btn_res);
    g_trigger_hook = std::move(*trg_res);
    g_btn_target_addr = reinterpret_cast<std::uintptr_t>(btn_target);
    g_trg_target_addr = reinterpret_cast<std::uintptr_t>(trg_target);
    if (!g_button_hook.enable() || !g_trigger_hook.enable()) {
        MT_WARN("input: EnginePad hook enable failed; trying next input source");
        g_button_hook.reset();
        g_trigger_hook.reset();
        g_btn_target_addr = 0;
        g_trg_target_addr = 0;
        return InstallResult::Failed;
    }
    g_hooked = true;
    MT_INFO("input: EnginePad hooked at base+0x%llx / base+0x%llx",
            static_cast<unsigned long long>(game::kPadSetButtonRva),
            static_cast<unsigned long long>(game::kPadSetTriggerRva));
    return InstallResult::Installed;
}

void EnginePadInputSource::uninstall() {
    if (!g_hooked) return;
    g_stopping.store(true, std::memory_order_release);
    drain_inflight();
    const std::uintptr_t targets[2] = {g_btn_target_addr, g_trg_target_addr};
    const bool cleaned = safe_reset_hooks_under_pause(g_inflight, targets, [] {
        g_button_hook.reset();
        g_trigger_hook.reset();
    });
    if (!cleaned) {
        MT_WARN("input: EnginePad hooks left pinned as pass-through during teardown");
    } else {
        g_btn_target_addr = 0;
        g_trg_target_addr = 0;
    }
    g_hooked = false;
    g_pad_owner.reset();
    g_pause_raw.store(0, kRelaxed);
    shared().set_pad_clutch(false);
}

}  // namespace mt::plugin
