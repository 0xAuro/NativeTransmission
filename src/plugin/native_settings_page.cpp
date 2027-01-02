#include "plugin/native_settings_page.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "core/hud_layout.hpp"
#include "core/lang.hpp"
#include "core/pause_menu_logic.hpp"
#include "core/settings_lang.hpp"
#include "plugin/host_log.hpp"
#include "plugin/hud.hpp"
#include "plugin/plugin_state.hpp"

namespace mt::plugin {
namespace {

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

constexpr std::uint32_t kRowKindBool = 0u;
constexpr std::uint32_t kRowKindInt = 1u;
constexpr std::uint32_t kRowKindFloat = 2u;
constexpr std::uint32_t kRowKindList = 3u;
constexpr std::uint32_t kRowKindAction = 4u;

constexpr std::size_t kGameUiOffSize = 0u;
constexpr std::size_t kGameUiOffCtx = 16u;
constexpr std::size_t kGameUiOffPageCreate = 792u;
constexpr std::size_t kGameUiOffPageDestroy = 800u;
constexpr std::size_t kGameUiOffTabAdd = 808u;
constexpr std::size_t kGameUiOffSectionAdd = 816u;
constexpr std::size_t kGameUiOffRowAdd = 824u;
constexpr std::size_t kGameUiOffRowSetInt = 832u;
constexpr std::size_t kGameUiOffRowSetFloat = 840u;
constexpr std::size_t kGameUiOffRowPoll = 856u;
constexpr std::size_t kGameUiOffPageOpen = 864u;
constexpr std::size_t kGameUiOffPageIsOpen = 872u;
constexpr std::size_t kGameUiOffRowSetHelp = 880u;
constexpr std::size_t kGameUiOffPageGetFocusedRow = 888u;
constexpr std::size_t kGameUiOffPageSelectTab = 896u;
constexpr std::size_t kGameUiMinSize = kGameUiOffPageIsOpen + sizeof(void*);
constexpr std::size_t kGameUiExtendedSize = kGameUiOffPageSelectTab + sizeof(void*);

constexpr auto kOpenGrace = std::chrono::milliseconds(1500);
constexpr float kPreviewHoldSec = 2.2f;
constexpr float kPreviewFadeSec = 0.45f;

struct SettingsRowDesc {
    std::uint32_t size = sizeof(SettingsRowDesc);
    std::uint32_t kind = 0u;
    const char* label = nullptr;
    const char* help = nullptr;
    std::int32_t int_value = 0;
    std::int32_t int_min = 0;
    std::int32_t int_max = 0;
    std::int32_t int_step = 1;
    std::int32_t int_default = 0;
    float float_value = 0.0f;
    float float_min = 0.0f;
    float float_max = 0.0f;
    float float_step = 0.1f;
    float float_default = 0.0f;
    const char* const* options = nullptr;
    std::uint32_t option_count = 0u;
    std::uint32_t flags = 0u;
};

static_assert(sizeof(SettingsRowDesc) == 80u, "SettingsRowDesc must match VISE C ABI");
static_assert(offsetof(SettingsRowDesc, label) == 8u);
static_assert(offsetof(SettingsRowDesc, int_value) == 24u);
static_assert(offsetof(SettingsRowDesc, float_value) == 44u);
static_assert(offsetof(SettingsRowDesc, options) == 64u);
static_assert(offsetof(SettingsRowDesc, option_count) == 72u);

using GetGameUiApiFn = int(VISE_CALL*)(void* out_api, std::uint32_t api_size);
using PageCreateFn = vise_status_t(VISE_CALL*)(void* ctx, const char* title, std::uint32_t* out_page_id);
using PageDestroyFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t page_id);
using TabAddFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t page_id, const char* label,
                                           std::uint32_t* out_tab_id);
using SectionAddFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t tab_id, const char* label,
                                               std::uint32_t* out_section_id);
using RowAddFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t section_id, const SettingsRowDesc* desc,
                                           std::uint32_t* out_row_id);
using RowSetIntFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t row_id, std::int32_t value);
using RowSetFloatFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t row_id, float value);
using RowPollFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t row_id, std::int32_t* out_int, float* out_float,
                                            std::int32_t* out_changed);
using PageOpenFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t page_id);
using PageIsOpenFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t page_id, std::int32_t* out_open);
using RowSetHelpFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t row_id, const char* help);
using PageGetFocusedRowFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t page_id, std::uint32_t* out_row_id);
using PageSelectTabFn = vise_status_t(VISE_CALL*)(void* ctx, std::uint32_t page_id, std::uint32_t tab_id);

struct SettingsPagesApi {
    void* ctx = nullptr;
    PageCreateFn page_create = nullptr;
    PageDestroyFn page_destroy = nullptr;
    TabAddFn tab_add = nullptr;
    SectionAddFn section_add = nullptr;
    RowAddFn row_add = nullptr;
    RowSetIntFn row_set_int = nullptr;
    RowSetFloatFn row_set_float = nullptr;
    RowPollFn row_poll = nullptr;
    PageOpenFn page_open = nullptr;
    PageIsOpenFn page_is_open = nullptr;
    RowSetHelpFn row_set_help = nullptr;
    PageGetFocusedRowFn page_get_focused_row = nullptr;
    PageSelectTabFn page_select_tab = nullptr;

    [[nodiscard]] bool valid() const noexcept {
        return ctx && page_create && page_destroy && tab_add && section_add && row_add && row_set_int &&
               row_set_float && row_poll && page_open && page_is_open;
    }
};

template <typename T>
T read_field(const std::byte* base, std::size_t off) noexcept {
    T v{};
    std::memcpy(&v, base + off, sizeof(T));
    return v;
}

bool resolve_settings_pages_api(SettingsPagesApi& out) noexcept {
    out = {};
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    if (!core) return false;
    const auto get_api = reinterpret_cast<GetGameUiApiFn>(GetProcAddress(core, "vise_core_get_gameui_api"));
    if (!get_api) return false;
    alignas(8) std::array<std::byte, kGameUiExtendedSize> buf{};
    if (get_api(buf.data(), static_cast<std::uint32_t>(buf.size())) == 0) return false;
    const std::uint32_t reported_size = read_field<std::uint32_t>(buf.data(), kGameUiOffSize);
    if (reported_size < kGameUiMinSize || reported_size > buf.size()) return false;
    out.ctx = read_field<void*>(buf.data(), kGameUiOffCtx);
    out.page_create = read_field<PageCreateFn>(buf.data(), kGameUiOffPageCreate);
    out.page_destroy = read_field<PageDestroyFn>(buf.data(), kGameUiOffPageDestroy);
    out.tab_add = read_field<TabAddFn>(buf.data(), kGameUiOffTabAdd);
    out.section_add = read_field<SectionAddFn>(buf.data(), kGameUiOffSectionAdd);
    out.row_add = read_field<RowAddFn>(buf.data(), kGameUiOffRowAdd);
    out.row_set_int = read_field<RowSetIntFn>(buf.data(), kGameUiOffRowSetInt);
    out.row_set_float = read_field<RowSetFloatFn>(buf.data(), kGameUiOffRowSetFloat);
    out.row_poll = read_field<RowPollFn>(buf.data(), kGameUiOffRowPoll);
    out.page_open = read_field<PageOpenFn>(buf.data(), kGameUiOffPageOpen);
    out.page_is_open = read_field<PageIsOpenFn>(buf.data(), kGameUiOffPageIsOpen);
    if (reported_size >= kGameUiOffRowSetHelp + sizeof(void*)) {
        out.row_set_help = read_field<RowSetHelpFn>(buf.data(), kGameUiOffRowSetHelp);
    }
    if (reported_size >= kGameUiOffPageGetFocusedRow + sizeof(void*)) {
        out.page_get_focused_row = read_field<PageGetFocusedRowFn>(buf.data(), kGameUiOffPageGetFocusedRow);
    }
    if (reported_size >= kGameUiOffPageSelectTab + sizeof(void*)) {
        out.page_select_tab = read_field<PageSelectTabFn>(buf.data(), kGameUiOffPageSelectTab);
    }
    return out.valid();
}

// ---- Option list identifiers (resolved per active Lang when building page) ---

enum class OptionListKind : std::uint8_t {
    None = 0,
    StartMode,
    StartGear,
    EngineBrake,
    BrakeFade,
    BrakeFadeFb,
    LaunchMode,
    LaunchTrigger,
    RevLimiter,
    ExhaustFlame,
    ExhaustDynamics,
    ExhaustSmoke,
    AssistLevel,
    DriftAssist,
    TriggerFeedback,
    TruckMode,
    SpeedUnit,
    HudStart,
    HudTheme,
    HudColor,
    HudFont,
    HudBadgeStyle,
    HudBadgeColor,
    TempUnit,
    PowerUnit,
    InputMode,
    OverRev,
    PadOpt,
    PadReq,
    PadModeSwitch,
    KeyOpt,
    KeyReq,
    Language,
};

struct DynamicOptionArrays {
    std::array<const char*, 22> over_rev{};
    std::array<const char*, 13> pad_opt{};
    std::array<const char*, 3> pad_mode_switch{};
    std::array<const char*, 25> key_opt{};
    std::array<const char*, kLangCount + 1u> language{};
};

constexpr std::int32_t input_mode_to_opt_idx(InputMode m) noexcept {
    switch (m) {
        case InputMode::Auto:
            return 0;
        case InputMode::Gamepad:
            return 1;
        case InputMode::Keyboard:
            return 2;
    }
    return 0;
}

constexpr InputMode opt_idx_to_input_mode(std::int32_t idx) noexcept {
    switch (idx) {
        case 0:
            return InputMode::Auto;
        case 1:
            return InputMode::Gamepad;
        case 2:
            return InputMode::Keyboard;
        default:
            return InputMode::Auto;
    }
}

// Native Scaleform input_icons.gfx tokens (~INPUT_FRONTEND_*~). The game's
// text formatter (type 5 -> Main_Button_%d) resolves each token through
// CControl and renders the live icon for whichever controller family the port
// loads into input_icons.gfx (Xbox, PlayStation, or Switch).
constexpr std::array<std::uint32_t, 13> kPadOptionBits = {
    0u,          button::kA,    button::kB,    button::kX,     button::kY,  button::kLB, button::kRB,
    button::kUp, button::kDown, button::kLeft, button::kRight, button::kLS, button::kRS,
};
constexpr std::array<const char*, 13> kPadOptionLabels = {
    "Off",
    "~INPUT_FRONTEND_ACCEPT~",
    "~INPUT_FRONTEND_CANCEL~",
    "~INPUT_FRONTEND_X~",
    "~INPUT_FRONTEND_Y~",
    "~INPUT_FRONTEND_LB~",
    "~INPUT_FRONTEND_RB~",
    "~INPUT_FRONTEND_UP~",
    "~INPUT_FRONTEND_DOWN~",
    "~INPUT_FRONTEND_LEFT~",
    "~INPUT_FRONTEND_RIGHT~",
    "~INPUT_FRONTEND_LS~",
    "~INPUT_FRONTEND_RS~",
};
constexpr std::array<std::uint32_t, 12> kPadReqOptionBits = {
    button::kA,  button::kB,    button::kX,    button::kY,     button::kLB, button::kRB,
    button::kUp, button::kDown, button::kLeft, button::kRight, button::kLS, button::kRS,
};
constexpr std::array<const char*, 12> kPadReqOptionLabels = {
    "~INPUT_FRONTEND_ACCEPT~", "~INPUT_FRONTEND_CANCEL~", "~INPUT_FRONTEND_X~",  "~INPUT_FRONTEND_Y~",
    "~INPUT_FRONTEND_LB~",     "~INPUT_FRONTEND_RB~",     "~INPUT_FRONTEND_UP~", "~INPUT_FRONTEND_DOWN~",
    "~INPUT_FRONTEND_LEFT~",   "~INPUT_FRONTEND_RIGHT~",  "~INPUT_FRONTEND_LS~", "~INPUT_FRONTEND_RS~",
};
constexpr std::array<std::uint32_t, 3> kPadModeSwitchOptionBits = {
    0u,
    button::kA,
    button::kRS,
};
constexpr std::array<const char*, 3> kPadModeSwitchOptionLabels = {
    "Off",
    "~INPUT_FRONTEND_ACCEPT~",
    "~INPUT_FRONTEND_RS~",
};

