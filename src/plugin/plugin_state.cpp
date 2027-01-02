#include "plugin/plugin_state.hpp"

#include <immintrin.h>
#include <windows.h>

#include <atomic>
#include <fstream>
#include <sstream>
#include <type_traits>

#include "plugin/host_log.hpp"
#include "plugin/mid_hooks.hpp"

namespace mt::plugin {
namespace {
static_assert(std::is_trivially_copyable_v<Config>);

SharedState g_shared;
Config g_config;
std::atomic_flag g_config_lock = ATOMIC_FLAG_INIT;

void lock_config() noexcept {
    while (g_config_lock.test_and_set(std::memory_order_acquire)) {
        _mm_pause();
    }
}
void unlock_config() noexcept {
    g_config_lock.clear(std::memory_order_release);
}

std::int64_t qpc_frequency() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart;
}
const std::int64_t g_frequency = qpc_frequency();
}  // namespace

SharedState& shared() {
    return g_shared;
}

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
    mt::set_pinned_lang(c.language);
    g_shared.live_input_mode.store(static_cast<std::uint8_t>(c.input), std::memory_order_relaxed);
    g_shared.live_hud.store(c.hud, std::memory_order_relaxed);
    g_shared.live_pause_menu.store(c.pause_menu, std::memory_order_relaxed);
    g_shared.live_real_auto_mode.store(c.real_auto_mode, std::memory_order_relaxed);
    g_shared.live_auto_downshift_first.store(c.auto_downshift_first, std::memory_order_relaxed);
    g_shared.live_reverse_lockout_moving.store(c.reverse_lockout_moving, std::memory_order_relaxed);
    g_shared.live_hud_speedometer.store(c.hud_speedometer, std::memory_order_relaxed);
    g_shared.live_hud_theme.store(static_cast<std::uint8_t>(c.hud_theme), std::memory_order_relaxed);
    g_shared.live_hud_accent_color.store(static_cast<std::uint8_t>(c.hud_accent_color), std::memory_order_relaxed);
    g_shared.live_hud_needle_color.store(static_cast<std::uint8_t>(c.hud_needle_color), std::memory_order_relaxed);
    g_shared.live_hud_text_color.store(static_cast<std::uint8_t>(c.hud_text_color), std::memory_order_relaxed);
    g_shared.live_hud_font.store(static_cast<std::uint8_t>(c.hud_font), std::memory_order_relaxed);
    g_shared.live_hud_status_badges.store(c.hud_status_badges, std::memory_order_relaxed);
    g_shared.live_hud_badge_style.store(static_cast<std::uint8_t>(c.hud_badge_style), std::memory_order_relaxed);
    g_shared.live_hud_badge_color.store(static_cast<std::uint8_t>(c.hud_badge_color), std::memory_order_relaxed);
    g_shared.live_hud_widget_scale.store(c.hud_widget_scale);
    g_shared.live_hud_speed_x.store(c.hud_speed_x);
    g_shared.live_hud_speed_y.store(c.hud_speed_y);
    g_shared.live_hud_speed_unit_x.store(c.hud_speed_unit_x);
    g_shared.live_hud_speed_unit_y.store(c.hud_speed_unit_y);
    g_shared.live_hud_shift_light_x.store(c.hud_shift_light_x);
    g_shared.live_hud_shift_light_y.store(c.hud_shift_light_y);
    g_shared.live_hud_pedals_x.store(c.hud_pedals_x);
    g_shared.live_hud_pedals_y.store(c.hud_pedals_y);
    g_shared.live_hud_badges_x.store(c.hud_badges_x);
    g_shared.live_hud_badges_y.store(c.hud_badges_y);
    g_shared.live_hud_telemetry_x.store(c.hud_telemetry_x);
    g_shared.live_hud_telemetry_y.store(c.hud_telemetry_y);
    g_shared.live_hud_boost_x.store(c.hud_boost_x);
    g_shared.live_hud_boost_y.store(c.hud_boost_y);
    g_shared.live_hud_fuel_x.store(c.hud_fuel_x);
    g_shared.live_hud_fuel_y.store(c.hud_fuel_y);
    g_shared.live_hud_sensors_x.store(c.hud_sensors_x);
    g_shared.live_hud_sensors_y.store(c.hud_sensors_y);
    g_shared.live_hud_drift_x.store(c.hud_drift_x);
    g_shared.live_hud_drift_y.store(c.hud_drift_y);
    g_shared.live_hud_gforce_x.store(c.hud_gforce_x);
    g_shared.live_hud_gforce_y.store(c.hud_gforce_y);
    g_shared.live_hud_drag_x.store(c.hud_drag_x);
    g_shared.live_hud_drag_y.store(c.hud_drag_y);
    g_shared.live_hud_gear_only_x.store(c.hud_gear_only_x);
    g_shared.live_hud_gear_only_y.store(c.hud_gear_only_y);
    g_shared.live_hud_core_scale.store(c.hud_core_scale);
    g_shared.live_hud_speed_scale.store(c.hud_speed_scale);
    g_shared.live_hud_speed_unit_scale.store(c.hud_speed_unit_scale);
    g_shared.live_hud_shift_light_scale.store(c.hud_shift_light_scale);
    g_shared.live_hud_pedals_scale.store(c.hud_pedals_scale);
    g_shared.live_hud_badges_scale.store(c.hud_badges_scale);
    g_shared.live_hud_boost_scale.store(c.hud_boost_scale);
    g_shared.live_hud_fuel_scale.store(c.hud_fuel_scale);
    g_shared.live_hud_sensors_scale.store(c.hud_sensors_scale);
    g_shared.live_hud_drift_scale.store(c.hud_drift_scale);
    g_shared.live_hud_gforce_scale.store(c.hud_gforce_scale);
    g_shared.live_hud_drag_scale.store(c.hud_drag_scale);
    g_shared.live_hud_gear_only_scale.store(c.hud_gear_only_scale);
    g_shared.live_start_gear.store(static_cast<std::uint8_t>(c.start_gear), std::memory_order_relaxed);
    g_shared.live_auto_park_service_menu.store(c.auto_park_service_menu, std::memory_order_relaxed);
    g_shared.live_require_clutch.store(c.require_clutch_to_shift, std::memory_order_relaxed);
    g_shared.live_clutch_bite.store(c.clutch_bite);
    g_shared.live_rev_retention.store(c.rev_retention, std::memory_order_relaxed);
    g_shared.live_rev_limiter.store(static_cast<std::uint8_t>(c.rev_limiter), std::memory_order_relaxed);
    g_shared.live_engine_braking.store(static_cast<std::uint8_t>(c.engine_braking), std::memory_order_relaxed);
    g_shared.live_engine_braking_in_auto_d.store(c.engine_braking_in_auto_d, std::memory_order_relaxed);
    g_shared.live_auto_fast_shifts.store(c.auto_fast_shifts, std::memory_order_relaxed);
    g_shared.live_auto_temp_manual.store(c.auto_temp_manual, std::memory_order_relaxed);
    g_shared.live_auto_hold_gear.store(c.auto_hold_gear, std::memory_order_relaxed);
    g_shared.live_auto_sport_mode.store(c.auto_sport_mode, std::memory_order_relaxed);
    g_shared.live_tyre_heat.store(c.tyre_heat, std::memory_order_relaxed);
    g_shared.live_brake_heat_fade.store(static_cast<std::uint8_t>(c.brake_heat_fade), std::memory_order_relaxed);
    g_shared.live_brake_fade_feedback.store(static_cast<std::uint8_t>(c.brake_fade_feedback),
                                            std::memory_order_relaxed);
    g_shared.live_rear_wheel_steering.store(c.rear_wheel_steering, std::memory_order_relaxed);
    g_shared.live_launch_control.store(static_cast<std::uint8_t>(c.launch_control), std::memory_order_relaxed);
    g_shared.live_launch_trigger.store(static_cast<std::uint8_t>(c.launch_trigger), std::memory_order_relaxed);
    g_shared.live_launch_rpm_pct.store(c.launch_rpm_pct);
    g_shared.live_launch_turbo_spool.store(c.launch_turbo_spool, std::memory_order_relaxed);
    g_shared.live_free_rev_audio.store(c.free_rev_audio, std::memory_order_relaxed);
    g_shared.live_exhaust_volume_boost.store(c.exhaust_volume_boost);
    g_shared.live_exhaust_open_valves_manual.store(c.exhaust_open_valves_manual, std::memory_order_relaxed);
    g_shared.live_exhaust_on_stock.store(c.exhaust_on_stock, std::memory_order_relaxed);
    g_shared.live_exhaust_pops.store(c.exhaust_pops, std::memory_order_relaxed);
    g_shared.live_exhaust_pop_min.store(c.exhaust_pop_min, std::memory_order_relaxed);
    g_shared.live_exhaust_pop_max.store(c.exhaust_pop_max, std::memory_order_relaxed);
    g_shared.live_exhaust_pop_interval_ms.store(c.exhaust_pop_interval_ms, std::memory_order_relaxed);
    g_shared.live_exhaust_pop_interval_random.store(c.exhaust_pop_interval_random, std::memory_order_relaxed);
    g_shared.live_exhaust_pop_interval_min_ms.store(c.exhaust_pop_interval_min_ms, std::memory_order_relaxed);
    g_shared.live_exhaust_pop_interval_max_ms.store(c.exhaust_pop_interval_max_ms, std::memory_order_relaxed);
    g_shared.live_exhaust_pop_min_rpm_pct.store(c.exhaust_pop_min_rpm_pct);
    g_shared.live_exhaust_pop_chance.store(c.exhaust_pop_chance);
    g_shared.live_overrun_burble.store(c.overrun_burble, std::memory_order_relaxed);
    g_shared.live_burble_max_pops.store(c.burble_max_pops, std::memory_order_relaxed);
    g_shared.live_burble_intensity.store(c.burble_intensity);
    g_shared.live_burble_duration_ms.store(c.burble_duration_ms, std::memory_order_relaxed);
    g_shared.live_burble_min_rpm_pct.store(c.burble_min_rpm_pct);
    g_shared.live_burble_min_speed_mph.store(c.burble_min_speed_mph);
    g_shared.live_exhaust_flames.store(static_cast<std::uint8_t>(c.exhaust_flames), std::memory_order_relaxed);
    g_shared.live_exhaust_dynamics.store(static_cast<std::uint8_t>(c.exhaust_dynamics), std::memory_order_relaxed);
    mid_hooks_set_reverb_mode(static_cast<std::uint8_t>(c.exhaust_dynamics));
    g_shared.live_exhaust_flame_scale.store(c.exhaust_flame_scale);
    g_shared.live_exhaust_flame_interval_ms.store(c.exhaust_flame_interval_ms, std::memory_order_relaxed);
    g_shared.live_exhaust_smoke.store(static_cast<std::uint8_t>(c.exhaust_smoke), std::memory_order_relaxed);
    g_shared.live_tcs_mode.store(static_cast<std::uint8_t>(c.tcs_mode), std::memory_order_relaxed);
    g_shared.live_esc_mode.store(static_cast<std::uint8_t>(c.esc_mode), std::memory_order_relaxed);
    g_shared.live_abs_mode.store(static_cast<std::uint8_t>(c.abs_mode), std::memory_order_relaxed);
    g_shared.live_drift_assist.store(static_cast<std::uint8_t>(c.drift_assist), std::memory_order_relaxed);
    g_shared.live_trigger_grip_feedback.store(static_cast<std::uint8_t>(c.trigger_grip_feedback),
                                              std::memory_order_relaxed);
    g_shared.live_rev_limiter_vibration.store(static_cast<std::uint8_t>(c.rev_limiter_vibration),
                                              std::memory_order_relaxed);
    g_shared.live_power_slide_protection.store(c.power_slide_protection, std::memory_order_relaxed);
    g_shared.live_truck_range_splitter.store(static_cast<std::uint8_t>(c.truck_range_splitter),
                                             std::memory_order_relaxed);
    g_shared.live_jake_brake.store(c.jake_brake, std::memory_order_relaxed);
    g_shared.live_hud_passenger_mode.store(c.hud_passenger_mode, std::memory_order_relaxed);
    g_shared.live_hud_boost_gauge.store(c.hud_boost_gauge, std::memory_order_relaxed);
    g_shared.live_hud_fuel_gauge.store(c.hud_fuel_gauge, std::memory_order_relaxed);
    g_shared.live_hud_fuel_warn_pct.store(c.hud_fuel_warn_pct);
    g_shared.live_hud_engine_sensors.store(c.hud_engine_sensors, std::memory_order_relaxed);
    g_shared.live_temp_unit.store(static_cast<std::uint8_t>(c.temp_unit), std::memory_order_relaxed);
    g_shared.live_power_unit.store(static_cast<std::uint8_t>(c.power_unit), std::memory_order_relaxed);
    g_shared.live_hud_shift_light.store(c.hud_shift_light, std::memory_order_relaxed);
    g_shared.live_hud_pedal_bars.store(c.hud_pedal_bars, std::memory_order_relaxed);
    g_shared.live_hud_gforce_globe.store(c.hud_gforce_globe, std::memory_order_relaxed);
    g_shared.live_hud_drift_telemetry.store(c.hud_drift_telemetry, std::memory_order_relaxed);
    g_shared.live_hud_drag_timers.store(c.hud_drag_timers, std::memory_order_relaxed);
    g_shared.live_auto_brake_lights.store(c.auto_brake_lights, std::memory_order_relaxed);
    g_shared.live_idle_creep.store(c.idle_creep, std::memory_order_relaxed);
    g_shared.live_creep_strength.store(c.creep_strength);
    g_shared.live_shift_throttle_cut.store(c.shift_throttle_cut, std::memory_order_relaxed);
    g_shared.live_shift_throttle_cut_ms.store(c.shift_throttle_cut_ms, std::memory_order_relaxed);
    g_shared.live_fast_manual_shifts.store(c.fast_manual_shifts, std::memory_order_relaxed);
    g_shared.live_auto_clutch_when_armed.store(c.auto_clutch_when_armed, std::memory_order_relaxed);
    g_shared.live_auto_switch_weapon_manual.store(c.auto_switch_weapon_manual, std::memory_order_relaxed);
    g_shared.live_auto_switch_phone_manual.store(c.auto_switch_phone_manual, std::memory_order_relaxed);
    g_shared.live_stall_engine.store(c.stall_engine, std::memory_order_relaxed);
    g_shared.live_engine_damage.store(c.engine_damage, std::memory_order_relaxed);
    g_shared.live_engine_damage_scale.store(c.engine_damage_scale);
    g_shared.live_over_rev_limit.store(c.over_rev_limit);
    g_shared.live_kb_soft_throttle.store(c.kb_soft_throttle, std::memory_order_relaxed);
    g_shared.live_kb_soft_throttle_cap.store(c.kb_soft_throttle_cap);
    g_shared.live_plane_throttle_hold.store(c.plane_throttle_hold, std::memory_order_relaxed);
    g_shared.live_plane_throttle_preset.store(c.plane_throttle_preset);
    g_shared.live_log.store(c.log, std::memory_order_relaxed);
    g_shared.config_gen.fetch_add(1, std::memory_order_release);
}

