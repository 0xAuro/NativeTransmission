#include "plugin/mid_hooks.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <safetyhook.hpp>

#include "core/game_facts.hpp"
#include "plugin/host_log.hpp"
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
SafetyHookInline g_exhaust_vol_hook;
SafetyHookMid g_disable_ctrl_hook;
SafetyHookMid g_open_list_hook;
SafetyHookMid g_close_list_hook;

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

// Per-wheel brake / line-lock mailbox
std::atomic_flag g_brake_lock = ATOMIC_FLAG_INIT;
std::atomic<bool> g_brake_active{false};
WheelBrakeCmd g_brake_cmd{};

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
            WheelSample& ws = next.samples[static_cast<std::size_t>(i)];
            ws.rolling_mps = rolling;
            ws.longitudinal_mps = (std::isfinite(along) && std::fabs(along) < 400.0f) ? along : 0.0f;
            ws.lateral_mps = (std::isfinite(across) && std::fabs(across) < 400.0f) ? across : 0.0f;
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
        if (count < 4) return;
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
    if ((!cmd.free_roll && cmd.wheel_mask == 0) || cmd.gearbox == 0 || cmd.engine == 0 || now < cmd.stamp_ms ||
        (now - cmd.stamp_ms) > 120u) {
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

// ---- 7b. Continuous Native Exhaust & Engine Volume Gain (0x83cad0, MIT DriveLab) ----
bool exhaust_vol_layout_ok() {
    if (!mid_code_ok(game::ecs::kAudioVolumesRva, 25u)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kAudioVolumesRva),
                           "\x41\x57\x41\x56\x41\x55\x41\x54\x56\x57\x55\x53\x48\x81\xec\xf8"
                           "\x00\x00\x00\xc5\x78\x29\xbc\x24\xe0",
                           25) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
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
    int ok_vol = 0;
    if (exhaust_vol_layout_ok()) {
        auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(g_base + game::ecs::kAudioVolumesRva),
                                                  reinterpret_cast<void*>(&on_audio_volumes));
        if (res) {
            g_exhaust_vol_hook = std::move(*res);
            ok_vol = 1;
        } else {
            MT_WARN("mid_hooks: inline hook exhaust_vol failed");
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
    MT_INFO("mid_hooks: wheel=%d brake=%d rpm=%d turbo=%d dash=%d mix=%d reverb=%d vol=%d ctrl=%d list=%d", ok_wheel,
            ok_brake, ok_rpm, ok_turbo, ok_dash, ok_mix, ok_reverb, ok_vol, ok_ctrl, ok_list);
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
    g_veh_accel_disabled_ms.store(0, std::memory_order_relaxed);
    g_list_menu_open.store(false, std::memory_order_relaxed);
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
    const std::uintptr_t targets[11] = {
        g_wheel_hook ? g_wheel_hook.target_address() : 0u,
        g_brake_hook ? g_brake_hook.target_address() : 0u,
        g_rpm_hook ? g_rpm_hook.target_address() : 0u,
        g_turbo_hook ? g_turbo_hook.target_address() : 0u,
        g_dash_hook ? g_dash_hook.target_address() : 0u,
        g_mix_hook ? g_mix_hook.target_address() : 0u,
        g_exhaust_reverb_hook ? g_exhaust_reverb_hook.target_address() : 0u,
        g_exhaust_vol_hook ? g_exhaust_vol_hook.target_address() : 0u,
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
        g_exhaust_vol_hook.reset();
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

void mid_hooks_set_exhaust_volume_db(float db) {
    const float clamped = (std::isfinite(db) && db > 0.0f) ? std::clamp(db, 0.0f, 8.0f) : 0.0f;
    g_exhaust_vol_db.store(clamped, std::memory_order_relaxed);
}

void mid_hooks_set_wheel_brake(const WheelBrakeCmd& cmd) {
    if ((!cmd.free_roll && cmd.wheel_mask == 0) || cmd.gearbox == 0 || cmd.engine == 0) {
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

}  // namespace mt::plugin