constexpr std::int32_t pad_mode_switch_bit_to_idx(std::uint32_t bit) noexcept {
    for (std::size_t i = 0; i < kPadModeSwitchOptionBits.size(); ++i) {
        if (kPadModeSwitchOptionBits[i] == bit) return static_cast<std::int32_t>(i);
    }
    return 0;
}

constexpr std::string_view native_pad_blip(std::uint32_t bit) noexcept {
    switch (bit) {
        case button::kA:
            return "~INPUT_FRONTEND_ACCEPT~";
        case button::kB:
            return "~INPUT_FRONTEND_CANCEL~";
        case button::kX:
            return "~INPUT_FRONTEND_X~";
        case button::kY:
            return "~INPUT_FRONTEND_Y~";
        case button::kLB:
            return "~INPUT_FRONTEND_LB~";
        case button::kRB:
            return "~INPUT_FRONTEND_RB~";
        case button::kUp:
            return "~INPUT_FRONTEND_UP~";
        case button::kDown:
            return "~INPUT_FRONTEND_DOWN~";
        case button::kLeft:
            return "~INPUT_FRONTEND_LEFT~";
        case button::kRight:
            return "~INPUT_FRONTEND_RIGHT~";
        case button::kLS:
            return "~INPUT_FRONTEND_LS~";
        case button::kRS:
            return "~INPUT_FRONTEND_RS~";
        case button::kMenu:
            return "~INPUT_FRONTEND_PAUSE~";
        case button::kView:
            return "~INPUT_FRONTEND_SELECT~";
        default:
            return "Off";
    }
}

std::string resolve_native_help_token(std::string_view tok, const Config& cfg, bool is_pad,
                                      const LocalizedOptions& opts) {
    const auto pad_or_off = [&](std::uint32_t bit) -> std::string {
        return bit != 0u ? std::string(native_pad_blip(bit)) : std::string(opts.off);
    };
    const auto key_or_off = [&](std::uint8_t vk) -> std::string {
        return vk != 0u ? key_name(vk) : std::string(opts.off);
    };
    if (tok == "shift_up") return pad_or_off(cfg.shift_up);
    if (tok == "shift_down") return pad_or_off(cfg.shift_down);
    if (tok == "pad_clutch") return pad_or_off(cfg.clutch);
    if (tok == "hands_off") return pad_or_off(cfg.hands_off);
    if (tok == "gauge_pad") return pad_or_off(cfg.gauge_toggle);
    if (tok == "rb") return pad_or_off(button::kRB);
    if (tok == "rs") return pad_or_off(button::kRS);
    if (tok == "a") return pad_or_off(button::kA);
    if (tok == "b") return pad_or_off(button::kB);
    if (tok == "dpad_down") return "~INPUT_FRONTEND_DOWN~";
    if (tok == "dpad_lr")
        return is_pad ? "~INPUT_FRONTEND_LEFT~ / ~INPUT_FRONTEND_RIGHT~" : std::string(opts.left_right);
    if (tok == "key_up") return key_or_off(cfg.keys.up);
    if (tok == "key_down") return key_or_off(cfg.keys.down);
    if (tok == "key_park") return key_or_off(cfg.keys.park);
    if (tok == "key_clutch") return key_or_off(cfg.keys.clutch);
    if (tok == "key_toggle") return key_or_off(cfg.keys.toggle);
    if (tok == "key_gauge") return key_or_off(cfg.keys.gauge);
    if (tok == "key_w") return "W";
    if (tok == "key_n") return "N";
    if (tok == "key_l") return "L";
    if (tok == "key_k") return "K";
    if (!is_pad) {
        if (tok == "accept") return "Enter";
        if (tok == "back") return "Esc";
        if (tok == "pos_key") return "X";
        if (tok == "fast_step") return "Shift";
        if (tok == "throttle") return "W";
        if (tok == "brake") return "S";
        if (tok == "handbrake") return "Space";
        if (tok == "active_shift_up") return key_or_off(cfg.keys.up);
        if (tok == "active_shift_down") return key_or_off(cfg.keys.down);
        if (tok == "clutch") return key_or_off(cfg.keys.clutch);
        return std::string(tok);
    }
    if (tok == "accept") return "~INPUT_FRONTEND_ACCEPT~";
    if (tok == "back") return "~INPUT_FRONTEND_CANCEL~";
    if (tok == "pos_key") return "~INPUT_FRONTEND_X~";
    if (tok == "fast_step") return "~INPUT_FRONTEND_ACCEPT~";
    if (tok == "throttle") return "~INPUT_VEH_ACCELERATE~";
    if (tok == "brake") return "~INPUT_VEH_BRAKE~";
    if (tok == "handbrake") return "~INPUT_VEH_HANDBRAKE~";
    if (tok == "active_shift_up") return pad_or_off(cfg.shift_up);
    if (tok == "active_shift_down") return pad_or_off(cfg.shift_down);
    if (tok == "clutch") return pad_or_off(cfg.clutch);
    return std::string(tok);
}

std::string expand_native_help_tokens(std::string_view src, const Config& cfg, bool is_pad,
                                      const LocalizedOptions& opts) {
    std::string out;
    out.reserve(src.size() + 24u);
    std::size_t pos = 0u;
    while (pos < src.size()) {
        const std::size_t open = src.find('{', pos);
        if (open == std::string_view::npos) {
            out.append(src.substr(pos));
            break;
        }
        out.append(src.substr(pos, open - pos));
        const std::size_t close = src.find('}', open + 1u);
        if (close == std::string_view::npos) {
            out.append(src.substr(open));
            break;
        }
        out.append(resolve_native_help_token(src.substr(open + 1u, close - open - 1u), cfg, is_pad, opts));
        pos = close + 1u;
    }
    return out;
}

void clamp_utf8_help_budget(std::string& out) {
    constexpr std::size_t kMaxHelpBytes = 254u;
    if (out.size() <= kMaxHelpBytes) return;
    std::size_t cut = kMaxHelpBytes;
    while (cut > 0u && (static_cast<unsigned char>(out[cut]) & 0xC0u) == 0x80u) --cut;
    const std::size_t last_tilde = out.rfind('~', cut > 0u ? cut - 1u : 0u);
    if (last_tilde != std::string::npos) {
        std::size_t tilde_count = 0u;
        for (std::size_t i = 0u; i < cut; ++i) {
            if (out[i] == '~') ++tilde_count;
        }
        if ((tilde_count & 1u) != 0u) cut = last_tilde;
    }
    out.resize(cut);
}

std::string build_live_help_text(PauseRow row, const Config& cfg, Lang lang) {
    const bool is_pad = (cfg.input != InputMode::Keyboard);
    const SettingsStrings& strings = settings_strings(lang);
    std::string out;
    if (const auto row_id = localized_row_id_for(row)) {
        const auto idx = static_cast<std::size_t>(*row_id);
        out = expand_native_help_tokens(strings.rows[idx].help, cfg, is_pad, strings.options);
    } else if (const auto layout = localized_hud_layout_row(lang, row)) {
        out = expand_native_help_tokens(layout->help, cfg, is_pad, strings.options);
    }
    clamp_utf8_help_budget(out);
    return out;
}

struct NativeWidgetPosSpec {
    PauseRow mode_row;
    PauseRow x_row;
    PauseRow y_row;
    float Config::* x_member;
    float Config::* y_member;
    HudRect HudLayout::* rect_member;
    HudLayoutHighlight hl;
    const char* section;
};

constexpr std::array<NativeWidgetPosSpec, 13> kNativeWidgetPos = {{
    {PauseRow::PosSpeedMode, PauseRow::PosSpeedX, PauseRow::PosSpeedY, &Config::hud_speed_x, &Config::hud_speed_y,
     &HudLayout::speed, HudLayoutHighlight::Speed, "SPEEDOMETER"},
    {PauseRow::PosSpeedUnitMode, PauseRow::PosSpeedUnitX, PauseRow::PosSpeedUnitY, &Config::hud_speed_unit_x,
     &Config::hud_speed_unit_y, &HudLayout::speed_unit, HudLayoutHighlight::SpeedUnit, "SPEED UNIT"},
    {PauseRow::PosShiftLightMode, PauseRow::PosShiftLightX, PauseRow::PosShiftLightY, &Config::hud_shift_light_x,
     &Config::hud_shift_light_y, &HudLayout::shift_light, HudLayoutHighlight::ShiftLight, "SHIFT LIGHT"},
    {PauseRow::PosPedalsMode, PauseRow::PosPedalsX, PauseRow::PosPedalsY, &Config::hud_pedals_x, &Config::hud_pedals_y,
     &HudLayout::pedals, HudLayoutHighlight::Pedals, "PEDAL BARS"},
    {PauseRow::PosBadgesMode, PauseRow::PosBadgesX, PauseRow::PosBadgesY, &Config::hud_badges_x, &Config::hud_badges_y,
     &HudLayout::badges, HudLayoutHighlight::Badges, "STATUS BADGES"},
    {PauseRow::PosTelemetryMode, PauseRow::PosTelemetryX, PauseRow::PosTelemetryY, &Config::hud_telemetry_x,
     &Config::hud_telemetry_y, &HudLayout::telemetry_stack, HudLayoutHighlight::TelemetryWidgets, "TELEMETRY STACK"},
    {PauseRow::PosBoostMode, PauseRow::PosBoostX, PauseRow::PosBoostY, &Config::hud_boost_x, &Config::hud_boost_y,
     &HudLayout::boost, HudLayoutHighlight::Boost, "BOOST GAUGE"},
    {PauseRow::PosFuelMode, PauseRow::PosFuelX, PauseRow::PosFuelY, &Config::hud_fuel_x, &Config::hud_fuel_y,
     &HudLayout::fuel, HudLayoutHighlight::Fuel, "FUEL GAUGE"},
    {PauseRow::PosSensorsMode, PauseRow::PosSensorsX, PauseRow::PosSensorsY, &Config::hud_sensors_x,
     &Config::hud_sensors_y, &HudLayout::sensors, HudLayoutHighlight::Sensors, "ENGINE SENSORS"},
    {PauseRow::PosDriftMode, PauseRow::PosDriftX, PauseRow::PosDriftY, &Config::hud_drift_x, &Config::hud_drift_y,
     &HudLayout::drift, HudLayoutHighlight::Drift, "DRIFT TELEMETRY"},
    {PauseRow::PosGforceMode, PauseRow::PosGforceX, PauseRow::PosGforceY, &Config::hud_gforce_x, &Config::hud_gforce_y,
     &HudLayout::gforce, HudLayoutHighlight::Gforce, "G-FORCE GLOBE"},
    {PauseRow::PosDragMode, PauseRow::PosDragX, PauseRow::PosDragY, &Config::hud_drag_x, &Config::hud_drag_y,
     &HudLayout::drag, HudLayoutHighlight::Drag, "DRAG TIMERS"},
    {PauseRow::PosGearOnlyMode, PauseRow::PosGearOnlyX, PauseRow::PosGearOnlyY, &Config::hud_gear_only_x,
     &Config::hud_gear_only_y, &HudLayout::gear_only, HudLayoutHighlight::GearOnly, "MINIMAL GAUGE (GEAR ONLY)"},
}};

struct NativeWidgetScaleSpec {
    PauseRow row;
    float Config::* member;
};

constexpr std::array<NativeWidgetScaleSpec, 13> kNativeWidgetScale = {{
    {PauseRow::PosCoreScale, &Config::hud_core_scale},
    {PauseRow::PosSpeedScale, &Config::hud_speed_scale},
    {PauseRow::PosSpeedUnitScale, &Config::hud_speed_unit_scale},
    {PauseRow::PosShiftLightScale, &Config::hud_shift_light_scale},
    {PauseRow::PosPedalsScale, &Config::hud_pedals_scale},
    {PauseRow::PosBadgesScale, &Config::hud_badges_scale},
    {PauseRow::PosBoostScale, &Config::hud_boost_scale},
    {PauseRow::PosFuelScale, &Config::hud_fuel_scale},
    {PauseRow::PosSensorsScale, &Config::hud_sensors_scale},
    {PauseRow::PosDriftScale, &Config::hud_drift_scale},
    {PauseRow::PosGforceScale, &Config::hud_gforce_scale},
    {PauseRow::PosDragScale, &Config::hud_drag_scale},
    {PauseRow::PosGearOnlyScale, &Config::hud_gear_only_scale},
}};

