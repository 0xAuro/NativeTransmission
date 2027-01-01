#include "plugin/vehicle_ecs.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/game_facts.hpp"
#include "plugin/host_log.hpp"
#include "plugin/mid_hooks.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

std::uintptr_t g_base = 0;
std::size_t g_image_size = 0;
PeTextRange g_text{};
bool g_layout_ok = false;
bool g_boost_ok = false;
bool g_probe_ok = false;
bool g_audio_ok = false;
bool g_ctrl_probe_ok = false;
bool g_lights_ok = false;

bool code_ok(std::uint64_t rva, std::size_t len) noexcept {
    return code_rva_in_text(g_base, g_text, rva, len);
}

bool data_ok(std::uint64_t rva, std::size_t len) noexcept {
    return data_rva_readable(g_base, g_image_size, rva, len);
}

bool ptr_ok(std::uintptr_t p) {
    return p >= 0x10000ull && (p >> 47) == 0 && (p & 7) == 0;
}

bool ptr_ok_4(std::uintptr_t p) {
    return p >= 0x10000ull && (p >> 47) == 0 && (p & 3) == 0;
}

template <typename T>
T read_mem(std::uintptr_t addr, std::size_t off = 0) {
    return *reinterpret_cast<const T*>(addr + off);
}

std::uintptr_t call_comp(std::uint64_t rva, std::uint32_t ecs) {
    using CompFn = std::uintptr_t(__fastcall*)(std::uint32_t);
    return reinterpret_cast<CompFn>(g_base + rva)(ecs);
}

bool check_core_layout(const char** failed_at) {
    const unsigned char accessor[] = {0x89, 0xc8, 0x25, 0, 0, 0x3e, 0, 0x3d, 0, 0, 4, 0, 0x75, 0x3a, 0x81, 0xe1};
    const unsigned char channel[] = {0x48, 0x83, 0xec, 0x38, 0x8b, 0x44, 0x24, 0x60,
                                     0x4d, 0x8b, 0x10, 0x4c, 0x8d, 0x44, 0x24, 0x30};
    const unsigned char resolve[] = {0x56, 0x48, 0x83, 0xec, 0x20, 0xe8, 0x76, 0x22, 0x70, 0xff};
    if (!code_ok(game::ecs::kVehicleResolveRva, sizeof(resolve)) || !code_ok(game::ecs::kElectricCheckRva, 13u) ||
        !code_ok(game::ecs::kTransCompRva, sizeof(accessor)) || !code_ok(game::ecs::kEngineCompRva, sizeof(accessor)) ||
        !code_ok(game::ecs::kControlCompRva, sizeof(accessor)) ||
        !code_ok(game::ecs::kPedalWriteRva, sizeof(channel))) {
        *failed_at = "TextBounds";
        return false;
    }
    __try {
        if (std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kVehicleResolveRva), resolve,
                        sizeof(resolve)) != 0) {
            *failed_at = "VehicleResolve";
            return false;
        }
        if (std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kElectricCheckRva), accessor, 13) != 0) {
            *failed_at = "ElectricCheck";
            return false;
        }
        if (std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kTransCompRva), accessor, sizeof(accessor)) !=
            0) {
            *failed_at = "TransComp";
            return false;
        }
        if (std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kEngineCompRva), accessor,
                        sizeof(accessor)) != 0) {
            *failed_at = "EngineComp";
            return false;
        }
        if (std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kControlCompRva), accessor,
                        sizeof(accessor)) != 0) {
            *failed_at = "ControlComp";
            return false;
        }
        if (std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kPedalWriteRva), channel, sizeof(channel)) !=
            0) {
            *failed_at = "PedalWrite";
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *failed_at = "SEH";
        return false;
    }
}

