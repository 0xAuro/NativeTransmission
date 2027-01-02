// Small helpers for talking to the VISE host, shared by the plugin's parts.
#pragma once

// clang-format off
#include <windows.h>
#include <tlhelp32.h>
// clang-format on
#include <vise.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mt::plugin {

constexpr vise_str_view_t sv(std::string_view s) {
    return {s.data(), s.size()};
}

// Calls a game native by hash with the arguments already in `c`. False when
// the call failed; on success `c.returns` holds `c.return_count` cells.
inline bool call_native(const vise_host_api_v1* host, std::uint64_t hash, vise_native_ctx_v1& c) {
    if (host == nullptr || host->invoke_native == nullptr) return false;
    c.size = sizeof(c);
    c.return_count = 0;
    return host->invoke_native(host->ctx, hash, &c) == VISE_OK;
}

// Size-checked wrapper for ABI 1.2+ host->is_menu_open (safe across all ABI minors).
inline bool host_is_menu_open(const vise_host_api_v1* host) noexcept {
    constexpr std::size_t kReq = offsetof(vise_host_api_v1, is_menu_open) + sizeof(vise_host_api_v1::is_menu_open);
    if (host == nullptr || host->size < kReq || host->is_menu_open == nullptr) return false;
    int32_t open = 0;
    return host->is_menu_open(host->ctx, &open) == VISE_OK && open != 0;
}

// Pins this plugin DLL in process memory once before installing any inline/mid hook so
// hot-reload or host teardown can never unmap code while an external thread is in-flight.
inline void pin_self_module() noexcept {
    static std::atomic<bool> pinned{false};
    if (pinned.exchange(true, std::memory_order_acq_rel)) return;
    HMODULE self = nullptr;
    (void)GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                             reinterpret_cast<LPCWSTR>(&pin_self_module), &self);
}

// Set when any MinHook detour still had an in-flight thread on teardown so plugin_main
// leaves MinHook's trampoline heap allocated (safe because the DLL is pinned).
inline std::atomic<bool>& minhook_hooks_retained() noexcept {
    static std::atomic<bool> flag{false};
    return flag;
}

namespace detail {

using NtGetNextThreadFn = LONG(NTAPI*)(HANDLE process, HANDLE thread, ACCESS_MASK access, ULONG attributes, ULONG flags,
                                       HANDLE* next);
using NtQueryInformationThreadFn = LONG(NTAPI*)(HANDLE thread, ULONG what, void* out, ULONG size, ULONG* needed);
using NtSuspendThreadFn = LONG(NTAPI*)(HANDLE thread, ULONG* previous_count);

inline constexpr LONG kStatusNoMoreEntries = static_cast<LONG>(0x8000001Au);
inline constexpr LONG kStatusThreadIsTerminating = static_cast<LONG>(0xC000004Bu);
inline constexpr DWORD kTerminatingThreadWaitMs = 1000u;
inline constexpr ULONGLONG kSuspendRetryMs = 1000u;

struct NtdllThreadFns {
    NtGetNextThreadFn next = nullptr;
    NtQueryInformationThreadFn query = nullptr;
    NtSuspendThreadFn suspend = nullptr;
};

inline NtdllThreadFns resolve_ntdll_thread_fns() noexcept {
    NtdllThreadFns out{};
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll == nullptr) return out;
    out.next = reinterpret_cast<NtGetNextThreadFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "NtGetNextThread")));
    out.query = reinterpret_cast<NtQueryInformationThreadFn>(
        reinterpret_cast<void*>(GetProcAddress(ntdll, "NtQueryInformationThread")));
    out.suspend =
        reinterpret_cast<NtSuspendThreadFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "NtSuspendThread")));
    return out;
}

// Under Wine a thread can be listed before it starts running: it has no TEB
// yet and GetThreadContext blocks waiting for it to start.
inline bool thread_not_started(NtQueryInformationThreadFn query, HANDLE thread) noexcept {
    if (query == nullptr) return false;
    struct ThreadBasicInformation {
        LONG_PTR exit_status;
        void* teb;
        ULONG_PTR rest[4];
    } info{};
    return query(thread, 0u, &info, static_cast<ULONG>(sizeof(info)), nullptr) >= 0 && info.teb == nullptr;
}

}  // namespace detail