HudLayout compute_preview_layout(const Config& c, float vw, float vh) noexcept {
    return compute_hud_layout(std::max(640.0f, vw), std::max(360.0f, vh), c, c.hud_boost_gauge, c.hud_fuel_gauge,
                              c.hud_engine_sensors, c.hud_drift_telemetry, c.hud_gforce_globe, c.hud_drag_timers);
}

constexpr std::array<const char*, 22> kOverRevOpts = {
    "Off",   "1.00x", "1.05x", "1.10x", "1.15x", "1.20x", "1.25x", "1.30x", "1.35x", "1.40x", "1.45x",
    "1.50x", "1.55x", "1.60x", "1.65x", "1.70x", "1.75x", "1.80x", "1.85x", "1.90x", "1.95x", "2.00x",
};

constexpr std::array<std::uint8_t, 25> kKeyOptionVks = {
    0u,
    key::kLBracket,
    key::kRBracket,
    key::kP,
    key::kMinus,
    key::kEquals,
    key::k0,
    key::kMouse4,
    key::kMouse5,
    key::kMouse3,
    'E',
    'Q',
    'R',
    'F',
    'Z',
    'X',
    'C',
    'V',
    'G',
    'H',
    key::kPgUp,
    key::kPgDn,
    key::kNumAdd,
    key::kNumSub,
    key::kUp,
};
constexpr std::array<const char*, 25> kKeyOptionLabels = {
    "Off", "[", "]", "P", "-", "=", "0", "Mouse4", "Mouse5", "Mouse3", "E",    "Q",  "R",
    "F",   "Z", "X", "C", "V", "G", "H", "PgUp",   "PgDn",   "Num+",   "Num-", "Up",
};
constexpr std::array<const char*, 24> kKeyReqOptionLabels = {
    "[", "]", "P", "-", "=", "0", "Mouse4", "Mouse5", "Mouse3", "E",    "Q",    "R",
    "F", "Z", "X", "C", "V", "G", "H",      "PgUp",   "PgDn",   "Num+", "Num-", "Up",
};

int over_rev_to_idx(float v) noexcept {
    if (v <= 0.0f) return 0;
    const float c = std::clamp(v, 1.0f, 2.0f);
    return 1 + static_cast<int>(std::lround((c - 1.0f) / 0.05f));
}
float idx_to_over_rev(int idx) noexcept {
    if (idx <= 0) return 0.0f;
    const int s = std::clamp(idx, 1, 21);
    return 1.0f + static_cast<float>(s - 1) * 0.05f;
}

int hud_start_to_idx(GaugeMode m) noexcept {
    if (m == GaugeMode::Full) return 0;
    if (m == GaugeMode::GearOnly) return 1;
    return 2;
}
GaugeMode idx_to_hud_start(int idx) noexcept {
    if (idx == 0) return GaugeMode::Full;
    if (idx == 1) return GaugeMode::GearOnly;
    return GaugeMode::Off;
}

int pad_bit_to_idx(std::uint32_t bit, bool allow_off) noexcept {
    if (allow_off) {
        for (std::size_t i = 0; i < kPadOptionBits.size(); ++i) {
            if (kPadOptionBits[i] == bit) return static_cast<int>(i);
        }
        return 0;
    }
    for (std::size_t i = 0; i < kPadReqOptionBits.size(); ++i) {
        if (kPadReqOptionBits[i] == bit) return static_cast<int>(i);
    }
    return 0;
}

int key_vk_to_idx(std::uint8_t vk, bool allow_off) noexcept {
    const std::size_t start = allow_off ? 0u : 1u;
    for (std::size_t i = start; i < kKeyOptionVks.size(); ++i) {
        if (kKeyOptionVks[i] == vk) return static_cast<int>(i - start);
    }
    return 0;
}

std::int32_t pct_from_frac(float frac, int lo, int hi) noexcept {
    return std::clamp(static_cast<std::int32_t>(std::lround(frac * 100.0f)), lo, hi);
}

// ---- Row registry & Config <-> Native value mapping --------------------------

struct RowBinding {
    PauseRow row = PauseRow::StartManual;
    std::uint32_t row_id = 0u;
    std::uint32_t kind = kRowKindBool;
    bool triggers_hud_preview = false;
    HudLayoutHighlight preview_hl = HudLayoutHighlight::None;
    std::string last_help;
};

struct RowSpec {
    PauseRow row = PauseRow::StartManual;
    std::uint32_t kind = kRowKindBool;
    std::int32_t int_min = 0;
    std::int32_t int_max = 1;
    std::int32_t int_step = 1;
    float float_min = 0.0f;
    float float_max = 1.0f;
    float float_step = 0.1f;
    OptionListKind option_list = OptionListKind::None;
    bool triggers_hud_preview = false;
    HudLayoutHighlight preview_hl = HudLayoutHighlight::None;
};

struct OptionSlice {
    const char* const* ptrs = nullptr;
    std::uint32_t count = 0u;
};

DynamicOptionArrays build_dynamic_options(Lang lang) noexcept {
    const auto& opts = settings_strings(lang).options;
    DynamicOptionArrays dyn{};
    dyn.over_rev = kOverRevOpts;
    dyn.over_rev[0] = opts.off;
    dyn.pad_opt = kPadOptionLabels;
    dyn.pad_opt[0] = opts.off;
    dyn.pad_mode_switch = kPadModeSwitchOptionLabels;
    dyn.pad_mode_switch[0] = opts.off;
    dyn.key_opt = kKeyOptionLabels;
    dyn.key_opt[0] = opts.off;
    dyn.language = language_picker_options(lang);
    return dyn;
}

template <std::size_t N>
constexpr OptionSlice slice_of(const std::array<const char*, N>& arr) noexcept {
    return {arr.data(), static_cast<std::uint32_t>(N)};
}

OptionSlice resolve_option_slice(OptionListKind kind, const LocalizedOptions& opts,
                                 const DynamicOptionArrays& dyn) noexcept {
    switch (kind) {
        case OptionListKind::StartMode:
            return slice_of(opts.start_mode);
        case OptionListKind::StartGear:
            return slice_of(opts.start_gear);
        case OptionListKind::EngineBrake:
            return slice_of(opts.engine_brake);
        case OptionListKind::BrakeFade:
            return slice_of(opts.brake_fade);
        case OptionListKind::BrakeFadeFb:
            return slice_of(opts.brake_fade_fb);
        case OptionListKind::LaunchMode:
            return slice_of(opts.launch_mode);
        case OptionListKind::LaunchTrigger:
            return slice_of(opts.launch_trigger);
        case OptionListKind::RevLimiter:
            return slice_of(opts.rev_limiter);
        case OptionListKind::ExhaustFlame:
            return slice_of(opts.exhaust_flame);
        case OptionListKind::ExhaustDynamics:
            return slice_of(opts.exhaust_dynamics);
        case OptionListKind::ExhaustSmoke:
            return slice_of(opts.exhaust_smoke);
        case OptionListKind::AssistLevel:
            return slice_of(opts.assist_level);
        case OptionListKind::DriftAssist:
            return slice_of(opts.drift_assist);
        case OptionListKind::TriggerFeedback:
            return slice_of(opts.trigger_feedback);
        case OptionListKind::TruckMode:
            return slice_of(opts.truck_mode);
        case OptionListKind::SpeedUnit:
            return slice_of(opts.speed_unit);
        case OptionListKind::HudStart:
            return slice_of(opts.hud_start);
        case OptionListKind::HudTheme:
            return slice_of(opts.hud_theme);
        case OptionListKind::HudColor:
            return slice_of(opts.hud_color);
        case OptionListKind::HudFont:
            return slice_of(opts.hud_font);
        case OptionListKind::HudBadgeStyle:
            return slice_of(opts.hud_badge_style);
        case OptionListKind::HudBadgeColor:
            return slice_of(opts.hud_badge_color);
        case OptionListKind::TempUnit:
            return slice_of(opts.temp_unit);
        case OptionListKind::PowerUnit:
            return slice_of(opts.power_unit);
        case OptionListKind::InputMode:
            return slice_of(opts.input_mode);
        case OptionListKind::OverRev:
            return slice_of(dyn.over_rev);
        case OptionListKind::PadOpt:
            return slice_of(dyn.pad_opt);
        case OptionListKind::PadReq:
            return slice_of(kPadReqOptionLabels);
        case OptionListKind::PadModeSwitch:
            return slice_of(dyn.pad_mode_switch);
        case OptionListKind::KeyOpt:
            return slice_of(dyn.key_opt);
        case OptionListKind::KeyReq:
            return slice_of(kKeyReqOptionLabels);
        case OptionListKind::Language:
            return slice_of(dyn.language);
        case OptionListKind::None:
        default:
            return {};
    }
}

