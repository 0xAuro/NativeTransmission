#include "plugin/input_gameinput.hpp"

#include <MinHook.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

#include "core/pad.hpp"
#include "core/pad_router.hpp"
#include "core/shift_input.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

// Official GameInputGamepadState ABI (28 bytes, matching GameInput.h).
struct GameInputGamepadState {
    std::uint32_t buttons;
    float left_trigger;
    float right_trigger;
    float left_thumbstick_x;
    float left_thumbstick_y;
    float right_thumbstick_x;
    float right_thumbstick_y;
};
static_assert(sizeof(GameInputGamepadState) == 28);

// Official GameInputRumbleParams ABI (16 bytes, matching GameInput.h).
struct GameInputRumbleParams {
    float low_frequency;
    float high_frequency;
    float left_trigger;
    float right_trigger;
};
static_assert(sizeof(GameInputRumbleParams) == 16);

constexpr std::uint32_t kGameInputKindKeyboard = 0x00000010u;
constexpr std::uint32_t kGameInputKindGamepad = 0x00040000u;
constexpr HRESULT kGameInputReadingNotFound = static_cast<HRESULT>(0x838A0003u);
constexpr std::size_t kVtblRelease = 2;
constexpr std::size_t kVtblGetCurrentReading = 4;      // IGameInput::GetCurrentReading (0x20)
constexpr std::size_t kVtblGetDevice = 6;              // IGameInputReading::GetDevice (0x30)
constexpr std::size_t kVtblNothingStub = 7;            // IGameInputReading::GetRawReport (0x38)
constexpr std::size_t kVtblDeviceSetRumbleState = 10;  // IGameInputDevice::SetRumbleState (GameInput.h v0)
constexpr std::size_t kVtblGetKeyCount = 14;           // IGameInputReading::GetKeyCount (0x70)
constexpr std::size_t kVtblGetKeyState = 15;           // IGameInputReading::GetKeyState (0x78)
constexpr std::size_t kVtblGetGamepadState = 22;       // IGameInputReading::GetGamepadState (0xB0)
constexpr std::uint64_t kProbeIntervalMs = 250;
constexpr std::uint64_t kLogWaitMs = 5000;
constexpr std::uint64_t kFallbackGiveUpMs = 3000;
constexpr std::uint64_t kIatKbGiveUpMs = 30000;
constexpr std::uint64_t kDeviceQuietMs = 1000;
constexpr float kDeviceClaimTrigger = 0.12f;

using GameInputCreateFn = HRESULT(WINAPI*)(void** out_input);
using ReleaseFn = std::uint32_t(WINAPI*)(void* self);
using GetCurrentReadingFn = HRESULT(WINAPI*)(void* self, std::uint32_t kind, void* device, void** out_reading);
using GetDeviceFn = void(WINAPI*)(void* reading, void** out_device);
using GetKeyCountFn = std::uint32_t(WINAPI*)(void* reading);
using GetKeyStateFn = std::uint32_t(WINAPI*)(void* reading, std::uint32_t count, GameInputKeyEntry* out_state);
using GetGamepadStateFn = bool(WINAPI*)(void* reading, GameInputGamepadState* out_state);
using SetRumbleStateFn = void(WINAPI*)(void* device, const GameInputRumbleParams* params);

GetGamepadStateFn g_original = nullptr;
void* g_target = nullptr;
SetRumbleStateFn g_orig_set_rumble = nullptr;
void* g_set_rumble_target = nullptr;
std::atomic<bool> g_rumble_hooked{false};
std::atomic<bool> g_haptic_active{false};
std::atomic<std::uintptr_t> g_gi_img_base{0};
std::atomic<std::size_t> g_gi_img_size{0};
std::atomic<bool> g_gi_bridge_init{false};
std::atomic<void*> g_gi_bridge_input{nullptr};
AtomicFloat g_game_low, g_game_high, g_game_lt, g_game_rt;
AtomicFloat g_want_low, g_want_high, g_want_lt, g_want_rt;
std::atomic<std::uint64_t> g_last_rumble_ms{0};
thread_local bool g_in_our_rumble = false;
GetKeyCountFn g_orig_key_count = nullptr;
void* g_key_count_target = nullptr;
GetKeyStateFn g_orig_key_state = nullptr;
void* g_key_state_target = nullptr;
std::uint32_t g_w_scan_code = 0x11u;
std::uint32_t g_s_scan_code = 0x1Fu;
bool g_hooked = false;
bool g_kb_hooked = false;
std::atomic<bool> g_stopping{false};
std::atomic<std::uint32_t> g_inflight{0};

PadOwnerTracker g_device_owner;
std::atomic<bool> g_device_switched{false};

struct InflightGuard {
    InflightGuard() noexcept { g_inflight.fetch_add(1u, std::memory_order_acquire); }
    ~InflightGuard() noexcept { g_inflight.fetch_sub(1u, std::memory_order_release); }
    InflightGuard(const InflightGuard&) = delete;
    InflightGuard& operator=(const InflightGuard&) = delete;
};

std::atomic<std::uint32_t> g_watched{0};
std::atomic<std::uint32_t> g_hands_off{0};
std::atomic<std::uint32_t> g_seen_gen{0};
ShiftInput g_shift{ShiftKeys{}};
bool g_pad_shifts = false;

std::atomic<std::uint32_t> g_out{0};
std::atomic_flag g_busy = ATOMIC_FLAG_INIT;

void apply_gi_bindings(const Config& c) {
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
    // Always include button::kUp when pad shifting/clutch is active so ShiftInput can observe
    // D-Pad Up holds for NPC/passenger dialogue priority without ever consuming D-Pad Up itself.
    const std::uint32_t talk_watch = (up | down | clutch) != 0u ? button::kUp : 0u;
    g_watched.store(up | down | clutch | c.hands_off | gauge | mode_switch | talk_watch, std::memory_order_relaxed);
    g_hands_off.store(c.hands_off, std::memory_order_relaxed);
    g_out.store(0, std::memory_order_relaxed);
}