bool check_boost_layout() {
    if (!code_ok(game::ecs::kAudioCompRva, 5u) || !code_ok(game::ecs::kAudioVoiceFindRva, 9u) ||
        !code_ok(0x4538dc0u, 6u) || !data_ok(0x662ef90u, sizeof(std::uintptr_t))) {
        return false;
    }
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kAudioCompRva), "\xe9\x4b\x6d\xd6\xff",
                           5) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kAudioVoiceFindRva),
                           "\x48\x83\xec\x28\xe8\x17\x00\x00\x00", 9) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x4538dc0), "\xb8\x3e\x9f\xcb\x63\xc3", 6) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool check_probe_layout() {
    if (!code_ok(0x23713a7u, 8u) || !code_ok(0x4fe416du, 8u) || !data_ok(game::ecs::kOutsideTempRva, sizeof(float)) ||
        !data_ok(game::ecs::kVoltageRunRva, sizeof(float)) || !data_ok(game::ecs::kVoltageOffRva, sizeof(float))) {
        return false;
    }
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + 0x23713a7), "\xc5\xfa\x11\x05\xa9\x4f\x7d\x08", 8) ==
                   0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x4fe416d), "\xc5\xf9\x6e\x15\xe3\x21\xb6\x05", 8) ==
                   0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool check_audio_layout() {
    if (!code_ok(game::ecs::kAudioCompRva, 5u) || !code_ok(0x7a0c50u, 8u) ||
        !code_ok(game::ecs::kExhaustEventRva, 8u) || !code_ok(0x52b3070u, 8u) || !code_ok(0x544b920u, 9u) ||
        !code_ok(0x4de1380u, 5u) || !code_ok(0x3e1f30u, 8u) || !data_ok(0xabbef40u, sizeof(unsigned))) {
        return false;
    }
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kAudioCompRva), "\xe9\x4b\x6d\xd6\xff",
                           5) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x7a0c50), "\x48\x83\xec\x28\x48\x85\xc9\x75", 8) ==
                   0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kExhaustEventRva),
                           "\x41\x57\x41\x56\x41\x54\x56\x57", 8) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x52b3070), "\x56\x57\x48\x83\xec\x28\xc5\xfa", 8) ==
                   0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x544b920), "\xc5\xf9\x7e\xd0\x25\xff\xff\xff\x7f",
                           9) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x4de1380), "\xe9\x0b\x00\x00\x00", 5) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + 0x3e1f30), "\x8b\x41\x44\x48\x85\xc0\x74\x17", 8) ==
                   0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool check_ctrl_probe_layout() {
    if (!code_ok(game::ecs::kControlGetRva, 12u) || !code_ok(game::ecs::kControlResolveRva, 12u) ||
        !code_ok(game::ecs::kControlInputGetRva, 12u)) {
        return false;
    }
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kControlGetRva),
                           "\x83\xf9\x01\x74\x0b\x85\xc9\x75\x0e\xb1\x01\xe9", 12) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kControlResolveRva),
                           "\x41\x56\x56\x57\x53\x48\x83\xec\x28\x48\x89\xd6", 12) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kControlInputGetRva),
                           "\x66\x45\x85\xc0\x48\x89\xc8\x0f\x95\xc1\x45\x84", 12) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void set_audio_param(unsigned char* init, std::uint32_t name, float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, 4);
    using ParamFn = void(__fastcall*)(void*, std::uint32_t, std::uint32_t);
    reinterpret_cast<ParamFn>(g_base + 0x3e1f30)(init, name, bits);
}

