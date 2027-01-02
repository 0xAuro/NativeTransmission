// VISE entry points: checks the ABI, loads the ini, checks the game build and
// the gearbox function's bytes, then installs the gearbox hook, the input path
// and the vehicle probe (docs/ARCHITECTURE.md, startup sequence). On any
// mismatch: one log line, and the game is left alone.
#include <MinHook.h>
#include <vise.h>
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

#include "core/config.hpp"
#include "core/game_facts.hpp"
#include "core/lang.hpp"
#include "core/pause_menu_logic.hpp"
#include "core/telemetry_export.hpp"
#include "plugin/game_prompt.hpp"
#include "plugin/gearbox_hook.hpp"
#include "plugin/host_log.hpp"
#include "plugin/hud.hpp"
#include "plugin/input_engine_pad.hpp"
#include "plugin/input_gameinput.hpp"
#include "plugin/input_keyboard.hpp"
#include "plugin/input_sdl3.hpp"
#include "plugin/mid_hooks.hpp"
#include "plugin/pause_menu.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/update_check.hpp"
#include "plugin/vehicle_ecs.hpp"
#include "plugin/vehicle_probe.hpp"
#include "plugin/vise_util.hpp"

namespace {

using namespace mt;

const vise_host_api_v1* g_host = nullptr;
Config g_config;
vise_handle_t g_wait_tick{};
bool g_image_checked = false;

// Input paths in order of preference: EnginePad (build 1.0.2.1 CPad setters, strictly
// downstream of every host GameInput implementation and third-party vtable wrapper such as
// Kerosene/vise-mnk), then GameInput (vtable hook fallback), falling back to SDL3.
plugin::EnginePadInputSource g_engine_pad;
plugin::GameInputInputSource g_gameinput;
plugin::Sdl3InputSource g_sdl3;
plugin::InputSource* const g_inputs[] = {&g_engine_pad, &g_gameinput, &g_sdl3};
plugin::InputSource* g_input = nullptr;  // the one installed
bool g_input_settled = true;             // true: nothing left to try
bool g_kb_pedal_settled = true;          // true: optional GameInput keyboard-only hook settled
bool g_mode_initialized = false;

bool host_abi_compatible(const vise_host_api_v1* host) {
    constexpr std::size_t kMinHostSize =
        offsetof(vise_host_api_v1, unregister_hook) + sizeof(vise_host_api_v1::unregister_hook);
    return host != nullptr && host->abi_major == VISE_ABI_MAJOR && host->abi_minor >= 4u &&
           host->size >= kMinHostSize && host->register_tick != nullptr && host->unregister_tick != nullptr &&
           host->query_capability != nullptr && host->target_image != nullptr && host->register_hook != nullptr &&
           host->unregister_hook != nullptr;
}

void ensure_start_mode_initialized() {
    if (g_mode_initialized) return;
    g_mode_initialized = true;
    SharedState& s = plugin::shared();
    const DriveMode init_mode =
        g_config.start_mode == StartMode::Manual
            ? DriveMode::Manual
            : (g_config.start_mode == StartMode::RealAuto ? DriveMode::RealAuto : DriveMode::Stock);
    s.manual.store(init_mode == DriveMode::Manual, std::memory_order_relaxed);
    s.drive_mode.store(static_cast<std::uint8_t>(init_mode), std::memory_order_relaxed);
    s.live_auto_sport_mode.store(g_config.auto_sport_mode, std::memory_order_relaxed);
    s.apply_start_gear(init_mode, static_cast<std::uint8_t>(g_config.start_gear), true);
}

using plugin::sv;

// NativeTransmission.ini in the plugins folder, also when VISE's hot reload
// runs us from a shadow copy in plugins\.vise-hot\ (plugin: ini_path_for_module).
std::wstring ini_path() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&ini_path), &self);
    wchar_t buf[MAX_PATH * 2]{};
    const DWORD n = GetModuleFileNameW(self, buf, static_cast<DWORD>(std::size(buf)));
    return plugin::ini_path_for_module(std::wstring_view(buf, n));
}