// Coordinates with VISE's process-wide hook-patch mutex, suspends all other threads via
// NtGetNextThread (with Toolhelp fallback) using fixed stack buffers, guards unstarted
// Wine threads and terminating/elevated threads, retries within a bounded window, verifies
// inflight == 0 and no thread RIP sits within [target, target + 16), and runs `reset_fn()`.
// Returns true if the hooks were cleanly reset; false if left armed (safe while DLL is pinned).
template <typename ResetFn>
inline bool safe_reset_hooks_under_pause(const std::atomic<std::uint32_t>& inflight,
                                         std::span<const std::uintptr_t> targets, ResetFn&& reset_fn) noexcept {
    // Resolve ntdll entrypoints before pausing any thread (takes loader lock).
    const detail::NtdllThreadFns fns = detail::resolve_ntdll_thread_fns();
    const DWORD self_pid = GetCurrentProcessId();
    const DWORD self_tid = GetCurrentThreadId();
    wchar_t mtx_name[64]{};
    std::swprintf(mtx_name, std::size(mtx_name), L"Local\\VISE.HookPatch.%08X", static_cast<unsigned>(self_pid));

    const ULONGLONG retry_start = GetTickCount64();
    for (;;) {
        HANDLE mtx = CreateMutexW(nullptr, FALSE, mtx_name);
        if (mtx != nullptr) {
            const DWORD wait_rc = WaitForSingleObject(mtx, 2000u);
            if (wait_rc == WAIT_OBJECT_0 || wait_rc == WAIT_ABANDONED) {
                constexpr std::size_t kMaxThreads = 1024u;
                HANDLE handles[kMaxThreads]{};
                DWORD tids[kMaxThreads]{};
                DWORD skipped[kMaxThreads]{};
                std::size_t count = 0u;
                std::size_t skipped_count = 0u;

                auto already_known = [&](DWORD tid) noexcept {
                    for (std::size_t i = 0u; i < count; ++i) {
                        if (tids[i] == tid) return true;
                    }
                    for (std::size_t i = 0u; i < skipped_count; ++i) {
                        if (skipped[i] == tid) return true;
                    }
                    return false;
                };

                auto suspend_one = [&](DWORD tid) noexcept -> bool {
                    if (tid == 0u) return false;
                    if (tid == self_tid || already_known(tid)) return true;
                    if (count >= kMaxThreads) return false;

                    constexpr DWORD kAccess =
                        SYNCHRONIZE | THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION;
                    HANDLE th = OpenThread(kAccess, FALSE, tid);
                    if (th == nullptr) {
                        const DWORD err = GetLastError();
                        if (err == ERROR_INVALID_PARAMETER) return true;
                        if (err == ERROR_ACCESS_DENIED) {
                            if (skipped_count < kMaxThreads) skipped[skipped_count++] = tid;
                            return true;
                        }
                        return false;
                    }
                    const DWORD owner = GetProcessIdOfThread(th);
                    if (owner != self_pid) {
                        CloseHandle(th);
                        return owner != 0u;
                    }
                    LONG status = 0;
                    bool suspended = false;
                    if (fns.suspend != nullptr) {
                        ULONG prev = 0u;
                        status = fns.suspend(th, &prev);
                        suspended = status >= 0;
                    } else {
                        suspended = SuspendThread(th) != static_cast<DWORD>(-1);
                    }
                    if (suspended) {
                        handles[count] = th;
                        tids[count] = tid;
                        ++count;
                        if (detail::thread_not_started(fns.query, th)) return true;
                        CONTEXT ctx{};
                        ctx.ContextFlags = CONTEXT_CONTROL;
                        return GetThreadContext(th, &ctx) != 0 || WaitForSingleObject(th, 0u) == WAIT_OBJECT_0;
                    }
                    const DWORD wait =
                        status == detail::kStatusThreadIsTerminating ? detail::kTerminatingThreadWaitMs : 0u;
                    const bool exited = WaitForSingleObject(th, wait) == WAIT_OBJECT_0;
                    CloseHandle(th);
                    return exited;
                };

                bool ok = false;
                for (int pass = 0; pass < 8; ++pass) {
                    const std::size_t prev_count = count;
                    bool listed = true;
                    if (fns.next != nullptr) {
                        HANDLE at = nullptr;
                        while (listed) {
                            HANDLE next = nullptr;
                            const LONG st =
                                fns.next(GetCurrentProcess(), at, THREAD_QUERY_LIMITED_INFORMATION, 0u, 0u, &next);
                            if (at != nullptr) {
                                CloseHandle(at);
                                at = nullptr;
                            }
                            if (st < 0) {
                                listed = (st == detail::kStatusNoMoreEntries);
                                break;
                            }
                            at = next;
                            listed = suspend_one(GetThreadId(at));
                        }
                        if (at != nullptr) CloseHandle(at);
                    } else {
                        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0u);
                        if (snap == INVALID_HANDLE_VALUE) {
                            listed = false;
                        } else {
                            THREADENTRY32 te{};
                            te.dwSize = sizeof(te);
                            listed = Thread32First(snap, &te) != FALSE;
                            while (listed) {
                                if (te.th32OwnerProcessID == self_pid && !suspend_one(te.th32ThreadID)) {
                                    listed = false;
                                    break;
                                }
                                te.dwSize = sizeof(te);
                                SetLastError(ERROR_SUCCESS);
                                if (!Thread32Next(snap, &te)) {
                                    listed = (GetLastError() == ERROR_NO_MORE_FILES);
                                    break;
                                }
                            }
                            CloseHandle(snap);
                        }
                    }
                    if (!listed) break;
                    if (count == prev_count) {
                        ok = true;
                        break;
                    }
                }

                if (ok && inflight.load(std::memory_order_acquire) != 0u) ok = false;

                if (ok && !targets.empty()) {
                    for (std::size_t i = 0u; i < count && ok; ++i) {
                        if (detail::thread_not_started(fns.query, handles[i])) continue;
                        CONTEXT ctx{};
                        ctx.ContextFlags = CONTEXT_CONTROL;
                        if (!GetThreadContext(handles[i], &ctx)) {
                            if (WaitForSingleObject(handles[i], 0u) == WAIT_OBJECT_0) continue;
                            ok = false;
                            break;
                        }
                        const auto rip = static_cast<std::uintptr_t>(ctx.Rip);
                        for (const std::uintptr_t target : targets) {
                            if (target != 0u && rip >= target && rip < target + 16u) {
                                ok = false;
                                break;
                            }
                        }
                    }
                }

                if (ok) reset_fn();

                for (std::size_t i = 0u; i < count; ++i) {
                    ResumeThread(handles[i]);
                    CloseHandle(handles[i]);
                }
                ReleaseMutex(mtx);
                CloseHandle(mtx);
                if (ok) return true;
            } else {
                CloseHandle(mtx);
            }
        }
        if (GetTickCount64() - retry_start >= detail::kSuspendRetryMs) return false;
        Sleep(5u);
    }
}

