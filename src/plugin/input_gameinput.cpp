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
#include "core/shift_input.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

// Official GameInputGamepadState ABI (28 bytes, matching GameInput.h and VODKA's PadState).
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

constexpr std::uint32_t kGameInputKindKeyboard = 0x00000010u;
constexpr std::uint32_t kGameInputKindGamepad = 0x00040000u;
constexpr HRESULT kGameInputReadingNotFound = static_cast<HRESULT>(0x838A0003u);
constexpr std::size_t kVtblRelease = 2;
constexpr std::size_t kVtblGetCurrentReading = 4;  // IGameInput::GetCurrentReading (0x20)
constexpr std::size_t kVtblGetDevice = 6;          // IGameInputReading::GetDevice (0x30)
constexpr std::size_t kVtblNothingStub = 7;        // IGameInputReading::GetRawReport (0x38)
constexpr std::size_t kVtblGetKeyCount = 14;       // IGameInputReading::GetKeyCount (0x70)
constexpr std::size_t kVtblGetKeyState = 15;       // IGameInputReading::GetKeyState (0x78)
constexpr std::size_t kVtblGetGamepadState = 22;   // IGameInputReading::GetGamepadState (0xB0)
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

GetGamepadStateFn g_original = nullptr;
void* g_target = nullptr;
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

