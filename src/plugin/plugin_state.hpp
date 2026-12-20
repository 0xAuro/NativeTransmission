// What the plugin's parts share: the settings (read once at load, then
// constant) and the lock-free SharedState, plus one clock for every thread.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "core/config.hpp"
#include "core/shared_state.hpp"

namespace mt::plugin {

SharedState& shared();

// Set once in vise_plugin_init, before any hook or tick is installed.
const Config& config();
void set_config(const Config& c);

// Monotonic milliseconds (QueryPerformanceCounter), safe on any thread.
std::uint64_t now_ms();

// A whole file's bytes (the ini); nothing when it can't be opened.
std::optional<std::string> read_text_file(const std::wstring& path);

}  // namespace mt::plugin