std::int32_t read_int_from_config(PauseRow row, const Config& c) noexcept {
    switch (row) {
        case PauseRow::StartManual:
            return static_cast<std::int32_t>(c.start_mode);
        case PauseRow::RealAutoMode:
            return c.real_auto_mode ? 1 : 0;
        case PauseRow::StartGear:
            return static_cast<std::int32_t>(c.start_gear);
        case PauseRow::RequireClutchToShift:
            return c.require_clutch_to_shift ? 1 : 0;
        case PauseRow::AutoDownshiftFirst:
            return c.auto_downshift_first ? 1 : 0;
        case PauseRow::ReverseLockoutMoving:
            return c.reverse_lockout_moving ? 1 : 0;
        case PauseRow::AutoParkServiceMenu:
            return c.auto_park_service_menu ? 1 : 0;
        case PauseRow::ClutchBite:
            return pct_from_frac(c.clutch_bite, 10, 90);
        case PauseRow::RevRetention:
            return c.rev_retention ? 1 : 0;
        case PauseRow::OverRevLimit:
            return over_rev_to_idx(c.over_rev_limit);
        case PauseRow::AutoFastShifts:
            return c.auto_fast_shifts ? 1 : 0;
        case PauseRow::AutoTempManual:
            return c.auto_temp_manual ? 1 : 0;
        case PauseRow::AutoHoldGear:
            return c.auto_hold_gear ? 1 : 0;
        case PauseRow::AutoSportMode:
            return c.auto_sport_mode ? 1 : 0;
        case PauseRow::IdleCreep:
            return c.idle_creep ? 1 : 0;
        case PauseRow::ShiftThrottleCut:
            return c.shift_throttle_cut ? 1 : 0;
        case PauseRow::ShiftThrottleCutMs:
            return static_cast<std::int32_t>(c.shift_throttle_cut_ms);
        case PauseRow::FastManualShifts:
            return c.fast_manual_shifts ? 1 : 0;
        case PauseRow::EngineBraking:
            return static_cast<std::int32_t>(c.engine_braking);
        case PauseRow::EngineBrakingInAutoD:
            return c.engine_braking_in_auto_d ? 1 : 0;
        case PauseRow::AutoBrakeLights:
            return c.auto_brake_lights ? 1 : 0;
        case PauseRow::TyreHeat:
            return c.tyre_heat ? 1 : 0;
        case PauseRow::BrakeHeatFade:
            return static_cast<std::int32_t>(c.brake_heat_fade);
        case PauseRow::BrakeFadeFeedback:
            return static_cast<std::int32_t>(c.brake_fade_feedback);
        case PauseRow::RearWheelSteering:
            return c.rear_wheel_steering ? 1 : 0;
        case PauseRow::LaunchControl:
            return static_cast<std::int32_t>(c.launch_control);
        case PauseRow::LaunchTriggerRow:
            return static_cast<std::int32_t>(c.launch_trigger);
        case PauseRow::LaunchRpmPct:
            return pct_from_frac(c.launch_rpm_pct, 30, 90);
        case PauseRow::LaunchTurboSpool:
            return c.launch_turbo_spool ? 1 : 0;
        case PauseRow::RevLimiter:
            return static_cast<std::int32_t>(c.rev_limiter);
        case PauseRow::FreeRevAudio:
            return c.free_rev_audio ? 1 : 0;
        case PauseRow::ExhaustOpenValvesManual:
            return c.exhaust_open_valves_manual ? 1 : 0;
        case PauseRow::ExhaustOnStock:
            return c.exhaust_on_stock ? 1 : 0;
        case PauseRow::ExhaustPops:
            return c.exhaust_pops ? 1 : 0;
        case PauseRow::ExhaustPopMin:
            return static_cast<std::int32_t>(c.exhaust_pop_min);
        case PauseRow::ExhaustPopMax:
            return static_cast<std::int32_t>(c.exhaust_pop_max);
        case PauseRow::ExhaustPopIntervalMs:
            return static_cast<std::int32_t>(c.exhaust_pop_interval_ms);
        case PauseRow::ExhaustPopIntervalRandom:
            return c.exhaust_pop_interval_random ? 1 : 0;
        case PauseRow::ExhaustPopIntervalMinMs:
            return static_cast<std::int32_t>(c.exhaust_pop_interval_min_ms);
        case PauseRow::ExhaustPopIntervalMaxMs:
            return static_cast<std::int32_t>(c.exhaust_pop_interval_max_ms);
        case PauseRow::ExhaustPopMinRpm:
            return pct_from_frac(c.exhaust_pop_min_rpm_pct, 30, 95);
        case PauseRow::ExhaustPopChance:
            return pct_from_frac(c.exhaust_pop_chance, 10, 100);
        case PauseRow::OverrunBurble:
            return c.overrun_burble ? 1 : 0;
        case PauseRow::BurbleMaxPops:
            return static_cast<std::int32_t>(c.burble_max_pops);
        case PauseRow::BurbleIntensity:
            return pct_from_frac(c.burble_intensity, 10, 100);
        case PauseRow::BurbleDurationMs:
            return static_cast<std::int32_t>(c.burble_duration_ms);
        case PauseRow::BurbleMinRpmPct:
            return pct_from_frac(c.burble_min_rpm_pct, 20, 85);
        case PauseRow::BurbleMinSpeedMph:
            return static_cast<std::int32_t>(std::lround(c.burble_min_speed_mph));
        case PauseRow::ExhaustDynamics:
            return static_cast<std::int32_t>(c.exhaust_dynamics);
        case PauseRow::ExhaustFlames:
            return static_cast<std::int32_t>(c.exhaust_flames);
        case PauseRow::ExhaustFlameScale:
            return pct_from_frac(c.exhaust_flame_scale, 25, 200);
        case PauseRow::ExhaustFlameIntervalMs:
            return static_cast<std::int32_t>(c.exhaust_flame_interval_ms);
        case PauseRow::ExhaustSmoke:
            return static_cast<std::int32_t>(c.exhaust_smoke);
        case PauseRow::TcsMode:
            return static_cast<std::int32_t>(c.tcs_mode);
        case PauseRow::EscMode:
            return static_cast<std::int32_t>(c.esc_mode);
        case PauseRow::AbsMode:
            return static_cast<std::int32_t>(c.abs_mode);
        case PauseRow::DriftAssist:
            return static_cast<std::int32_t>(c.drift_assist);
        case PauseRow::TriggerGripFeedback:
            return static_cast<std::int32_t>(c.trigger_grip_feedback);
        case PauseRow::RevLimiterVibration:
            return static_cast<std::int32_t>(c.rev_limiter_vibration);
        case PauseRow::PowerSlideProtection:
            return c.power_slide_protection ? 1 : 0;
        case PauseRow::AutoClutchArmed:
            return c.auto_clutch_when_armed ? 1 : 0;
        case PauseRow::AutoSwitchWeaponManual:
            return c.auto_switch_weapon_manual ? 1 : 0;
        case PauseRow::AutoSwitchPhoneManual:
            return c.auto_switch_phone_manual ? 1 : 0;
        case PauseRow::StallEngine:
            return c.stall_engine ? 1 : 0;
        case PauseRow::EngineDamage:
            return c.engine_damage ? 1 : 0;
        case PauseRow::TruckRangeSplitter:
            return static_cast<std::int32_t>(c.truck_range_splitter);
        case PauseRow::JakeBrake:
            return c.jake_brake ? 1 : 0;
        case PauseRow::PlaneThrottleHold:
            return c.plane_throttle_hold ? 1 : 0;
        case PauseRow::PlaneThrottlePreset:
            return pct_from_frac(c.plane_throttle_preset, 20, 90);
        case PauseRow::SpeedUnit:
            return static_cast<std::int32_t>(c.speed_unit);
        case PauseRow::HudStartMode:
            return hud_start_to_idx(c.hud_start_mode);
        case PauseRow::HudThemeRow:
            return static_cast<std::int32_t>(c.hud_theme);
        case PauseRow::HudAccentColorRow:
            return static_cast<std::int32_t>(c.hud_accent_color);
        case PauseRow::HudNeedleColorRow:
            return static_cast<std::int32_t>(c.hud_needle_color);
        case PauseRow::HudTextColorRow:
            return static_cast<std::int32_t>(c.hud_text_color);
        case PauseRow::HudFontRow:
            return static_cast<std::int32_t>(c.hud_font);
        case PauseRow::HudStatusBadges:
            return c.hud_status_badges ? 1 : 0;
        case PauseRow::HudBadgeStyleRow:
            return static_cast<std::int32_t>(c.hud_badge_style);
        case PauseRow::HudBadgeColorRow:
            return static_cast<std::int32_t>(c.hud_badge_color);
        case PauseRow::HudSpeedometer:
            return c.hud_speedometer ? 1 : 0;
        case PauseRow::HudSize:
            return static_cast<std::int32_t>(std::lround(c.hud_size));
        case PauseRow::HudPassengerMode:
            return c.hud_passenger_mode ? 1 : 0;
        case PauseRow::HudBoostGauge:
            return c.hud_boost_gauge ? 1 : 0;
        case PauseRow::HudFuelGauge:
            return c.hud_fuel_gauge ? 1 : 0;
        case PauseRow::HudFuelWarnPct:
            return static_cast<std::int32_t>(std::lround(c.hud_fuel_warn_pct));
        case PauseRow::HudEngineSensors:
            return c.hud_engine_sensors ? 1 : 0;
        case PauseRow::TempUnitRow:
            return static_cast<std::int32_t>(c.temp_unit);
        case PauseRow::PowerUnitRow:
            return static_cast<std::int32_t>(c.power_unit);
        case PauseRow::HudShiftLight:
            return c.hud_shift_light ? 1 : 0;
        case PauseRow::HudPedalBars:
            return c.hud_pedal_bars ? 1 : 0;
        case PauseRow::HudGforceGlobe:
            return c.hud_gforce_globe ? 1 : 0;
        case PauseRow::HudDriftTelemetry:
            return c.hud_drift_telemetry ? 1 : 0;
        case PauseRow::HudDragTimers:
            return c.hud_drag_timers ? 1 : 0;
        case PauseRow::InputModeRow:
            return input_mode_to_opt_idx(c.input);
        case PauseRow::PadShiftUp:
            return pad_bit_to_idx(c.shift_up, false);
        case PauseRow::PadShiftDown:
            return pad_bit_to_idx(c.shift_down, false);
        case PauseRow::PadClutch:
            return pad_bit_to_idx(c.clutch, true);
        case PauseRow::PadHandsOff:
            return pad_bit_to_idx(c.hands_off, true);
        case PauseRow::PadGaugeToggle:
            return c.gauge_toggle != 0u ? 1 : 0;
        case PauseRow::PadHandsOffModeSwitch:
            return pad_mode_switch_bit_to_idx(c.hands_off_mode_switch);
        case PauseRow::KeyShiftUp:
            return key_vk_to_idx(c.keys.up, false);
        case PauseRow::KeyShiftDown:
            return key_vk_to_idx(c.keys.down, false);
        case PauseRow::KeyPark:
            return key_vk_to_idx(c.keys.park, true);
        case PauseRow::KeyClutch:
            return key_vk_to_idx(c.keys.clutch, true);
        case PauseRow::KeyToggle:
            return key_vk_to_idx(c.keys.toggle, true);
        case PauseRow::KeyGauge:
            return key_vk_to_idx(c.keys.gauge, true);
        case PauseRow::KbSoftThrottle:
            return c.kb_soft_throttle ? 1 : 0;
        case PauseRow::KbSoftThrottleCap:
            return pct_from_frac(c.kb_soft_throttle_cap, 20, 85);
        case PauseRow::PauseMenuEntry:
            return c.pause_menu ? 1 : 0;
        case PauseRow::CheckUpdates:
            return c.check_updates ? 1 : 0;
        case PauseRow::WarnOutdatedVise:
            return c.warn_outdated_vise ? 1 : 0;
        case PauseRow::DiagnosticLog:
            return c.log ? 1 : 0;
        case PauseRow::Language:
            return lang_to_list_index(c.language);
        default: {
            for (const auto& w : kNativeWidgetPos) {
                if (row == w.mode_row) return (c.*(w.x_member) >= 0.0f && c.*(w.y_member) >= 0.0f) ? 1 : 0;
            }
            return 0;
        }
    }
}

float read_float_from_config(PauseRow row, const Config& c, float vw = 1920.0f, float vh = 1080.0f) noexcept {
    switch (row) {
        case PauseRow::CreepStrength:
            return c.creep_strength;
        case PauseRow::ExhaustVolumeBoost:
            return c.exhaust_volume_boost;
        case PauseRow::EngineDamageScale:
            return c.engine_damage_scale;
        case PauseRow::HudWidgetScale:
            return c.hud_widget_scale;
        case PauseRow::PosCoreX:
            return c.hud_x;
        case PauseRow::PosCoreY:
            return c.hud_y;
        default: {
            for (const auto& s : kNativeWidgetScale) {
                if (row == s.row) return std::clamp(c.*(s.member), 0.50f, 2.50f);
            }
            for (const auto& w : kNativeWidgetPos) {
                if (row == w.x_row || row == w.y_row) {
                    const float stored = (row == w.x_row) ? (c.*(w.x_member)) : (c.*(w.y_member));
                    if (stored >= 0.0f) return std::clamp(stored, 0.0f, 100.0f);
                    const HudLayout lay = compute_preview_layout(c, vw, vh);
                    const HudRect& r = lay.*(w.rect_member);
                    const float dim = (row == w.x_row) ? std::max(640.0f, vw) : std::max(360.0f, vh);
                    const float coord = (row == w.x_row) ? r.x : r.y;
                    return std::clamp((coord / dim) * 100.0f, 0.0f, 100.0f);
                }
            }
            return 0.0f;
        }
    }
}