std::uint64_t now_ms() {
    if (g_frequency <= 0) return GetTickCount64();
    LARGE_INTEGER t{};
    if (!QueryPerformanceCounter(&t) || t.QuadPart < 0) return GetTickCount64();
    const auto q = static_cast<std::uint64_t>(t.QuadPart);
    const auto freq = static_cast<std::uint64_t>(g_frequency);
    return (q / freq) * 1000ull + ((q % freq) * 1000ull) / freq;
}

namespace {

constexpr std::size_t kMaxTextFileBytes = 1024u * 1024u;  // 1 MiB cap for INI / manifest reads

bool is_reparse_point(const std::wstring& path) noexcept {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0u;
}

}  // namespace

std::optional<std::string> read_text_file(const std::wstring& path) {
    if (path.empty() || is_reparse_point(path)) return std::nullopt;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return std::nullopt;

    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(h, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0u) {
        CloseHandle(h);
        return std::nullopt;
    }
    const std::uint64_t size_u64 =
        (static_cast<std::uint64_t>(info.nFileSizeHigh) << 32u) | static_cast<std::uint64_t>(info.nFileSizeLow);
    if (size_u64 > kMaxTextFileBytes) {
        CloseHandle(h);
        return std::nullopt;
    }

    std::string out;
    out.reserve(static_cast<std::size_t>(size_u64));
    char chunk[8192];
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(h, chunk, sizeof(chunk), &got, nullptr)) {
            CloseHandle(h);
            return std::nullopt;
        }
        if (got == 0) break;
        if (out.size() + got > kMaxTextFileBytes) {
            CloseHandle(h);
            return std::nullopt;
        }
        out.append(chunk, got);
    }
    CloseHandle(h);
    return out;
}