bool iequals_cstr(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) return false;
    while (*a != '\0' && *b != '\0') {
        if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

bool is_executable_host_fn(std::uintptr_t addr, std::uintptr_t image_base, std::size_t image_size) {
    if (addr < 0x10000u || (addr >= image_base && addr < image_base + image_size)) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD prot = mbi.Protect & 0xFFu;
    return prot == PAGE_EXECUTE || prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE ||
           prot == PAGE_EXECUTE_WRITECOPY;
}

void* match_gameinput_descriptor(std::uintptr_t base, std::size_t image_size, const IMAGE_IMPORT_DESCRIPTOR& desc) {
    if (desc.Name == 0 || desc.Name >= image_size) return nullptr;
    const auto* dll_name = reinterpret_cast<const char*>(base + desc.Name);
    if (!iequals_cstr(dll_name, "gameinput.dll")) return nullptr;

    const std::uint32_t ilt_rva = desc.OriginalFirstThunk != 0 ? desc.OriginalFirstThunk : desc.FirstThunk;
    const std::uint32_t iat_rva = desc.FirstThunk;
    if (ilt_rva == 0 || iat_rva == 0 || ilt_rva >= image_size || iat_rva >= image_size) return nullptr;

    const auto* ilt = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + ilt_rva);
    const auto* iat = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + iat_rva);
    for (std::size_t i = 0; ilt_rva + (i + 1) * sizeof(IMAGE_THUNK_DATA64) <= image_size &&
                            iat_rva + (i + 1) * sizeof(IMAGE_THUNK_DATA64) <= image_size;
         ++i) {
        const std::uint64_t entry = ilt[i].u1.Ordinal;
        if (entry == 0) break;
        bool match = false;
        if (IMAGE_SNAP_BY_ORDINAL64(entry)) {
            match = IMAGE_ORDINAL64(entry) == 1;
        } else if (entry + sizeof(WORD) + 1 < image_size) {
            const auto* ibn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + entry);
            match = std::strcmp(ibn->Name, "GameInputCreate") == 0;
        }
        const auto fn_addr = static_cast<std::uintptr_t>(iat[i].u1.Function);
        if (match && is_executable_host_fn(fn_addr, base, image_size)) {
            return reinterpret_cast<void*>(fn_addr);
        }
    }
    return nullptr;
}

bool plausible_import_descriptor(std::size_t image_size, const IMAGE_IMPORT_DESCRIPTOR& desc) {
    if (desc.Name == 0 || desc.Name >= image_size || desc.FirstThunk == 0 || desc.FirstThunk >= image_size) {
        return false;
    }
    return desc.OriginalFirstThunk == 0 || desc.OriginalFirstThunk < image_size;
}

// Walks the loaded game image's PE import table to find the resolved IAT entry for
// gameinput.dll ordinal #1 (or "GameInputCreate"). If the host repointed DataDirectory[IMPORT]
// to the empty terminator so LoadLibraryExW skips console DLL resolution, walks backwards
// through the intact import descriptors preceding that terminator (RVA-free, same strategy
// as VISE v1.0.0's game_input_pad). SEH-guarded with no C++ unwinders.
void* find_gameinput_create_in_iat(std::uintptr_t base, std::size_t image_size) {
    if (base == 0 || image_size < sizeof(IMAGE_DOS_HEADER)) return nullptr;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
        if (dos->e_lfanew <= 0 || static_cast<std::size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > image_size) {
            return nullptr;
        }
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<std::size_t>(dos->e_lfanew));
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            return nullptr;
        }
        const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        const std::size_t dir_off = dir.VirtualAddress;
        if (dir_off == 0 || dir_off + sizeof(IMAGE_IMPORT_DESCRIPTOR) > image_size) return nullptr;

        constexpr std::size_t kMaxImportDescs = 1024;
        const auto* head = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir_off);
        if (head->Name != 0) {
            for (std::size_t i = 0; i < kMaxImportDescs; ++i) {
                const std::size_t off = dir_off + i * sizeof(IMAGE_IMPORT_DESCRIPTOR);
                if (off + sizeof(IMAGE_IMPORT_DESCRIPTOR) > image_size) break;
                const auto& desc = *reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + off);
                if (!plausible_import_descriptor(image_size, desc)) break;
                if (void* fn = match_gameinput_descriptor(base, image_size, desc)) return fn;
            }
            return nullptr;
        }
        for (std::size_t i = 1; i <= kMaxImportDescs; ++i) {
            const std::size_t step = i * sizeof(IMAGE_IMPORT_DESCRIPTOR);
            if (step > dir_off) break;
            const std::size_t off = dir_off - step;
            const auto& desc = *reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + off);
            if (!plausible_import_descriptor(image_size, desc)) break;
            if (void* fn = match_gameinput_descriptor(base, image_size, desc)) return fn;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    return nullptr;
}

GameInputCreateFn resolve_gameinput_create(std::uintptr_t base, std::size_t size, const char** out_origin = nullptr) {
    // Always check the game image's own IAT FIRST. Host runtimes patch the game's
    // gameinput.dll#1 IAT entry to their HLE GameInputCreate; checking GetModuleHandleW
    // first can accidentally hook Windows' System32\gameinput.dll (loaded by SDL3,
    // Steam overlay, or Xbox Game Bar on Windows 11) which the game never calls!
    if (auto* fn = reinterpret_cast<GameInputCreateFn>(find_gameinput_create_in_iat(base, size))) {
        if (out_origin != nullptr) *out_origin = "game IAT";
        return fn;
    }
    if (HMODULE mod = GetModuleHandleW(L"gameinput.dll"); mod != nullptr) {
        wchar_t path_w[MAX_PATH * 2]{};
        const DWORD path_len = GetModuleFileNameW(mod, path_w, static_cast<DWORD>(std::size(path_w)));
        std::string path_utf8;
        if (path_len > 0) {
            const int n =
                WideCharToMultiByte(CP_UTF8, 0, path_w, static_cast<int>(path_len), nullptr, 0, nullptr, nullptr);
            if (n > 0) {
                path_utf8.resize(static_cast<std::size_t>(n));
                WideCharToMultiByte(CP_UTF8, 0, path_w, static_cast<int>(path_len), path_utf8.data(), n, nullptr,
                                    nullptr);
            }
        }
        const bool sdl3_loaded = GetModuleHandleW(L"SDL3.dll") != nullptr;
        if (should_skip_non_iat_gameinput(path_utf8, sdl3_loaded)) {
            static bool logged_skip = false;
            if (!logged_skip) {
                logged_skip = true;
                MT_INFO("input: ignoring system gameinput.dll (not in game IAT, SDL3.dll present); trying SDL3");
            }
            return nullptr;
        }
        if (auto* fn = reinterpret_cast<GameInputCreateFn>(GetProcAddress(mod, "GameInputCreate"))) {
            if (out_origin != nullptr) *out_origin = "gameinput.dll";
            return fn;
        }
        if (auto* fn = reinterpret_cast<GameInputCreateFn>(GetProcAddress(mod, MAKEINTRESOURCEA(1)))) {
            if (out_origin != nullptr) *out_origin = "gameinput.dll#1";
            return fn;
        }
    }
    return nullptr;
}