// Writes one polled native row value back into `c`. Returns true if any coupled
// rows (e.g. min/max pairs or Reset actions) should be re-synced back to native.
bool apply_polled_row_to_config(PauseRow row, std::int32_t iv, float fv, Config& c, float vw, float vh) noexcept {
    switch (row) {
        case PauseRow::StartManual:
            c.start_mode = static_cast<StartMode>(std::clamp(iv, 0, 2));
            c.start_manual = (c.start_mode == StartMode::Manual);
            return false;
        case PauseRow::RealAutoMode:
            c.real_auto_mode = (iv != 0);
            return false;
        case PauseRow::StartGear:
            c.start_gear = static_cast<StartGear>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::RequireClutchToShift:
            c.require_clutch_to_shift = (iv != 0);
            return false;
        case PauseRow::AutoDownshiftFirst:
            c.auto_downshift_first = (iv != 0);
            return false;
        case PauseRow::ReverseLockoutMoving:
            c.reverse_lockout_moving = (iv != 0);
            return false;
        case PauseRow::AutoParkServiceMenu:
            c.auto_park_service_menu = (iv != 0);
            return false;
        case PauseRow::ClutchBite:
            c.clutch_bite = static_cast<float>(std::clamp(iv, 10, 90)) / 100.0f;
            return false;
        case PauseRow::RevRetention:
            c.rev_retention = (iv != 0);
            return false;
        case PauseRow::OverRevLimit:
            c.over_rev_limit = idx_to_over_rev(iv);
            return false;
        case PauseRow::AutoFastShifts:
            c.auto_fast_shifts = (iv != 0);
            return false;
        case PauseRow::AutoTempManual:
            c.auto_temp_manual = (iv != 0);
            return false;
        case PauseRow::AutoHoldGear:
            c.auto_hold_gear = (iv != 0);
            return false;
        case PauseRow::AutoSportMode:
            c.auto_sport_mode = (iv != 0);
            return false;
        case PauseRow::IdleCreep:
            c.idle_creep = (iv != 0);
            return false;
        case PauseRow::CreepStrength:
            c.creep_strength = std::clamp(fv, 0.2f, 2.0f);
            return false;
        case PauseRow::ShiftThrottleCut:
            c.shift_throttle_cut = (iv != 0);
            return false;
        case PauseRow::ShiftThrottleCutMs:
            c.shift_throttle_cut_ms = static_cast<std::uint32_t>(std::clamp(iv, 20, 500));
            return false;
        case PauseRow::FastManualShifts:
            c.fast_manual_shifts = (iv != 0);
            return false;
        case PauseRow::EngineBraking:
            c.engine_braking = static_cast<EngineBrakeMode>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::EngineBrakingInAutoD:
            c.engine_braking_in_auto_d = (iv != 0);
            return false;
        case PauseRow::AutoBrakeLights:
            c.auto_brake_lights = (iv != 0);
            return false;
        case PauseRow::TyreHeat:
            c.tyre_heat = (iv != 0);
            return false;
        case PauseRow::BrakeHeatFade:
            c.brake_heat_fade = static_cast<BrakeFadeMode>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::BrakeFadeFeedback:
            c.brake_fade_feedback = static_cast<BrakeFadeFeedbackMode>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::RearWheelSteering:
            c.rear_wheel_steering = (iv != 0);
            return false;
        case PauseRow::LaunchControl:
            c.launch_control = static_cast<LaunchMode>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::LaunchTriggerRow:
            c.launch_trigger = static_cast<LaunchTrigger>(std::clamp(iv, 0, 1));
            return false;
        case PauseRow::LaunchRpmPct:
            c.launch_rpm_pct = static_cast<float>(std::clamp(iv, 30, 90)) / 100.0f;
            return false;
        case PauseRow::LaunchTurboSpool:
            c.launch_turbo_spool = (iv != 0);
            return false;
        case PauseRow::RevLimiter:
            c.rev_limiter = static_cast<RevLimiterMode>(std::clamp(iv, 0, 2));
            return false;
        case PauseRow::FreeRevAudio:
            c.free_rev_audio = (iv != 0);
            return false;
        case PauseRow::ExhaustVolumeBoost:
            c.exhaust_volume_boost = std::clamp(fv, 0.0f, 8.0f);
            return false;
        case PauseRow::ExhaustOpenValvesManual:
            c.exhaust_open_valves_manual = (iv != 0);
            return false;
        case PauseRow::ExhaustOnStock:
            c.exhaust_on_stock = (iv != 0);
            return false;
        case PauseRow::ExhaustPops:
            c.exhaust_pops = (iv != 0);
            return false;
        case PauseRow::ExhaustPopMin: {
            const auto v = static_cast<std::uint32_t>(std::clamp(iv, 0, 6));
            c.exhaust_pop_min = v;
            if (c.exhaust_pop_max < std::max<std::uint32_t>(1u, v)) {
                c.exhaust_pop_max = std::max<std::uint32_t>(1u, v);
                return true;
            }
            return false;
        }
        case PauseRow::ExhaustPopMax: {
            const auto v = static_cast<std::uint32_t>(std::clamp(iv, 1, 6));
            c.exhaust_pop_max = v;
            if (c.exhaust_pop_min > v) {
                c.exhaust_pop_min = v;
                return true;
            }
            return false;
        }
        case PauseRow::ExhaustPopIntervalMs:
            c.exhaust_pop_interval_ms = static_cast<std::uint32_t>(std::clamp(iv, 50, 300));
            return false;
        case PauseRow::ExhaustPopIntervalRandom:
            c.exhaust_pop_interval_random = (iv != 0);
            return false;
        case PauseRow::ExhaustPopIntervalMinMs: {
            const auto v = static_cast<std::uint32_t>(std::clamp(iv, 50, 300));
            c.exhaust_pop_interval_min_ms = v;
            if (c.exhaust_pop_interval_max_ms < v) {
                c.exhaust_pop_interval_max_ms = v;
                return true;
            }
            return false;
        }
        case PauseRow::ExhaustPopIntervalMaxMs: {
            const auto v = static_cast<std::uint32_t>(std::clamp(iv, 50, 300));
            c.exhaust_pop_interval_max_ms = v;
            if (c.exhaust_pop_interval_min_ms > v) {
                c.exhaust_pop_interval_min_ms = v;
                return true;
            }
            return false;
        }
        case PauseRow::ExhaustPopMinRpm:
            c.exhaust_pop_min_rpm_pct = static_cast<float>(std::clamp(iv, 30, 95)) / 100.0f;
            return false;
        case PauseRow::ExhaustPopChance:
            c.exhaust_pop_chance = static_cast<float>(std::clamp(iv, 10, 100)) / 100.0f;
            return false;
        case PauseRow::OverrunBurble:
            c.overrun_burble = (iv != 0);
            return false;
        case PauseRow::BurbleMaxPops:
            c.burble_max_pops = static_cast<std::uint32_t>(std::clamp(iv, 1, 12));
            return false;
        case PauseRow::BurbleIntensity:
            c.burble_intensity = static_cast<float>(std::clamp(iv, 10, 100)) / 100.0f;
            return false;
        case PauseRow::BurbleDurationMs:
            c.burble_duration_ms = static_cast<std::uint32_t>(std::clamp(iv, 200, 3000));
            return false;
        case PauseRow::BurbleMinRpmPct:
            c.burble_min_rpm_pct = static_cast<float>(std::clamp(iv, 20, 85)) / 100.0f;
            return false;
        case PauseRow::BurbleMinSpeedMph:
            c.burble_min_speed_mph = static_cast<float>(std::clamp(iv, 0, 80));
            return false;
        case PauseRow::ExhaustDynamics:
            c.exhaust_dynamics = static_cast<ExhaustReverbMode>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::ExhaustFlames:
            c.exhaust_flames = static_cast<ExhaustFlameMode>(std::clamp(iv, 0, 2));
            return false;
        case PauseRow::ExhaustFlameScale:
            c.exhaust_flame_scale = static_cast<float>(std::clamp(iv, 25, 200)) / 100.0f;
            return false;
        case PauseRow::ExhaustFlameIntervalMs:
            c.exhaust_flame_interval_ms = static_cast<std::uint32_t>(std::clamp(iv, 100, 1200));
            return false;
        case PauseRow::ExhaustSmoke:
            c.exhaust_smoke = static_cast<ExhaustSmokeMode>(std::clamp(iv, 0, 2));
            return false;
        case PauseRow::TcsMode:
            c.tcs_mode = static_cast<AssistLevel>(std::clamp(iv, 0, 2));
            return false;
        case PauseRow::EscMode:
            c.esc_mode = static_cast<AssistLevel>(std::clamp(iv, 0, 2));
            return false;
        case PauseRow::AbsMode:
            c.abs_mode = static_cast<AssistLevel>(std::clamp(iv, 0, 2));
            return false;
        case PauseRow::DriftAssist:
            c.drift_assist = static_cast<DriftAssistLevel>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::TriggerGripFeedback:
            c.trigger_grip_feedback = static_cast<TriggerFeedbackMode>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::RevLimiterVibration:
            c.rev_limiter_vibration = static_cast<TriggerFeedbackMode>(std::clamp(iv, 0, 3));
            return false;
        case PauseRow::PowerSlideProtection:
            c.power_slide_protection = (iv != 0);
            return false;
        case PauseRow::AutoClutchArmed:
            c.auto_clutch_when_armed = (iv != 0);
            return false;
        case PauseRow::AutoSwitchWeaponManual:
            c.auto_switch_weapon_manual = (iv != 0);
            return false;
        case PauseRow::AutoSwitchPhoneManual:
            c.auto_switch_phone_manual = (iv != 0);
            return false;
        case PauseRow::StallEngine:
            c.stall_engine = (iv != 0);
            return false;
        case PauseRow::EngineDamage:
            c.engine_damage = (iv != 0);
            return false;
        case PauseRow::EngineDamageScale:
            c.engine_damage_scale = std::clamp(fv, 0.1f, 5.0f);
            return false;
        case PauseRow::TruckRangeSplitter:
            c.truck_range_splitter = static_cast<TruckMode>(std::clamp(iv, 0, 2));
            return false;
        case PauseRow::JakeBrake:
            c.jake_brake = (iv != 0);
            return false;
        case PauseRow::PlaneThrottleHold:
            c.plane_throttle_hold = (iv != 0);
            return false;
        case PauseRow::PlaneThrottlePreset:
            c.plane_throttle_preset = static_cast<float>(std::clamp(iv, 20, 90)) / 100.0f;
            return false;
        case PauseRow::SpeedUnit:
            c.speed_unit = static_cast<SpeedUnit>(std::clamp(iv, 0, 1));
            return false;
        case PauseRow::HudStartMode:
            c.hud_start_mode = idx_to_hud_start(iv);
            return false;
        case PauseRow::HudThemeRow:
            c.hud_theme = static_cast<HudTheme>(std::clamp(iv, 0, 9));
            return false;
        case PauseRow::HudAccentColorRow:
            c.hud_accent_color = static_cast<HudColorPreset>(std::clamp(iv, 0, 7));
            return false;
        case PauseRow::HudNeedleColorRow:
            c.hud_needle_color = static_cast<HudColorPreset>(std::clamp(iv, 0, 7));
            return false;
        case PauseRow::HudTextColorRow:
            c.hud_text_color = static_cast<HudColorPreset>(std::clamp(iv, 0, 7));
            return false;
        case PauseRow::HudFontRow:
            c.hud_font = static_cast<HudFontPreset>(std::clamp(iv, 0, 4));
            return false;
        case PauseRow::HudStatusBadges:
            c.hud_status_badges = (iv != 0);
            return false;
        case PauseRow::HudBadgeStyleRow:
            c.hud_badge_style = static_cast<HudBadgeStyle>(std::clamp(iv, 0, 1));
            return false;
        case PauseRow::HudBadgeColorRow:
            c.hud_badge_color = static_cast<HudBadgeColorPreset>(std::clamp(iv, 0, 6));
            return false;
        case PauseRow::HudSpeedometer:
            c.hud_speedometer = (iv != 0);
            return false;
        case PauseRow::HudSize:
            c.hud_size = static_cast<float>(std::clamp(iv, 75, 400));
            return false;
        case PauseRow::HudWidgetScale:
            c.hud_widget_scale = std::clamp(fv, 0.75f, 2.00f);
            return false;
        case PauseRow::HudPassengerMode:
            c.hud_passenger_mode = (iv != 0);
            return false;
        case PauseRow::HudBoostGauge:
            c.hud_boost_gauge = (iv != 0);
            return false;
        case PauseRow::HudFuelGauge:
            c.hud_fuel_gauge = (iv != 0);
            return false;
        case PauseRow::HudFuelWarnPct:
            c.hud_fuel_warn_pct = static_cast<float>(std::clamp(iv, 5, 40));
            return false;
        case PauseRow::HudEngineSensors:
            c.hud_engine_sensors = (iv != 0);
            return false;
        case PauseRow::TempUnitRow:
            c.temp_unit = static_cast<TempUnit>(std::clamp(iv, 0, 1));
            return false;
        case PauseRow::PowerUnitRow:
            c.power_unit = static_cast<PowerUnit>(std::clamp(iv, 0, 1));
            return false;
        case PauseRow::HudShiftLight:
            c.hud_shift_light = (iv != 0);
            return false;
        case PauseRow::HudPedalBars:
            c.hud_pedal_bars = (iv != 0);
            return false;
        case PauseRow::HudGforceGlobe:
            c.hud_gforce_globe = (iv != 0);
            return false;
        case PauseRow::HudDriftTelemetry:
            c.hud_drift_telemetry = (iv != 0);
            return false;
        case PauseRow::HudDragTimers:
            c.hud_drag_timers = (iv != 0);
            return false;
        case PauseRow::PosCoreX:
            c.hud_x = std::clamp(fv, 0.0f, 100.0f);
            return false;
        case PauseRow::PosCoreY:
            c.hud_y = std::clamp(fv, 0.0f, 100.0f);
            return false;
        case PauseRow::PosResetAll: {
            const Config def{};
            c.hud_x = def.hud_x;
            c.hud_y = def.hud_y;
            for (const auto& p : kNativeWidgetPos) {
                c.*(p.x_member) = def.*(p.x_member);
                c.*(p.y_member) = def.*(p.y_member);
            }
            for (const auto& s : kNativeWidgetScale) {
                c.*(s.member) = def.*(s.member);
            }
            return true;
        }
        case PauseRow::InputModeRow:
            c.input = opt_idx_to_input_mode(iv);
            return false;
        case PauseRow::PadShiftUp:
            c.shift_up = kPadReqOptionBits[static_cast<std::size_t>(
                std::clamp(iv, 0, static_cast<int>(kPadReqOptionBits.size()) - 1))];
            return false;
        case PauseRow::PadShiftDown:
            c.shift_down = kPadReqOptionBits[static_cast<std::size_t>(
                std::clamp(iv, 0, static_cast<int>(kPadReqOptionBits.size()) - 1))];
            return false;
        case PauseRow::PadClutch:
            c.clutch = kPadOptionBits[static_cast<std::size_t>(
                std::clamp(iv, 0, static_cast<int>(kPadOptionBits.size()) - 1))];
            return false;
        case PauseRow::PadHandsOff:
            c.hands_off = kPadOptionBits[static_cast<std::size_t>(
                std::clamp(iv, 0, static_cast<int>(kPadOptionBits.size()) - 1))];
            return false;
        case PauseRow::PadGaugeToggle:
            c.gauge_toggle = (iv != 0) ? (c.hands_off == button::kB ? 0u : button::kB) : 0u;
            return false;
        case PauseRow::PadHandsOffModeSwitch:
            c.hands_off_mode_switch = kPadModeSwitchOptionBits[static_cast<std::size_t>(
                std::clamp(iv, 0, static_cast<int>(kPadModeSwitchOptionBits.size()) - 1))];
            return false;
        case PauseRow::KeyShiftUp:
            c.keys.up = kKeyOptionVks[1u + static_cast<std::size_t>(
                                               std::clamp(iv, 0, static_cast<int>(kKeyOptionVks.size()) - 2))];
            return false;
        case PauseRow::KeyShiftDown:
            c.keys.down = kKeyOptionVks[1u + static_cast<std::size_t>(
                                                 std::clamp(iv, 0, static_cast<int>(kKeyOptionVks.size()) - 2))];
            return false;
        case PauseRow::KeyPark:
            c.keys.park =
                kKeyOptionVks[static_cast<std::size_t>(std::clamp(iv, 0, static_cast<int>(kKeyOptionVks.size()) - 1))];
            return false;
        case PauseRow::KeyClutch:
            c.keys.clutch =
                kKeyOptionVks[static_cast<std::size_t>(std::clamp(iv, 0, static_cast<int>(kKeyOptionVks.size()) - 1))];
            return false;
        case PauseRow::KeyToggle:
            c.keys.toggle =
                kKeyOptionVks[static_cast<std::size_t>(std::clamp(iv, 0, static_cast<int>(kKeyOptionVks.size()) - 1))];
            return false;
        case PauseRow::KeyGauge:
            c.keys.gauge =
                kKeyOptionVks[static_cast<std::size_t>(std::clamp(iv, 0, static_cast<int>(kKeyOptionVks.size()) - 1))];
            return false;
        case PauseRow::KbSoftThrottle:
            c.kb_soft_throttle = (iv != 0);
            return false;
        case PauseRow::KbSoftThrottleCap:
            c.kb_soft_throttle_cap = static_cast<float>(std::clamp(iv, 20, 85)) / 100.0f;
            return false;
        case PauseRow::PauseMenuEntry:
            c.pause_menu = (iv != 0);
            return false;
        case PauseRow::CheckUpdates:
            c.check_updates = (iv != 0);
            return false;
        case PauseRow::WarnOutdatedVise:
            c.warn_outdated_vise = (iv != 0);
            return false;
        case PauseRow::DiagnosticLog:
            c.log = (iv != 0);
            return false;
        case PauseRow::Language:
            c.language = list_index_to_lang(iv);
            return false;
        case PauseRow::ResetDefaults:
            c = Config{};
            return true;
        default: {
            for (const auto& s : kNativeWidgetScale) {
                if (row == s.row) {
                    c.*(s.member) = std::clamp(fv, 0.50f, 2.50f);
                    return false;
                }
            }
            for (const auto& w : kNativeWidgetPos) {
                if (row == w.mode_row) {
                    if (iv != 0) {
                        if (c.*(w.x_member) < 0.0f || c.*(w.y_member) < 0.0f) {
                            const HudLayout lay = compute_preview_layout(c, vw, vh);
                            const HudRect& r = lay.*(w.rect_member);
                            c.*(w.x_member) = std::clamp((r.x / std::max(640.0f, vw)) * 100.0f, 0.0f, 100.0f);
                            c.*(w.y_member) = std::clamp((r.y / std::max(360.0f, vh)) * 100.0f, 0.0f, 100.0f);
                            return true;
                        }
                    } else {
                        c.*(w.x_member) = -1.0f;
                        c.*(w.y_member) = -1.0f;
                        return true;
                    }
                    return false;
                }
                if (row == w.x_row || row == w.y_row) {
                    bool turned_custom = false;
                    if (c.*(w.x_member) < 0.0f || c.*(w.y_member) < 0.0f) {
                        const HudLayout lay = compute_preview_layout(c, vw, vh);
                        const HudRect& r = lay.*(w.rect_member);
                        c.*(w.x_member) = std::clamp((r.x / std::max(640.0f, vw)) * 100.0f, 0.0f, 100.0f);
                        c.*(w.y_member) = std::clamp((r.y / std::max(360.0f, vh)) * 100.0f, 0.0f, 100.0f);
                        turned_custom = true;
                    }
                    if (row == w.x_row) {
                        c.*(w.x_member) = std::clamp(fv, 0.0f, 100.0f);
                    } else {
                        c.*(w.y_member) = std::clamp(fv, 0.0f, 100.0f);
                    }
                    return turned_custom;
                }
            }
            return false;
        }
    }
}

