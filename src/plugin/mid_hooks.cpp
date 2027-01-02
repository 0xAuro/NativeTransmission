#include "plugin/mid_hooks.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <safetyhook.hpp>

#include "core/chassis_physics.hpp"
#include "core/game_facts.hpp"
#include "core/hook_match.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

std::uintptr_t g_base = 0;
std::size_t g_image_size = 0;
PeTextRange g_text{};
std::atomic<bool> g_stopping{false};
std::atomic<std::uint32_t> g_inflight{0};

bool mid_code_ok(std::uint64_t rva, std::size_t len) noexcept {
    return code_rva_in_text(g_base, g_text, rva, len);
}

struct InflightGuard {
    InflightGuard() noexcept { g_inflight.fetch_add(1u, std::memory_order_acquire); }
    ~InflightGuard() noexcept { g_inflight.fetch_sub(1u, std::memory_order_release); }
    InflightGuard(const InflightGuard&) = delete;
    InflightGuard& operator=(const InflightGuard&) = delete;
};

SafetyHookMid g_wheel_hook;
SafetyHookMid g_brake_hook;
SafetyHookMid g_rpm_hook;
SafetyHookMid g_turbo_hook;
SafetyHookMid g_dash_hook;
SafetyHookMid g_mix_hook;
SafetyHookMid g_exhaust_reverb_hook;
SafetyHookInline g_exhaust_event_hook;
SafetyHookInline g_gear_shift_sound_hook;
SafetyHookInline g_exhaust_vol_hook;
SafetyHookInline g_engine_torque_hook;
SafetyHookInline g_tyre_heat_hook;
SafetyHookInline g_rear_steer_hook;
SafetyHookMid g_disable_ctrl_hook;
SafetyHookMid g_open_list_hook;
SafetyHookMid g_close_list_hook;
SafetyHookMid g_wanted_clamp_hook;

// Read-only service-menu observers (PAD::DISABLE_CONTROL_ACTION + HUD list menu)
std::atomic<std::uint64_t> g_veh_accel_disabled_ms{0};
std::atomic<bool> g_list_menu_open{false};

constexpr std::uint32_t joaat_ascii(const char* s) {
    std::uint32_t h = 0;
    for (std::size_t i = 0; s[i] != '\0'; ++i) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        h += static_cast<std::uint8_t>(c);
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}
constexpr std::uint32_t kInputVehAccelerate = joaat_ascii("INPUT_VEH_ACCELERATE");
constexpr std::uint32_t kInputVehBrake = joaat_ascii("INPUT_VEH_BRAKE");

// Clean exhaust-only voice router state (0x500604c)
std::atomic<DWORD> g_mix_thread{0};
std::atomic<std::uint32_t> g_mix_mask{0};
std::atomic<bool> g_mix_lift{false};
std::atomic<bool> g_mix_ready{false};
std::uint32_t g_lift_cursor[19]{};

struct ExhaustRoute {
    std::uint32_t source, pair;
};
constexpr ExhaustRoute kExhaustRoutes[19] = {
    {0x121919u, 0x121a8cu}, {0x121ad4u, 0x121b36u}, {0x121c8au, 0x121de8u}, {0x121e3du, 0x121ed2u},
    {0x121ff6u, 0x12204au}, {0x1221a9u, 0x122305u}, {0x12235fu, 0x1223aeu}, {0x122511u, 0x122669u},
    {0x1226c2u, 0x12281cu}, {0x122875u, 0x1229cdu}, {0x122a26u, 0x122b92u}, {0x122bd9u, 0x122d86u},
    {0x122d8au, 0x122ef8u}, {0x122f40u, 0x1230f5u}, {0x1230f9u, 0x12326au}, {0x1232b2u, 0x12340du},
    {0x123468u, 0x12350eu}, {0x123622u, 0x12376fu}, {0x1237d7u, 0x123943u},
};
constexpr std::uint32_t kLiftClips[32] = {
    0x121884u, 0x121885u, 0x121886u, 0x121887u, 0x121888u, 0x121889u, 0x12188au, 0x12187fu,
    0x121880u, 0x121881u, 0x121882u, 0x121883u, 0x121866u, 0x121867u, 0x121868u, 0x121869u,
    0x1218f6u, 0x1218f7u, 0x1218a8u, 0x1218a9u, 0x1218aau, 0x1218abu, 0x1218acu, 0x12190eu,
    0x12190fu, 0x121878u, 0x121879u, 0x12187au, 0x12187bu, 0x12187cu, 0x12187du, 0x12187eu,
};
struct LiftSpan {
    std::uint8_t first, count;
};
constexpr LiftSpan kLiftSpans[19] = {
    {0, 7}, {0, 7}, {7, 5},  {0, 7},  {12, 4}, {0, 7},  {7, 5},  {0, 7},  {16, 2}, {7, 5},
    {0, 7}, {7, 5}, {18, 5}, {18, 5}, {7, 5},  {23, 2}, {25, 7}, {18, 5}, {7, 5},
};
constexpr std::uint64_t voice_id(std::uint32_t id) {
    return 0x001fffff00000000ull | id;
}

// Active vehicle targeting
std::atomic<std::uint32_t> g_target_ecs{0};
std::atomic<std::uintptr_t> g_target_box{0};
std::atomic<std::uintptr_t> g_target_engine{0};
std::atomic<std::uintptr_t> g_target_audio_owner{0};
std::atomic<std::uint64_t> g_heartbeat_ms{0};

// Free-rev audio pitch packed as (ecs_id << 32) | pitch_u16
std::atomic<std::uint64_t> g_free_rev_packed{0};
std::atomic<bool> g_launch_spool{false};

// Per-wheel linear speeds published from physics thread
std::atomic_flag g_wheel_lock = ATOMIC_FLAG_INIT;
WheelSpeeds g_wheels{};
std::uint64_t g_wheels_ms = 0;

// Per-wheel native brake rotor temperature override (CWheel + 0x13dc, 0..800 C)
std::atomic<bool> g_brake_temp_override_active{false};
std::atomic<bool> g_brake_temp_faulted{false};
std::atomic<std::uint8_t> g_brake_temp_override_count{0};
std::array<std::atomic<float>, 8> g_brake_temp_override_c{};

// Per-wheel brake / line-lock mailbox
std::atomic_flag g_brake_lock = ATOMIC_FLAG_INIT;
std::atomic<bool> g_brake_active{false};
WheelBrakeCmd g_brake_cmd{};
std::atomic<std::uint32_t> g_abs_hook_hits{0};
std::atomic<std::uint32_t> g_abs_clamped_wheels{0};
std::atomic<int> g_abs_last_count{0};
std::atomic<float> g_abs_min_mps{999.0f};

// Dashboard 51-float telemetry
std::atomic_flag g_dash_lock = ATOMIC_FLAG_INIT;
DashboardTelemetry g_dash{};
std::uint64_t g_dash_ms = 0;

bool ptr_ok(std::uintptr_t p) {
    return p >= 0x10000ull && (p >> 47) == 0 && (p & 7) == 0;
}

template <typename T>
T rd(std::uintptr_t base, std::size_t off) {
    return *reinterpret_cast<const T*>(base + off);
}

bool heartbeat_fresh() {
    const std::uint64_t hb = g_heartbeat_ms.load(std::memory_order_relaxed);
    if (hb == 0) return false;
    const std::uint64_t now = GetTickCount64();
    return now >= hb && (now - hb) <= 300u;
}