struct GameInputReadingTargets {
    void* gamepad_state = nullptr;
    void* key_count = nullptr;
    void* key_state = nullptr;
};

// Queries IGameInput::GetCurrentReading for gamepad and keyboard readings and extracts
// GetGamepadState (slot 22) plus GetKeyCount / GetKeyState (slots 14 / 15) from the COM vtable.
InstallResult resolve_reading_targets(GameInputCreateFn create_fn, GameInputReadingTargets& out_targets) {
    out_targets = {};
    __try {
        void* input = nullptr;
        const HRESULT hr = create_fn(&input);
        if (FAILED(hr) || input == nullptr) return InstallResult::Failed;

        auto** input_vtbl = *reinterpret_cast<void***>(input);
        if (input_vtbl == nullptr || input_vtbl[kVtblGetCurrentReading] == nullptr) {
            if (input_vtbl != nullptr && input_vtbl[kVtblRelease] != nullptr) {
                reinterpret_cast<ReleaseFn>(input_vtbl[kVtblRelease])(input);
            }
            return InstallResult::Failed;
        }
        auto get_reading = reinterpret_cast<GetCurrentReadingFn>(input_vtbl[kVtblGetCurrentReading]);
        void* pad_reading = nullptr;
        const HRESULT pad_hr = get_reading(input, kGameInputKindGamepad, nullptr, &pad_reading);
        void* kb_reading = nullptr;
        (void)get_reading(input, kGameInputKindKeyboard, nullptr, &kb_reading);
        if (input_vtbl[kVtblRelease] != nullptr) {
            reinterpret_cast<ReleaseFn>(input_vtbl[kVtblRelease])(input);
        }
        auto release_reading = [](void* r) {
            if (r == nullptr) return;
            auto** vt = *reinterpret_cast<void***>(r);
            if (vt != nullptr && vt[kVtblRelease] != nullptr) {
                reinterpret_cast<ReleaseFn>(vt[kVtblRelease])(r);
            }
        };
        if (pad_hr == kGameInputReadingNotFound || pad_reading == nullptr) {
            release_reading(kb_reading);
            return InstallResult::NotYet;
        }
        if (FAILED(pad_hr)) {
            release_reading(kb_reading);
            return InstallResult::Failed;
        }
        auto** pad_vtbl = *reinterpret_cast<void***>(pad_reading);
        out_targets.gamepad_state = (pad_vtbl != nullptr) ? pad_vtbl[kVtblGetGamepadState] : nullptr;
        auto** key_vtbl = (kb_reading != nullptr) ? *reinterpret_cast<void***>(kb_reading) : pad_vtbl;
        if (key_vtbl != nullptr) {
            void* kc = key_vtbl[kVtblGetKeyCount];
            void* ks = key_vtbl[kVtblGetKeyState];
            void* stub = key_vtbl[kVtblNothingStub];
            if (kc != nullptr && ks != nullptr && kc != ks && kc != stub && ks != stub) {
                out_targets.key_count = kc;
                out_targets.key_state = ks;
            }
        }
        release_reading(kb_reading);
        release_reading(pad_reading);
        if (out_targets.gamepad_state == nullptr) return InstallResult::Failed;
        return InstallResult::Installed;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return InstallResult::Failed;
    }
}

// Resolves only IGameInputReading::GetKeyCount (slot 14) and GetKeyState (slot 15) for
// EnginePad-primary sessions so non-Kerosene raw-keyboard pedals also get W/S routing
// without touching GetGamepadState.
InstallResult resolve_keyboard_targets(GameInputCreateFn create_fn, void*& out_key_count, void*& out_key_state) {
    out_key_count = nullptr;
    out_key_state = nullptr;
    __try {
        void* input = nullptr;
        const HRESULT hr = create_fn(&input);
        if (FAILED(hr) || input == nullptr) return InstallResult::Failed;

        auto** input_vtbl = *reinterpret_cast<void***>(input);
        if (input_vtbl == nullptr || input_vtbl[kVtblGetCurrentReading] == nullptr) {
            if (input_vtbl != nullptr && input_vtbl[kVtblRelease] != nullptr) {
                reinterpret_cast<ReleaseFn>(input_vtbl[kVtblRelease])(input);
            }
            return InstallResult::Failed;
        }
        auto get_reading = reinterpret_cast<GetCurrentReadingFn>(input_vtbl[kVtblGetCurrentReading]);
        void* kb_reading = nullptr;
        const HRESULT kb_hr = get_reading(input, kGameInputKindKeyboard, nullptr, &kb_reading);
        void* pad_reading = nullptr;
        HRESULT pad_hr = kGameInputReadingNotFound;
        if (kb_reading == nullptr) {
            pad_hr = get_reading(input, kGameInputKindGamepad, nullptr, &pad_reading);
        }
        if (input_vtbl[kVtblRelease] != nullptr) {
            reinterpret_cast<ReleaseFn>(input_vtbl[kVtblRelease])(input);
        }
        auto release_reading = [](void* r) {
            if (r == nullptr) return;
            auto** vt = *reinterpret_cast<void***>(r);
            if (vt != nullptr && vt[kVtblRelease] != nullptr) {
                reinterpret_cast<ReleaseFn>(vt[kVtblRelease])(r);
            }
        };
        void* reading = kb_reading != nullptr ? kb_reading : pad_reading;
        if (reading == nullptr) {
            if (kb_hr == kGameInputReadingNotFound || pad_hr == kGameInputReadingNotFound) {
                return InstallResult::NotYet;
            }
            return InstallResult::Failed;
        }
        auto** key_vtbl = *reinterpret_cast<void***>(reading);
        if (key_vtbl != nullptr) {
            void* kc = key_vtbl[kVtblGetKeyCount];
            void* ks = key_vtbl[kVtblGetKeyState];
            void* stub = key_vtbl[kVtblNothingStub];
            if (kc != nullptr && ks != nullptr && kc != ks && kc != stub && ks != stub) {
                out_key_count = kc;
                out_key_state = ks;
            }
        }
        release_reading(kb_reading);
        release_reading(pad_reading);
        return (out_key_count != nullptr && out_key_state != nullptr) ? InstallResult::Installed
                                                                      : InstallResult::Failed;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return InstallResult::Failed;
    }
}