// ---- VISE ABI 1.12 host_info (safe across older ABI minors) -----------------

struct ViseHostInfoV1 {
    std::uint32_t size;
    std::uint32_t reserved;
    vise_str_view_t version;
    vise_str_view_t runner_root;
    vise_str_view_t game_dir;
    vise_str_view_t config_file;
    vise_str_view_t plugins_dir;
    vise_str_view_t scripts_dir;
    vise_str_view_t packages_dir;
    vise_str_view_t mods_dir;
    vise_str_view_t profiles_dir;
    const vise_str_view_t* features;
    std::size_t feature_count;
};
static_assert(sizeof(ViseHostInfoV1) == 168u, "ViseHostInfoV1 must match VISE ABI 1.12 x64 layout");
static_assert(offsetof(ViseHostInfoV1, version) == 8u);
static_assert(offsetof(ViseHostInfoV1, runner_root) == 24u);
static_assert(offsetof(ViseHostInfoV1, game_dir) == 40u);
static_assert(offsetof(ViseHostInfoV1, plugins_dir) == 72u);
static_assert(offsetof(ViseHostInfoV1, scripts_dir) == 88u);
static_assert(offsetof(ViseHostInfoV1, feature_count) == 160u);

struct ViseHostInfoSnapshot {
    std::string version;
    std::filesystem::path runner_root;
    std::filesystem::path game_dir;
    std::filesystem::path plugins_dir;
    std::filesystem::path scripts_dir;
};