// ---- 1. Wheel Speed Telemetry (0x5198abf) -----------------------------------
bool wheel_layout_ok() {
    if (!mid_code_ok(game::ecs::kWheelReadMidRva, 12u) || !mid_code_ok(0x519895du, 16u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kWheelReadMidRva),
                           "\x48\x8b\x46\x08\xc5\xf8\x28\xf8\x80\x78\x71\x00", 12) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x519895d),
                           "\x4e\x8b\xac\xf8\xe8\x02\x00\x00\x41\xf6\x85\x98\x11\x00\x00\x10", 16) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_wheel_read_seh(std::uintptr_t rsi, std::uintptr_t r14) {
    __try {
        if (!ptr_ok(rsi) || !ptr_ok(r14)) return;
        const std::uintptr_t fixed = rd<std::uintptr_t>(rsi, 8);
        const std::uintptr_t body = rd<std::uintptr_t>(rsi, 16);
        if (!ptr_ok(fixed) || body != r14) return;
        const int count = rd<int>(fixed, 0x64);
        if (count < 2 || count > 16) return;
        const int limit = std::min(count, 8);
        WheelSpeeds next{};
        float lin[4]{};
        for (int i = 0; i < limit; ++i) {
            const std::uintptr_t info = rd<std::uintptr_t>(fixed, 0x2e8 + 8 * static_cast<std::size_t>(i));
            const std::uintptr_t wheel = rd<std::uintptr_t>(body, 0x1270 + 8 * static_cast<std::size_t>(i));
            if (!ptr_ok(info) || !ptr_ok(wheel)) return;
            const float radius = rd<float>(info, 0x1290);
            const float omega = rd<float>(wheel, 0x14);
            if (!std::isfinite(radius) || !std::isfinite(omega) || radius <= 0.05f || radius > 4.0f) return;
            const float rolling = omega * radius;
            if (i < 4) lin[i] = rolling;
            const float along = rd<float>(info, 0xb94);
            const float across = rd<float>(info, 0xb90);
            const std::uint32_t contacts = rd<std::uint32_t>(info, 0xa0);
            const std::uint32_t flags = rd<std::uint32_t>(info, 0x1198);
            const float native_bt = rd<float>(info, 0x13dc);
            if (g_brake_temp_override_active.load(std::memory_order_acquire) &&
                !g_brake_temp_faulted.load(std::memory_order_relaxed) && heartbeat_fresh()) {
                if (i < static_cast<int>(g_brake_temp_override_count.load(std::memory_order_relaxed))) {
                    if (std::isfinite(native_bt) && native_bt >= -1.0f && native_bt <= 1200.0f) {
                        const float target_bt = std::clamp(
                            g_brake_temp_override_c[static_cast<std::size_t>(i)].load(std::memory_order_relaxed), 0.0f,
                            800.0f);
                        *reinterpret_cast<float*>(info + 0x13dc) = target_bt;
                    } else {
                        g_brake_temp_faulted.store(true, std::memory_order_relaxed);
                    }
                }
            }
            WheelSample& ws = next.samples[static_cast<std::size_t>(i)];
            ws.rolling_mps = rolling;
            ws.longitudinal_mps = (std::isfinite(along) && std::fabs(along) < 400.0f) ? along : 0.0f;
            ws.lateral_mps = (std::isfinite(across) && std::fabs(across) < 400.0f) ? across : 0.0f;
            ws.radius_m = radius;
            ws.brake_temp_c =
                (std::isfinite(native_bt) && native_bt >= 0.0f && native_bt <= 1200.0f) ? native_bt : 0.0f;
            ws.grounded = contacts != 0u;
            ws.driven = (flags & 0x10u) != 0u;
            ws.valid = true;
            next.sample_count = static_cast<std::uint8_t>(i + 1);
        }
        next.fl = lin[0];
        next.fr = lin[1];
        next.rl = lin[2];
        next.rr = lin[3];
        next.valid = (count >= 4);
        if (!g_wheel_lock.test_and_set(std::memory_order_acquire)) {
            g_wheels = next;
            g_wheels_ms = GetTickCount64();
            g_wheel_lock.clear(std::memory_order_release);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void on_wheel_read(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire)) return;
    const std::uintptr_t wanted = g_target_box.load(std::memory_order_relaxed);
    if (wanted == 0 || ctx.rdi != wanted) return;
    on_wheel_read_seh(ctx.rsi, ctx.r14);
}

// ---- 2. Per-Wheel Brake / Line-Lock / ESC (0x51911f8) -----------------------
bool brake_layout_ok() {
    if (!mid_code_ok(game::ecs::kWheelBrakeMidRva, 12u) || !mid_code_ok(0x519118cu, 8u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kWheelBrakeMidRva),
                           "\xc5\xf8\x28\x74\x24\x20\xc5\xf8\x28\x7c\x24\x30", 12) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x519118c), "\x4b\x8b\xbc\xfc\x70\x12\x00\x00", 8) ==
                   0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_wheel_brake_seh(std::uintptr_t rsi, const WheelBrakeCmd& cmd) {
    __try {
        if (!ptr_ok(rsi)) return;
        const std::uintptr_t body = rd<std::uintptr_t>(rsi, 16);
        const std::uintptr_t fixed = rd<std::uintptr_t>(rsi, 8);
        if (!ptr_ok(body) || !ptr_ok(fixed)) return;
        if (rd<std::uintptr_t>(body, 0x2a8) != cmd.gearbox || rd<std::uintptr_t>(body, 0x2a0) != cmd.engine) return;
        const int count = rd<int>(fixed, 0x64);
        if (cmd.free_roll) {
            if (count < 2 || count > 16) return;
            const int limit = std::min(count, 8);
            const float abs_fwd = std::fabs(cmd.forward_speed_ms);
            for (int i = 0; i < limit; ++i) {
                const std::uintptr_t info = rd<std::uintptr_t>(fixed, 0x2e8 + 8 * static_cast<std::size_t>(i));
                const std::uintptr_t wheel = rd<std::uintptr_t>(body, 0x1270 + 8 * static_cast<std::size_t>(i));
                if (!ptr_ok(info) || !ptr_ok(wheel)) continue;
                const float radius = rd<float>(info, 0x1290);
                if (!(radius > 0.05f && radius < 4.0f)) continue;
                if (rd<std::uint32_t>(info, 0xa0) == 0u) continue;
                const float cur_omega = rd<float>(wheel, 0x14);
                const bool locked_or_wrong =
                    std::fabs(cur_omega * radius) < abs_fwd * 0.75f || (cur_omega * cmd.forward_speed_ms) < 0.0f;
                if (abs_fwd <= 3.5f || locked_or_wrong) {
                    const float target_omega = cmd.forward_speed_ms / radius;
                    *reinterpret_cast<float*>(wheel + 0x0c) = 0.0f;
                    *reinterpret_cast<float*>(wheel + 0x14) = target_omega;
                    if (info != wheel) {
                        *reinterpret_cast<float*>(info + 0x14) = target_omega;
                    }
                }
            }
            return;
        }
        if (cmd.abs_active) {
            g_abs_hook_hits.fetch_add(1u, std::memory_order_relaxed);
            g_abs_last_count.store(count, std::memory_order_relaxed);
            if (count < 2 || count > 16) return;
            const int limit = std::min(count, 8);
            const float abs_fwd = std::fabs(cmd.forward_speed_ms);
            if (abs_fwd < 2.5f) return;
            // Real-world ~14 Hz ABS hydraulic modulation (+/-0.02 around peak-grip / CBC roll ratio)
            // keeps tires at peak braking friction while preserving lateral steering grip.
            const bool high_phase = ((cmd.stamp_ms / 36u) % 2u) == 0u;
            const float pulse = high_phase ? 0.02f : -0.02f;
            const float base_roll = std::clamp(cmd.abs_min_roll_factor + pulse, 0.72f, 0.91f);
            float min_lin = 999.0f;
            std::uint32_t clamped_now = 0u;
            for (int i = 0; i < limit; ++i) {
                const std::uintptr_t info = rd<std::uintptr_t>(fixed, 0x2e8 + 8 * static_cast<std::size_t>(i));
                const std::uintptr_t wheel = rd<std::uintptr_t>(body, 0x1270 + 8 * static_cast<std::size_t>(i));
                if (!ptr_ok(info) || !ptr_ok(wheel)) continue;
                const float radius = rd<float>(info, 0x1290);
                if (!(radius > 0.05f && radius < 4.0f)) continue;
                if (rd<std::uint32_t>(info, 0xa0) == 0u) continue;
                // Slightly higher rear-wheel roll floor (EBD bias) keeps the tail planted under panic braking.
                const bool is_rear = (count == 2) ? (i == 1) : (i >= 2);
                const float roll_ratio = std::clamp(base_roll + (is_rear ? 0.03f : 0.0f), 0.72f, 0.93f);
                const float cur_omega = rd<float>(wheel, 0x14);
                const float cur_drive = rd<float>(wheel, 0x0c);
                min_lin = std::min(min_lin, std::fabs(cur_omega * radius));
                const float floor_mag = (abs_fwd * roll_ratio) / radius;
                if (cmd.forward_speed_ms > 0.0f) {
                    if (cur_omega < floor_mag) {
                        *reinterpret_cast<float*>(wheel + 0x14) = floor_mag;
                        if (cur_drive < 0.0f) *reinterpret_cast<float*>(wheel + 0x0c) = 0.0f;
                        if (info != wheel) *reinterpret_cast<float*>(info + 0x14) = floor_mag;
                        ++clamped_now;
                    }
                } else {
                    if (cur_omega > -floor_mag) {
                        *reinterpret_cast<float*>(wheel + 0x14) = -floor_mag;
                        if (cur_drive > 0.0f) *reinterpret_cast<float*>(wheel + 0x0c) = 0.0f;
                        if (info != wheel) *reinterpret_cast<float*>(info + 0x14) = -floor_mag;
                        ++clamped_now;
                    }
                }
            }
            if (clamped_now > 0u) g_abs_clamped_wheels.fetch_add(clamped_now, std::memory_order_relaxed);
            if (min_lin < 900.0f) g_abs_min_mps.store(min_lin, std::memory_order_relaxed);
            return;
        }
        if (cmd.wheel_mask != 0 && count >= 4) {
            for (unsigned i = 0; i < 4; ++i) {
                if ((cmd.wheel_mask & (1u << i)) == 0) continue;
                const std::uintptr_t info = rd<std::uintptr_t>(fixed, 0x2e8 + 8 * i);
                const std::uintptr_t wheel = rd<std::uintptr_t>(body, 0x1270 + 8 * i);
                if (!ptr_ok(info) || !ptr_ok(wheel)) continue;
                const float radius = rd<float>(info, 0x1290);
                if (!(radius > 0.05f && radius < 4.0f)) continue;
                // ESC outer-wheel angular speed clamp
                const float slip_factor = 1.0f - std::clamp(cmd.esc_strength, 0.05f, 0.35f);
                const float cap = std::max(0.0f, cmd.vehicle_speed_ms * slip_factor / radius);
                const float cur_omega = rd<float>(wheel, 0x14);
                const float cur_drive = rd<float>(wheel, 0x0c);
                const float next_omega = std::clamp(cur_omega, -cap, cap);
                const float next_drive = std::clamp(cur_drive, -cap - next_omega, cap - next_omega);
                if (next_drive != cur_drive) *reinterpret_cast<float*>(wheel + 0x0c) = next_drive;
                if (next_omega != cur_omega) *reinterpret_cast<float*>(wheel + 0x14) = next_omega;
            }
            return;
        }
        if (cmd.engine_brake_slip > 0.001f && count >= 2 && count <= 16 && cmd.forward_speed_ms > 2.0f) {
            // Physics-based engine braking: apply controlled negative longitudinal slip strictly to
            // grounded driven wheels (scaled by wheel radius and transferred through RAGE's tire
            // contact patch proportional to vehicle weight) without touching the service brake pedal.
            const int limit = std::min(count, 8);
            const float slip = std::clamp(cmd.engine_brake_slip, 0.0f, 0.15f);
            bool any_driven = false;
            for (int i = 0; i < limit; ++i) {
                const std::uintptr_t info = rd<std::uintptr_t>(fixed, 0x2e8 + 8 * static_cast<std::size_t>(i));
                if (ptr_ok(info) && (rd<std::uint32_t>(info, 0x1198) & 0x10u) != 0u) {
                    any_driven = true;
                    break;
                }
            }
            for (int i = 0; i < limit; ++i) {
                const std::uintptr_t info = rd<std::uintptr_t>(fixed, 0x2e8 + 8 * static_cast<std::size_t>(i));
                const std::uintptr_t wheel = rd<std::uintptr_t>(body, 0x1270 + 8 * static_cast<std::size_t>(i));
                if (!ptr_ok(info) || !ptr_ok(wheel)) continue;
                if (rd<std::uint32_t>(info, 0xa0) == 0u) continue;
                const bool is_driven = any_driven ? ((rd<std::uint32_t>(info, 0x1198) & 0x10u) != 0u)
                                                  : ((count == 2) ? (i == 1) : (i >= 2));
                if (!is_driven) continue;
                const float radius = rd<float>(info, 0x1290);
                if (!(radius > 0.05f && radius < 4.0f)) continue;
                const float target_omega = (cmd.forward_speed_ms * (1.0f - slip)) / radius;
                const float cur_omega = rd<float>(wheel, 0x14);
                if (cur_omega > target_omega) {
                    *reinterpret_cast<float*>(wheel + 0x14) = target_omega;
                    const float cur_drive = rd<float>(wheel, 0x0c);
                    if (cur_drive > 0.0f) *reinterpret_cast<float*>(wheel + 0x0c) = 0.0f;
                    if (info != wheel) *reinterpret_cast<float*>(info + 0x14) = target_omega;
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void on_wheel_brake(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire) || !g_brake_active.load(std::memory_order_relaxed)) return;
    WheelBrakeCmd cmd{};
    if (g_brake_lock.test_and_set(std::memory_order_acquire)) return;
    cmd = g_brake_cmd;
    g_brake_lock.clear(std::memory_order_release);

    const std::uint64_t now = GetTickCount64();
    if ((!cmd.free_roll && !cmd.abs_active && cmd.wheel_mask == 0 && cmd.engine_brake_slip <= 0.001f) ||
        cmd.gearbox == 0 || cmd.engine == 0 || now < cmd.stamp_ms || (now - cmd.stamp_ms) > 120u) {
        return;
    }
    on_wheel_brake_seh(ctx.rsi, cmd);
}

// ---- 3. Free-Rev Neutral Audio RPM Pitch (0x83ea47) -------------------------
bool rpm_layout_ok() {
    if (!mid_code_ok(0x83e8ffu, 6u) || !mid_code_ok(game::ecs::kAudioRpmMidRva - 4u, 19u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + 0x83e8ff), "\x8b\xa8\x9c\x00\x00\x00", 6) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kAudioRpmMidRva - 4),
                           "\xc5\xf0\x55\xca\xc5\xfa\x11\x0e\xc5\xfa\x10\x4c\x11\x78\xc5\xfa\x11\x4e\x04", 19) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_audio_rpm(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire) || !heartbeat_fresh()) return;
    const std::uint64_t packed = g_free_rev_packed.load(std::memory_order_relaxed);
    if (packed == 0) return;
    if (static_cast<std::uint32_t>(packed >> 32) != static_cast<std::uint32_t>(ctx.rbp)) return;
    ctx.xmm1.f32[0] = static_cast<float>(packed & 0xffffu) / 65535.0f;
}