std::atomic<void*> g_device{nullptr};
std::atomic<bool> g_device_set{false};
std::atomic<std::uint64_t> g_device_seen{0};
std::atomic<std::uint64_t> g_device_active_seen{0};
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
    g_shift = ShiftInput(ShiftKeys{up, down, clutch, c.hands_off, gauge, gauge_elsewhere});
    g_watched.store(up | down | clutch | c.hands_off | gauge, std::memory_order_relaxed);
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
    r.burnout_line_lock = s.burnout_line_lock.load(std::memory_order_relaxed);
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
    if (!g_device_set.load(std::memory_order_acquire)) {
        g_device.store(dev, std::memory_order_relaxed);
        g_device_seen.store(now, std::memory_order_relaxed);
        if (active) g_device_active_seen.store(now, std::memory_order_relaxed);
        g_device_set.store(true, std::memory_order_release);
        return true;
    }
    void* owner = g_device.load(std::memory_order_relaxed);
    if (owner != dev) {
        const std::uint64_t seen = g_device_seen.load(std::memory_order_relaxed);
        const std::uint64_t active_seen = g_device_active_seen.load(std::memory_order_relaxed);
        const bool owner_gone = now >= seen && (now - seen) >= kDeviceQuietMs;
        const bool owner_idle =
            active && (active_seen == 0 || (now >= active_seen && (now - active_seen) >= kDeviceQuietMs));
        if (!owner_gone && !owner_idle) return false;
        g_device.compare_exchange_strong(owner, dev, std::memory_order_relaxed);
        if (g_device.load(std::memory_order_relaxed) != dev) return false;
        g_out.store(0, std::memory_order_relaxed);
        shared().lt.store(0.0f);
        shared().rt.store(0.0f);
        shared().set_pad_clutch(false);
        g_device_switched.store(true, std::memory_order_release);
    }
    g_device_seen.store(now, std::memory_order_relaxed);
    if (active) g_device_active_seen.store(now, std::memory_order_relaxed);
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

    const bool paused = s.is_paused(now);
    const bool driving = !paused && s.driving(now);
    const bool live_in_car = !paused && s.vehicle() == InVehicle::Yes && s.probe_fresh(now);
    std::uint32_t out_pad = raw_watched;
    if (watched != 0) {
        if (!g_busy.test_and_set(std::memory_order_acquire)) {
            if (g_device_switched.exchange(false, std::memory_order_acquire)) {
                g_shift.reset();
            }
            const bool clutch_bypass = s.live_auto_clutch_when_armed.load(std::memory_order_relaxed) &&
                                       s.ped_armed.load(std::memory_order_relaxed);
            const bool suppressed =
                s.phone_open.load(std::memory_order_relaxed) || s.in_struggle.load(std::memory_order_relaxed) ||
                s.in_service_menu.load(std::memory_order_relaxed) || !s.is_driver.load(std::memory_order_relaxed);
            const bool in_plane = s.in_plane.load(std::memory_order_relaxed) &&
                                  s.live_plane_throttle_hold.load(std::memory_order_relaxed) && !paused && !suppressed;
            const bool shift_active =
                in_plane ? s.plane_hold_active.load(std::memory_order_relaxed)
                         : (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto);
            const bool temp_manual = !in_plane && s.current_drive_mode() == DriveMode::Stock &&
                                     s.live_auto_temp_manual.load(std::memory_order_relaxed);
            const ShiftContext ctx{in_plane || driving || live_in_car,
                                   !in_plane && is_in_car(s.vehicle(), driving) && (driving || live_in_car),
                                   shift_active,
                                   !in_plane && s.gauge_ready.load(std::memory_order_relaxed),
                                   !in_plane && clutch_bypass,
                                   suppressed,
                                   temp_manual};
            const ShiftOutput o = g_shift.update(raw_watched, now, ctx);
            if (in_plane) {
                if (o.toggled) s.plane_toggle_req.store(true, std::memory_order_relaxed);
                if (o.shift != 0) s.plane_step_req.fetch_add(o.shift, std::memory_order_relaxed);
                s.gauge_prompt.store(false, std::memory_order_relaxed);
                if (g_pad_shifts) s.set_pad_clutch(false);
            } else {
                if (o.toggled) s.toggle();
                if (o.gauge_toggled && game_input_focus_allowed()) {
                    s.cycle_gauge_mode();
                }
                const bool hands_off_now = hands_off_mask != 0 && (raw_watched & hands_off_mask) != 0;
                const bool was_hands_off = s.hands_off_held.exchange(hands_off_now, std::memory_order_relaxed);
                if (hands_off_now && !was_hands_off) {
                    s.hands_off_since_ms.store(now, std::memory_order_relaxed);
                }
                s.gauge_prompt.store(o.gauge_prompt, std::memory_order_relaxed);
                if (o.park) s.park_req.store(true, std::memory_order_relaxed);
                if (o.shift != 0) s.pending.fetch_add(o.shift, std::memory_order_relaxed);
                if (g_pad_shifts) s.set_pad_clutch(o.clutch);
            }
            out_pad = o.buttons;
            g_out.store(out_pad, std::memory_order_relaxed);
            g_busy.clear(std::memory_order_release);
        } else {
            out_pad = g_out.load(std::memory_order_relaxed);
        }
        const std::uint32_t watched_gi = pad_to_gameinput_buttons(watched);
        out->buttons = (out->buttons & ~watched_gi) | pad_to_gameinput_buttons(out_pad & watched);
    }

    // While revving in Park/Neutral at a full stop, or launch-staging, hold native handbrake (A / Cross)
    // so revving never creeps forward or burns out. When RT is released (or a service menu is open),
    // leave A completely free so in-game menus (gas stations, shops, prompts) work normally;
    // vehicle_probe.cpp already holds native SET_VEHICLE_HANDBRAKE while parked.
    if ((watched & button::kA) == 0) {
        const bool hands_off_held = hands_off_mask != 0 && (raw_pad & hands_off_mask) != 0;
        const bool hold_hb_pad = s.launch_staged.load(std::memory_order_relaxed) ||
                                 ((s.parked.load(std::memory_order_relaxed) ||
                                   (s.neutral_gear.load(std::memory_order_relaxed) && s.road_speed.load() <= 0.35f)) &&
                                  s.driver_gas() >= 0.05f);
        if (s.input_ready.load(std::memory_order_relaxed) && !paused &&
            (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto) &&
            hold_hb_pad && s.vehicle() == InVehicle::Yes && s.is_driver.load(std::memory_order_relaxed) &&
            s.probe_fresh(now) && !s.screen_hidden.load(std::memory_order_relaxed) &&
            !s.phone_open.load(std::memory_order_relaxed) && !s.in_service_menu.load(std::memory_order_relaxed) &&
            !hands_off_held) {
            out->buttons |= gameinput_button::kA;
        }
    }

    const bool in_menu_or_shop =
        s.in_service_menu.load(std::memory_order_relaxed) || !s.is_driver.load(std::memory_order_relaxed);
    const bool remap = s.input_ready.load(std::memory_order_relaxed) &&
                       (s.manual.load(std::memory_order_relaxed) || s.current_drive_mode() == DriveMode::RealAuto) &&
                       !paused && !in_menu_or_shop && (driving || live_in_car) && s.vehicle() != InVehicle::No;
    if (remap) {
        const auto raw_lt = static_cast<std::int16_t>(raw_lt_f * 32767.0f + 0.5f);
        const auto raw_rt = static_cast<std::int16_t>(raw_rt_f * 32767.0f + 0.5f);
        const float throttle_cap =
            s.kb_soft_active.load(std::memory_order_relaxed) ? std::clamp(s.kb_throttle_cap.load(), 0.0f, 1.0f) : 1.0f;
        const bool in_rev = s.in_reverse.load(std::memory_order_relaxed);
        const bool parked = s.parked.load(std::memory_order_relaxed);
        const bool stalled = s.stalled.load(std::memory_order_relaxed);
        const float speed = s.road_speed.load();
        const bool clutch_or_neutral =
            s.clutch.load(std::memory_order_relaxed) || s.neutral_gear.load(std::memory_order_relaxed);
        const bool kb_pedal_active = s.kb_gas.load() >= 0.05f || s.kb_brake.load() > kBrakeCancelNorm;
        if (kb_pedal_active && raw_lt == 0 && raw_rt == 0) {
            // While keyboard W/S pedals are actively driving with the gamepad triggers untouched,
            // do not inject idle gamepad reverse-light or clutch-coast triggers onto the pad.
            out->left_trigger = 0.0f;
            out->right_trigger = 0.0f;
        } else {
            const std::int16_t creep =
                compute_creep_trigger(s.live_idle_creep.load(std::memory_order_relaxed) && !stalled && !kb_pedal_active,
                                      clutch_or_neutral, raw_lt, speed, s.creep_target_ms.load(),
                                      s.creep_torque_scale.load(), parked, s.live_creep_strength.load());
            const TriggerOut routed = route_manual_triggers(
                raw_lt, raw_rt, in_rev, speed, creep, parked, clutch_or_neutral, s.signed_forward_speed(),
                s.burnout_two_pedal.load(std::memory_order_relaxed), s.uses_reverse_gear(),
                s.burnout_line_lock.load(std::memory_order_relaxed), throttle_cap);
            out->left_trigger = static_cast<float>(routed.lt) / 32767.0f;
            out->right_trigger = static_cast<float>(routed.rt) / 32767.0f;
            const float lim_cut = s.limiter_throttle_cut.load();
            if (lim_cut > 0.001f) {
                out->right_trigger *= std::clamp(1.0f - lim_cut, 0.0f, 1.0f);
            }
        }
    } else if (!paused && !in_menu_or_shop && s.input_ready.load(std::memory_order_relaxed) &&
               s.in_plane.load(std::memory_order_relaxed) && s.plane_hold_active.load(std::memory_order_relaxed)) {
        const float hold = std::clamp(s.plane_hold_level.load(), 0.0f, 1.0f);
        if (out->right_trigger < hold) out->right_trigger = hold;
    }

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
    g_device.store(nullptr, std::memory_order_relaxed);
    g_device_set.store(false, std::memory_order_relaxed);
    g_device_seen.store(0, std::memory_order_relaxed);
    g_device_active_seen.store(0, std::memory_order_relaxed);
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
    } else {
        minhook_hooks_retained().store(true, std::memory_order_release);
        MT_WARN("input: GameInput hooks left pinned as pass-through during teardown");
    }
    // Never null g_original / g_orig_* pointers so any late in-flight caller stays safe.
    g_hooked = false;
    g_kb_hooked = false;
    g_device.store(nullptr, std::memory_order_relaxed);
    g_device_set.store(false, std::memory_order_relaxed);
    shared().set_pad_clutch(false);
}

}  // namespace mt::plugin