bool write_text_file_atomic(const std::wstring& path, std::string_view content) {
    if (path.empty() || is_reparse_point(path)) return false;
    const std::wstring tmp =
        path + L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetCurrentThreadId());
    if (is_reparse_point(tmp)) return false;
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
    if (is_reparse_point(path)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        return true;
    }
    DeleteFileW(tmp.c_str());
    if (is_reparse_point(path)) return false;
    std::ofstream direct(path, std::ios::binary | std::ios::trunc);
    if (!direct.is_open()) return false;
    direct.write(content.data(), static_cast<std::streamsize>(content.size()));
    direct.flush();
    return direct.good();
}

bool detect_drivelab_in_process() noexcept {
    if (GetModuleHandleW(L"DriveLab.dll") != nullptr || GetModuleHandleW(L"DriveLab.asi") != nullptr) {
        return true;
    }
    // Proxy / renamed-DLL installs (e.g. winmm.dll) still create Local\DriveLabNtGear_<pid>.
    const std::wstring map_name = L"Local\\DriveLabNtGear_" + std::to_wstring(GetCurrentProcessId());
    HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, map_name.c_str());
    if (h != nullptr) {
        CloseHandle(h);
        return true;
    }
    return false;
}

bool poll_drivelab_detected(std::uint64_t now_ms) noexcept {
    if (g_shared.drivelab_detected.load(std::memory_order_acquire)) return true;
    static std::atomic<std::uint64_t> s_next_probe_ms{0};
    const std::uint64_t next = s_next_probe_ms.load(std::memory_order_relaxed);
    if (next != 0u && now_ms < next) return false;
    s_next_probe_ms.store(now_ms + 2000u, std::memory_order_relaxed);
    if (!detect_drivelab_in_process()) return false;
    if (!g_shared.drivelab_detected.exchange(true, std::memory_order_release)) {
        MT_INFO(
            "compat: DriveLab detected -- deferring Tyre Heat, Rear-Wheel Steering, Look-Ahead Drift Assist, "
            "and tire-slip trigger rumble (keeping Brake Fade trigger feedback active)");
    }
    return true;
}

}  // namespace mt::plugin
