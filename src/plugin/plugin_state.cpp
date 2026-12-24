#include "plugin/plugin_state.hpp"

#include <windows.h>

#include <atomic>
#include <fstream>
#include <sstream>
#include <type_traits>

namespace mt::plugin {
namespace {
static_assert(std::is_trivially_copyable_v<Config>);

SharedState g_shared;
Config g_config;
std::atomic_flag g_config_lock = ATOMIC_FLAG_INIT;

void lock_config() noexcept {
    while (g_config_lock.test_and_set(std::memory_order_acquire)) {
    }
}
void unlock_config() noexcept { g_config_lock.clear(std::memory_order_release); }

std::int64_t qpc_frequency() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart;
}
const std::int64_t g_frequency = qpc_frequency();
}  // namespace

SharedState& shared() { return g_shared; }

Config config() {
    lock_config();
    const Config copy = g_config;
    unlock_config();
    return copy;
}

void set_config(const Config& c) {
    lock_config();
    g_config = c;
    unlock_config();
    g_shared.live_pause_menu.store(c.pause_menu, std::memory_order_relaxed);
    g_shared.live_auto_brake_lights.store(c.auto_brake_lights, std::memory_order_relaxed);
    g_shared.live_idle_creep.store(c.idle_creep, std::memory_order_relaxed);
    g_shared.live_creep_strength.store(c.creep_strength);
    g_shared.live_shift_throttle_cut.store(c.shift_throttle_cut, std::memory_order_relaxed);
    g_shared.live_shift_throttle_cut_ms.store(c.shift_throttle_cut_ms, std::memory_order_relaxed);
    g_shared.live_auto_clutch_when_armed.store(c.auto_clutch_when_armed, std::memory_order_relaxed);
    g_shared.live_stall_engine.store(c.stall_engine, std::memory_order_relaxed);
    g_shared.live_engine_damage.store(c.engine_damage, std::memory_order_relaxed);
    g_shared.live_engine_damage_scale.store(c.engine_damage_scale);
    g_shared.live_over_rev_limit.store(c.over_rev_limit);
    g_shared.live_log.store(c.log, std::memory_order_relaxed);
}

std::uint64_t now_ms() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<std::uint64_t>(t.QuadPart / (g_frequency / 1000));
}

std::optional<std::string> read_text_file(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

bool write_text_file_atomic(const std::wstring& path, std::string_view content) {
    if (path.empty()) return false;
    const std::wstring tmp = path + L".tmp." + std::to_wstring(GetCurrentThreadId());
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            DeleteFileW(tmp.c_str());
            return false;
        }
    }
    if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        return true;
    }
    DeleteFileW(tmp.c_str());
    std::ofstream direct(path, std::ios::binary | std::ios::trunc);
    if (!direct.is_open()) return false;
    direct.write(content.data(), static_cast<std::streamsize>(content.size()));
    direct.flush();
    return direct.good();
}

}  // namespace mt::plugin
