// PlayStation pads (DualShock 4, DualSense, DualSense Edge) read straight from HID,
// over USB or Bluetooth, using shared overlapped reads so the host and game keep full access.
// Adapted from @nickolasdeluca's sony_hid reader (NativeQuit PR #18), extended with L1/R1
// shoulder buttons and connection state for PlayStation icon auto-detection.
#pragma once

// clang-format off
#include <windows.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <setupapi.h>
// clang-format on

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "plugin/host_log.hpp"

namespace mt::plugin::sony_hid {

inline constexpr std::uint16_t kPadUp = 0x0001;
inline constexpr std::uint16_t kPadDown = 0x0002;
inline constexpr std::uint16_t kPadLeft = 0x0004;
inline constexpr std::uint16_t kPadRight = 0x0008;
inline constexpr std::uint16_t kPadLB = 0x0100;
inline constexpr std::uint16_t kPadRB = 0x0200;
inline constexpr std::uint16_t kPadA = 0x1000;
inline constexpr std::uint16_t kPadB = 0x2000;
inline constexpr std::uint16_t kPadX = 0x4000;
inline constexpr std::uint16_t kPadY = 0x8000;

enum class Kind : std::uint8_t { DualShock4, DualSense };

inline std::optional<Kind> classify(std::uint16_t vendor, std::uint16_t product) {
    if (vendor != 0x054Cu) return std::nullopt;
    switch (product) {
        case 0x05C4u:
        case 0x09CCu:
        case 0x0BA0u:
            return Kind::DualShock4;
        case 0x0CE6u:
        case 0x0DF2u:
            return Kind::DualSense;
        default:
            return std::nullopt;
    }
}

inline std::optional<std::pair<std::size_t, std::size_t>> offsets(Kind pad, std::uint8_t report_id, bool bluetooth) {
    if (pad == Kind::DualSense && report_id == 0x01u && !bluetooth) return std::pair{1u, 8u};
    if (pad == Kind::DualSense && report_id == 0x31u) return std::pair{2u, 9u};
    if (pad == Kind::DualSense && report_id == 0x01u && bluetooth) return std::pair{1u, 5u};
    if (pad == Kind::DualShock4 && report_id == 0x01u) return std::pair{1u, 5u};
    if (pad == Kind::DualShock4 && report_id == 0x11u) return std::pair{3u, 7u};
    return std::nullopt;
}

inline std::optional<std::uint16_t> parse_report(Kind pad, const std::uint8_t* data, std::size_t len, bool bluetooth) {
    if (!data || len == 0) return std::nullopt;
    // Self-heal DualSense report 0x01 layout from packet length on newer Windows 11 BT stacks:
    // USB report 0x01 is 64 bytes (buttons at offset 8), BT simple report 0x01 is 10 bytes (offset 5).
    bool effective_bt = bluetooth;
    if (pad == Kind::DualSense && data[0] == 0x01u) {
        if (!bluetooth && len >= 10u && len <= 16u)
            effective_bt = true;
        else if (bluetooth && len >= 64u)
            effective_bt = false;
    }
    const auto off = offsets(pad, data[0], effective_bt);
    if (!off) return std::nullopt;
    const auto [stick, at] = *off;
    if (len < stick + 2 || len < at + 3) return std::nullopt;

    const std::uint8_t b0 = data[at];
    const std::uint8_t b1 = data[at + 1];
    std::uint16_t out = 0;
    switch (b0 & 0x0Fu) {
        case 0:
            out = kPadUp;
            break;
        case 1:
            out = kPadUp | kPadRight;
            break;
        case 2:
            out = kPadRight;
            break;
        case 3:
            out = kPadRight | kPadDown;
            break;
        case 4:
            out = kPadDown;
            break;
        case 5:
            out = kPadDown | kPadLeft;
            break;
        case 6:
            out = kPadLeft;
            break;
        case 7:
            out = kPadLeft | kPadUp;
            break;
        default:
            break;
    }
    if (b0 & 0x10u) out |= kPadX;   // Square
    if (b0 & 0x20u) out |= kPadA;   // Cross
    if (b0 & 0x40u) out |= kPadB;   // Circle
    if (b0 & 0x80u) out |= kPadY;   // Triangle
    if (b1 & 0x01u) out |= kPadLB;  // L1
    if (b1 & 0x02u) out |= kPadRB;  // R1

    const std::uint8_t lx = data[stick];
    const std::uint8_t ly = data[stick + 1];
    if (lx < 64u) out |= kPadLeft;
    if (lx > 192u) out |= kPadRight;
    if (ly < 64u) out |= kPadUp;
    if (ly > 192u) out |= kPadDown;
    return out;
}

namespace detail {

using Clock = std::chrono::steady_clock;

struct Pad {
    Kind kind{};
    bool bluetooth = false;
    std::wstring path_key;
    HANDLE handle = INVALID_HANDLE_VALUE;
    std::unique_ptr<OVERLAPPED> ov;
    std::unique_ptr<std::uint8_t[]> buf;
    std::size_t buf_len = 0;
    bool pending = false;
    std::uint16_t state = 0;

