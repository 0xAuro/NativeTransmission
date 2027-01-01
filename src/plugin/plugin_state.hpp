// What the plugin's parts share: the settings (initialized at load and updated
// atomically on INI reload / Pause Menu save) and the lock-free SharedState,
// plus one clock for every thread.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "core/config.hpp"
#include "core/shared_state.hpp"

namespace mt::plugin {

SharedState& shared();

// Thread-safe snapshot of the active configuration.
Config config();
void set_config(const Config& c);

// Monotonic milliseconds (QueryPerformanceCounter), safe on any thread.
std::uint64_t now_ms();

// A whole file's bytes (the ini); nothing when it can't be opened.
std::optional<std::string> read_text_file(const std::wstring& path);

// Writes `content` to `path` via a thread-unique temp sibling and atomic replace,
// falling back to direct write if rename is blocked.
bool write_text_file_atomic(const std::wstring& path, std::string_view content);

// Runtime DriveLab presence detection (checks DriveLab.dll / DriveLab.asi and
// DriveLab's per-PID shared-memory marker Local\DriveLabNtGear_<pid> for proxy installs).
bool detect_drivelab_in_process() noexcept;
bool poll_drivelab_detected(std::uint64_t now_ms) noexcept;

}  // namespace mt::plugin