std::uint32_t resolve_ecs_id(std::uint64_t veh_lo, std::uint64_t veh_hi, std::uint32_t* out_model_joaat = nullptr) {
    if (!g_base || (veh_lo == 0 && veh_hi == 0)) return 0;
    alignas(16) std::uint64_t guid[2] = {veh_lo, veh_hi};
    __try {
        using ResolveFn = std::uintptr_t(__fastcall*)(const void*);
        const std::uintptr_t veh = reinterpret_cast<ResolveFn>(g_base + game::ecs::kVehicleResolveRva)(guid);
        if (!ptr_ok(veh)) return 0;
        if (out_model_joaat) {
            const std::uintptr_t mi = read_mem<std::uintptr_t>(veh, 0x20u);
            if (ptr_ok(mi)) {
                *out_model_joaat = read_mem<std::uint32_t>(mi, 0x68u);
            }
        }
        const std::uint32_t ecs = read_mem<std::uint32_t>(veh, 0x9c);
        return ecs;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

float clean_range(float v, float lo, float hi) {
    return (std::isfinite(v) && v >= lo && v <= hi) ? v : std::numeric_limits<float>::quiet_NaN();
}

}  // namespace

bool check_lights_layout() {
    const unsigned char accessor[] = {0x89, 0xc8, 0x25, 0, 0, 0x3e, 0, 0x3d, 0, 0, 4, 0, 0x75, 0x3a, 0x81, 0xe1};
    const unsigned char setter[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
                                    0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0xb8};
    if (!code_ok(game::ecs::kLightsCompRva, sizeof(accessor)) ||
        !code_ok(game::ecs::kLightsSetChannelRva, sizeof(setter))) {
        return false;
    }
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kLightsCompRva), accessor,
                           sizeof(accessor)) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(g_base + game::ecs::kLightsSetChannelRva), setter,
                           sizeof(setter)) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void ecs_init(std::uintptr_t image_base, std::size_t image_size) {
    g_base = image_base;
    g_image_size = image_size;
    g_text = pe_find_text_section(image_base, image_size);
    const char* core_fail = "none";
    g_layout_ok = g_base != 0 && g_text.valid() && check_core_layout(&core_fail);
    g_boost_ok = g_layout_ok && check_boost_layout();
    g_probe_ok = g_layout_ok && check_probe_layout();
    g_audio_ok = g_layout_ok && check_audio_layout();
    g_ctrl_probe_ok = g_base != 0 && g_text.valid() && check_ctrl_probe_layout();
    g_lights_ok = g_layout_ok && check_lights_layout();
    if (!g_layout_ok && g_base != 0) {
        MT_WARN("ecs: core layout mismatch at %s", core_fail);
    }
    MT_INFO("ecs: core=%d boost=%d probe=%d audio=%d ctrl=%d lights=%d", g_layout_ok ? 1 : 0, g_boost_ok ? 1 : 0,
            g_probe_ok ? 1 : 0, g_audio_ok ? 1 : 0, g_ctrl_probe_ok ? 1 : 0, g_lights_ok ? 1 : 0);
}