// For the log: a wide path as UTF-8.
std::string narrow(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

void load_vise_menu_language_fallback(const std::wstring& ini_file) {
    const auto slash = ini_file.find_last_of(L"\\/");
    const std::wstring dir = (slash == std::wstring::npos) ? std::wstring{} : ini_file.substr(0u, slash + 1u);
    const std::wstring settings_path = dir + L"vise-menu-settings.json";
    if (const auto json = plugin::read_text_file(settings_path)) {
        set_host_fallback_lang(parse_vise_menu_language(*json));
    } else {
        set_host_fallback_lang(std::nullopt);
    }
}

void load_config() {
    const std::wstring path = ini_path();
    load_vise_menu_language_fallback(path);
    auto text = plugin::read_text_file(path);
    if (!text) {
        const std::string defaults = default_ini_text();
        if (plugin::write_text_file_atomic(path, defaults)) {
            MT_INFO("created default %s", narrow(path).c_str());
        } else {
            MT_INFO("no %s, using defaults", narrow(path).c_str());
        }
        return;
    }
    if (auto synced = append_missing_ini_keys(*text)) {
        if (plugin::write_text_file_atomic(path, synced->text)) {
            auto join_keys = [](const std::vector<std::string_view>& list) {
                std::string keys;
                for (std::size_t i = 0; i < list.size(); ++i) {
                    if (i > 0) keys += ", ";
                    keys.append(list[i]);
                }
                return keys;
            };
            if (!synced->added_keys.empty()) {
                MT_INFO("appended missing NativeTransmission.ini setting(s): %s",
                        join_keys(synced->added_keys).c_str());
            }
            if (!synced->removed_keys.empty()) {
                MT_INFO("pruned deprecated NativeTransmission.ini setting(s): %s",
                        join_keys(synced->removed_keys).c_str());
            }
            text = std::move(synced->text);
        }
    }
    MT_INFO("settings from %s", narrow(path).c_str());
    auto result = parse_config(*text);
    for (const auto& w : result.warnings) MT_WARN("ini: %s", w.c_str());
    g_config = result.config;
    if (result.bindings_reset) {
        PauseMenuState st;
        st.load_from(g_config);
        const auto updated = update_ini_from_pause_state(*text, st);
        if (updated != *text && mt::plugin::write_text_file_atomic(path, updated)) {
            MT_INFO("rewrote NativeTransmission.ini with valid default controller bindings");
        }
    }
    auto name_or_off = [](std::uint32_t b) { return b ? button_name(b) : std::string_view("off"); };
    const auto up = button_name(g_config.shift_up), down = button_name(g_config.shift_down);
    const auto clutch = name_or_off(g_config.clutch), hands_off = name_or_off(g_config.hands_off);
    const auto gauge_toggle = name_or_off(g_config.gauge_toggle);
    MT_INFO(
        "settings: up=%.*s down=%.*s clutch=%.*s hands_off=%.*s gauge_toggle=%.*s start=%s hud=%d speed=%.*s log=%d",
        static_cast<int>(up.size()), up.data(), static_cast<int>(down.size()), down.data(),
        static_cast<int>(clutch.size()), clutch.data(), static_cast<int>(hands_off.size()), hands_off.data(),
        static_cast<int>(gauge_toggle.size()), gauge_toggle.data(), g_config.start_manual ? "manual" : "auto",
        g_config.hud, static_cast<int>(speed_unit_name(g_config.speed_unit).size()),
        speed_unit_name(g_config.speed_unit).data(), g_config.log);
    if (g_config.input == InputMode::Keyboard) {
        auto key_or_off = [](std::uint8_t k) { return k ? key_name(k) : std::string("off"); };
        MT_INFO(
            "settings: input=keyboard (the pad's up/down/clutch/gauge_toggle above are unused) key_up=%s "
            "key_down=%s key_clutch=%s key_toggle=%s key_gauge=%s",
            key_name(g_config.keys.up).c_str(), key_name(g_config.keys.down).c_str(),
            key_or_off(g_config.keys.clutch).c_str(), key_or_off(g_config.keys.toggle).c_str(),
            key_or_off(g_config.keys.gauge).c_str());
    } else if (g_config.input == InputMode::Auto) {
        MT_INFO("settings: input=auto (both gamepad and keyboard active)");
    } else {
        MT_INFO("settings: input=gamepad");
    }
}

// Compares game memory without faulting if it isn't readable.
// (SEH needs a function without C++ objects that unwind.)
bool bytes_match(const void* at, const void* expected, std::size_t len) {
    __try {
        return std::memcmp(at, expected, len) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool has_capability(std::string_view name) {
    int32_t present = 0;
    return g_host->query_capability(g_host->ctx, sv(name), &present) == VISE_OK && present != 0;
}

// Returns true once the image question is settled (matched or not).
bool check_target_image() {
    vise_target_image_info_v1 info{};
    info.size = sizeof(info);
    const vise_status_t st = g_host->target_image(g_host->ctx, &info);
    if (st == VISE_ERR_UNAVAILABLE) return false;  // not mapped yet: ask again next tick
    if (st != VISE_OK) {
        MT_ERROR("target_image failed (%s); staying idle", vise_status_name(st));
        return true;
    }
    const std::string_view build(info.build.data, info.build.len);
    MT_INFO("game image base=0x%llx size=0x%llx build='%.*s'", static_cast<unsigned long long>(info.base_address),
            static_cast<unsigned long long>(info.image_size), static_cast<int>(build.size()), build.data());
    if (build != game::kSupportedBuild) {
        MT_WARN("unsupported game build '%.*s' (need %.*s); staying idle", static_cast<int>(build.size()), build.data(),
                static_cast<int>(game::kSupportedBuild.size()), game::kSupportedBuild.data());
        return true;
    }
    const auto* fn = reinterpret_cast<const void*>(info.base_address + game::kGearboxUpdateRva);
    const bool prologue_ok = bytes_match(fn, game::kGearboxUpdatePrologue.data(), game::kGearboxUpdatePrologue.size());
    if (prologue_ok) {
        MT_INFO("gearbox prologue OK at base+0x%llx", static_cast<unsigned long long>(game::kGearboxUpdateRva));
    } else {
        MT_INFO("gearbox prologue differs at base+0x%llx; deferring to VISE register_hook chaining",
                static_cast<unsigned long long>(game::kGearboxUpdateRva));
    }
    const bool hooks = has_capability("hooks");
    const bool overlay_draw = has_capability("overlay_draw");
    MT_INFO("capabilities: hooks=%d fibers=%d overlay_draw=%d", hooks, has_capability("fibers"), overlay_draw);
    if (!hooks) {
        MT_WARN("VISE has no hooks capability; staying idle");
        return true;
    }
    const auto base = static_cast<std::uintptr_t>(info.base_address);
    const auto image_size = static_cast<std::size_t>(info.image_size);
    if (!plugin::gearbox_install(g_host, base, image_size)) return true;
    plugin::ecs_init(base, image_size);
    plugin::mid_hooks_install(base, image_size);
    g_gameinput.set_target_image(base, image_size);
    g_engine_pad.set_target_image(base, image_size);
    plugin::vehicle_probe_install(g_host);
    plugin::hud_install(g_host, overlay_draw, ini_path());
    plugin::pause_menu_install(g_host, overlay_draw, ini_path());
    plugin::update_check_start(g_host, overlay_draw, ini_path());
    plugin::game_prompt_install(g_host);
    ensure_start_mode_initialized();
    plugin::keyboard_install(g_host);
    if (g_config.input == InputMode::Keyboard || g_config.input == InputMode::Auto) {
        // Enable keyboard shifting immediately even if GameInput/EnginePad/SDL3 is still waiting.
        plugin::shared().input_ready.store(true, std::memory_order_release);
    }
    g_input_settled = false;  // the input path next, from try_inputs()
    g_kb_pedal_settled = true;
    return true;
}

void try_kb_pedal_hook() {
    if (g_kb_pedal_settled || g_input != &g_engine_pad) return;
    switch (g_gameinput.install_keyboard_only()) {
        case plugin::InstallResult::Installed:
        case plugin::InstallResult::Failed:
            g_kb_pedal_settled = true;
            break;
        case plugin::InstallResult::NotYet:
            break;
    }
}

// Installs the first input path that works (startup step 7). Until one does,
// the plugin never shifts: the hook sees input_ready false.
void try_inputs() {
    if (g_input_settled) return;
    for (plugin::InputSource* in : g_inputs) {
        switch (in->install()) {
            case plugin::InstallResult::Installed: {
                g_input = in;
                g_input_settled = true;
                g_kb_pedal_settled = (g_input != &g_engine_pad);
                ensure_start_mode_initialized();
                SharedState& s = plugin::shared();
                const DriveMode cur_mode = s.current_drive_mode();
                s.input_ready.store(true, std::memory_order_release);
                const std::string how =
                    g_config.input == InputMode::Keyboard
                        ? (g_config.keys.toggle ? "press the " + key_name(g_config.keys.toggle) + " key"
                                                : "no switch key")
                    : g_config.input == InputMode::Auto
                        ? (std::string(button_name(g_config.shift_up)) + " + " +
                           std::string(button_name(g_config.shift_down)) + " or " + key_name(g_config.keys.toggle))
                        : "press " + std::string(button_name(g_config.shift_up)) + " + " +
                              std::string(button_name(g_config.shift_down)) + " together";
                const char* mode_label = cur_mode == DriveMode::Manual
                                             ? "MANUAL"
                                             : (cur_mode == DriveMode::RealAuto ? "Real Auto (PRND)" : "Native Auto");
                MT_INFO("input: %s%s; starting in %s (%s to switch)", in->name(),
                        g_config.input != InputMode::Gamepad ? " + keyboard" : "", mode_label, how.c_str());
                try_kb_pedal_hook();
                return;
            }
            case plugin::InstallResult::NotYet:
                return;  // ask again next tick, before trying a worse path
            case plugin::InstallResult::Failed:
                break;
        }
    }
    g_input_settled = true;
    g_kb_pedal_settled = true;
    if (g_config.input == InputMode::Gamepad) {
        MT_WARN("input: no way to read the pad and hide buttons here; staying in automatic");
    } else {
        MT_INFO("input: no gamepad hook found; keyboard shifting active");
    }
}

void VISE_CALL startup_tick(void* /*user*/, double /*dt*/) {
    if (!g_image_checked) g_image_checked = check_target_image();
    if (g_image_checked) {
        try_inputs();
        try_kb_pedal_hook();
    }
    if (g_image_checked && g_input_settled && g_kb_pedal_settled && vise_handle_valid(g_wait_tick) &&
        g_host != nullptr && g_host->unregister_tick != nullptr) {
        g_host->unregister_tick(g_host->ctx, g_wait_tick);
        g_wait_tick = {};
    }
}

}  // namespace

// For other mods' gauges: the driver's gear as this HUD shows it (-2 park, -1 reverse, 0 neutral, 1.. forward), or
// INT32_MIN while the player isn't driving a supported vehicle. Matches HUD semantics so stalled/engine-off cars
// still report their engaged gear and passengers never leak NPC gears. Find it with GetProcAddress; any thread.
extern "C" __declspec(dllexport) std::int32_t VISE_CALL NativeTransmission_GetDriverGear() {
    const mt::SharedState& s = mt::plugin::shared();
    const std::uint64_t now = mt::plugin::now_ms();
    if (s.vehicle() != mt::InVehicle::Yes || !s.is_driver.load(std::memory_order_relaxed) || !s.hud_probe_fresh(now)) {
        return std::numeric_limits<std::int32_t>::min();
    }
    const mt::DriveMode dmode =
        s.input_ready.load(std::memory_order_relaxed) ? s.current_drive_mode() : mt::DriveMode::Stock;
    return mt::resolve_display_gear(
        dmode, s.driving(now), s.parked.load(std::memory_order_relaxed), s.in_reverse.load(std::memory_order_relaxed),
        s.neutral_gear.load(std::memory_order_relaxed), s.gear.load(std::memory_order_relaxed));
}

// For partner HUDs and companion mods (e.g. DriveLab, Drive HUD): versioned C ABI snapshot
// of gear, drive mode, active assist badges (ABS, ABS-CBC, TCS, ESC, Drift, Burnout, Launch
// Control, Brake Hot/Fade, Jake Brake, Soft Throttle), drivetrain state, RPM, and peak brake
// temperature. Caller sets `out->size = sizeof(NtTelemetryV1)`. Returns 1 on success, 0 on error.
extern "C" __declspec(dllexport) std::int32_t VISE_CALL NativeTransmission_GetTelemetryV1(NtTelemetryV1* out) {
    if (out == nullptr || out->size < sizeof(NtTelemetryV1)) return 0;
    const mt::SharedState& s = mt::plugin::shared();
    const std::uint64_t now = mt::plugin::now_ms();
    constexpr auto kR = std::memory_order_relaxed;
    mt::TelemetrySnapshotInput in{};
    in.in_vehicle = (s.vehicle() == mt::InVehicle::Yes);
    in.is_driver = s.is_driver.load(kR);
    in.probe_fresh = s.hud_probe_fresh(now);
    in.driving = s.driving(now);
    in.drive_mode = s.input_ready.load(kR) ? s.current_drive_mode() : mt::DriveMode::Stock;
    in.raw_gear = s.gear.load(kR);
    in.parked = s.parked.load(kR);
    in.in_reverse = s.in_reverse.load(kR);
    in.neutral = s.neutral_gear.load(kR);
    in.sport = s.sport_active.load(kR);
    in.clutch = s.clutch.load(kR);
    in.temp_manual = s.temp_manual_gear.load(kR) > 0;
    in.limiter_cutting = s.limiter_cutting.load(kR);
    in.abs_active = s.abs_active.load(kR);
    in.abs_cbc_active = s.abs_cbc_active.load(kR);
    in.tcs_active = s.tcs_active.load(kR);
    in.esc_active = s.esc_active.load(kR);
    in.drift_assist_active = s.drift_assist_active.load(kR);
    in.burnout_active = s.burnout_active.load(kR);
    in.launch_staged = s.launch_staged.load(kR);
    in.launch_ready = s.launch_ready.load(kR);
    in.brake_hot_active = s.brake_hot_active.load(kR);
    in.brake_fade_active = s.brake_fade_active.load(kR);
    in.jake_active = s.jake_active.load(kR);
    in.kb_soft_active = s.kb_soft_active.load(kR);
    in.power_slide_active = s.yield_gear_lock.load(kR);
    in.rpm = s.rpm.load();
    in.top_rpm = s.top_rpm.load();
    in.brake_peak_temp_c = s.brake_peak_temp_c.load(kR);
    in.driven_wheel_slip = s.driven_wheel_slip.load();
    *out = mt::build_telemetry_v1(in);
    return 1;
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    static constexpr std::string_view kName = "NativeTransmission";
    static constexpr std::string_view kVersion = MT_VERSION;
    static constexpr std::string_view kAuthor = "0xAuro (from Eq-Transmission-control & Manual-6)";

    if (info != nullptr) {
        info->size = sizeof(*info);
        info->abi_major = VISE_ABI_MAJOR;
        info->abi_minor = VISE_ABI_MINOR;
        info->name = sv(kName);
        info->version = sv(kVersion);
        info->author = sv(kAuthor);
    }
    if (!host_abi_compatible(host)) {
        // No way to log without a compatible host; VISE reports the mismatch itself.
        return VISE_ERR_ABI_MISMATCH;
    }
    g_host = host;
    g_wait_tick = {};
    g_image_checked = false;
    g_input = nullptr;
    g_input_settled = true;
    g_kb_pedal_settled = true;
    g_mode_initialized = false;
    mt::plugin::log_init(host);
    MT_INFO("v%s loading (VISE ABI %u.%u)", MT_VERSION, host->abi_major, host->abi_minor);

    load_config();
    mt::plugin::set_config(g_config);
    mt::plugin::shared().gauge_mode.store(static_cast<std::int8_t>(g_config.hud_start_mode), std::memory_order_relaxed);

    g_image_checked = check_target_image();
    if (!g_image_checked) MT_INFO("game image not matched yet; checking again from the script tick");
    try_inputs();
    try_kb_pedal_hook();
    if (!g_image_checked || !g_input_settled || !g_kb_pedal_settled) {
        host->register_tick(host->ctx, &startup_tick, nullptr, &g_wait_tick);
    }
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (vise_handle_valid(g_wait_tick) && host != nullptr && host->unregister_tick != nullptr) {
        host->unregister_tick(host->ctx, g_wait_tick);
    }
    g_wait_tick = {};
    g_gameinput.uninstall_keyboard_only();
    if (g_input != nullptr) g_input->uninstall();
    g_input = nullptr;
    if (!mt::plugin::minhook_hooks_retained().load(std::memory_order_acquire)) {
        MH_Uninitialize();
    }
    mt::plugin::shared().input_ready.store(false, std::memory_order_relaxed);
    mt::plugin::keyboard_shutdown(host);
    mt::plugin::game_prompt_shutdown(host);
    mt::plugin::update_check_shutdown(host);
    mt::plugin::pause_menu_shutdown(host);
    mt::plugin::hud_shutdown(host);
    mt::plugin::vehicle_probe_shutdown(host);
    mt::plugin::gearbox_shutdown(host);
    mt::plugin::mid_hooks_remove();
    g_image_checked = false;
    g_input_settled = true;
    g_kb_pedal_settled = true;
    g_mode_initialized = false;
    MT_INFO("unloaded");
    mt::plugin::log_init(nullptr);
    g_host = nullptr;
}