    Pad() = default;
    Pad(const Pad&) = delete;
    Pad& operator=(const Pad&) = delete;
    Pad(Pad&& o) noexcept
        : kind(o.kind),
          bluetooth(o.bluetooth),
          path_key(std::move(o.path_key)),
          handle(std::exchange(o.handle, INVALID_HANDLE_VALUE)),
          ov(std::move(o.ov)),
          buf(std::move(o.buf)),
          buf_len(std::exchange(o.buf_len, 0)),
          pending(std::exchange(o.pending, false)),
          state(o.state) {}
    Pad& operator=(Pad&& o) noexcept {
        if (this != &o) {
            close();
            kind = o.kind;
            bluetooth = o.bluetooth;
            path_key = std::move(o.path_key);
            handle = std::exchange(o.handle, INVALID_HANDLE_VALUE);
            ov = std::move(o.ov);
            buf = std::move(o.buf);
            buf_len = std::exchange(o.buf_len, 0);
            pending = std::exchange(o.pending, false);
            state = o.state;
        }
        return *this;
    }
    ~Pad() { close(); }

    void close() {
        if (handle != INVALID_HANDLE_VALUE) {
            if (pending && ov) {
                CancelIoEx(handle, ov.get());
                DWORD read = 0;
                GetOverlappedResult(handle, ov.get(), &read, TRUE);
                pending = false;
            }
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
        if (ov && ov->hEvent != nullptr) {
            CloseHandle(ov->hEvent);
            ov->hEvent = nullptr;
        }
    }

    bool start() {
        if (!buf || buf_len == 0) return false;
        const BOOL ok = ReadFile(handle, buf.get(), static_cast<DWORD>(buf_len), nullptr, ov.get());
        if (!ok && GetLastError() != ERROR_IO_PENDING) return false;
        pending = true;
        return true;
    }

    bool drain() {
        for (int i = 0; i < 64; ++i) {
            if (!pending && !start()) return false;
            if (WaitForSingleObject(ov->hEvent, 0) != WAIT_OBJECT_0) return true;
            DWORD read = 0;
            pending = false;
            if (!GetOverlappedResult(handle, ov.get(), &read, FALSE)) return false;
            const std::size_t n = std::min<std::size_t>(read, buf_len);
            if (auto parsed = parse_report(kind, buf.get(), n, bluetooth)) state = *parsed;
        }
        return true;
    }
};

inline std::optional<std::uint16_t> gamepad_hid_input_len(HANDLE probe) {
    PHIDP_PREPARSED_DATA preparsed = nullptr;
    if (!HidD_GetPreparsedData(probe, &preparsed) || preparsed == nullptr) return std::nullopt;
    HIDP_CAPS caps{};
    const NTSTATUS st = HidP_GetCaps(preparsed, &caps);
    HidD_FreePreparsedData(preparsed);
    if (st != HIDP_STATUS_SUCCESS || caps.UsagePage != 0x01u || (caps.Usage != 0x05u && caps.Usage != 0x04u)) {
        return std::nullopt;
    }
    return caps.InputReportByteLength;
}

inline std::wstring lowercase_path(const wchar_t* path) {
    std::wstring lower(path);
    for (wchar_t& ch : lower) ch = static_cast<wchar_t>(std::towlower(ch));
    return lower;
}

inline std::optional<Pad> open_pad(const wchar_t* path, const std::wstring& path_key) {
    constexpr DWORD kShare = FILE_SHARE_READ | FILE_SHARE_WRITE;
    HANDLE probe = CreateFileW(path, 0, kShare, nullptr, OPEN_EXISTING, 0, nullptr);
    if (probe == INVALID_HANDLE_VALUE) return std::nullopt;
    HIDD_ATTRIBUTES attrs{};
    attrs.Size = sizeof(attrs);
    const BOOLEAN ok = HidD_GetAttributes(probe, &attrs);
    const auto kind = ok ? classify(attrs.VendorID, attrs.ProductID) : std::nullopt;
    const auto input_len = kind ? gamepad_hid_input_len(probe) : std::nullopt;
    CloseHandle(probe);
    if (!kind || !input_len) return std::nullopt;

    HANDLE h = CreateFileW(path, FILE_GENERIC_READ, kShare, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) return std::nullopt;
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ev == nullptr) {
        CloseHandle(h);
        return std::nullopt;
    }
    Pad p;
    p.kind = *kind;
    p.path_key = path_key;
    p.bluetooth = path_key.find(L"00001124-0000-1000-8000-00805f9b34fb") != std::wstring::npos ||
                  path_key.find(L"00001812-0000-1000-8000-00805f9b34fb") != std::wstring::npos ||
                  path_key.find(L"bthenum") != std::wstring::npos || *input_len > 64u;
    p.handle = h;
    p.ov = std::make_unique<OVERLAPPED>();
    *p.ov = {};
    p.ov->hEvent = ev;
    p.buf_len = std::max<std::size_t>(128u, static_cast<std::size_t>(*input_len));
    p.buf = std::make_unique<std::uint8_t[]>(p.buf_len);
    return p;
}

inline void merge_scan_pads(std::vector<Pad>& pads) {
    GUID guid{};
    HidD_GetHidGuid(&guid);
    HDEVINFO set = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;

    constexpr std::size_t kPathOff = offsetof(SP_DEVICE_INTERFACE_DETAIL_DATA_W, DevicePath);
    for (DWORD index = 0;; ++index) {
        SP_DEVICE_INTERFACE_DATA iface{};
        iface.cbSize = sizeof(iface);
        if (!SetupDiEnumDeviceInterfaces(set, nullptr, &guid, index, &iface)) break;
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &iface, nullptr, 0, &size, nullptr);
        if (size <= kPathOff) continue;
        std::vector<std::uint8_t> storage(size, 0u);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &iface, detail, size, nullptr, nullptr)) continue;
        const std::wstring key = lowercase_path(detail->DevicePath);
        const bool already = std::any_of(pads.begin(), pads.end(), [&](const Pad& p) { return p.path_key == key; });
        if (already) continue;
        if (auto p = open_pad(detail->DevicePath, key)) pads.push_back(std::move(*p));
    }
    SetupDiDestroyDeviceInfoList(set);
}