bool ecs_set_reverse_light_override(std::uint32_t ecs_id, bool on) {
    if (!g_lights_ok || ecs_id == 0u) return false;
    __try {
        const std::uintptr_t comp = call_comp(game::ecs::kLightsCompRva, ecs_id);
        if (!ptr_ok(comp)) return false;
        alignas(16) std::uint8_t scratch[0x68]{};
        const std::uint32_t key = game::ecs::kLightKeyReverse;
        using SetLightFn = void(__fastcall*)(std::uintptr_t, const std::uint32_t*, std::uint8_t, std::uint8_t,
                                             std::uint32_t, std::uint32_t, void*);
        reinterpret_cast<SetLightFn>(g_base + game::ecs::kLightsSetChannelRva)(
            comp, &key, game::ecs::kLightPrioScript, on ? std::uint8_t{1} : std::uint8_t{0}, 0u, 0u, scratch);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ecs_layout_ok() {
    return g_layout_ok;
}

EcsVehicleInfo ecs_inspect_vehicle(std::uint64_t veh_lo, std::uint64_t veh_hi) {
    EcsVehicleInfo out{};
    if (!g_layout_ok) return out;
    std::uint32_t model_joaat = 0;
    const std::uint32_t ecs = resolve_ecs_id(veh_lo, veh_hi, &model_joaat);
    if (ecs == 0) return out;
    __try {
        out.ecs_id = ecs;
        out.model_joaat = model_joaat;
        out.is_electric = call_comp(game::ecs::kElectricCheckRva, ecs) != 0;
        const std::uintptr_t trans = call_comp(game::ecs::kTransCompRva, ecs);
        const std::uintptr_t eng = call_comp(game::ecs::kEngineCompRva, ecs);
        const std::uintptr_t ctrl = call_comp(game::ecs::kControlCompRva, ecs);
        if (ptr_ok(trans)) {
            out.trans_comp = trans;
            out.gearbox = trans + 0x10;
        }
        if (ptr_ok(eng)) {
            out.engine_comp = eng;
            out.engine = read_mem<std::uintptr_t>(eng, 0xf0);
        }
        if (ptr_ok(ctrl)) out.control = ctrl;
        if (g_boost_ok || g_audio_ok) {
            const std::uintptr_t owner = call_comp(game::ecs::kAudioCompRva, ecs);
            if (ptr_ok(owner)) out.audio_owner = owner;
        }
        out.valid = ptr_ok(out.gearbox) && ptr_ok(out.engine) && ptr_ok(out.control);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = {};
    }
    return out;
}

void ecs_write_pedal(std::uintptr_t control, std::uint64_t action, float value, int duration_ms) {
    if (!g_layout_ok || !ptr_ok(control)) return;
    float pair[2] = {std::clamp(value, 0.0f, 1.0f), 0.0f};
    __try {
        using WriteFn = std::int64_t(__fastcall*)(std::uintptr_t, std::uint64_t, const float*, int, int);
        reinterpret_cast<WriteFn>(g_base + game::ecs::kPedalWriteRva)(control, action, pair, 1, duration_ms);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void ecs_set_engine_rpm(std::uintptr_t engine, float rpm) {
    if (!g_layout_ok || !ptr_ok(engine) || !std::isfinite(rpm) || rpm < 0.0f || rpm > 25000.0f) return;
    constexpr float kRpmPerRad = 9.5492966f;
    __try {
        *reinterpret_cast<float*>(engine + 0x34u) = rpm / kRpmPerRad;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

EcsTuneSnapshot ecs_read_tune_snapshot(const EcsVehicleInfo& info) {
    EcsTuneSnapshot out{};
    if (!g_layout_ok || !info.valid || !ptr_ok(info.trans_comp) || !ptr_ok(info.engine_comp) || !ptr_ok(info.engine)) {
        return out;
    }
    __try {
        const std::uint32_t count = read_mem<std::uint32_t>(info.trans_comp, 0x30u);
        const std::uintptr_t arr = read_mem<std::uintptr_t>(info.trans_comp, 0x38u);
        const std::uintptr_t defp = read_mem<std::uintptr_t>(info.engine, 0x10u);
        if (count == 0u || count > 10u || !ptr_ok_4(arr) || !ptr_ok(defp)) return out;
        for (std::uint32_t i = 0; i < count; ++i) {
            out.ratios[i] = read_mem<float>(arr, static_cast<std::size_t>(i) * 4u);
        }
        out.torque = read_mem<float>(defp, 0x20u);
        out.engaged = read_mem<std::int32_t>(info.trans_comp, 0xd4u);
        out.ratio_arr = arr;
        out.defp = defp;
        out.count = count;
        out.valid = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = {};
    }
    return out;
}

bool ecs_write_tune_values(const EcsVehicleInfo& info, const EcsTuneSnapshot& snap, const float* ratios,
                           std::uint32_t count, float target_tq) {
    if (!g_layout_ok || !info.valid || !snap.valid || !ratios || count == 0u || count > snap.count ||
        !std::isfinite(target_tq) || target_tq <= 1.0f || target_tq >= 50000.0f) {
        return false;
    }
    __try {
        for (std::uint32_t i = 0; i < count; ++i) {
            if (!std::isfinite(ratios[i])) continue;
            auto* slot = reinterpret_cast<float*>(snap.ratio_arr + static_cast<std::size_t>(i) * 4u);
            if (std::fabs(*slot - ratios[i]) > 0.005f) {
                *slot = ratios[i];
            }
        }
        auto* def_tq = reinterpret_cast<float*>(snap.defp + 0x20u);
        if (std::fabs(*def_tq - target_tq) > 5.0f) {
            *def_tq = target_tq;
        }
        // Maintain static torque-capacity gates (MIT DriveLab) so crashes, shop visits, or
        // component rebuilds never silently mute the tuned torque output.
        auto* eng_cap = reinterpret_cast<float*>(info.engine + 0x78u);
        if (std::fabs(*eng_cap - target_tq) > 5.0f) {
            *eng_cap = target_tq;
        }
        auto* dyn_cap = reinterpret_cast<float*>(info.engine_comp + 0x170u);
        if (std::fabs(*dyn_cap - target_tq) > 5.0f) {
            *dyn_cap = target_tq;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

DirectEngineProbe ecs_probe_engine(const EcsVehicleInfo& info) {
    DirectEngineProbe out{};
    if (!g_probe_ok || !info.valid) return out;
    __try {
        out.outside_c = clean_range(read_mem<float>(g_base, game::ecs::kOutsideTempRva), -90.0f, 80.0f);
        const std::uintptr_t drive = call_comp(game::ecs::kEngineCompRva, info.ecs_id);
        if (!ptr_ok(drive) || read_mem<std::uintptr_t>(drive, 0xf0) != info.engine) return out;
        const int n = read_mem<int>(drive, 0xec);
        if (n <= 0 || n > 16) return out;
        float load = 0.0f;
        float motor = 0.0f;
        bool combustion = false;
        for (int i = 0; i < n; ++i) {
            const std::uintptr_t eng = info.engine + 0x120 * static_cast<std::size_t>(i);
            motor += read_mem<float>(eng, 0x68);
            load += read_mem<float>(eng, 0x44);
            combustion |= read_mem<std::uint8_t>(eng, 0xed) == 0;
        }
        out.coolant_c = clean_range(motor / static_cast<float>(n), -90.0f, 350.0f);
        out.load_pct = std::clamp(load * 100.0f, 0.0f, 100.0f);
        if (combustion) {
            const bool running = (read_mem<std::uint32_t>(drive, 0x10) & 4u) != 0;
            out.voltage = clean_range(
                read_mem<float>(g_base, running ? game::ecs::kVoltageRunRva : game::ecs::kVoltageOffRva), 1.0f, 60.0f);
        }
        out.valid = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = {};
    }
    return out;
}

TurboProbe ecs_probe_turbo(const EcsVehicleInfo& info) {
    TurboProbe out{};
    if (!g_boost_ok || !info.valid || info.is_electric) return out;
    __try {
        const std::uintptr_t owner = call_comp(game::ecs::kAudioCompRva, info.ecs_id);
        if (!ptr_ok(owner)) return out;
        const std::uintptr_t vtbl = read_mem<std::uintptr_t>(owner, 0);
        if (!ptr_ok(vtbl)) return out;
        const std::uintptr_t getter = read_mem<std::uintptr_t>(vtbl, 0x160);
        if (getter < g_text.start || getter >= g_text.end) return out;
        using GetSetFn = std::uintptr_t(__fastcall*)(std::uintptr_t);
        const std::uintptr_t set = reinterpret_cast<GetSetFn>(getter)(owner);
        if (!ptr_ok(set)) return out;
        using FindFn = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t);
        const std::uintptr_t mod =
            reinterpret_cast<FindFn>(g_base + game::ecs::kAudioVoiceFindRva)(set, game::ecs::kTurboVoiceHash);
        if (!ptr_ok(mod)) return out;
        if (read_mem<std::uintptr_t>(mod, 0x40) != owner) return out;
        // Verify genuine turbo voice vtable (1.0.2.1); rejects placeholder induction slots on NA cars.
        if (read_mem<std::uintptr_t>(mod, 0x00) != g_base + 0x662ef90) return out;
        const float sig = read_mem<float>(mod, 0x68);
        if (std::isfinite(sig) && sig >= -1.0f && sig <= 4.0f) {
            out.fitted = true;
            out.signal = std::clamp(sig, 0.0f, 1.2f);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = {};
    }
    return out;
}

bool ecs_trigger_exhaust_pop(std::uint32_t ecs_id, bool native_lift, float intensity) {
    if (!g_audio_ok || !mid_hooks_exhaust_router_ready() || ecs_id == 0) return false;
    const float clamped_i = std::clamp(intensity, 0.1f, 1.0f);
    __try {
        const std::uintptr_t entity = call_comp(game::ecs::kAudioCompRva, ecs_id);
        if (!ptr_ok(entity)) return false;
        using AudioFn = std::uintptr_t(__fastcall*)(std::uintptr_t);
        const std::uintptr_t audio = reinterpret_cast<AudioFn>(g_base + 0x7a0c50)(entity);
        if (!ptr_ok(audio)) return false;
        const std::uintptr_t engine = read_mem<std::uintptr_t>(audio, 0x68);
        if (!ptr_ok(engine)) return false;
        alignas(16) unsigned char init[0x3b0] = {};
        using InitFn = void(__fastcall*)(void*);
        reinterpret_cast<InitFn>(g_base + 0x52b3070)(init);
        __try {
            // Route strictly to the clean exhaust-only pop pair or native lift rumble clip
            // via the 0x500604c mid-hook so the mechanical drivetrain clunk never plays.
            mid_hooks_arm_exhaust_router(0x7ffffu, native_lift);
            using PlayFn = void(__fastcall*)(std::uintptr_t, std::uint32_t, void*);
            if (native_lift) {
                using AppendFloatFn = bool(__fastcall*)(void*, std::uint32_t, float, bool);
                reinterpret_cast<AppendFloatFn>(g_base + 0x544b920)(init, 0xefcd993du, clamped_i, true);
                reinterpret_cast<PlayFn>(g_base + game::ecs::kExhaustEventRva)(engine, game::ecs::kExhaustLiftHash,
                                                                               init);
            } else {
                set_audio_param(init, 0xb8f9d92fu, 0.25f);
                set_audio_param(init, 0xefcd993du, clamped_i);
                set_audio_param(init, 0xe326fbeau, 0.01f);
                set_audio_param(init, 0x37b8b90du, 1.0f);
                set_audio_param(init, 0xdb13ffbfu, 0.0f);
                set_audio_param(init, 0xda8f8d9bu, 1.0f);
                set_audio_param(init, 0x7c46ececu, 0.0f);
                set_audio_param(init, 0x742323d9u, 1.0f);
                set_audio_param(init, 0xbb304615u, 0.1f);
                *reinterpret_cast<unsigned*>(engine + 0x210) = *reinterpret_cast<unsigned*>(g_base + 0xabbef40) - 1000u;
                reinterpret_cast<PlayFn>(g_base + game::ecs::kExhaustEventRva)(engine, game::ecs::kExhaustPopHash,
                                                                               init);
            }
        } __finally {
            mid_hooks_disarm_exhaust_router();
            reinterpret_cast<InitFn>(g_base + 0x4de1380)(init + 0x37a);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        mid_hooks_disarm_exhaust_router();
        return false;
    }
}

ControlState ecs_query_control_state(std::uint32_t action_hash) {
    if (!g_ctrl_probe_ok || g_base == 0 || action_hash == 0u) return ControlState::Unknown;
    __try {
        using GetCtrlFn = std::uintptr_t(__fastcall*)(std::uint32_t);
        using ResolveFn = void(__fastcall*)(std::uintptr_t, std::uint8_t*, std::uint32_t);
        using GetInpFn = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint8_t, std::uint16_t, std::uint8_t);
        const std::uintptr_t ctrl = reinterpret_cast<GetCtrlFn>(g_base + game::ecs::kControlGetRva)(0u);
        if (!ptr_ok(ctrl)) return ControlState::Unknown;
        std::uint8_t resolved[4]{};
        reinterpret_cast<ResolveFn>(g_base + game::ecs::kControlResolveRva)(ctrl + 0x2c0, resolved, action_hash);
        const std::uint16_t idx =
            static_cast<std::uint16_t>(resolved[0]) | (static_cast<std::uint16_t>(resolved[1]) << 8u);
        const std::uint8_t layer = resolved[2];
        if (idx == 0u || layer == 0u) return ControlState::Unknown;
        const std::uintptr_t table = read_mem<std::uintptr_t>(ctrl, 0x308);
        if (!ptr_ok(table)) return ControlState::Unknown;
        const std::uint8_t gen = read_mem<std::uint8_t>(ctrl, 0x2a45);
        const std::uintptr_t inp =
            reinterpret_cast<GetInpFn>(g_base + game::ecs::kControlInputGetRva)(table, gen, idx, layer);
        if (!ptr_ok(inp)) return ControlState::Disabled;
        const bool bound = (read_mem<std::uint8_t>(inp, 0x158) & 2u) != 0u;
        const bool enabled = read_mem<std::uint8_t>(inp, 0x115) == 1u;
        const bool not_disabled = (read_mem<std::uint8_t>(inp, 0x116) & 1u) == 0u;
        return (bound && enabled && not_disabled) ? ControlState::Enabled : ControlState::Disabled;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return ControlState::Unknown;
    }
}

}  // namespace mt::plugin