struct TabSpec {
    std::size_t tab_idx = 0u;
    const RowSpec* rows = nullptr;
    std::size_t count = 0u;
};

constexpr RowSpec bool_spec(PauseRow r, bool hud = false, HudLayoutHighlight hl = HudLayoutHighlight::None) {
    RowSpec s{};
    s.row = r;
    s.kind = kRowKindBool;
    s.triggers_hud_preview = hud;
    s.preview_hl = hl;
    return s;
}

constexpr RowSpec int_spec(PauseRow r, std::int32_t lo, std::int32_t hi, std::int32_t step, bool hud = false,
                           HudLayoutHighlight hl = HudLayoutHighlight::None) {
    RowSpec s{};
    s.row = r;
    s.kind = kRowKindInt;
    s.int_min = lo;
    s.int_max = hi;
    s.int_step = step;
    s.triggers_hud_preview = hud;
    s.preview_hl = hl;
    return s;
}

constexpr RowSpec float_spec(PauseRow r, float lo, float hi, float step, bool hud = false,
                             HudLayoutHighlight hl = HudLayoutHighlight::None) {
    RowSpec s{};
    s.row = r;
    s.kind = kRowKindFloat;
    s.float_min = lo;
    s.float_max = hi;
    s.float_step = step;
    s.triggers_hud_preview = hud;
    s.preview_hl = hl;
    return s;
}

constexpr RowSpec list_spec(PauseRow r, OptionListKind opts, bool hud = false,
                            HudLayoutHighlight hl = HudLayoutHighlight::None) {
    RowSpec s{};
    s.row = r;
    s.kind = kRowKindList;
    s.option_list = opts;
    s.triggers_hud_preview = hud;
    s.preview_hl = hl;
    return s;
}

constexpr std::array<RowSpec, 22> kTabTransmission = {
    list_spec(PauseRow::StartManual, OptionListKind::StartMode),
    bool_spec(PauseRow::RealAutoMode),
    list_spec(PauseRow::StartGear, OptionListKind::StartGear),
    bool_spec(PauseRow::AutoParkServiceMenu),
    bool_spec(PauseRow::RequireClutchToShift),
    int_spec(PauseRow::ClutchBite, 10, 90, 5),
    bool_spec(PauseRow::RevRetention),
    list_spec(PauseRow::OverRevLimit, OptionListKind::OverRev),
    bool_spec(PauseRow::AutoDownshiftFirst),
    bool_spec(PauseRow::ReverseLockoutMoving),
    bool_spec(PauseRow::AutoSportMode),
    bool_spec(PauseRow::AutoFastShifts),
    bool_spec(PauseRow::AutoHoldGear),
    bool_spec(PauseRow::AutoTempManual),
    bool_spec(PauseRow::ShiftThrottleCut),
    int_spec(PauseRow::ShiftThrottleCutMs, 20, 500, 10),
    bool_spec(PauseRow::FastManualShifts),
    bool_spec(PauseRow::IdleCreep),
    float_spec(PauseRow::CreepStrength, 0.2f, 2.0f, 0.1f),
    list_spec(PauseRow::EngineBraking, OptionListKind::EngineBrake),
    bool_spec(PauseRow::EngineBrakingInAutoD),
    bool_spec(PauseRow::AutoBrakeLights),
};

constexpr std::array<RowSpec, 10> kTabPerformance = {
    bool_spec(PauseRow::TyreHeat),
    list_spec(PauseRow::BrakeHeatFade, OptionListKind::BrakeFade),
    list_spec(PauseRow::BrakeFadeFeedback, OptionListKind::BrakeFadeFb),
    bool_spec(PauseRow::RearWheelSteering),
    list_spec(PauseRow::LaunchControl, OptionListKind::LaunchMode),
    list_spec(PauseRow::LaunchTriggerRow, OptionListKind::LaunchTrigger),
    int_spec(PauseRow::LaunchRpmPct, 30, 90, 5),
    bool_spec(PauseRow::LaunchTurboSpool),
    list_spec(PauseRow::RevLimiter, OptionListKind::RevLimiter),
    bool_spec(PauseRow::FreeRevAudio),
};

constexpr std::array<RowSpec, 23> kTabExhaust = {
    float_spec(PauseRow::ExhaustVolumeBoost, 0.0f, 8.0f, 0.5f),
    bool_spec(PauseRow::ExhaustOpenValvesManual),
    list_spec(PauseRow::ExhaustDynamics, OptionListKind::ExhaustDynamics),
    bool_spec(PauseRow::ExhaustOnStock),
    bool_spec(PauseRow::ExhaustPops),
    int_spec(PauseRow::ExhaustPopMin, 0, 6, 1),
    int_spec(PauseRow::ExhaustPopMax, 1, 6, 1),
    int_spec(PauseRow::ExhaustPopIntervalMs, 50, 300, 10),
    bool_spec(PauseRow::ExhaustPopIntervalRandom),
    int_spec(PauseRow::ExhaustPopIntervalMinMs, 50, 300, 10),
    int_spec(PauseRow::ExhaustPopIntervalMaxMs, 50, 300, 10),
    int_spec(PauseRow::ExhaustPopMinRpm, 30, 95, 5),
    int_spec(PauseRow::ExhaustPopChance, 10, 100, 5),
    bool_spec(PauseRow::OverrunBurble),
    int_spec(PauseRow::BurbleMaxPops, 1, 12, 1),
    int_spec(PauseRow::BurbleIntensity, 10, 100, 5),
    int_spec(PauseRow::BurbleDurationMs, 200, 3000, 100),
    int_spec(PauseRow::BurbleMinRpmPct, 20, 85, 5),
    int_spec(PauseRow::BurbleMinSpeedMph, 0, 80, 5),
    list_spec(PauseRow::ExhaustFlames, OptionListKind::ExhaustFlame),
    int_spec(PauseRow::ExhaustFlameScale, 25, 200, 5),
    int_spec(PauseRow::ExhaustFlameIntervalMs, 100, 1200, 20),
    list_spec(PauseRow::ExhaustSmoke, OptionListKind::ExhaustSmoke),
};