namespace detail {

inline std::string copy_vise_view_utf8(vise_str_view_t v) {
    if (v.data == nullptr || v.len == 0u || v.len > 4096u) return {};
    std::string_view s(v.data, v.len);
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1u);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1u);
    }
    return std::string(s);
}

inline std::filesystem::path utf8_view_to_path(vise_str_view_t v) {
    const std::string utf8 = copy_vise_view_utf8(v);
    if (utf8.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return std::filesystem::path(std::move(wide));
}

inline std::optional<ViseHostInfoSnapshot> snapshot_from_raw_host_info(const ViseHostInfoV1& raw) {
    constexpr std::size_t kMinSize = offsetof(ViseHostInfoV1, scripts_dir) + sizeof(ViseHostInfoV1::scripts_dir);
    if (raw.size < kMinSize) return std::nullopt;
    ViseHostInfoSnapshot snap{};
    snap.version = copy_vise_view_utf8(raw.version);
    snap.runner_root = utf8_view_to_path(raw.runner_root);
    snap.game_dir = utf8_view_to_path(raw.game_dir);
    snap.plugins_dir = utf8_view_to_path(raw.plugins_dir);
    snap.scripts_dir = utf8_view_to_path(raw.scripts_dir);
    if (snap.version.empty() && snap.runner_root.empty() && snap.game_dir.empty() && snap.plugins_dir.empty() &&
        snap.scripts_dir.empty()) {
        return std::nullopt;
    }
    return snap;
}

}  // namespace detail

// Queries VISE ABI 1.12 host->host_info() (slot byte offset 240), falling back to
// vise_core.dll!vise_core_get_host_info_v1 when present.
inline std::optional<ViseHostInfoSnapshot> query_vise_host_info(const vise_host_api_v1* host) {
    using HostInfoFn = vise_status_t(VISE_CALL*)(void* ctx, ViseHostInfoV1* out_info);
    using CoreGetHostInfoFn = vise_status_t(VISE_CALL*)(ViseHostInfoV1 * out_info);
    constexpr std::size_t kHostInfoOff = 240u;

    if (host != nullptr && host->size >= kHostInfoOff + sizeof(HostInfoFn)) {
        HostInfoFn fn = nullptr;
        std::memcpy(&fn, reinterpret_cast<const std::uint8_t*>(host) + kHostInfoOff, sizeof(fn));
        if (fn != nullptr) {
            ViseHostInfoV1 raw{};
            raw.size = sizeof(raw);
            if (fn(host->ctx, &raw) == VISE_OK) {
                if (auto snap = detail::snapshot_from_raw_host_info(raw)) return snap;
            }
        }
    }

    if (const HMODULE core = GetModuleHandleW(L"vise_core.dll"); core != nullptr) {
        const auto get_info = reinterpret_cast<CoreGetHostInfoFn>(
            reinterpret_cast<void*>(GetProcAddress(core, "vise_core_get_host_info_v1")));
        if (get_info != nullptr) {
            ViseHostInfoV1 raw{};
            raw.size = sizeof(raw);
            if (get_info(&raw) == VISE_OK) {
                return detail::snapshot_from_raw_host_info(raw);
            }
        }
    }
    return std::nullopt;
}

inline HWND foreground_own_window() noexcept {
    HWND fg = GetForegroundWindow();
    if (!fg) return nullptr;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId() ? fg : nullptr;
}