// ---- 4. Launch Control Turbo Spool Audio (0xa9f4a5) -------------------------
constexpr std::uint64_t kTurboSiteRva = 0xa9f4a5;

bool turbo_layout_ok() {
    if (!mid_code_ok(kTurboSiteRva - 8u, 24u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + kTurboSiteRva - 8),
                           "\xc5\xfa\x10\x88\x40\x02\x00\x00\x48\x8d\x8e\xa0\x00\x00\x00"
                           "\xe8\xbf\x0a\x30\x04\xc5\xaa\x59\xc8",
                           24) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool turbo_owner_matches_seh(std::uintptr_t rsi, std::uintptr_t want_owner) {
    __try {
        return rd<std::uintptr_t>(rsi, 0x40) == want_owner;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_turbo_spool(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire) || !g_launch_spool.load(std::memory_order_relaxed) ||
        !heartbeat_fresh()) {
        return;
    }
    const std::uintptr_t want_owner = g_target_audio_owner.load(std::memory_order_relaxed);
    if (want_owner == 0 || !ptr_ok(ctx.rsi)) return;
    if (!turbo_owner_matches_seh(ctx.rsi, want_owner)) return;
    ctx.xmm1.f32[0] = 1.0f;
    ctx.xmm10.f32[0] = 1.0f;
}

// ---- 5. Dashboard 51-Float Packet (0x3d3d80e) -------------------------------
bool dash_layout_ok() {
    if (!mid_code_ok(game::ecs::kDashboardMidRva, 14u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kDashboardMidRva),
                           "\x8b\x55\x10\x48\x89\xc1\x49\x89\xf8\xe8\xb4\x9a\x6f\xfd", 14) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_dashboard_seh(std::uint32_t id, std::uintptr_t rdi, std::uintptr_t rbp) {
    __try {
        const std::uintptr_t car = rd<std::uintptr_t>(rbp, 8) & ~std::uintptr_t{15};
        if (!ptr_ok(car) || rd<std::uint32_t>(car, 0x9c) != id) return;
        const auto* fields = reinterpret_cast<const float*>(rdi);
        // Channel 14 = oil temperature (C), channel 17 = battery/alternator voltage (V)
        const float oil = fields[14];
        const float volts = fields[17];
        if (!g_dash_lock.test_and_set(std::memory_order_acquire)) {
            if (std::isfinite(oil) && oil > -50.0f && oil < 260.0f) g_dash.oil_temp_c = oil;
            if (std::isfinite(volts) && volts > 1.0f && volts < 60.0f) g_dash.voltage = volts;
            g_dash.valid = true;
            g_dash_ms = GetTickCount64();
            g_dash_lock.clear(std::memory_order_release);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void on_dashboard(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire)) return;
    const std::uint32_t id = g_target_ecs.load(std::memory_order_relaxed);
    if (id == 0 || id != static_cast<std::uint32_t>(ctx.rbx) || !ptr_ok(ctx.rdi) || !ptr_ok(ctx.rbp)) return;
    on_dashboard_seh(id, ctx.rdi, ctx.rbp);
}

// ---- 6. Clean Exhaust-Only Voice Router (0x500604c) -------------------------
bool mix_layout_ok() {
    if (!mid_code_ok(game::ecs::kAudioMixMidRva, 8u) || !mid_code_ok(0x50061f0u, 9u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kAudioMixMidRva),
                           "\xe8\x9f\x01\x00\x00\x48\x85\xc0", 8) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x50061f0), "\x41\x56\x56\x57\x53\x48\x83\xec\x28",
                           9) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_audio_mix(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire)) return;
    DWORD owner = g_mix_thread.load(std::memory_order_acquire);
    if (owner == 0 || owner != GetCurrentThreadId()) return;
    const std::uint32_t mask = g_mix_mask.load(std::memory_order_relaxed);
    for (unsigned i = 0; i < 19u; ++i) {
        if ((mask & (1u << i)) != 0 && ctx.rcx == voice_id(kExhaustRoutes[i].source)) {
            if (g_mix_thread.compare_exchange_strong(owner, 0)) {
                if (g_mix_lift.load(std::memory_order_relaxed)) {
                    const auto& sp = kLiftSpans[i];
                    const std::uint32_t clip = kLiftClips[sp.first + (g_lift_cursor[i]++ % sp.count)];
                    ctx.rcx = voice_id(clip);
                } else {
                    ctx.rcx = voice_id(kExhaustRoutes[i].pair);
                }
            }
            return;
        }
    }
}

// ---- 7. Global Exhaust Pop / Backfire Submix & Reverb Routing (0x8409e6) ----
bool exhaust_reverb_layout_ok() {
    if (!mid_code_ok(game::ecs::kExhaustReverbMidRva - 22u, 30u) ||
        !mid_code_ok(game::ecs::kAudioInitAddEnvIdRva, 7u)) {
        return false;
    }
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kExhaustReverbMidRva - 22u),
                           "\xc4\xc1\x7a\x11\x84\x24\x8c\x03\x00\x00", 10) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kExhaustReverbMidRva),
                           "\xe8\xd5\x68\xc6\xff\x48\x89\xf9", 8) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kAudioInitAddEnvIdRva),
                           "\x48\x63\x81\x6c\x03\x00\x00", 7) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::atomic<float> g_player_enclosure{0.0f};
std::atomic<std::uint8_t> g_reverb_mode{1u};  // 0=Off, 1=Subtle, 2=Realistic, 3=Loud
std::atomic<float> g_exhaust_vol_db{0.0f};    // 0.0..8.0 dB continuous native exhaust/engine volume gain
std::atomic<bool> g_manual_mode_active{false};
std::atomic<std::uint64_t> g_last_manual_shift_ms{0};
std::atomic<std::uint64_t> g_last_manual_downshift_ms{0};
std::atomic<float> g_rev_limiter_torque_mult{1.0f};
std::atomic<float> g_last_engine_torque{0.0f};