constexpr std::array<RowSpec, 17> kTabAssists = {
    list_spec(PauseRow::TcsMode, OptionListKind::AssistLevel),
    list_spec(PauseRow::EscMode, OptionListKind::AssistLevel),
    list_spec(PauseRow::AbsMode, OptionListKind::AssistLevel),
    list_spec(PauseRow::DriftAssist, OptionListKind::DriftAssist),
    list_spec(PauseRow::TriggerGripFeedback, OptionListKind::TriggerFeedback),
    list_spec(PauseRow::RevLimiterVibration, OptionListKind::TriggerFeedback),
    bool_spec(PauseRow::PowerSlideProtection),
    bool_spec(PauseRow::AutoClutchArmed),
    bool_spec(PauseRow::AutoSwitchWeaponManual),
    bool_spec(PauseRow::AutoSwitchPhoneManual),
    bool_spec(PauseRow::StallEngine),
    bool_spec(PauseRow::EngineDamage),
    float_spec(PauseRow::EngineDamageScale, 0.1f, 5.0f, 0.1f),
    list_spec(PauseRow::TruckRangeSplitter, OptionListKind::TruckMode),
    bool_spec(PauseRow::JakeBrake),
    bool_spec(PauseRow::PlaneThrottleHold),
    int_spec(PauseRow::PlaneThrottlePreset, 20, 90, 5),
};

constexpr std::array<RowSpec, 25> kTabHud = {
    list_spec(PauseRow::SpeedUnit, OptionListKind::SpeedUnit, true, HudLayoutHighlight::SpeedUnit),
    list_spec(PauseRow::HudStartMode, OptionListKind::HudStart, true, HudLayoutHighlight::Core),
    list_spec(PauseRow::HudThemeRow, OptionListKind::HudTheme, true, HudLayoutHighlight::Core),
    list_spec(PauseRow::HudAccentColorRow, OptionListKind::HudColor, true, HudLayoutHighlight::Core),
    list_spec(PauseRow::HudNeedleColorRow, OptionListKind::HudColor, true, HudLayoutHighlight::CoreDial),
    list_spec(PauseRow::HudTextColorRow, OptionListKind::HudColor, true, HudLayoutHighlight::Speed),
    list_spec(PauseRow::HudFontRow, OptionListKind::HudFont, true, HudLayoutHighlight::Core),
    bool_spec(PauseRow::HudStatusBadges, true, HudLayoutHighlight::Badges),
    list_spec(PauseRow::HudBadgeStyleRow, OptionListKind::HudBadgeStyle, true, HudLayoutHighlight::Badges),
    list_spec(PauseRow::HudBadgeColorRow, OptionListKind::HudBadgeColor, true, HudLayoutHighlight::Badges),
    bool_spec(PauseRow::HudSpeedometer, true, HudLayoutHighlight::Speed),
    int_spec(PauseRow::HudSize, 75, 400, 5, true, HudLayoutHighlight::Core),
    float_spec(PauseRow::HudWidgetScale, 0.75f, 2.00f, 0.05f, true, HudLayoutHighlight::TelemetryWidgets),
    bool_spec(PauseRow::HudPassengerMode),
    bool_spec(PauseRow::HudBoostGauge, true, HudLayoutHighlight::Boost),
    bool_spec(PauseRow::HudFuelGauge, true, HudLayoutHighlight::Fuel),
    int_spec(PauseRow::HudFuelWarnPct, 5, 40, 1, true, HudLayoutHighlight::Fuel),
    bool_spec(PauseRow::HudEngineSensors, true, HudLayoutHighlight::Sensors),
    list_spec(PauseRow::TempUnitRow, OptionListKind::TempUnit, true, HudLayoutHighlight::Sensors),
    list_spec(PauseRow::PowerUnitRow, OptionListKind::PowerUnit, true, HudLayoutHighlight::Sensors),
    bool_spec(PauseRow::HudShiftLight, true, HudLayoutHighlight::ShiftLight),
    bool_spec(PauseRow::HudPedalBars, true, HudLayoutHighlight::Pedals),
    bool_spec(PauseRow::HudGforceGlobe, true, HudLayoutHighlight::Gforce),
    bool_spec(PauseRow::HudDriftTelemetry, true, HudLayoutHighlight::Drift),
    bool_spec(PauseRow::HudDragTimers, true, HudLayoutHighlight::Drag),
};

constexpr std::array<RowSpec, 54> kTabHudLayout = {
    float_spec(PauseRow::PosCoreX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Core),
    float_spec(PauseRow::PosCoreY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Core),
    float_spec(PauseRow::PosCoreScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::CoreDial),
    bool_spec(PauseRow::PosSpeedMode, true, HudLayoutHighlight::Speed),
    float_spec(PauseRow::PosSpeedX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Speed),
    float_spec(PauseRow::PosSpeedY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Speed),
    float_spec(PauseRow::PosSpeedScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Speed),
    bool_spec(PauseRow::PosSpeedUnitMode, true, HudLayoutHighlight::SpeedUnit),
    float_spec(PauseRow::PosSpeedUnitX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::SpeedUnit),
    float_spec(PauseRow::PosSpeedUnitY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::SpeedUnit),
    float_spec(PauseRow::PosSpeedUnitScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::SpeedUnit),
    bool_spec(PauseRow::PosShiftLightMode, true, HudLayoutHighlight::ShiftLight),
    float_spec(PauseRow::PosShiftLightX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::ShiftLight),
    float_spec(PauseRow::PosShiftLightY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::ShiftLight),
    float_spec(PauseRow::PosShiftLightScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::ShiftLight),
    bool_spec(PauseRow::PosPedalsMode, true, HudLayoutHighlight::Pedals),
    float_spec(PauseRow::PosPedalsX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Pedals),
    float_spec(PauseRow::PosPedalsY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Pedals),
    float_spec(PauseRow::PosPedalsScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Pedals),
    bool_spec(PauseRow::PosBadgesMode, true, HudLayoutHighlight::Badges),
    float_spec(PauseRow::PosBadgesX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Badges),
    float_spec(PauseRow::PosBadgesY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Badges),
    float_spec(PauseRow::PosBadgesScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Badges),
    bool_spec(PauseRow::PosTelemetryMode, true, HudLayoutHighlight::TelemetryWidgets),
    float_spec(PauseRow::PosTelemetryX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::TelemetryWidgets),
    float_spec(PauseRow::PosTelemetryY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::TelemetryWidgets),
    bool_spec(PauseRow::PosBoostMode, true, HudLayoutHighlight::Boost),
    float_spec(PauseRow::PosBoostX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Boost),
    float_spec(PauseRow::PosBoostY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Boost),
    float_spec(PauseRow::PosBoostScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Boost),
    bool_spec(PauseRow::PosFuelMode, true, HudLayoutHighlight::Fuel),
    float_spec(PauseRow::PosFuelX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Fuel),
    float_spec(PauseRow::PosFuelY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Fuel),
    float_spec(PauseRow::PosFuelScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Fuel),
    bool_spec(PauseRow::PosSensorsMode, true, HudLayoutHighlight::Sensors),
    float_spec(PauseRow::PosSensorsX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Sensors),
    float_spec(PauseRow::PosSensorsY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Sensors),
    float_spec(PauseRow::PosSensorsScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Sensors),
    bool_spec(PauseRow::PosDriftMode, true, HudLayoutHighlight::Drift),
    float_spec(PauseRow::PosDriftX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Drift),
    float_spec(PauseRow::PosDriftY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Drift),
    float_spec(PauseRow::PosDriftScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Drift),
    bool_spec(PauseRow::PosGforceMode, true, HudLayoutHighlight::Gforce),
    float_spec(PauseRow::PosGforceX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Gforce),
    float_spec(PauseRow::PosGforceY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Gforce),
    float_spec(PauseRow::PosGforceScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Gforce),
    bool_spec(PauseRow::PosDragMode, true, HudLayoutHighlight::Drag),
    float_spec(PauseRow::PosDragX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Drag),
    float_spec(PauseRow::PosDragY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::Drag),
    float_spec(PauseRow::PosDragScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::Drag),
    bool_spec(PauseRow::PosGearOnlyMode, true, HudLayoutHighlight::GearOnly),
    float_spec(PauseRow::PosGearOnlyX, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::GearOnly),
    float_spec(PauseRow::PosGearOnlyY, 0.0f, 100.0f, 0.5f, true, HudLayoutHighlight::GearOnly),
    float_spec(PauseRow::PosGearOnlyScale, 0.50f, 2.50f, 0.05f, true, HudLayoutHighlight::GearOnly),
};

constexpr std::array<RowSpec, 20> kTabControls = {
    list_spec(PauseRow::InputModeRow, OptionListKind::InputMode),
    list_spec(PauseRow::PadShiftUp, OptionListKind::PadReq),
    list_spec(PauseRow::PadShiftDown, OptionListKind::PadReq),
    list_spec(PauseRow::PadClutch, OptionListKind::PadOpt),
    list_spec(PauseRow::PadHandsOff, OptionListKind::PadOpt),
    bool_spec(PauseRow::PadGaugeToggle),
    list_spec(PauseRow::PadHandsOffModeSwitch, OptionListKind::PadModeSwitch),
    list_spec(PauseRow::KeyShiftUp, OptionListKind::KeyReq),
    list_spec(PauseRow::KeyShiftDown, OptionListKind::KeyReq),
    list_spec(PauseRow::KeyPark, OptionListKind::KeyOpt),
    list_spec(PauseRow::KeyClutch, OptionListKind::KeyOpt),
    list_spec(PauseRow::KeyToggle, OptionListKind::KeyOpt),
    list_spec(PauseRow::KeyGauge, OptionListKind::KeyOpt),
    bool_spec(PauseRow::KbSoftThrottle),
    int_spec(PauseRow::KbSoftThrottleCap, 20, 85, 5),
    bool_spec(PauseRow::PauseMenuEntry),
    bool_spec(PauseRow::CheckUpdates),
    bool_spec(PauseRow::WarnOutdatedVise),
    bool_spec(PauseRow::DiagnosticLog),
    list_spec(PauseRow::Language, OptionListKind::Language),
};

constexpr std::array<TabSpec, kNativeTabCount> kTabs = {{
    {0u, kTabTransmission.data(), kTabTransmission.size()},
    {1u, kTabPerformance.data(), kTabPerformance.size()},
    {2u, kTabExhaust.data(), kTabExhaust.size()},
    {3u, kTabAssists.data(), kTabAssists.size()},
    {4u, kTabHud.data(), kTabHud.size()},
    {5u, kTabHudLayout.data(), kTabHudLayout.size()},
    {6u, kTabControls.data(), kTabControls.size()},
}};

// ---- Runtime state -----------------------------------------------------------

std::mutex g_native_mu;
SettingsPagesApi g_api{};
std::uint32_t g_page_id = 0u;
bool g_built_with_drivelab = false;
std::optional<Lang> g_built_lang;
DynamicOptionArrays g_built_options{};
std::vector<RowBinding> g_rows;
std::atomic<bool> g_native_active{false};
TimePoint g_opened_at{};
bool g_seen_open = false;
TimePoint g_preview_until{};
HudLayoutHighlight g_preview_hl = HudLayoutHighlight::None;
float g_last_vw = 1920.0f;
float g_last_vh = 1080.0f;

bool is_binding_or_input_row(PauseRow row) noexcept {
    switch (row) {
        case PauseRow::InputModeRow:
        case PauseRow::PadShiftUp:
        case PauseRow::PadShiftDown:
        case PauseRow::PadClutch:
        case PauseRow::PadHandsOff:
        case PauseRow::PadGaugeToggle:
        case PauseRow::PadHandsOffModeSwitch:
        case PauseRow::KeyShiftUp:
        case PauseRow::KeyShiftDown:
        case PauseRow::KeyPark:
        case PauseRow::KeyClutch:
        case PauseRow::KeyToggle:
        case PauseRow::KeyGauge:
        case PauseRow::ResetDefaults:
            return true;
        default:
            return false;
    }
}