inline HWND find_game_window() noexcept {
    static std::atomic<std::uintptr_t> cached_hwnd{0};
    const auto cached = reinterpret_cast<HWND>(cached_hwnd.load(std::memory_order_relaxed));
    if (cached && IsWindow(cached)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(cached, &pid);
        if (pid == GetCurrentProcessId()) return cached;
    }
    if (HWND fg = foreground_own_window()) {
        cached_hwnd.store(reinterpret_cast<std::uintptr_t>(fg), std::memory_order_relaxed);
        return fg;
    }
    struct FindCtx {
        DWORD pid = 0;
        HWND best = nullptr;
        long long best_area = -1;
    } ctx{GetCurrentProcessId(), nullptr, -1};
    EnumWindows(
        [](HWND hwnd, LPARAM lparam) -> BOOL {
            auto* c = reinterpret_cast<FindCtx*>(lparam);
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid != c->pid || !IsWindowVisible(hwnd)) return TRUE;
            const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE));
            const DWORD ex = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_EXSTYLE));
            if ((style & WS_CHILD) != 0u || (ex & WS_EX_TOOLWINDOW) != 0u) return TRUE;
            RECT rc{};
            if (!GetWindowRect(hwnd, &rc)) return TRUE;
            const long long w = rc.right > rc.left ? static_cast<long long>(rc.right - rc.left) : 0LL;
            const long long h = rc.bottom > rc.top ? static_cast<long long>(rc.bottom - rc.top) : 0LL;
            const long long area = w * h;
            if (area > c->best_area) {
                c->best_area = area;
                c->best = hwnd;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    if (ctx.best) cached_hwnd.store(reinterpret_cast<std::uintptr_t>(ctx.best), std::memory_order_relaxed);
    return ctx.best;
}

inline bool game_window_visible_unminimized() noexcept {
    HWND hwnd = find_game_window();
    return hwnd != nullptr && IsWindowVisible(hwnd) != 0 && IsIconic(hwnd) == 0;
}

// Allows gameplay & overlay input when our process owns foreground OR when a click-through
// non-activating external overlay window (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE) owns
// foreground over our visible, unminimized game window.
inline bool game_input_focus_allowed() noexcept {
    if (foreground_own_window() != nullptr) return true;
    HWND fg = GetForegroundWindow();
    if (fg == nullptr) return false;
    const DWORD ex = static_cast<DWORD>(GetWindowLongW(fg, GWL_EXSTYLE));
    constexpr DWORD kExternalOverlayMask = WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    if ((ex & kExternalOverlayMask) != kExternalOverlayMask) return false;
    return game_window_visible_unminimized();
}

// Resolves candidate VISE installation root directories from ABI 1.12 host_info
// (when available), vise_core.dll's own directory, a 4-level ancestor walk from
// plugin_dir (covering packages\<id>\plugins\), and the host exe.
inline std::vector<std::filesystem::path> vise_root_candidates(const std::filesystem::path& plugin_dir,
                                                               const ViseHostInfoSnapshot* host_info = nullptr) {
    namespace fs = std::filesystem;
    std::vector<fs::path> out;
    auto add_unique = [&](const fs::path& p) {
        if (p.empty()) return;
        for (const auto& existing : out) {
            if (existing == p) return;
        }
        out.push_back(p);
    };

    if (host_info != nullptr && !host_info->runner_root.empty()) {
        add_unique(host_info->runner_root);
    }

    if (const HMODULE core = GetModuleHandleW(L"vise_core.dll"); core != nullptr) {
        wchar_t core_path[MAX_PATH * 2]{};
        const DWORD n = GetModuleFileNameW(core, core_path, static_cast<DWORD>(std::size(core_path)));
        if (n > 0) {
            const fs::path dir = fs::path(std::wstring_view(core_path, n)).parent_path();
            add_unique(dir);
            if (dir.has_parent_path() && dir.parent_path() != dir) add_unique(dir.parent_path());
        }
    }

    if (!plugin_dir.empty()) {
        fs::path cur = plugin_dir;
        for (int depth = 0; depth <= 4; ++depth) {
            add_unique(cur);
            if (!cur.has_parent_path() || cur.parent_path() == cur) break;
            cur = cur.parent_path();
        }
    }

    wchar_t exe[MAX_PATH * 2]{};
    const DWORD n = GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    if (n > 0) {
        add_unique(fs::path(std::wstring_view(exe, n)).parent_path());
    }
    return out;
}

inline constexpr std::wstring_view kIniFileName = L"NativeTransmission.ini";