bool is_player_audio_engine_seh(std::uintptr_t engine) noexcept {
    __try {
        if (!ptr_ok(engine)) return false;
        const std::uintptr_t veh_audio = rd<std::uintptr_t>(engine, 0x10);
        if (!ptr_ok(veh_audio)) return false;
        const std::uintptr_t owner = rd<std::uintptr_t>(veh_audio, 0x40);
        const std::uintptr_t want_owner = g_target_audio_owner.load(std::memory_order_relaxed);
        return (want_owner != 0u) && (owner == want_owner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool exhaust_event_layout_ok() {
    if (!mid_code_ok(game::ecs::kExhaustEventRva, 8u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kExhaustEventRva),
                           "\x41\x57\x41\x56\x41\x54\x56\x57", 8) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool is_player_veh_audio_seh(std::uintptr_t veh_audio) noexcept {
    __try {
        if (!ptr_ok(veh_audio)) return false;
        const std::uintptr_t owner = rd<std::uintptr_t>(veh_audio, 0x40);
        const std::uintptr_t want_owner = g_target_audio_owner.load(std::memory_order_relaxed);
        return (want_owner != 0u) && (owner == want_owner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_exhaust_event(std::uintptr_t engine, std::uint32_t event_hash, std::uintptr_t init) {
    InflightGuard guard;
    if (!g_stopping.load(std::memory_order_acquire) && event_hash == game::ecs::kExhaustDownshiftHash &&
        g_manual_mode_active.load(std::memory_order_relaxed) && is_player_audio_engine_seh(engine)) {
        const std::uint64_t now = GetTickCount64();
        const std::uint64_t last_ds = g_last_manual_downshift_ms.load(std::memory_order_relaxed);
        if (last_ds == 0u || now < last_ds || (now - last_ds) > 450u) {
            return;
        }
    }
    g_exhaust_event_hook.call<void>(engine, event_hash, init);
}

bool gear_shift_sound_layout_ok() {
    if (!mid_code_ok(game::ecs::kGearShiftSoundRva, 16u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kGearShiftSoundRva),
                           "\x56\x57\x55\x53\x48\x81\xec\xd8\x03\x00\x00\x48\x89\xcf\x48\x8d", 16) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void on_gear_shift_sound(std::uintptr_t veh_audio, std::uint64_t sound_ref, std::uint8_t is_interior,
                         std::int32_t gear) {
    InflightGuard guard;
    if (!g_stopping.load(std::memory_order_acquire) && g_manual_mode_active.load(std::memory_order_relaxed) &&
        is_player_veh_audio_seh(veh_audio)) {
        const std::uint64_t now = GetTickCount64();
        const std::uint64_t last_sh = g_last_manual_shift_ms.load(std::memory_order_relaxed);
        if (last_sh == 0u || now < last_sh || (now - last_sh) > 450u) {
            return;
        }
    }
    g_gear_shift_sound_hook.call<void>(veh_audio, sound_ref, is_interior, gear);
}

// ---- 7a. Root-Cause Gearbox Wanted-Gear Clamp (0x519AE0A) -------------------
// Inside gearbox update (0x5199C60), both auto-downshift (0x519A52B) and
// emergency brake-to-1st (0x519ADFF) jump to 0x519AE0A (`mov [rsi+0xcc], eax`)
// BEFORE the kLowest/kHighest clamp at 0x519A547, so `engaged != wanted` skips
// the clamp and triggers a brief phantom shift + clutch drop + RPM rev-match.
// Clamping `eax` to [kLowest, kHighest] for the player's gearbox fixes the root
// cause cleanly while preserving real manual shifts and stock auto behavior.
bool wanted_clamp_layout_ok() {
    if (!mid_code_ok(game::ecs::kGearboxWantedClampMidRva, 11u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kGearboxWantedClampMidRva),
                           "\x89\x86\xcc\x00\x00\x00\xe9\x1c\xf7\xff\xff", 11) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void clamp_wanted_gear_seh(std::uintptr_t gearbox, std::uintptr_t& rax_reg) noexcept {
    __try {
        const std::int32_t hi = rd<std::int32_t>(gearbox, game::gearbox::kHighest);
        const std::int32_t lo = rd<std::int32_t>(gearbox, game::gearbox::kLowest);
        if (lo < 0 || hi < lo || hi >= 32) return;
        const auto cur = static_cast<std::int32_t>(static_cast<std::uint32_t>(rax_reg));
        const std::int32_t clamped = std::clamp(cur, lo, hi);
        if (clamped != cur) {
            rax_reg = static_cast<std::uint32_t>(clamped);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void on_wanted_gear_clamp(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire)) return;
    const std::uintptr_t target = g_target_box.load(std::memory_order_relaxed);
    if (target == 0u || ctx.rsi != target) return;
    clamp_wanted_gear_seh(ctx.rsi, ctx.rax);
}

bool read_code_bytes_seh(std::uintptr_t addr, std::uint8_t* dst, std::size_t len) noexcept {
    __try {
        std::memcpy(dst, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

PrologueMatch engine_torque_layout_match() {
    static constexpr std::array<std::uint8_t, 32> kStock = {
        0x48, 0x83, 0xec, 0x58, 0xc5, 0xf8, 0x29, 0x74, 0x24, 0x40, 0xc5, 0xfa, 0x10, 0x99, 0xc4, 0x00,
        0x00, 0x00, 0xc5, 0xfa, 0x10, 0x81, 0xbc, 0x00, 0x00, 0x00, 0xc5, 0xfa, 0x10, 0xa1, 0xc0, 0x00,
    };
    if (!mid_code_ok(game::ecs::kEngineTorqueRva, kStock.size())) return PrologueMatch::Mismatch;
    std::array<std::uint8_t, kStock.size()> observed{};
    if (!read_code_bytes_seh(g_base + game::ecs::kEngineTorqueRva, observed.data(), observed.size())) {
        return PrologueMatch::Mismatch;
    }
    return match_prologue_or_detour(observed, kStock, /*near_tail_off=*/10u, /*abs_tail_off=*/18u);
}

float on_engine_torque(std::uintptr_t engine, float speed, float boost) {
    InflightGuard guard;
    const float torque = g_engine_torque_hook.call<float>(engine, speed, boost);
    if (g_stopping.load(std::memory_order_acquire) || !heartbeat_fresh() || !(torque > 0.0f)) return torque;
    const std::uintptr_t target_eng = g_target_engine.load(std::memory_order_relaxed);
    if (target_eng == 0u || engine != target_eng) return torque;
    g_last_engine_torque.store(torque, std::memory_order_relaxed);
    const float mult = g_rev_limiter_torque_mult.load(std::memory_order_relaxed);
    if (std::fabs(mult - 1.0f) <= 0.001f) return torque;
    return torque * std::clamp(mult, 0.0f, 2.0f);
}

// ---- 7b. Continuous Native Exhaust & Engine Volume Gain (0x83cad0, MIT DriveLab) ----
PrologueMatch exhaust_vol_layout_match() {
    static constexpr std::array<std::uint8_t, 25> kStock = {
        0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48,
        0x81, 0xec, 0xf8, 0x00, 0x00, 0x00, 0xc5, 0x78, 0x29, 0xbc, 0x24, 0xe0,
    };
    if (!mid_code_ok(game::ecs::kAudioVolumesRva, kStock.size())) return PrologueMatch::Mismatch;
    std::array<std::uint8_t, kStock.size()> observed{};
    if (!read_code_bytes_seh(g_base + game::ecs::kAudioVolumesRva, observed.data(), observed.size())) {
        return PrologueMatch::Mismatch;
    }
    return match_prologue_or_detour(observed, kStock, /*near_tail_off=*/6u, /*abs_tail_off=*/19u,
                                    /*mov_jmp_tail_off=*/12u);
}

void apply_exhaust_vol_seh(std::uintptr_t sound, float* engine_db, float* exhaust_db, float gain_db) {
    __try {
        if (!ptr_ok(sound) || !engine_db || !exhaust_db) return;
        const std::uintptr_t veh_audio = rd<std::uintptr_t>(sound, 0x10);
        if (!ptr_ok(veh_audio)) return;
        const std::uintptr_t owner = rd<std::uintptr_t>(veh_audio, 0x40);
        const std::uintptr_t want_owner = g_target_audio_owner.load(std::memory_order_relaxed);
        if (want_owner == 0u || owner != want_owner) return;
        *exhaust_db += gain_db;
        *engine_db += gain_db * 0.35f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void on_audio_volumes(std::uintptr_t sound, float* engine_db, float* exhaust_db) {
    InflightGuard guard;
    g_exhaust_vol_hook.call<void>(sound, engine_db, exhaust_db);
    if (g_stopping.load(std::memory_order_acquire) || !heartbeat_fresh()) return;
    const float gain_db = g_exhaust_vol_db.load(std::memory_order_relaxed);
    if (!(gain_db > 0.01f)) return;
    apply_exhaust_vol_seh(sound, engine_db, exhaust_db, std::clamp(gain_db, 0.0f, 8.0f));
}

void on_exhaust_reverb_seh(std::uintptr_t engine, std::uintptr_t init, std::uint32_t event_hash) {
    __try {
        const std::uint8_t mode = g_reverb_mode.load(std::memory_order_relaxed);
        if (mode == 0u || !ptr_ok(engine) || !ptr_ok(init)) return;
        const float scale = (mode == 1u) ? 0.55f : (mode == 3u ? 1.35f : 1.0f);
        const std::uintptr_t veh_audio = rd<std::uintptr_t>(engine, 0x10);
        const std::uintptr_t owner = ptr_ok(veh_audio) ? rd<std::uintptr_t>(veh_audio, 0x40) : 0u;
        const std::uintptr_t want_owner = g_target_audio_owner.load(std::memory_order_relaxed);
        const bool is_player_engine = (want_owner != 0u) && (owner == want_owner);
        const float enc =
            is_player_engine ? std::clamp(g_player_enclosure.load(std::memory_order_relaxed), 0.0f, 1.0f) : 0.0f;

        // Pure open air on the player's car: leave pops 100% crisp and dry (vanilla routing).
        if (is_player_engine && enc < 0.05f) return;

        // Route exhaust pop/backfire/lift one-shots through the vehicle's active exhaust DSP
        // submix (same path as continuous exhaust audio at 0x8430ae) and clear the conflicting
        // 0x392/0x393/0x397:0x10 route flags so tunnel/roof/wall reflections apply cleanly.
        const std::uintptr_t combined = rd<std::uintptr_t>(engine, 0x118);
        const std::uintptr_t exhaust_wrap = combined ? combined : rd<std::uintptr_t>(engine, 0xe8);
        if (ptr_ok(exhaust_wrap)) {
            const std::uintptr_t submix = rd<std::uintptr_t>(exhaust_wrap, 0x00);
            if (ptr_ok(submix)) {
                const std::uint16_t submix_idx = rd<std::uint16_t>(submix, 0x7d4);
                if (submix_idx != 0xffffu) {
                    *reinterpret_cast<std::uint16_t*>(init + 0x382) = submix_idx;
                    *reinterpret_cast<std::uint64_t*>(init + 0x370) = combined ? 2ull : 0ull;
                    *reinterpret_cast<std::uint8_t*>(init + 0x392) = 0xffu;
                    *reinterpret_cast<std::uint8_t*>(init + 0x393) = 0xffu;
                    *reinterpret_cast<std::uint8_t*>(init + 0x397) &= static_cast<std::uint8_t>(~0x10u);
                }
            }
        }

        // Exclude NativeTransmission's own audio-only Overrun Burble on Lift. For vanilla
        // throttle-lift events (0xD09AE492), apply a smooth quadratic ramp starting at
        // intensity = 0.27 (0% below 0.27 so idle/overrun crackles stay natural, ramping
        // smoothly to 100% by 0.55 for big lift flame bangs). All other backfire/pop hashes
        // get full 100% weight.
        // Exclude NativeTransmission's own audio-only Overrun Burble on Lift.
        // For vanilla throttle-lift (0xD09AE492), burbles sit at 0.10..0.43 while real
        // flame blips sit at 0.64..0.98 -> soft-knee expander 0.50 -> 0.60 -> 0.85.
        // For upshift (0xF57E41C7), gentle shifts sit at 0.07..0.19 while hard shifts sit
        // at 0.41..1.00 -> soft-knee expander 0.24 -> 0.35 -> 0.52.
        const bool nt_overrun_burble = g_mix_lift.load(std::memory_order_relaxed) &&
                                       (g_mix_thread.load(std::memory_order_acquire) == GetCurrentThreadId());
        float lift_weight = nt_overrun_burble ? 0.0f : 1.0f;
        if (is_player_engine && lift_weight > 0.0f) {
            float intensity = -1.0f;
            const std::uint32_t pcount = std::min(rd<std::uint32_t>(init, 0x44), 32u);
            for (std::uint32_t i = 0; i < pcount; ++i) {
                if (rd<std::uint32_t>(init, 0x48u + i * 8u) == 0xefcd993du) {
                    intensity = rd<float>(init, 0x4cu + i * 8u);
                    break;
                }
            }
            if (std::isfinite(intensity) && intensity >= 0.0f) {
                const bool is_lift = (event_hash == game::ecs::kExhaustLiftHash);
                const float lo = is_lift ? 0.44f : 0.24f;
                const float knee = is_lift ? 0.48f : 0.35f;
                const float hi = is_lift ? 0.72f : 0.52f;
                if (intensity <= lo) {
                    lift_weight = 0.0f;
                } else if (intensity < knee) {
                    const float u = (intensity - lo) / (knee - lo);
                    lift_weight = 0.15f * u * u * u;
                } else {
                    const float v = std::clamp((intensity - knee) / (hi - knee), 0.0f, 1.0f);
                    const float inv = 1.0f - v;
                    lift_weight = 0.15f + 0.85f * (1.0f - inv * inv);
                }
            }
        }
        if (is_player_engine && lift_weight > 0.01f) {
            // Scale punch, wet reverb send, and bassy pitch drop by real acoustic enclosure,
            // Exhaust Dynamics preset, and the soft-knee intensity weight. Because 0xD09AE492
            // randomly mixes burble clips and flame blips at high intensity, cap its gain at 50%
            // with zero pitch drop so burbles echo naturally while flame blips still ring cleanly.
            const bool is_lift = (event_hash == game::ecs::kExhaustLiftHash);
            const float gain_mul = is_lift ? 0.68f : 1.0f;
            const float wet_mul = 1.0f;
            const float eff_punch = enc * scale * lift_weight * gain_mul;
            const float eff_wet = enc * scale * std::sqrt(lift_weight) * wet_mul;
            auto* const vol_ptr = reinterpret_cast<float*>(init + 0x14c);
            const float orig_vol = std::isfinite(*vol_ptr) ? *vol_ptr : 0.0f;
            *vol_ptr = std::min(orig_vol + eff_punch * 4.0f, 24.0f);

            auto* const post_vol_ptr = reinterpret_cast<float*>(init + 0x150);
            const float orig_post_vol = std::isfinite(*post_vol_ptr) ? *post_vol_ptr : 0.0f;
            *post_vol_ptr = std::min(orig_post_vol + (4.0f + enc * 14.0f) * scale * lift_weight * gain_mul, 24.0f);

            const float wet_scale = std::min(1.0f + eff_wet * 7.0f, 12.0f);
            auto* const wet_ptr = reinterpret_cast<float*>(init + 0x260);
            for (std::size_t i = 0; i < 4u; ++i) {
                wet_ptr[i] = wet_scale;
            }

            if (!is_lift) {
                auto* const pitch_ptr = reinterpret_cast<std::int16_t*>(init + 0x270);
                const int pitch_drop = std::min(static_cast<int>(eff_punch * 300.0f), 380);
                const int new_pitch = std::clamp(static_cast<int>(*pitch_ptr) - pitch_drop, -2400, 2400);
                *pitch_ptr = static_cast<std::int16_t>(new_pitch);
            }
        }

        if (ptr_ok(owner)) {
            const std::uintptr_t vtbl = rd<std::uintptr_t>(owner, 0x00);
            if (ptr_ok(vtbl)) {
                const std::uintptr_t getter = rd<std::uintptr_t>(vtbl, 0x1e8);
                if (getter >= g_text.start && getter < g_text.end) {
                    using GetEnvFn = std::uintptr_t(__fastcall*)(std::uintptr_t);
                    const std::uintptr_t env_obj = reinterpret_cast<GetEnvFn>(getter)(owner);
                    if (ptr_ok(env_obj)) {
                        using AddIdFn = void(__fastcall*)(std::uintptr_t, std::uint32_t);
                        reinterpret_cast<AddIdFn>(g_base + game::ecs::kAudioInitAddEnvIdRva)(
                            init, rd<std::uint32_t>(env_obj, 8));
                    }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void on_exhaust_reverb(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire)) return;
    on_exhaust_reverb_seh(ctx.rsi, ctx.r9, static_cast<std::uint32_t>(ctx.rbx));
}

bool bytes_eq(std::uint64_t rva, const void* expected, std::size_t len) {
    if (!mid_code_ok(rva, len)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + rva), expected, len) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool install_mid_checked(const char* label, std::uint64_t rva, SafetyHookMid& slot, safetyhook::MidHookFn fn) {
    if (!mid_code_ok(rva, 16u)) {
        MT_WARN("mid_hooks: %s RVA 0x%llx outside .text section; skipped", label, static_cast<unsigned long long>(rva));
        return false;
    }
    auto res = safetyhook::MidHook::create(reinterpret_cast<void*>(g_base + rva), fn);
    if (!res) {
        MT_WARN("mid_hooks: %s failed at base+0x%llx (err=%d)", label, static_cast<unsigned long long>(rva),
                static_cast<int>(res.error().type));
        return false;
    }
    slot = std::move(*res);
    return true;
}

void on_disable_ctrl(SafetyHookContext& ctx) {
    InflightGuard guard;
    if (g_stopping.load(std::memory_order_acquire)) return;
    if (static_cast<std::uint32_t>(ctx.rcx) != 0u) return;
    const std::uint32_t act = static_cast<std::uint32_t>(ctx.rdx);
    if (act == kInputVehAccelerate || act == kInputVehBrake) {
        g_veh_accel_disabled_ms.store(GetTickCount64(), std::memory_order_relaxed);
    }
}

void on_open_list(SafetyHookContext&) {
    InflightGuard guard;
    if (!g_stopping.load(std::memory_order_acquire)) {
        g_list_menu_open.store(true, std::memory_order_relaxed);
    }
}

void on_close_list(SafetyHookContext&) {
    InflightGuard guard;
    if (!g_stopping.load(std::memory_order_acquire)) {
        g_list_menu_open.store(false, std::memory_order_relaxed);
    }
}

// ---- 9. Tyre Heat Simulation (0x5191270) & Rear-Wheel Steering (0x5135ca0) --
// Ported from DriveLab (MIT License). Exact build 1.0.2.1 byte signatures are
// verified before installing; on any mismatch the hook stays uninstalled.
std::atomic<bool> g_tyre_heat_on{false};
std::atomic<bool> g_rear_steer_on{false};
std::atomic<std::uint32_t> g_chassis_model_joaat{0u};
std::atomic<float> g_chassis_fwd_ms{0.0f};
std::atomic<float> g_chassis_slide_deg{0.0f};
std::atomic<std::uint64_t> g_chassis_stamp_ms{0u};

// Tyre heat hook state (accessed on the player vehicle's physics thread)
std::atomic<std::uintptr_t> g_tyre_touched{0u};
std::atomic<bool> g_tyre_faulted{false};
TyreHeatModel g_tyre_models[8]{};
std::uintptr_t g_tyre_heated_veh = 0u;
std::int64_t g_tyre_last_qpc = 0;
struct TyreWritten {
    std::uintptr_t wheel = 0u;
    float ours = 0.0f;
    float own = 0.0f;
};
TyreWritten g_tyre_written[8]{};

// Rear-wheel steering hook state (accessed on the player vehicle's physics thread)
std::atomic<bool> g_rear_straight{true};
std::atomic<bool> g_rear_faulted{false};
RearSteerModel g_rear_model{};
std::uintptr_t g_rear_steered_veh = 0u;
std::int64_t g_rear_last_qpc = 0;
struct RearWritten {
    std::uintptr_t wheel = 0u;
    std::uint32_t bits = 0u;
};
RearWritten g_rear_written[4]{};

bool chassis_stamp_fresh() noexcept {
    const std::uint64_t stamp = g_chassis_stamp_ms.load(std::memory_order_relaxed);
    if (stamp == 0u) return false;
    const std::uint64_t now = GetTickCount64();
    return now >= stamp && (now - stamp) <= 250u;
}

float step_qpc_dt(std::int64_t& last_qpc) noexcept {
    LARGE_INTEGER now{}, freq{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    const float dt =
        (last_qpc != 0 && freq.QuadPart > 0)
            ? static_cast<float>(static_cast<double>(now.QuadPart - last_qpc) / static_cast<double>(freq.QuadPart))
            : 0.0f;
    last_qpc = now.QuadPart;
    return dt;
}

bool tyre_heat_layout_ok() {
    static constexpr std::uint8_t kSigPrepare[34] = {
        0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x78, 0xc5,
        0x78, 0x29, 0x44, 0x24, 0x60, 0xc5, 0xf8, 0x29, 0x7c, 0x24, 0x50, 0xc5, 0xf8, 0x29, 0x74, 0x24, 0x40,
    };
    static constexpr std::uint8_t kSigGripStore[39] = {
        0xc5, 0xfa, 0x10, 0x87, 0xc4, 0x02, 0x00, 0x00, 0xc5, 0xc2, 0x5c, 0x8f, 0xd8,
        0x02, 0x00, 0x00, 0x48, 0x89, 0xd9, 0xc4, 0xc1, 0x7a, 0x58, 0x84, 0x24, 0xe0,
        0x0b, 0x00, 0x00, 0xc4, 0xe3, 0x79, 0x21, 0xc1, 0x10, 0xc5, 0xf8, 0x5f, 0xc6,
    };
    static constexpr std::uint8_t kSigGripUse[13] = {
        0xc5, 0xb2, 0x59, 0x4e, 0x20, 0xc5, 0xfa, 0x59, 0x86, 0x00, 0x01, 0x00, 0x00,
    };
    return bytes_eq(game::ecs::kTyrePrepareRva, kSigPrepare, sizeof(kSigPrepare)) &&
           bytes_eq(0x51913ebu, kSigGripStore, sizeof(kSigGripStore)) &&
           bytes_eq(0x4ea9fa3u, kSigGripUse, sizeof(kSigGripUse));
}

struct PhysicsWheels {
    std::uintptr_t vehicle = 0u;
    int count = 0;
    const std::uintptr_t* list = nullptr;
};

PhysicsWheels read_step_wheels(std::uintptr_t step) {
    if (!ptr_ok(step)) return {};
    const std::uintptr_t comp = rd<std::uintptr_t>(step, 0x10);
    if (!ptr_ok(comp)) return {};
    return {rd<std::uintptr_t>(comp, 0x08) & ~static_cast<std::uintptr_t>(15u), rd<int>(comp, 0x94),
            rd<const std::uintptr_t*>(comp, 0x98)};
}

void tyre_restore_seh(std::uintptr_t step, std::uintptr_t touched) {
    __try {
        const PhysicsWheels w = read_step_wheels(step);
        if (w.vehicle != touched) return;
        if (w.list && ptr_ok(reinterpret_cast<std::uintptr_t>(w.list)) && w.count > 0 && w.count <= 8) {
            for (int i = 0; i < w.count; ++i) {
                const std::uintptr_t wh = w.list[i];
                if (!ptr_ok(wh)) continue;
                for (const TyreWritten& one : g_tyre_written) {
                    if (one.wheel == wh) {
                        auto& grip = *reinterpret_cast<float*>(wh + 0xbe0);
                        if (grip == one.ours) grip = one.own;
                    }
                }
            }
        }
        std::memset(g_tyre_written, 0, sizeof(g_tyre_written));
        g_tyre_touched.store(0u, std::memory_order_release);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_tyre_faulted.store(true, std::memory_order_relaxed);
        g_tyre_touched.store(0u, std::memory_order_release);
    }
}

void tyre_apply_seh(std::uintptr_t step, std::uint32_t target_ecs) {
    __try {
        const PhysicsWheels w = read_step_wheels(step);
        if (!ptr_ok(w.vehicle) || rd<std::uint32_t>(w.vehicle, 0x9c) != target_ecs) return;
        if (w.count < 4 || w.count > 8 || !w.list || !ptr_ok(reinterpret_cast<std::uintptr_t>(w.list))) return;
        if (g_tyre_heated_veh != w.vehicle) {
            for (auto& m : g_tyre_models) m.reset();
            g_tyre_heated_veh = w.vehicle;
            g_tyre_last_qpc = 0;
        }
        bool driven = false;
        float speed = 0.0f;
        for (int i = 0; i < w.count; ++i) {
            const std::uintptr_t wheel = w.list[i];
            if (!ptr_ok(wheel) || rd<std::uintptr_t>(wheel, 0x1160) != w.vehicle) {
                g_tyre_faulted.store(true, std::memory_order_relaxed);
                return;
            }
            driven |= (rd<std::uint32_t>(wheel, 0x1198) & 0x10u) != 0u;
            speed = std::max(speed, std::fabs(rd<float>(wheel, 0xb94)));
        }
        if (!driven) return;
        const float dt = step_qpc_dt(g_tyre_last_qpc);
        for (int i = 0; i < w.count; ++i) {
            const std::uintptr_t wheel = w.list[i];
            const float radius = rd<float>(wheel, 0x1290);
            const float along = rd<float>(wheel, 0xb94);
            const float across = rd<float>(wheel, 0xb90);
            const float spin = rd<float>(wheel, 0x14);
            TyreHeatInput in{};
            in.rub_mps = std::hypot(spin * radius - along, across);
            in.speed_mps = speed;
            in.grounded = rd<std::uint32_t>(wheel, 0xa0) != 0u && radius > 0.1f && radius < 3.0f;
            const float grip = g_tyre_models[i].step(in, dt);
            auto& stored = *reinterpret_cast<float*>(wheel + 0xbe0);
            if (!std::isfinite(stored) || stored < 0.0f || stored >= 10.0f) {
                g_tyre_faulted.store(true, std::memory_order_relaxed);
                return;
            }
            const float ours = stored * grip;
            if (ours == stored) continue;
            g_tyre_written[i] = {wheel, ours, stored};
            g_tyre_touched.store(w.vehicle, std::memory_order_release);
            stored = ours;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_tyre_faulted.store(true, std::memory_order_relaxed);
    }
}

std::uintptr_t on_tyre_prepare(std::uintptr_t step, std::uintptr_t out, std::uintptr_t c, std::uintptr_t d) {
    InflightGuard guard;
    const std::uintptr_t touched = g_tyre_touched.load(std::memory_order_acquire);
    if (touched != 0u) {
        tyre_restore_seh(step, touched);
    }
    const std::uintptr_t result = g_tyre_heat_hook.call<std::uintptr_t>(step, out, c, d);
    if (!g_stopping.load(std::memory_order_acquire) && g_tyre_heat_on.load(std::memory_order_relaxed) &&
        !g_tyre_faulted.load(std::memory_order_relaxed) && g_tyre_touched.load(std::memory_order_acquire) == 0u) {
        const std::uint32_t target_ecs = g_target_ecs.load(std::memory_order_relaxed);
        if (target_ecs != 0u && chassis_stamp_fresh()) {
            tyre_apply_seh(step, target_ecs);
        }
    }
    return result;
}

bool rear_steer_layout_ok() {
    static constexpr std::uint8_t kSigSteerWheels[36] = {
        0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x28, 0x01, 0x00,
        0x00, 0xc5, 0x78, 0x29, 0xbc, 0x24, 0x10, 0x01, 0x00, 0x00, 0xc5, 0x78, 0x29, 0xb4, 0x24, 0x00, 0x01, 0x00,
    };
    static constexpr std::uint8_t kSigSetAngle[29] = {
        0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x60, 0xc5, 0x78, 0x29, 0x4c,
        0x24, 0x50, 0xc5, 0x78, 0x29, 0x44, 0x24, 0x40, 0xc5, 0xf8, 0x29, 0x7c, 0x24, 0x30,
    };
    static constexpr std::uint8_t kSigHeading[25] = {
        0x56, 0x57, 0x53, 0x48, 0x81, 0xec, 0x90, 0x00, 0x00, 0x00, 0xc5, 0x78, 0x29,
        0xa4, 0x24, 0x80, 0x00, 0x00, 0x00, 0xc5, 0x78, 0x29, 0x5c, 0x24, 0x70,
    };
    static constexpr std::uint8_t kSigSteerLoop[23] = {
        0x48, 0x8b, 0x83, 0x98, 0x11, 0x00, 0x00, 0xa8, 0x08, 0x75, 0x24, 0xc5,
        0xf0, 0x57, 0xc9, 0x48, 0x89, 0xd9, 0xe8, 0x62, 0x04, 0x00, 0x00,
    };
    static constexpr std::uint8_t kSigAngleStore[24] = {
        0xc5, 0xf8, 0x28, 0xc8, 0xc5, 0xf9, 0x7e, 0xc8, 0xc5, 0xfa, 0x11, 0x81,
        0xc4, 0x12, 0x00, 0x00, 0xc5, 0xfa, 0x11, 0x89, 0xbc, 0x12, 0x00, 0x00,
    };
    return bytes_eq(game::ecs::kSteerWheelsRva, kSigSteerWheels, sizeof(kSigSteerWheels)) &&
           bytes_eq(0x5136380u, kSigSetAngle, sizeof(kSigSetAngle)) &&
           bytes_eq(0x5138250u, kSigHeading, sizeof(kSigHeading)) &&
           bytes_eq(0x5135f07u, kSigSteerLoop, sizeof(kSigSteerLoop)) &&
           bytes_eq(0x5136691u, kSigAngleStore, sizeof(kSigAngleStore));
}

float wheel_heading_per_angle(std::uintptr_t wheel) noexcept {
    const float k = rd<float>(wheel, 0x1300);
    return (std::isfinite(k) && k > 0.0f) ? (0.75f * k + 0.25f) / k : 1.0f;
}

void rear_steer_apply_seh(std::uintptr_t comp, std::uint32_t target_ecs, const RearSteerCar& car, bool on) {
    __try {
        if (!ptr_ok(comp)) return;
        const std::uintptr_t veh = rd<std::uintptr_t>(comp, 0x08) & ~static_cast<std::uintptr_t>(15u);
        if (!ptr_ok(veh) || rd<std::uint32_t>(veh, 0x9c) != target_ecs) return;
        if (g_rear_steered_veh != veh) {
            g_rear_model.reset();
            g_rear_steered_veh = veh;
            g_rear_last_qpc = 0;
            std::memset(g_rear_written, 0, sizeof(g_rear_written));
        }
        if (!on && g_rear_model.angle() == 0.0f) {
            g_rear_straight.store(true, std::memory_order_relaxed);
            return;
        }
        const int count = rd<int>(comp, 0x94);
        const auto* wheels = rd<const std::uintptr_t*>(comp, 0x98);
        if (count < 3 || count > 8 || !wheels || !ptr_ok(reinterpret_cast<std::uintptr_t>(wheels))) {
            g_rear_faulted.store(true, std::memory_order_relaxed);
            return;
        }
        std::uintptr_t rear[4]{};
        int rears = 0;
        int fronts = 0;
        RearSteerInput in{};
        in.enabled = on;
        for (int i = 0; i < count; ++i) {
            const std::uintptr_t w = wheels[i];
            if (!ptr_ok(w)) {
                g_rear_faulted.store(true, std::memory_order_relaxed);
                return;
            }
            const std::uint32_t flags = rd<std::uint32_t>(w, 0x1198);
            if ((flags & 0x04u) != 0u) {
                if ((flags & 0x08u) != 0u) return;  // game steers these rear wheels natively
                if (rears == 4) {
                    g_rear_faulted.store(true, std::memory_order_relaxed);
                    return;
                }
                rear[rears++] = w;
                in.grounded |= rd<std::uint32_t>(w, 0xa0) != 0u;
            } else if ((flags & 0x08u) != 0u) {
                in.front_rad += rd<float>(w, 0x12c4) * wheel_heading_per_angle(w);
                ++fronts;
            }
        }
        if (rears == 0 || fronts == 0) return;
        in.front_rad /= static_cast<float>(fronts);
        constexpr float kMsToMph = 2.23693629f;
        in.speed_mph = g_chassis_fwd_ms.load(std::memory_order_relaxed) * kMsToMph;
        in.slide_deg = g_chassis_slide_deg.load(std::memory_order_relaxed);
        const float dt = step_qpc_dt(g_rear_last_qpc);
        const float angle = g_rear_model.step(car, in, dt);
        for (int i = 0; i < rears; ++i) {
            auto& stored = *reinterpret_cast<float*>(rear[i] + 0x12bc);
            std::uint32_t bits = 0u;
            std::memcpy(&bits, &stored, sizeof(bits));
            if (g_rear_written[i].wheel == rear[i] && g_rear_written[i].bits == bits) {
                g_rear_faulted.store(true, std::memory_order_relaxed);
                return;
            }
            if (!std::isfinite(stored) || std::fabs(stored) >= 0.5f) {
                g_rear_faulted.store(true, std::memory_order_relaxed);
                return;
            }
            const float with = stored + angle / wheel_heading_per_angle(rear[i]);
            if (with == stored) {
                g_rear_written[i] = {};
                continue;
            }
            stored = with;
            std::memcpy(&g_rear_written[i].bits, &with, sizeof(with));
            g_rear_written[i].wheel = rear[i];
        }
        g_rear_straight.store(false, std::memory_order_relaxed);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_rear_faulted.store(true, std::memory_order_relaxed);
    }
}

void on_steer_wheels(std::uintptr_t component, float steer, float handbrake_steer, float correction, int mode,
                     const void* wheel_speeds) {
    InflightGuard guard;
    g_rear_steer_hook.call<void>(component, steer, handbrake_steer, correction, mode, wheel_speeds);
    if (g_stopping.load(std::memory_order_acquire) || g_rear_faulted.load(std::memory_order_relaxed)) return;
    const std::uint32_t target_ecs = g_target_ecs.load(std::memory_order_relaxed);
    if (target_ecs == 0u || !chassis_stamp_fresh()) return;
    const RearSteerCar* car = find_rear_steer_car(g_chassis_model_joaat.load(std::memory_order_relaxed));
    if (!car) return;
    const bool on = g_rear_steer_on.load(std::memory_order_relaxed);
    if (!on && g_rear_straight.load(std::memory_order_relaxed)) return;
    rear_steer_apply_seh(component, target_ecs, *car, on);
}

}  // namespace

void mid_hooks_install(std::uintptr_t image_base, std::size_t image_size) {
    g_base = image_base;
    g_image_size = image_size;
    g_text = pe_find_text_section(image_base, image_size);
    g_stopping.store(false, std::memory_order_release);
    if (!g_base || !g_text.valid()) return;
    pin_self_module();

    int ok_wheel = 0, ok_brake = 0, ok_rpm = 0, ok_turbo = 0, ok_dash = 0, ok_mix = 0, ok_reverb = 0;
    if (wheel_layout_ok()) {
        ok_wheel = install_mid_checked("wheel", game::ecs::kWheelReadMidRva, g_wheel_hook, on_wheel_read) ? 1 : 0;
    }
    if (brake_layout_ok()) {
        ok_brake = install_mid_checked("brake", game::ecs::kWheelBrakeMidRva, g_brake_hook, on_wheel_brake) ? 1 : 0;
    }
    if (rpm_layout_ok()) {
        ok_rpm = install_mid_checked("rpm", game::ecs::kAudioRpmMidRva, g_rpm_hook, on_audio_rpm) ? 1 : 0;
    }
    if (turbo_layout_ok()) {
        ok_turbo = install_mid_checked("turbo", kTurboSiteRva, g_turbo_hook, on_turbo_spool) ? 1 : 0;
    }
    if (dash_layout_ok()) {
        ok_dash = install_mid_checked("dash", game::ecs::kDashboardMidRva, g_dash_hook, on_dashboard) ? 1 : 0;
    }
    if (mix_layout_ok()) {
        ok_mix = install_mid_checked("mix", game::ecs::kAudioMixMidRva, g_mix_hook, on_audio_mix) ? 1 : 0;
        g_mix_ready.store(ok_mix != 0, std::memory_order_release);
    }
    if (exhaust_reverb_layout_ok()) {
        ok_reverb = install_mid_checked("exhaust_reverb", game::ecs::kExhaustReverbMidRva, g_exhaust_reverb_hook,
                                        on_exhaust_reverb)
                        ? 1
                        : 0;
    }
    int ok_ev = 0, ok_mech = 0, ok_vol = 0, ok_tq = 0, ok_tyre = 0, ok_rear = 0;
    if (exhaust_event_layout_ok()) {
        auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(g_base + game::ecs::kExhaustEventRva),
                                                  reinterpret_cast<void*>(&on_exhaust_event));
        if (res) {
            g_exhaust_event_hook = std::move(*res);
            ok_ev = 1;
        } else {
            MT_WARN("mid_hooks: inline hook exhaust_event failed");
        }
    }
    if (gear_shift_sound_layout_ok()) {
        auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(g_base + game::ecs::kGearShiftSoundRva),
                                                  reinterpret_cast<void*>(&on_gear_shift_sound));
        if (res) {
            g_gear_shift_sound_hook = std::move(*res);
            ok_mech = 1;
        } else {
            MT_WARN("mid_hooks: inline hook gear_shift_sound failed");
        }
    }
    if (const PrologueMatch vol_match = exhaust_vol_layout_match(); vol_match != PrologueMatch::Mismatch) {
        if (vol_match == PrologueMatch::ChainedDetour) {
            MT_INFO("mid_hooks: exhaust_vol at base+0x%llx already detoured; chaining via SafetyHook",
                    static_cast<unsigned long long>(game::ecs::kAudioVolumesRva));
        }
        auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(g_base + game::ecs::kAudioVolumesRva),
                                                  reinterpret_cast<void*>(&on_audio_volumes));
        if (res) {
            g_exhaust_vol_hook = std::move(*res);
            ok_vol = 1;
        } else {
            MT_WARN("mid_hooks: inline hook exhaust_vol failed");
        }
    }
    if (const PrologueMatch tq_match = engine_torque_layout_match(); tq_match != PrologueMatch::Mismatch) {
        if (tq_match == PrologueMatch::ChainedDetour) {
            MT_INFO("mid_hooks: engine_torque at base+0x%llx already detoured; chaining via SafetyHook",
                    static_cast<unsigned long long>(game::ecs::kEngineTorqueRva));
        }
        auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(g_base + game::ecs::kEngineTorqueRva),
                                                  reinterpret_cast<void*>(&on_engine_torque));
        if (res) {
            g_engine_torque_hook = std::move(*res);
            ok_tq = 1;
        } else {
            MT_WARN("mid_hooks: inline hook engine_torque failed");
        }
    }
    const bool dl_present = poll_drivelab_detected(now_ms());
    if (!dl_present && tyre_heat_layout_ok()) {
        auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(g_base + game::ecs::kTyrePrepareRva),
                                                  reinterpret_cast<void*>(&on_tyre_prepare));
        if (res) {
            g_tyre_heat_hook = std::move(*res);
            ok_tyre = 1;
        } else {
            MT_WARN("mid_hooks: inline hook tyre_heat failed");
        }
    }
    if (!dl_present && rear_steer_layout_ok()) {
        auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(g_base + game::ecs::kSteerWheelsRva),
                                                  reinterpret_cast<void*>(&on_steer_wheels));
        if (res) {
            g_rear_steer_hook = std::move(*res);
            ok_rear = 1;
        } else {
            MT_WARN("mid_hooks: inline hook rear_steer failed");
        }
    }
    int ok_ctrl = 0, ok_list = 0;
    auto hash_matches = [](std::uint64_t rva, std::uint64_t expected) -> bool {
        if (!mid_code_ok(rva, 16u)) return false;
        __try {
            // The documented address is the start of the `mov reg, imm64` instruction
            // (2-byte REX+opcode prefix before the 8-byte immediate hash). Scan a small
            // 16-byte window at that instruction so exact build verification still holds.
            for (std::uint64_t off = 0; off <= 8; ++off) {
                if (*reinterpret_cast<const std::uint64_t*>(g_base + rva + off) == expected) {
                    return true;
                }
            }
            return false;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    };
    if (hash_matches(game::ecs::kDisableCtrlHashRva, 0xF863094301664992ull) &&
        bytes_eq(game::ecs::kDisableCtrlImplRva, "\x41\x57\x41\x56\x41\x54\x56\x57\x55\x53\x48\x83\xec\x30", 14)) {
        ok_ctrl =
            install_mid_checked("disable_ctrl", game::ecs::kDisableCtrlImplRva, g_disable_ctrl_hook, on_disable_ctrl)
                ? 1
                : 0;
    }
    if (hash_matches(game::ecs::kOpenListMenuHashRva, 0x99E3B31A96BBCDB7ull) &&
        hash_matches(game::ecs::kCloseListMenuHashRva, 0x147BAA06E0592E15ull) &&
        bytes_eq(game::ecs::kOpenListMenuImplRva, "\x56\x57\x53\x48\x83\xec\x50\x44\x89\xc6", 10) &&
        bytes_eq(game::ecs::kCloseListMenuImplRva, "\x48\x83\xec\x28\xe8\x47\x19\x9d\x00", 9)) {
        const bool open_ok =
            install_mid_checked("open_list", game::ecs::kOpenListMenuImplRva, g_open_list_hook, on_open_list);
        const bool close_ok = open_ok && install_mid_checked("close_list", game::ecs::kCloseListMenuImplRva,
                                                             g_close_list_hook, on_close_list);
        if (!close_ok) {
            // Never leave an asymmetric open-without-close pair that latches g_list_menu_open forever.
            g_open_list_hook.reset();
            g_close_list_hook.reset();
            g_list_menu_open.store(false, std::memory_order_relaxed);
        } else {
            ok_list = 1;
        }
    }
    int ok_clamp = 0;
    if (wanted_clamp_layout_ok()) {
        ok_clamp = install_mid_checked("wanted_clamp", game::ecs::kGearboxWantedClampMidRva, g_wanted_clamp_hook,
                                       on_wanted_gear_clamp)
                       ? 1
                       : 0;
    }
    MT_INFO(
        "mid_hooks: wheel=%d brake=%d rpm=%d turbo=%d dash=%d mix=%d reverb=%d ev=%d mech=%d clamp=%d vol=%d tq=%d "
        "tyre=%d rear=%d ctrl=%d list=%d",
        ok_wheel, ok_brake, ok_rpm, ok_turbo, ok_dash, ok_mix, ok_reverb, ok_ev, ok_mech, ok_clamp, ok_vol, ok_tq,
        ok_tyre, ok_rear, ok_ctrl, ok_list);
}

void mid_hooks_remove() {
    g_stopping.store(true, std::memory_order_release);
    g_mix_ready.store(false, std::memory_order_release);
    g_mix_thread.store(0, std::memory_order_relaxed);
    g_brake_active.store(false, std::memory_order_relaxed);
    g_free_rev_packed.store(0, std::memory_order_relaxed);
    g_launch_spool.store(false, std::memory_order_relaxed);
    g_target_audio_owner.store(0, std::memory_order_relaxed);
    g_player_enclosure.store(0.0f, std::memory_order_relaxed);
    g_exhaust_vol_db.store(0.0f, std::memory_order_relaxed);
    g_manual_mode_active.store(false, std::memory_order_relaxed);
    g_rev_limiter_torque_mult.store(1.0f, std::memory_order_relaxed);
    g_tyre_heat_on.store(false, std::memory_order_relaxed);
    g_rear_steer_on.store(false, std::memory_order_relaxed);
    g_chassis_model_joaat.store(0u, std::memory_order_relaxed);
    g_chassis_stamp_ms.store(0u, std::memory_order_relaxed);
    g_veh_accel_disabled_ms.store(0, std::memory_order_relaxed);
    g_list_menu_open.store(false, std::memory_order_relaxed);
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
    const std::uintptr_t targets[17] = {
        g_wheel_hook ? g_wheel_hook.target_address() : 0u,
        g_brake_hook ? g_brake_hook.target_address() : 0u,
        g_rpm_hook ? g_rpm_hook.target_address() : 0u,
        g_turbo_hook ? g_turbo_hook.target_address() : 0u,
        g_dash_hook ? g_dash_hook.target_address() : 0u,
        g_mix_hook ? g_mix_hook.target_address() : 0u,
        g_exhaust_reverb_hook ? g_exhaust_reverb_hook.target_address() : 0u,
        g_exhaust_event_hook ? g_exhaust_event_hook.target_address() : 0u,
        g_gear_shift_sound_hook ? g_gear_shift_sound_hook.target_address() : 0u,
        g_wanted_clamp_hook ? g_wanted_clamp_hook.target_address() : 0u,
        g_exhaust_vol_hook ? g_exhaust_vol_hook.target_address() : 0u,
        g_engine_torque_hook ? g_engine_torque_hook.target_address() : 0u,
        g_tyre_heat_hook ? g_tyre_heat_hook.target_address() : 0u,
        g_rear_steer_hook ? g_rear_steer_hook.target_address() : 0u,
        g_disable_ctrl_hook ? g_disable_ctrl_hook.target_address() : 0u,
        g_open_list_hook ? g_open_list_hook.target_address() : 0u,
        g_close_list_hook ? g_close_list_hook.target_address() : 0u,
    };
    const bool cleaned = safe_reset_hooks_under_pause(g_inflight, targets, [] {
        g_wheel_hook.reset();
        g_brake_hook.reset();
        g_rpm_hook.reset();
        g_turbo_hook.reset();
        g_dash_hook.reset();
        g_mix_hook.reset();
        g_exhaust_reverb_hook.reset();
        g_exhaust_event_hook.reset();
        g_gear_shift_sound_hook.reset();
        g_wanted_clamp_hook.reset();
        g_exhaust_vol_hook.reset();
        g_engine_torque_hook.reset();
        g_tyre_heat_hook.reset();
        g_rear_steer_hook.reset();
        g_disable_ctrl_hook.reset();
        g_open_list_hook.reset();
        g_close_list_hook.reset();
    });
    if (!cleaned) {
        MT_WARN("mid_hooks: hooks left pinned as pass-through during teardown");
    }
}

void mid_hooks_set_target(std::uint32_t ecs_id, std::uintptr_t gearbox, std::uintptr_t engine,
                          std::uintptr_t audio_owner, bool free_rev_active, float free_rev_pitch,
                          bool launch_spool_active, std::uint64_t /*now_ms*/) {
    g_target_ecs.store(ecs_id, std::memory_order_relaxed);
    g_target_box.store(gearbox, std::memory_order_relaxed);
    g_target_engine.store(engine, std::memory_order_relaxed);
    g_target_audio_owner.store(audio_owner, std::memory_order_relaxed);
    if (ecs_id == 0u) {
        g_manual_mode_active.store(false, std::memory_order_relaxed);
        g_rev_limiter_torque_mult.store(1.0f, std::memory_order_relaxed);
    }
    g_heartbeat_ms.store(GetTickCount64(), std::memory_order_relaxed);
    g_launch_spool.store(launch_spool_active && ecs_id != 0 && audio_owner != 0, std::memory_order_relaxed);
    if (free_rev_active && ecs_id != 0 && std::isfinite(free_rev_pitch)) {
        const float clamped = std::clamp(free_rev_pitch, 0.0f, 1.0f);
        const std::uint64_t packed =
            (static_cast<std::uint64_t>(ecs_id) << 32) | static_cast<std::uint64_t>(clamped * 65535.0f + 0.5f);
        g_free_rev_packed.store(packed, std::memory_order_relaxed);
    } else {
        g_free_rev_packed.store(0, std::memory_order_relaxed);
    }
}

void mid_hooks_set_enclosure(float enclosure) {
    g_player_enclosure.store(std::clamp(enclosure, 0.0f, 1.0f), std::memory_order_relaxed);
}

void mid_hooks_set_reverb_mode(std::uint8_t mode) {
    g_reverb_mode.store(mode <= 3u ? mode : 1u, std::memory_order_relaxed);
}

void mid_hooks_set_manual_mode(bool manual_active) {
    g_manual_mode_active.store(manual_active, std::memory_order_relaxed);
}

void mid_hooks_note_manual_shift(std::uint64_t /*now_ms*/, bool is_downshift) {
    const std::uint64_t tick = GetTickCount64();
    g_last_manual_shift_ms.store(tick, std::memory_order_relaxed);
    if (is_downshift) g_last_manual_downshift_ms.store(tick, std::memory_order_relaxed);
}

void mid_hooks_set_rev_limiter_torque_mult(float mult) {
    const float clamped = std::isfinite(mult) ? std::clamp(mult, 0.0f, 2.0f) : 1.0f;
    g_rev_limiter_torque_mult.store(clamped, std::memory_order_relaxed);
}

float mid_hooks_last_engine_torque() {
    return g_last_engine_torque.load(std::memory_order_relaxed);
}

void mid_hooks_set_exhaust_volume_db(float db) {
    const float clamped = (std::isfinite(db) && db > 0.0f) ? std::clamp(db, 0.0f, 8.0f) : 0.0f;
    g_exhaust_vol_db.store(clamped, std::memory_order_relaxed);
}

void mid_hooks_set_chassis_physics(bool tyre_heat_on, bool rear_steer_on, std::uint32_t model_joaat,
                                   float forward_speed_ms, float abs_slide_deg) {
    g_tyre_heat_on.store(tyre_heat_on, std::memory_order_relaxed);
    g_rear_steer_on.store(rear_steer_on, std::memory_order_relaxed);
    g_chassis_model_joaat.store(model_joaat, std::memory_order_relaxed);
    g_chassis_fwd_ms.store(std::isfinite(forward_speed_ms) ? forward_speed_ms : 0.0f, std::memory_order_relaxed);
    g_chassis_slide_deg.store((std::isfinite(abs_slide_deg) && abs_slide_deg >= 0.0f) ? abs_slide_deg : 0.0f,
                              std::memory_order_relaxed);
    g_chassis_stamp_ms.store(model_joaat != 0u ? GetTickCount64() : 0u, std::memory_order_relaxed);
}

void mid_hooks_set_wheel_brake(const WheelBrakeCmd& cmd) {
    if ((!cmd.free_roll && !cmd.abs_active && cmd.wheel_mask == 0 && cmd.engine_brake_slip <= 0.001f) ||
        cmd.gearbox == 0 || cmd.engine == 0) {
        g_brake_active.store(false, std::memory_order_relaxed);
        return;
    }
    if (!g_brake_lock.test_and_set(std::memory_order_acquire)) {
        g_brake_cmd = cmd;
        g_brake_cmd.stamp_ms = GetTickCount64();
        g_brake_active.store(true, std::memory_order_release);
        g_brake_lock.clear(std::memory_order_release);
    }
}

AbsDiagSnapshot mid_hooks_take_abs_diag() {
    AbsDiagSnapshot snap{};
    snap.hook_hits = g_abs_hook_hits.exchange(0u, std::memory_order_relaxed);
    snap.clamped_wheels = g_abs_clamped_wheels.exchange(0u, std::memory_order_relaxed);
    snap.wheel_count = g_abs_last_count.load(std::memory_order_relaxed);
    snap.min_omega_mps = g_abs_min_mps.exchange(999.0f, std::memory_order_relaxed);
    if (snap.min_omega_mps > 900.0f) snap.min_omega_mps = -1.0f;
    return snap;
}

WheelSpeeds mid_hooks_poll_wheels() {
    WheelSpeeds out{};
    if (!g_wheel_lock.test_and_set(std::memory_order_acquire)) {
        const std::uint64_t now = GetTickCount64();
        if (g_wheels.valid && now >= g_wheels_ms && (now - g_wheels_ms) <= 150u) {
            out = g_wheels;
        }
        g_wheel_lock.clear(std::memory_order_release);
    }
    return out;
}

DashboardTelemetry mid_hooks_poll_dashboard() {
    DashboardTelemetry out{};
    if (!g_dash_lock.test_and_set(std::memory_order_acquire)) {
        const std::uint64_t now = GetTickCount64();
        if (g_dash.valid && now >= g_dash_ms && (now - g_dash_ms) <= 1000u) {
            out = g_dash;
        }
        g_dash_lock.clear(std::memory_order_release);
    }
    return out;
}

bool mid_hooks_exhaust_router_ready() {
    return g_mix_ready.load(std::memory_order_acquire);
}

void mid_hooks_arm_exhaust_router(std::uint32_t route_mask, bool lift_mode) {
    g_mix_mask.store(route_mask, std::memory_order_relaxed);
    g_mix_lift.store(lift_mode, std::memory_order_relaxed);
    g_mix_thread.store(GetCurrentThreadId(), std::memory_order_release);
}

void mid_hooks_disarm_exhaust_router() {
    g_mix_thread.store(0, std::memory_order_release);
    g_mix_lift.store(false, std::memory_order_relaxed);
    g_mix_mask.store(0, std::memory_order_relaxed);
}

bool mid_hooks_veh_accel_disabled() {
    const std::uint64_t stamp = g_veh_accel_disabled_ms.load(std::memory_order_relaxed);
    if (stamp == 0) return false;
    const std::uint64_t now = GetTickCount64();
    return now >= stamp && (now - stamp) <= 200u;
}

bool mid_hooks_list_menu_open() {
    return g_list_menu_open.load(std::memory_order_relaxed);
}

void mid_hooks_set_brake_heat_override(bool active, const float* wheel_temps_c, std::uint8_t count) {
    if (!active || !wheel_temps_c || count == 0u) {
        g_brake_temp_override_active.store(false, std::memory_order_release);
        g_brake_temp_override_count.store(0u, std::memory_order_relaxed);
        return;
    }
    const std::uint8_t n = std::min<std::uint8_t>(count, 8u);
    for (std::uint8_t i = 0; i < n; ++i) {
        const float t = wheel_temps_c[i];
        g_brake_temp_override_c[i].store(std::isfinite(t) ? std::clamp(t, 0.0f, 800.0f) : 0.0f,
                                         std::memory_order_relaxed);
    }
    g_brake_temp_override_count.store(n, std::memory_order_relaxed);
    g_brake_temp_override_active.store(true, std::memory_order_release);
}

}  // namespace mt::plugin