void sync_all_help_texts_locked(const Config& c) noexcept {
    if (g_api.row_set_help == nullptr) return;
    const Lang lang = g_built_lang.value_or(Lang::En);
    for (RowBinding& b : g_rows) {
        std::string next = build_live_help_text(b.row, c, lang);
        if (next != b.last_help) {
            if (g_api.row_set_help(g_api.ctx, b.row_id, next.c_str()) == VISE_OK) {
                b.last_help = std::move(next);
            }
        }
    }
}

struct ResolvedRowStrings {
    std::string section;
    std::string label;
    std::string help;
};

ResolvedRowStrings resolve_row_strings(Lang lang, PauseRow row, const Config& cfg) {
    const SettingsStrings& strings = settings_strings(lang);
    ResolvedRowStrings out{};
    if (const auto row_id = localized_row_id_for(row)) {
        if (const auto sec = settings_section_for(row)) {
            out.section = strings.sections[static_cast<std::size_t>(*sec)];
        }
        out.label = strings.rows[static_cast<std::size_t>(*row_id)].label;
        out.help = build_live_help_text(row, cfg, lang);
        return out;
    }
    if (const auto layout = localized_hud_layout_row(lang, row)) {
        out.section = layout->section;
        out.label = layout->label;
        out.help = build_live_help_text(row, cfg, lang);
    }
    return out;
}

bool ensure_native_page_built_locked(const Config& initial) {
    const bool dl_present = poll_drivelab_detected(now_ms());
    const Lang target_lang = current_lang();
    if (g_page_id != 0u && g_built_with_drivelab == dl_present && g_built_lang == target_lang) return true;
    if (g_page_id != 0u && g_api.valid()) {
        (void)g_api.page_destroy(g_api.ctx, g_page_id);
        g_page_id = 0u;
        g_built_lang.reset();
        g_rows.clear();
    }
    if (!resolve_settings_pages_api(g_api)) return false;

    std::uint32_t page_id = 0u;
    if (g_api.page_create(g_api.ctx, kSettingsPageTitle, &page_id) != VISE_OK || page_id == 0u) {
        g_api = {};
        return false;
    }

    const SettingsStrings& strings = settings_strings(target_lang);
    g_built_options = build_dynamic_options(target_lang);
    const Config defaults{};
    std::vector<RowBinding> built_rows;
    built_rows.reserve(176u);

    auto fail = [&]() {
        (void)g_api.page_destroy(g_api.ctx, page_id);
        g_api = {};
        return false;
    };

    for (const TabSpec& tab : kTabs) {
        const char* tab_label = strings.tabs[tab.tab_idx];
        std::uint32_t tab_id = 0u;
        if (g_api.tab_add(g_api.ctx, page_id, tab_label, &tab_id) != VISE_OK || tab_id == 0u) return fail();
        std::uint32_t section_id = 0u;
        for (std::size_t i = 0; i < tab.count; ++i) {
            const RowSpec& spec = tab.rows[i];
            if (dl_present && is_drivelab_deferred_row(spec.row)) continue;
            ResolvedRowStrings row_text = resolve_row_strings(target_lang, spec.row, initial);
            if (!row_text.section.empty() || section_id == 0u) {
                const char* sec_cstr = row_text.section.empty() ? tab_label : row_text.section.c_str();
                if (g_api.section_add(g_api.ctx, tab_id, sec_cstr, &section_id) != VISE_OK || section_id == 0u) {
                    return fail();
                }
            }

            const OptionSlice opt_slice = resolve_option_slice(spec.option_list, strings.options, g_built_options);
            SettingsRowDesc desc{};
            desc.size = sizeof(desc);
            desc.kind = spec.kind;
            desc.label = row_text.label.c_str();
            desc.help = row_text.help.empty() ? nullptr : row_text.help.c_str();
            if (spec.kind == kRowKindFloat) {
                desc.float_value = read_float_from_config(spec.row, initial, g_last_vw, g_last_vh);
                desc.float_min = spec.float_min;
                desc.float_max = spec.float_max;
                desc.float_step = spec.float_step;
                desc.float_default = read_float_from_config(spec.row, defaults, g_last_vw, g_last_vh);
            } else {
                desc.int_value = read_int_from_config(spec.row, initial);
                desc.int_min = spec.int_min;
                desc.int_max = spec.int_max;
                desc.int_step = spec.int_step;
                desc.int_default = read_int_from_config(spec.row, defaults);
            }
            desc.options = opt_slice.ptrs;
            desc.option_count = opt_slice.count;

            std::uint32_t row_id = 0u;
            if (g_api.row_add(g_api.ctx, section_id, &desc, &row_id) != VISE_OK || row_id == 0u) return fail();
            built_rows.push_back(RowBinding{spec.row, row_id, spec.kind, spec.triggers_hud_preview, spec.preview_hl,
                                            std::move(row_text.help)});
        }
    }

    g_page_id = page_id;
    g_built_with_drivelab = dl_present;
    g_built_lang = target_lang;
    g_rows = std::move(built_rows);
    const auto code = lang_code(target_lang);
    MT_INFO("pause menu: registered Native Transmission native Settings page (%zu rows, lang=%.*s)", g_rows.size(),
            static_cast<int>(code.size()), code.data());
    return true;
}

void sync_all_rows_from_config_locked(const Config& c) noexcept {
    for (const RowBinding& b : g_rows) {
        if (b.kind == kRowKindAction) continue;
        if (b.kind == kRowKindFloat) {
            (void)g_api.row_set_float(g_api.ctx, b.row_id, read_float_from_config(b.row, c, g_last_vw, g_last_vh));
        } else {
            (void)g_api.row_set_int(g_api.ctx, b.row_id, read_int_from_config(b.row, c));
        }
    }
}

void drain_all_row_changes_locked() noexcept {
    for (const RowBinding& b : g_rows) {
        std::int32_t iv = 0;
        float fv = 0.0f;
        std::int32_t ch = 0;
        (void)g_api.row_poll(g_api.ctx, b.row_id, &iv, &fv, &ch);
    }
}

}  // namespace

bool native_settings_try_open(const Config& current) {
    std::lock_guard<std::mutex> lock(g_native_mu);
    if (!ensure_native_page_built_locked(current)) return false;
    sync_all_rows_from_config_locked(current);
    sync_all_help_texts_locked(current);
    drain_all_row_changes_locked();
    if (g_api.page_open(g_api.ctx, g_page_id) != VISE_OK) return false;
    g_opened_at = Clock::now();
    g_seen_open = false;
    g_preview_until = TimePoint{};
    g_preview_hl = HudLayoutHighlight::None;
    g_native_active.store(true, std::memory_order_release);
    return true;
}

void native_settings_poll_and_draw_preview(const vise_draw_api_v1* d, const Config& current,
                                           const NativeConfigApplyFn& on_apply,
                                           const NativeIniFlushFn& on_close_flush) {
    if (!g_native_active.load(std::memory_order_acquire)) return;

    Config working = current;
    bool any_changed = false;
    bool closed_now = false;
    float preview_alpha = 0.0f;
    HudLayoutHighlight preview_hl = HudLayoutHighlight::None;

    {
        std::lock_guard<std::mutex> lock(g_native_mu);
        if (g_page_id == 0u || !g_api.valid()) {
            g_native_active.store(false, std::memory_order_release);
            return;
        }
        if (d != nullptr && d->viewport_width >= 640.0f && d->viewport_height >= 360.0f) {
            g_last_vw = d->viewport_width;
            g_last_vh = d->viewport_height;
        }
        bool need_resync = false;
        bool need_help_refresh = false;
        std::array<bool, kNativeWidgetPos.size()> widget_turned_off{};
        const TimePoint now = Clock::now();
        for (const RowBinding& b : g_rows) {
            std::int32_t iv = 0;
            float fv = 0.0f;
            std::int32_t ch = 0;
            if (g_api.row_poll(g_api.ctx, b.row_id, &iv, &fv, &ch) != VISE_OK || ch == 0) continue;
            // When native Hold-Y Restore All resets a widget's Custom Position toggle to Off
            // and its X/Y sliders to default in the same poll pass, skip the paired X/Y change
            // so the widget stays anchored instead of turning Custom Position back On.
            bool skip_restored_xy = false;
            for (std::size_t wi = 0; wi < kNativeWidgetPos.size(); ++wi) {
                if (b.row == kNativeWidgetPos[wi].mode_row && iv == 0) {
                    widget_turned_off[wi] = true;
                    break;
                }
                if (widget_turned_off[wi] &&
                    (b.row == kNativeWidgetPos[wi].x_row || b.row == kNativeWidgetPos[wi].y_row)) {
                    skip_restored_xy = true;
                    break;
                }
            }
            if (skip_restored_xy) continue;
            any_changed = true;
            if (apply_polled_row_to_config(b.row, iv, fv, working, g_last_vw, g_last_vh)) need_resync = true;
            if (is_binding_or_input_row(b.row)) need_help_refresh = true;
            if (b.triggers_hud_preview) {
                g_preview_until = now + std::chrono::milliseconds(static_cast<int>(kPreviewHoldSec * 1000.0f));
                g_preview_hl = b.preview_hl;
            }
        }
        if (need_resync) sync_all_rows_from_config_locked(working);
        if (need_help_refresh) sync_all_help_texts_locked(working);

        std::int32_t is_open = 0;
        const bool ok = (g_api.page_is_open(g_api.ctx, g_page_id, &is_open) == VISE_OK);
        if (ok && is_open != 0) {
            g_seen_open = true;
            bool focused_hud = false;
            if (g_api.page_get_focused_row != nullptr) {
                std::uint32_t focused_id = 0u;
                if (g_api.page_get_focused_row(g_api.ctx, g_page_id, &focused_id) == VISE_OK && focused_id != 0u) {
                    for (const RowBinding& b : g_rows) {
                        if (b.row_id == focused_id && b.triggers_hud_preview) {
                            preview_alpha = 1.0f;
                            preview_hl = b.preview_hl;
                            focused_hud = true;
                            break;
                        }
                    }
                }
            }
            if (!focused_hud && g_preview_until > now) {
                const float rem = std::chrono::duration<float>(g_preview_until - now).count();
                preview_alpha = std::clamp(rem / kPreviewFadeSec, 0.0f, 1.0f);
                preview_hl = g_preview_hl;
            }
        } else if (g_seen_open || (now - g_opened_at) >= kOpenGrace) {
            g_seen_open = false;
            g_preview_until = TimePoint{};
            g_native_active.store(false, std::memory_order_release);
            closed_now = true;
        }
    }

    if (any_changed && on_apply) on_apply(working);
    if (d != nullptr && preview_alpha > 0.01f) hud_draw_layout_preview(d, working, preview_hl, preview_alpha);
    if (closed_now && on_close_flush) on_close_flush();
}

void native_settings_on_tick_resumed(const NativeIniFlushFn& on_close_flush) {
    if (!g_native_active.load(std::memory_order_acquire)) return;
    bool closed_now = false;
    {
        std::lock_guard<std::mutex> lock(g_native_mu);
        std::int32_t is_open = 0;
        const bool still_open = g_page_id != 0u && g_api.valid() &&
                                g_api.page_is_open(g_api.ctx, g_page_id, &is_open) == VISE_OK && is_open != 0;
        if (!still_open) {
            g_seen_open = false;
            g_preview_until = TimePoint{};
            g_native_active.store(false, std::memory_order_release);
            closed_now = true;
        }
    }
    if (closed_now && on_close_flush) on_close_flush();
}

void native_settings_shutdown() {
    g_native_active.store(false, std::memory_order_release);
    std::lock_guard<std::mutex> lock(g_native_mu);
    if (g_page_id != 0u && g_api.page_destroy != nullptr) {
        (void)g_api.page_destroy(g_api.ctx, g_page_id);
    }
    g_page_id = 0u;
    g_built_lang.reset();
    g_rows.clear();
    g_api = {};
    g_seen_open = false;
    g_preview_until = TimePoint{};
}

}  // namespace mt::plugin