// Wide Windows path helper: returns NativeTransmission.ini beside the loaded .asi,
// stepping out of a .vise-hot shadow directory when hot-reloaded by VISE.
inline std::wstring ini_path_for_module(std::wstring_view module_path) {
    auto is_sep = [](wchar_t c) { return c == L'\\' || c == L'/'; };
    auto parent = [&](std::wstring_view p) {
        auto end = p.size();
        while (end > 0 && !is_sep(p[end - 1])) --end;
        while (end > 0 && is_sep(p[end - 1])) --end;
        return p.substr(0, end);
    };
    auto last_name = [&](std::wstring_view p) {
        auto start = p.size();
        while (start > 0 && !is_sep(p[start - 1])) --start;
        return p.substr(start);
    };
    auto iequals = [](std::wstring_view a, std::wstring_view b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            auto lo = [](wchar_t c) { return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c; };
            if (lo(a[i]) != lo(b[i])) return false;
        }
        return true;
    };

    std::wstring_view dir = parent(module_path);
    if (iequals(last_name(dir), L".vise-hot")) dir = parent(dir);
    std::wstring out(dir);
    if (!out.empty()) out += L'\\';
    out += kIniFileName;
    return out;
}

struct PeTextRange {
    std::uintptr_t start = 0;
    std::uintptr_t end = 0;
    bool valid() const noexcept { return end > start; }
};

// Parses the loaded PE headers to locate the executable .text section bounds
// (falling back to the union of executable sections if none is named ".text"),
// clamped strictly inside [base, base + image_size].
inline PeTextRange pe_find_text_section(std::uintptr_t base, std::size_t image_size) noexcept {
    PeTextRange out{};
    if (base == 0u || image_size < sizeof(IMAGE_DOS_HEADER)) return out;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return out;
        const auto lfanew = static_cast<std::size_t>(dos->e_lfanew);
        if (lfanew + sizeof(IMAGE_NT_HEADERS64) > image_size) return out;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            return out;
        }
        const std::size_t sec_off =
            lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt->FileHeader.SizeOfOptionalHeader;
        const std::size_t sec_bytes =
            static_cast<std::size_t>(nt->FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
        if (sec_off + sec_bytes > image_size) return out;
        const auto* sec = IMAGE_FIRST_SECTION(nt);
        std::uintptr_t exec_lo = ~std::uintptr_t{0};
        std::uintptr_t exec_hi = 0;
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0u) continue;
            const std::size_t va = sec[i].VirtualAddress;
            const std::size_t vsz = std::max<std::size_t>(sec[i].Misc.VirtualSize, sec[i].SizeOfRawData);
            if (va >= image_size || vsz == 0u) continue;
            const std::size_t clamped_end = std::min<std::size_t>(image_size, va + std::min(vsz, image_size - va));
            if (std::memcmp(sec[i].Name, ".text\0\0", 6) == 0) {
                return {base + va, base + clamped_end};
            }
            exec_lo = std::min(exec_lo, base + va);
            exec_hi = std::max(exec_hi, base + clamped_end);
        }
        if (exec_hi > exec_lo) {
            out = {exec_lo, exec_hi};
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return {};
    }
    return out;
}

inline bool code_rva_in_text(std::uintptr_t base, const PeTextRange& text, std::uint64_t rva,
                             std::size_t len = 16u) noexcept {
    if (base == 0u || !text.valid() || rva > static_cast<std::uint64_t>(~std::uintptr_t{0} - base)) return false;
    const auto addr = static_cast<std::uintptr_t>(base + rva);
    return addr >= text.start && addr <= text.end && static_cast<std::size_t>(text.end - addr) >= len;
}

inline bool data_rva_readable(std::uintptr_t base, std::size_t image_size, std::uint64_t rva,
                              std::size_t len = sizeof(std::uint64_t)) noexcept {
    if (base == 0u || image_size < len || rva > image_size - len) return false;
    const auto addr = static_cast<std::uintptr_t>(base + rva);
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if ((mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0u) return false;
    const DWORD prot = mbi.Protect & 0xFFu;
    const bool readable = prot == PAGE_READONLY || prot == PAGE_READWRITE || prot == PAGE_WRITECOPY ||
                          prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
    if (!readable) return false;
    const auto region_end = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return region_end >= addr && static_cast<std::size_t>(region_end - addr) >= len;
}

}  // namespace mt::plugin