void init_wasd_scancodes() {
    const std::uint32_t mapped_w = MapVirtualKeyW('W', MAPVK_VK_TO_VSC_EX);
    const std::uint32_t mapped_s = MapVirtualKeyW('S', MAPVK_VK_TO_VSC_EX);
    g_w_scan_code = mapped_w != 0u ? mapped_w : 0x11u;
    g_s_scan_code = mapped_s != 0u ? mapped_s : 0x1Fu;
}

void drain_inflight() {
    const std::uint64_t deadline = GetTickCount64() + 500u;
    while (g_inflight.load(std::memory_order_acquire) != 0u && GetTickCount64() < deadline) {
        Sleep(1);
    }
}

KbKeyRoute build_kb_key_route(const SharedState& s, std::uint64_t now) {
    KbKeyRoute r{};
    if (!s.input_ready.load(std::memory_order_relaxed)) return r;
    if (s.pause_menu_open.load(std::memory_order_relaxed) || s.is_paused(now)) return r;
    const bool controlled = s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto;
    if (!controlled || !s.uses_reverse_gear()) return r;
    if (s.vehicle() != InVehicle::Yes || !s.is_driver.load(std::memory_order_relaxed)) return r;
    if (s.in_service_menu.load(std::memory_order_relaxed) || s.in_shop_or_cutscene.load(std::memory_order_relaxed)) {
        return r;
    }
    if (!s.driving(now) && !s.probe_fresh(now)) return r;
    r.active = true;
    r.in_reverse = s.in_reverse.load(std::memory_order_relaxed);
    r.parked = s.parked.load(std::memory_order_relaxed);
    r.burnout_active = s.burnout_active.load(std::memory_order_relaxed);
    r.road_speed_ms = s.road_speed.load();
    r.forward_speed_ms = s.signed_forward_speed();
    r.stop_thresh_ms = s.brake_hold_active.load(std::memory_order_relaxed) ? 1.5f : kKbStopThreshMs;
    r.w_scan_code = g_w_scan_code;
    r.s_scan_code = g_s_scan_code;
    return r;
}

std::uint32_t WINAPI key_count_detour(void* reading) {
    InflightGuard guard;
    const std::uint32_t raw_n = g_orig_key_count(reading);
    if (g_stopping.load(std::memory_order_acquire) || raw_n == 0u || g_orig_key_state == nullptr) return raw_n;
    const KbKeyRoute route = build_kb_key_route(shared(), now_ms());
    if (!route.active) return raw_n;
    constexpr std::uint32_t kMaxStackKeys = 64u;
    GameInputKeyEntry tmp[kMaxStackKeys]{};
    const std::uint32_t ask = std::min(raw_n, kMaxStackKeys);
    const std::uint32_t got = g_orig_key_state(reading, ask, tmp);
    if (got == 0u) return raw_n;
    const std::size_t kept = transform_gameinput_keys(tmp, got, route);
    return static_cast<std::uint32_t>(kept) + (raw_n > got ? (raw_n - got) : 0u);
}

std::uint32_t WINAPI key_state_detour(void* reading, std::uint32_t count, GameInputKeyEntry* out) {
    InflightGuard guard;
    const std::uint32_t got = g_orig_key_state(reading, count, out);
    if (g_stopping.load(std::memory_order_acquire) || got == 0u || out == nullptr) return got;
    const KbKeyRoute route = build_kb_key_route(shared(), now_ms());
    if (!route.active) return got;
    return static_cast<std::uint32_t>(transform_gameinput_keys(out, got, route));
}

bool install_key_hooks(void* key_count_fn, void* key_state_fn) {
    if (g_kb_hooked) return true;
    if (key_count_fn == nullptr || key_state_fn == nullptr) return false;
    init_wasd_scancodes();
    if (MH_CreateHook(key_count_fn, reinterpret_cast<void*>(&key_count_detour),
                      reinterpret_cast<void**>(&g_orig_key_count)) == MH_OK &&
        MH_CreateHook(key_state_fn, reinterpret_cast<void*>(&key_state_detour),
                      reinterpret_cast<void**>(&g_orig_key_state)) == MH_OK &&
        MH_EnableHook(key_count_fn) == MH_OK && MH_EnableHook(key_state_fn) == MH_OK) {
        g_key_count_target = key_count_fn;
        g_key_state_target = key_state_fn;
        g_kb_hooked = true;
        return true;
    }
    MH_DisableHook(key_count_fn);
    MH_DisableHook(key_state_fn);
    MH_RemoveHook(key_count_fn);
    MH_RemoveHook(key_state_fn);
    g_orig_key_count = nullptr;
    g_orig_key_state = nullptr;
    return false;
}

void WINAPI set_rumble_detour(void* dev, const GameInputRumbleParams* params) {
    InflightGuard guard;
    if (g_orig_set_rumble == nullptr) return;
    if (g_stopping.load(std::memory_order_acquire) || g_in_our_rumble || params == nullptr) {
        g_orig_set_rumble(dev, params);
        return;
    }
    g_game_low.store(std::clamp(params->low_frequency, 0.0f, 1.0f));
    g_game_high.store(std::clamp(params->high_frequency, 0.0f, 1.0f));
    g_game_lt.store(std::clamp(params->left_trigger, 0.0f, 1.0f));
    g_game_rt.store(std::clamp(params->right_trigger, 0.0f, 1.0f));
    if (g_haptic_active.load(std::memory_order_relaxed)) {
        GameInputRumbleParams merged = *params;
        merged.low_frequency = std::max(merged.low_frequency, g_want_low.load());
        merged.high_frequency = std::max(merged.high_frequency, g_want_high.load());
        merged.left_trigger = std::max(merged.left_trigger, g_want_lt.load());
        merged.right_trigger = std::max(merged.right_trigger, g_want_rt.load());
        g_orig_set_rumble(dev, &merged);
        return;
    }
    g_orig_set_rumble(dev, params);
}