struct State {
    std::atomic<std::uint16_t> latest{0};
    std::atomic<bool> connected{false};
    std::atomic<bool> stop_flag{false};
    std::atomic<std::uint64_t> last_wanted_ms{0};
    std::atomic<bool> worker_idle{true};
    std::mutex mu;
    std::condition_variable cv;
    bool active_shutdown = false;
    std::thread worker;
};

inline State& state() {
    static State s;
    return s;
}

inline bool is_wanted() {
    const std::uint64_t last = state().last_wanted_ms.load(std::memory_order_relaxed);
    if (last == 0) return false;
    const std::uint64_t now = GetTickCount64();
    return now >= last && (now - last) <= 1000u;
}

inline void worker_loop() {
    auto& s = state();
    std::vector<Pad> pads;
    bool has_scan = false;
    Clock::time_point next_scan{};
    bool logged = false;

    while (!s.stop_flag.load(std::memory_order_acquire)) {
        if (!is_wanted()) {
            pads.clear();
            s.connected.store(false, std::memory_order_release);
            s.latest.store(0, std::memory_order_release);
            has_scan = false;
            std::unique_lock<std::mutex> lock(s.mu);
            s.worker_idle.store(true, std::memory_order_release);
            s.cv.wait(lock, [&] { return s.stop_flag.load(std::memory_order_acquire) || is_wanted(); });
            s.worker_idle.store(false, std::memory_order_release);
            continue;
        }
        const auto now = Clock::now();
        if (!has_scan || now >= next_scan) {
            const std::size_t before = pads.size();
            merge_scan_pads(pads);
            has_scan = true;
            next_scan = now + std::chrono::seconds(2);
            if (pads.size() > before && !logged) {
                logged = true;
                MT_INFO("pause menu: reading PlayStation pad from HID (%zu connected)", pads.size());
            }
        }
        for (auto it = pads.begin(); it != pads.end();) {
            if (it->drain()) {
                ++it;
            } else {
                it = pads.erase(it);
            }
        }
        std::uint16_t combined = 0;
        for (const auto& p : pads) combined |= p.state;
        s.connected.store(!pads.empty(), std::memory_order_release);
        s.latest.store(combined, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds(pads.empty() ? 50 : 4));
    }
}

}  // namespace detail

inline void start() {
    auto& s = detail::state();
    std::lock_guard<std::mutex> lock(s.mu);
    if (!s.active_shutdown && !s.worker.joinable()) {
        s.stop_flag.store(false, std::memory_order_release);
        s.worker = std::thread(detail::worker_loop);
    }
}

// Lock-free on the DX12 Present thread: updates atomic wanted timestamp and wakes the
// parked worker only on idle -> active transition.
inline std::pair<std::uint16_t, bool> buttons() {
    auto& s = detail::state();
    s.last_wanted_ms.store(GetTickCount64(), std::memory_order_relaxed);
    if (s.worker_idle.exchange(false, std::memory_order_acq_rel)) {
        s.cv.notify_one();
    }
    return {s.latest.load(std::memory_order_acquire), s.connected.load(std::memory_order_acquire)};
}

inline void stop() {
    auto& s = detail::state();
    std::thread to_join;
    {
        std::lock_guard<std::mutex> lock(s.mu);
        s.active_shutdown = true;
        s.stop_flag.store(true, std::memory_order_release);
        to_join = std::move(s.worker);
    }
    s.cv.notify_all();
    if (to_join.joinable()) to_join.join();
    {
        std::lock_guard<std::mutex> lock(s.mu);
        s.active_shutdown = false;
        s.worker_idle.store(true, std::memory_order_release);
        s.last_wanted_ms.store(0, std::memory_order_relaxed);
    }
}

}  // namespace mt::plugin::sony_hid
