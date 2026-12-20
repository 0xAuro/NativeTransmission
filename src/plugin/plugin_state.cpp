#include "plugin/plugin_state.hpp"

#include <windows.h>

#include <fstream>
#include <sstream>

namespace mt::plugin {
namespace {
SharedState g_shared;
Config g_config;

std::int64_t qpc_frequency() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart;
}
const std::int64_t g_frequency = qpc_frequency();
}  // namespace

SharedState& shared() { return g_shared; }

const Config& config() { return g_config; }
void set_config(const Config& c) {
    g_config = c;
    g_shared.live_pause_menu.store(c.pause_menu, std::memory_order_relaxed);
    g_shared.live_idle_creep.store(c.idle_creep, std::memory_order_relaxed);
    g_shared.live_creep_strength.store(c.creep_strength);
    g_shared.live_shift_throttle_cut.store(c.shift_throttle_cut, std::memory_order_relaxed);
    g_shared.live_shift_throttle_cut_ms.store(c.shift_throttle_cut_ms, std::memory_order_relaxed);
    g_shared.live_auto_clutch_when_armed.store(c.auto_clutch_when_armed, std::memory_order_relaxed);
    g_shared.live_stall_engine.store(c.stall_engine, std::memory_order_relaxed);
    g_shared.live_engine_damage.store(c.engine_damage, std::memory_order_relaxed);
    g_shared.live_engine_damage_scale.store(c.engine_damage_scale);
    g_shared.live_shift_grind_sound.store(c.shift_grind_sound, std::memory_order_relaxed);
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

}  // namespace mt::plugin