void apply_gi_trigger_haptics(void* reading, const SharedState& s, std::uint64_t now, float raw_lt_f,
                              float raw_rt_f) noexcept {
    if (reading == nullptr) return;
    const bool base_allow = !s.pause_menu_open.load(std::memory_order_relaxed) && !s.is_paused(now) &&
                            !s.in_service_menu.load(std::memory_order_relaxed) &&
                            s.is_driver.load(std::memory_order_relaxed) && game_input_focus_allowed();
    const bool trig_allow = base_allow && s.live_trigger_grip_feedback.load(std::memory_order_relaxed) != 0u;
    const bool grip_allow = base_allow && s.live_rev_limiter_vibration.load(std::memory_order_relaxed) != 0u;
    const float hl = (trig_allow && raw_lt_f > 0.1f) ? std::clamp(s.haptic_left_trigger.load(), 0.0f, 0.6f) : 0.0f;
    const float hr_cap = grip_allow ? 1.0f : 0.6f;
    const float hr = ((trig_allow || grip_allow) && raw_rt_f > 0.1f)
                         ? std::clamp(s.haptic_right_trigger.load(), 0.0f, hr_cap)
                         : 0.0f;
    const float rlo = (grip_allow && raw_rt_f > 0.1f) ? std::clamp(s.haptic_rumble_low.load(), 0.0f, 1.0f) : 0.0f;
    const float rhi = (grip_allow && raw_rt_f > 0.1f) ? std::clamp(s.haptic_rumble_high.load(), 0.0f, 1.0f) : 0.0f;
    const bool want_now = hl > 0.001f || hr > 0.001f || rlo > 0.001f || rhi > 0.001f;
    const bool was_active = g_haptic_active.load(std::memory_order_relaxed);
    if (!want_now && !was_active) return;

    const std::uint64_t last = g_last_rumble_ms.load(std::memory_order_relaxed);
    if (want_now && was_active && now >= last && (now - last) < 20u) return;

    __try {
        auto** vtbl = *reinterpret_cast<void***>(reading);
        if (vtbl == nullptr || vtbl[kVtblGetDevice] == nullptr) return;
        void* dev = nullptr;
        reinterpret_cast<GetDeviceFn>(vtbl[kVtblGetDevice])(reading, &dev);
        if (dev == nullptr) return;
        auto** dev_vtbl = *reinterpret_cast<void***>(dev);
        if (dev_vtbl != nullptr && dev_vtbl[kVtblDeviceSetRumbleState] != nullptr) {
            if (!g_rumble_hooked.load(std::memory_order_acquire)) {
                void* slot_fn = dev_vtbl[kVtblDeviceSetRumbleState];
                if (MH_CreateHook(slot_fn, reinterpret_cast<void*>(&set_rumble_detour),
                                  reinterpret_cast<void**>(&g_orig_set_rumble)) == MH_OK &&
                    MH_EnableHook(slot_fn) == MH_OK) {
                    g_set_rumble_target = slot_fn;
                    g_rumble_hooked.store(true, std::memory_order_release);
                }
            }
            SetRumbleStateFn fn = g_orig_set_rumble != nullptr
                                      ? g_orig_set_rumble
                                      : reinterpret_cast<SetRumbleStateFn>(dev_vtbl[kVtblDeviceSetRumbleState]);
            g_want_low.store(rlo);
            g_want_high.store(rhi);
            g_want_lt.store(hl);
            g_want_rt.store(hr);
            g_haptic_active.store(want_now, std::memory_order_relaxed);
            g_last_rumble_ms.store(now, std::memory_order_relaxed);
            GameInputRumbleParams p{};
            p.low_frequency = want_now ? std::max(g_game_low.load(), rlo) : g_game_low.load();
            p.high_frequency = want_now ? std::max(g_game_high.load(), rhi) : g_game_high.load();
            p.left_trigger = want_now ? std::max(g_game_lt.load(), hl) : g_game_lt.load();
            p.right_trigger = want_now ? std::max(g_game_rt.load(), hr) : g_game_rt.load();
            g_in_our_rumble = true;
            fn(dev, &p);
            g_in_our_rumble = false;
            static std::atomic<bool> logged_first_gi{false};
            if (want_now && !logged_first_gi.exchange(true, std::memory_order_relaxed)) {
                MT_INFO("haptics: GameInput rumble sent (lo=%.2f hi=%.2f lt=%.2f rt=%.2f)",
                        static_cast<double>(p.low_frequency), static_cast<double>(p.high_frequency),
                        static_cast<double>(p.left_trigger), static_cast<double>(p.right_trigger));
            }
            static std::atomic<bool> logged_first_redline{false};
            if (rhi > 0.30f && !logged_first_redline.exchange(true, std::memory_order_relaxed)) {
                MT_INFO("haptics: GameInput redline sent (lo=%.2f hi=%.2f rt=%.2f hooked=%d)",
                        static_cast<double>(p.low_frequency), static_cast<double>(p.high_frequency),
                        static_cast<double>(p.right_trigger), g_rumble_hooked.load(std::memory_order_relaxed) ? 1 : 0);
            }
        }
        if (dev_vtbl != nullptr && dev_vtbl[kVtblRelease] != nullptr) {
            reinterpret_cast<ReleaseFn>(dev_vtbl[kVtblRelease])(dev);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_in_our_rumble = false;
    }
}

void* reading_device_key(void* reading) {
    if (reading == nullptr) return nullptr;
    __try {
        auto** vtbl = *reinterpret_cast<void***>(reading);
        if (vtbl == nullptr || vtbl[kVtblGetDevice] == nullptr) return nullptr;
        void* dev = nullptr;
        reinterpret_cast<GetDeviceFn>(vtbl[kVtblGetDevice])(reading, &dev);
        if (dev != nullptr) {
            auto** dev_vtbl = *reinterpret_cast<void***>(dev);
            if (dev_vtbl != nullptr && dev_vtbl[kVtblRelease] != nullptr) {
                reinterpret_cast<ReleaseFn>(dev_vtbl[kVtblRelease])(dev);
            }
        }
        return dev;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool is_player_device(void* dev, std::uint64_t now, bool active) {
    // Shift by +1 so nullptr remains a valid distinct GameInput device key.
    const std::uintptr_t id = reinterpret_cast<std::uintptr_t>(dev) + 1u;
    const PadClaimStatus status = g_device_owner.claim(id, now, active, kDeviceQuietMs);
    if (status == PadClaimStatus::Rejected) return false;
    if (status == PadClaimStatus::Switched) {
        g_out.store(0, std::memory_order_relaxed);
        shared().lt.store(0.0f);
        shared().rt.store(0.0f);
        shared().set_pad_clutch(false);
        g_device_switched.store(true, std::memory_order_release);
    }
    return true;
}

bool WINAPI gamepad_state_detour(void* reading, GameInputGamepadState* out) {
    InflightGuard guard;
    const bool ok = g_original(reading, out);
    if (g_stopping.load(std::memory_order_acquire) || !ok || out == nullptr) return ok;

    const std::uint64_t now = now_ms();
    SharedState& s = shared();

    const float raw_lt_f = normalize_unit_trigger(out->left_trigger);
    const float raw_rt_f = normalize_unit_trigger(out->right_trigger);
    const bool pad_active = out->buttons != 0u || raw_lt_f > kDeviceClaimTrigger || raw_rt_f > kDeviceClaimTrigger ||
                            std::fabs(out->left_thumbstick_x) > 0.35f || std::fabs(out->left_thumbstick_y) > 0.35f;
    if (!is_player_device(reading_device_key(reading), now, pad_active)) {
        return true;
    }

    // Always publish raw navigation state and trigger pull so releasing RT/LT while paused
    // never leaves stuck throttle/brake on unpause.
    s.lt.store(raw_lt_f);
    s.rt.store(raw_rt_f);
    if (std::isfinite(out->left_thumbstick_x)) {
        s.steer_x.store(std::clamp(out->left_thumbstick_x, -1.0f, 1.0f));
    }
    s.gi_pause_mask.store(gameinput_to_pause_mask(out->buttons, out->left_thumbstick_x, out->left_thumbstick_y),
                          std::memory_order_relaxed);
    s.gi_pause_seen_ms.store(now, std::memory_order_relaxed);
    if (s.pause_menu_open.load(std::memory_order_relaxed)) {
        return true;
    }

    const std::uint32_t gen = s.config_gen.load(std::memory_order_acquire);
    if (gen != g_seen_gen.load(std::memory_order_relaxed)) {
        if (!g_busy.test_and_set(std::memory_order_acquire)) {
            apply_gi_bindings(config());
            g_seen_gen.store(gen, std::memory_order_relaxed);
            g_busy.clear(std::memory_order_release);
        }
    }
    const std::uint32_t watched = g_watched.load(std::memory_order_relaxed);
    const std::uint32_t hands_off_mask = g_hands_off.load(std::memory_order_relaxed);
    const std::uint32_t raw_pad = gameinput_to_pad_buttons(out->buttons);
    const std::uint32_t raw_watched = raw_pad & watched;
    s.user_handbrake.store((raw_pad & button::kA) != 0, std::memory_order_relaxed);

    std::uint32_t out_pad = raw_watched;
    if (watched != 0) {
        if (!g_busy.test_and_set(std::memory_order_acquire)) {
            if (g_device_switched.exchange(false, std::memory_order_acquire)) {
                g_shift.reset();
            }
            const PadShiftDispatch dispatch = build_pad_shift_dispatch(s, now);
            const ShiftOutput o = g_shift.update(raw_watched, now, dispatch.ctx);
            apply_pad_shift_output(s, o, dispatch.in_plane, g_pad_shifts, raw_watched, hands_off_mask, now,
                                   game_input_focus_allowed());
            out_pad = o.buttons;
            g_out.store(out_pad, std::memory_order_relaxed);
            g_busy.clear(std::memory_order_release);
        } else {
            out_pad = g_out.load(std::memory_order_relaxed);
        }
        const std::uint32_t watched_gi = pad_to_gameinput_buttons(watched);
        out->buttons = (out->buttons & ~watched_gi) | pad_to_gameinput_buttons(out_pad & watched);
    }

    if ((watched & button::kA) == 0) {
        const bool hands_off_held = hands_off_mask != 0 && (raw_pad & hands_off_mask) != 0;
        if (should_hold_parked_handbrake(s, now, hands_off_held)) {
            out->buttons |= gameinput_button::kA;
        }
    }

    const auto raw_lt = static_cast<std::int16_t>(raw_lt_f * 32767.0f + 0.5f);
    const auto raw_rt = static_cast<std::int16_t>(raw_rt_f * 32767.0f + 0.5f);
    const PadTriggerResult tr = route_pad_triggers(s, now, raw_lt, raw_rt);
    if (tr.remapped) {
        out->left_trigger = tr.kb_yield ? 0.0f : static_cast<float>(tr.lt) / 32767.0f;
        out->right_trigger = tr.kb_yield ? 0.0f : static_cast<float>(tr.rt) / 32767.0f;
        if (s.drift_assist_active.load(std::memory_order_relaxed) && std::isfinite(out->left_thumbstick_x)) {
            const float ss = std::clamp(s.drift_steer_scale.load(), 0.25f, 1.0f);
            if (ss < 0.995f) out->left_thumbstick_x *= ss;
        }
    } else {
        out->right_trigger = apply_plane_throttle_floor(s, now, out->right_trigger);
    }
    apply_gi_trigger_haptics(reading, s, now, raw_lt_f, raw_rt_f);

    return true;
}

}  // namespace

InstallResult GameInputInputSource::install() {
    if (g_hooked) return InstallResult::Installed;

    const std::uint64_t now = now_ms();
    if (!create_resolved_) {
        create_resolved_ = true;
        cached_create_fn_ =
            reinterpret_cast<void*>(resolve_gameinput_create(image_base_, image_size_, &create_origin_));
    }
    const auto create_fn = reinterpret_cast<GameInputCreateFn>(cached_create_fn_);
    if (create_fn == nullptr) {
        MT_INFO("input: gameinput.dll not found in process or game IAT; trying next input source");
        return InstallResult::Failed;
    }

    if (next_probe_ms_ != 0 && now < next_probe_ms_) {
        return InstallResult::NotYet;
    }
    next_probe_ms_ = now + kProbeIntervalMs;

    GameInputReadingTargets targets{};
    const InstallResult probe = resolve_reading_targets(create_fn, targets);
    if (probe == InstallResult::NotYet) {
        if (first_wait_ms_ == 0) first_wait_ms_ = now;
        const std::uint64_t waited = now >= first_wait_ms_ ? (now - first_wait_ms_) : 0;
        const bool from_iat = std::strcmp(create_origin_, "game IAT") == 0;
        if (!from_iat && waited >= kFallbackGiveUpMs) {
            MT_INFO("input: no GameInput gamepad reading after %llums (non-IAT); trying next input source",
                    static_cast<unsigned long long>(waited));
            return InstallResult::Failed;
        }
        if (from_iat && GetModuleHandleW(L"SDL3.dll") != nullptr && waited >= kFallbackGiveUpMs) {
            MT_INFO("input: no GameInput gamepad reading after %llums with SDL3.dll loaded; trying next input source",
                    static_cast<unsigned long long>(waited));
            return InstallResult::Failed;
        }
        if (!logged_wait_ && waited >= kLogWaitMs) {
            logged_wait_ = true;
            MT_INFO("input: waiting for first GameInput reading (plug in or press a button on your controller)");
        }
        return InstallResult::NotYet;
    }
    if (probe != InstallResult::Installed || targets.gamepad_state == nullptr) {
        MT_WARN("input: could not resolve IGameInputReading::GetGamepadState; trying next input source");
        return InstallResult::Failed;
    }

    g_stopping.store(false, std::memory_order_release);
    g_device_owner.reset();
    g_device_switched.store(false, std::memory_order_relaxed);
    init_wasd_scancodes();
    apply_gi_bindings(config());
    g_seen_gen.store(shared().config_gen.load(std::memory_order_acquire), std::memory_order_relaxed);

    pin_self_module();
    MH_STATUS st = MH_Initialize();
    if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) {
        MT_WARN("input: MinHook init failed (%s)", MH_StatusToString(st));
        return InstallResult::Failed;
    }
    g_target = targets.gamepad_state;
    if ((st = MH_CreateHook(g_target, reinterpret_cast<void*>(&gamepad_state_detour),
                            reinterpret_cast<void**>(&g_original))) != MH_OK) {
        MT_WARN("input: GameInput hook not created (%s)", MH_StatusToString(st));
        g_target = nullptr;
        return InstallResult::Failed;
    }
    if ((st = MH_EnableHook(g_target)) != MH_OK) {
        MT_WARN("input: GameInput hook not enabled (%s)", MH_StatusToString(st));
        MH_RemoveHook(g_target);
        g_target = nullptr;
        return InstallResult::Failed;
    }
    const bool kb_hooked = install_key_hooks(targets.key_count, targets.key_state);
    g_hooked = true;
    shared().direct_rumble_backend.store(true, std::memory_order_relaxed);
    MT_INFO("input: GameInput resolved via %s (keyboard pedal hook=%d)", create_origin_, kb_hooked ? 1 : 0);
    return InstallResult::Installed;
}

InstallResult GameInputInputSource::install_keyboard_only() {
    if (g_kb_hooked) return InstallResult::Installed;

    const std::uint64_t now = now_ms();
    if (!create_resolved_) {
        create_resolved_ = true;
        cached_create_fn_ =
            reinterpret_cast<void*>(resolve_gameinput_create(image_base_, image_size_, &create_origin_));
    }
    const auto create_fn = reinterpret_cast<GameInputCreateFn>(cached_create_fn_);
    if (create_fn == nullptr) return InstallResult::Failed;

    if (kb_next_probe_ms_ != 0 && now < kb_next_probe_ms_) {
        return InstallResult::NotYet;
    }
    kb_next_probe_ms_ = now + kProbeIntervalMs;

    void* kc = nullptr;
    void* ks = nullptr;
    const InstallResult probe = resolve_keyboard_targets(create_fn, kc, ks);
    if (probe == InstallResult::NotYet) {
        if (kb_first_wait_ms_ == 0) kb_first_wait_ms_ = now;
        const std::uint64_t waited = now >= kb_first_wait_ms_ ? (now - kb_first_wait_ms_) : 0;
        const bool from_iat = std::strcmp(create_origin_, "game IAT") == 0;
        if ((!from_iat && waited >= kFallbackGiveUpMs) || waited >= kIatKbGiveUpMs) return InstallResult::Failed;
        return InstallResult::NotYet;
    }
    if (probe != InstallResult::Installed) return InstallResult::Failed;

    pin_self_module();
    g_stopping.store(false, std::memory_order_release);
    MH_STATUS st = MH_Initialize();
    if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) {
        MT_WARN("input: MinHook init failed for keyboard hook (%s)", MH_StatusToString(st));
        return InstallResult::Failed;
    }
    if (!install_key_hooks(kc, ks)) return InstallResult::Failed;
    MT_INFO("input: GameInput keyboard pedal hook active via %s", create_origin_);
    return InstallResult::Installed;
}

void GameInputInputSource::uninstall_keyboard_only() {
    if (!g_kb_hooked || g_hooked) return;
    g_stopping.store(true, std::memory_order_release);
    if (g_key_count_target != nullptr) MH_DisableHook(g_key_count_target);
    if (g_key_state_target != nullptr) MH_DisableHook(g_key_state_target);
    drain_inflight();
    if (g_inflight.load(std::memory_order_acquire) == 0u) {
        if (g_key_count_target != nullptr) {
            MH_RemoveHook(g_key_count_target);
            g_key_count_target = nullptr;
        }
        if (g_key_state_target != nullptr) {
            MH_RemoveHook(g_key_state_target);
            g_key_state_target = nullptr;
        }
    } else {
        minhook_hooks_retained().store(true, std::memory_order_release);
        MT_WARN("input: GameInput keyboard hooks left pinned as pass-through during teardown");
    }
    // Never null g_orig_* pointers so any late in-flight caller stays safe.
    g_kb_hooked = false;
}

void GameInputInputSource::uninstall() {
    if (!g_hooked && !g_kb_hooked) return;
    g_stopping.store(true, std::memory_order_release);
    if (g_key_count_target != nullptr) MH_DisableHook(g_key_count_target);
    if (g_key_state_target != nullptr) MH_DisableHook(g_key_state_target);
    if (g_target != nullptr) MH_DisableHook(g_target);
    if (g_set_rumble_target != nullptr) MH_DisableHook(g_set_rumble_target);
    drain_inflight();
    if (g_inflight.load(std::memory_order_acquire) == 0u) {
        if (g_key_count_target != nullptr) {
            MH_RemoveHook(g_key_count_target);
            g_key_count_target = nullptr;
        }
        if (g_key_state_target != nullptr) {
            MH_RemoveHook(g_key_state_target);
            g_key_state_target = nullptr;
        }
        if (g_target != nullptr) {
            MH_RemoveHook(g_target);
            g_target = nullptr;
        }
        if (g_set_rumble_target != nullptr) {
            MH_RemoveHook(g_set_rumble_target);
            g_set_rumble_target = nullptr;
        }
    } else {
        minhook_hooks_retained().store(true, std::memory_order_release);
        MT_WARN("input: GameInput hooks left pinned as pass-through during teardown");
    }
    // Never null g_original / g_orig_* pointers so any late in-flight caller stays safe.
    g_hooked = false;
    g_kb_hooked = false;
    g_rumble_hooked.store(false, std::memory_order_release);
    g_haptic_active.store(false, std::memory_order_relaxed);
    shared().direct_rumble_backend.store(false, std::memory_order_relaxed);
    g_device_owner.reset();
    shared().set_pad_clutch(false);
}

void gameinput_rumble_bridge_set_image(std::uintptr_t base, std::size_t size) noexcept {
    g_gi_img_base.store(base, std::memory_order_release);
    g_gi_img_size.store(size, std::memory_order_release);
}

namespace {

void try_init_gi_bridge() noexcept {
    if (g_gi_bridge_init.load(std::memory_order_acquire)) return;
    const std::uintptr_t base = g_gi_img_base.load(std::memory_order_acquire);
    const std::size_t size = g_gi_img_size.load(std::memory_order_acquire);
    const char* origin = "unknown";
    const GameInputCreateFn create_fn = resolve_gameinput_create(base, size, &origin);
    g_gi_bridge_init.store(true, std::memory_order_release);
    if (create_fn == nullptr) return;
    pin_self_module();
    const MH_STATUS mh_st = MH_Initialize();
    if (mh_st != MH_OK && mh_st != MH_ERROR_ALREADY_INITIALIZED) return;
    void* gi = nullptr;
    __try {
        if (SUCCEEDED(create_fn(&gi)) && gi != nullptr) {
            g_gi_bridge_input.store(gi, std::memory_order_release);
            MT_INFO("haptics: GameInput rumble bridge active via %s", origin);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_gi_bridge_input.store(nullptr, std::memory_order_release);
    }
}

void step_gi_bridge_reading(void* gi, const SharedState& s, float raw_lt_f, float raw_rt_f,
                            std::uint64_t now) noexcept {
    __try {
        auto** vtbl = *reinterpret_cast<void***>(gi);
        if (vtbl == nullptr || vtbl[kVtblGetCurrentReading] == nullptr) return;
        void* reading = nullptr;
        const HRESULT hr = reinterpret_cast<GetCurrentReadingFn>(vtbl[kVtblGetCurrentReading])(
            gi, kGameInputKindGamepad, nullptr, &reading);
        if (SUCCEEDED(hr) && reading != nullptr) {
            apply_gi_trigger_haptics(reading, s, now, raw_lt_f, raw_rt_f);
            auto** r_vtbl = *reinterpret_cast<void***>(reading);
            if (r_vtbl != nullptr && r_vtbl[kVtblRelease] != nullptr) {
                reinterpret_cast<ReleaseFn>(r_vtbl[kVtblRelease])(reading);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
}

}  // namespace

bool gameinput_rumble_bridge_update(const SharedState& s, float raw_lt_f, float raw_rt_f,
                                    std::uint64_t now_ms) noexcept {
    if (g_hooked || g_stopping.load(std::memory_order_acquire)) return false;
    if (!g_gi_bridge_init.load(std::memory_order_acquire)) try_init_gi_bridge();
    void* gi = g_gi_bridge_input.load(std::memory_order_acquire);
    if (gi == nullptr) return false;
    step_gi_bridge_reading(gi, s, raw_lt_f, raw_rt_f, now_ms);
    return true;
}

void gameinput_rumble_bridge_silence() noexcept {
    if (!g_haptic_active.exchange(false, std::memory_order_relaxed)) return;
    g_want_low.store(0.0f);
    g_want_high.store(0.0f);
    g_want_lt.store(0.0f);
    g_want_rt.store(0.0f);
    g_game_low.store(0.0f);
    g_game_high.store(0.0f);
    g_game_lt.store(0.0f);
    g_game_rt.store(0.0f);
}

void gameinput_rumble_bridge_shutdown() noexcept {
    void* gi = g_gi_bridge_input.exchange(nullptr, std::memory_order_acq_rel);
    g_gi_bridge_init.store(false, std::memory_order_release);
    if (!g_hooked && g_set_rumble_target != nullptr) {
        g_stopping.store(true, std::memory_order_release);
        MH_DisableHook(g_set_rumble_target);
        drain_inflight();
        if (g_inflight.load(std::memory_order_acquire) == 0u) {
            MH_RemoveHook(g_set_rumble_target);
            g_set_rumble_target = nullptr;
        } else {
            minhook_hooks_retained().store(true, std::memory_order_release);
        }
        g_rumble_hooked.store(false, std::memory_order_release);
        g_haptic_active.store(false, std::memory_order_relaxed);
    }
    if (gi != nullptr) {
        __try {
            auto** vtbl = *reinterpret_cast<void***>(gi);
            if (vtbl != nullptr && vtbl[kVtblRelease] != nullptr) {
                reinterpret_cast<ReleaseFn>(vtbl[kVtblRelease])(gi);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            // Ignore COM teardown faults during process shutdown.
        }
    }
}

}  // namespace mt::plugin
