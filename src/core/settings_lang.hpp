// Localized static string tables for the Native Transmission VISE Settings page
// across all 13 shipped game languages. Pure core module (no Windows / VISE / I/O).
#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "core/lang.hpp"
#include "core/pause_menu_logic.hpp"

namespace mt {

// Brand title kept invariant across locales so "VISE Plugins -> Native Transmission"
// navigation stays consistent in every language.
inline constexpr const char* kSettingsPageTitle = "Native Transmission";

// Invariant native autonyms for slots 1..13 of the 14-item language picker
// (matching lang_to_list_index order).
inline constexpr std::array<const char*, kLangCount> kLanguageAutonyms = {
    "English", "Français", "Deutsch", "Italiano", "Español",  "Português", "Polski",
    "Русский", "한국어",   "日本語",  "简体中文", "繁體中文", "Türkçe",
};

inline constexpr std::size_t kNativeTabCount = 7u;
inline constexpr std::size_t kNativeSectionCount = 24u;
inline constexpr std::size_t kHudLayoutWidgetCount = 14u;
inline constexpr std::size_t kLocalizedRowCount = 117u;

enum class SettingsSection : std::size_t {
    ModeAndStartup = 0,
    ManualAndClutch,
    AutomaticAndSport,
    ShiftAndCoastFeel,
    ChassisAndBrakes,
    LaunchControl,
    RevLimiterAndEngine,
    VolumeAndAcoustics,
    PopsAndBangs,
    OverrunBurble,
    FlamesAndSmoke,
    TractionAndStability,
    CombatAndRealism,
    HeavyTrucksAndUtility,
    Aircraft,
    CoreGauge,
    Appearance,
    StatusBadges,
    Instruments,
    TelemetryAndTimers,
    Controls,
    KeyboardAndMouse,
    System,
    Language,
    Count
};

static_assert(static_cast<std::size_t>(SettingsSection::Count) == kNativeSectionCount);

enum class LocalizedRowId : std::size_t {
    // Tab 0: Transmission (22)
    StartManual = 0,
    RealAutoMode,
    StartGear,
    AutoParkServiceMenu,
    RequireClutchToShift,
    ClutchBite,
    RevRetention,
    OverRevLimit,
    AutoDownshiftFirst,
    ReverseLockoutMoving,
    AutoSportMode,
    AutoFastShifts,
    AutoHoldGear,
    AutoTempManual,
    ShiftThrottleCut,
    ShiftThrottleCutMs,
    FastManualShifts,
    IdleCreep,
    CreepStrength,
    EngineBraking,
    EngineBrakingInAutoD,
    AutoBrakeLights,

    // Tab 1: Performance (10)
    TyreHeat,
    BrakeHeatFade,
    BrakeFadeFeedback,
    RearWheelSteering,
    LaunchControl,
    LaunchTriggerRow,
    LaunchRpmPct,
    LaunchTurboSpool,
    RevLimiter,
    FreeRevAudio,

    // Tab 2: Exhaust (23)
    ExhaustVolumeBoost,
    ExhaustOpenValvesManual,
    ExhaustDynamics,
    ExhaustOnStock,
    ExhaustPops,
    ExhaustPopMin,
    ExhaustPopMax,
    ExhaustPopIntervalMs,
    ExhaustPopIntervalRandom,
    ExhaustPopIntervalMinMs,
    ExhaustPopIntervalMaxMs,
    ExhaustPopMinRpm,
    ExhaustPopChance,
    OverrunBurble,
    BurbleMaxPops,
    BurbleIntensity,
    BurbleDurationMs,
    BurbleMinRpmPct,
    BurbleMinSpeedMph,
    ExhaustFlames,
    ExhaustFlameScale,
    ExhaustFlameIntervalMs,
    ExhaustSmoke,

    // Tab 3: Assists (17)
    TcsMode,
    EscMode,
    AbsMode,
    DriftAssist,
    TriggerGripFeedback,
    RevLimiterVibration,
    PowerSlideProtection,
    AutoClutchArmed,
    AutoSwitchWeaponManual,
    AutoSwitchPhoneManual,
    StallEngine,
    EngineDamage,
    EngineDamageScale,
    TruckRangeSplitter,
    JakeBrake,
    PlaneThrottleHold,
    PlaneThrottlePreset,

    // Tab 4: HUD & Gauges (25)
    SpeedUnit,
    HudStartMode,
    HudThemeRow,
    HudAccentColorRow,
    HudNeedleColorRow,
    HudTextColorRow,
    HudFontRow,
    HudStatusBadges,
    HudBadgeStyleRow,
    HudBadgeColorRow,
    HudSpeedometer,
    HudSize,
    HudWidgetScale,
    HudPassengerMode,
    HudBoostGauge,
    HudFuelGauge,
    HudFuelWarnPct,
    HudEngineSensors,
    TempUnitRow,
    PowerUnitRow,
    HudShiftLight,
    HudPedalBars,
    HudGforceGlobe,
    HudDriftTelemetry,
    HudDragTimers,

    // Tab 6: Controls (20)
    InputModeRow,
    PadShiftUp,
    PadShiftDown,
    PadClutch,
    PadHandsOff,
    PadGaugeToggle,
    PadHandsOffModeSwitch,
    KeyShiftUp,
    KeyShiftDown,
    KeyPark,
    KeyClutch,
    KeyToggle,
    KeyGauge,
    KbSoftThrottle,
    KbSoftThrottleCap,
    PauseMenuEntry,
    CheckUpdates,
    WarnOutdatedVise,
    DiagnosticLog,
    Language,

    Count
};

static_assert(static_cast<std::size_t>(LocalizedRowId::Count) == kLocalizedRowCount);

struct LocalizedRowText {
    const char* label;
    const char* help;
};

struct LocalizedHudLayout {
    // 14 HUD Layout widgets: Core Gauge, Speedometer, Speed Unit, Shift Light, Pedal Bars,
    // Status Badges, Telemetry Stack, Boost Gauge, Fuel Gauge, Engine Sensors, Drift Telemetry,
    // G-Force Globe, Drag Timers, Minimal Gauge (Gear Only).
    std::array<const char*, kHudLayoutWidgetCount> sections;
    std::array<const char*, kHudLayoutWidgetCount> names;
    const char* core_x_label;
    const char* core_y_label;
    const char* core_size_label;
    const char* custom_position_label;
    const char* x_suffix;
    const char* y_suffix;
    const char* size_suffix;
    const char* core_pos_help;
    const char* core_size_help;
    const char* widget_custom_pos_help;
    const char* widget_xy_help;
    const char* widget_size_help;
};

struct LocalizedOptions {
    const char* off;
    const char* left_right;
    const char* language_auto;
    std::array<const char*, 3> start_mode;
    std::array<const char*, 4> start_gear;
    std::array<const char*, 4> engine_brake;
    std::array<const char*, 4> brake_fade;
    std::array<const char*, 4> brake_fade_fb;
    std::array<const char*, 4> launch_mode;
    std::array<const char*, 2> launch_trigger;
    std::array<const char*, 3> rev_limiter;
    std::array<const char*, 3> exhaust_flame;
    std::array<const char*, 4> exhaust_dynamics;
    std::array<const char*, 3> exhaust_smoke;
    std::array<const char*, 3> assist_level;
    std::array<const char*, 4> drift_assist;
    std::array<const char*, 4> trigger_feedback;
    std::array<const char*, 3> truck_mode;
    std::array<const char*, 2> speed_unit;
    std::array<const char*, 3> hud_start;
    std::array<const char*, 10> hud_theme;
    std::array<const char*, 8> hud_color;
    std::array<const char*, 5> hud_font;
    std::array<const char*, 2> hud_badge_style;
    std::array<const char*, 7> hud_badge_color;
    std::array<const char*, 2> temp_unit;
    std::array<const char*, 2> power_unit;
    std::array<const char*, 3> input_mode;
};

struct SettingsStrings {
    std::array<const char*, kNativeTabCount> tabs;
    std::array<const char*, kNativeSectionCount> sections;
    std::array<LocalizedRowText, kLocalizedRowCount> rows;
    LocalizedHudLayout hud_layout;
    LocalizedOptions options;
};

// Returns the localized settings string table for `lang`.
[[nodiscard]] const SettingsStrings& settings_strings(Lang lang) noexcept;

// Returns the 14-item language picker array (slot 0 = localized Auto, slots 1..13 = autonyms).
[[nodiscard]] std::array<const char*, kLangCount + 1u> language_picker_options(Lang lang) noexcept;

// Maps a non-layout PauseRow to its LocalizedRowId, or std::nullopt for HUD Layout rows.
[[nodiscard]] std::optional<LocalizedRowId> localized_row_id_for(PauseRow row) noexcept;

// Maps the first row of each non-layout section to its SettingsSection, or std::nullopt.
[[nodiscard]] std::optional<SettingsSection> settings_section_for(PauseRow row) noexcept;

// Formats the localized section (empty if continuing), label, and help text for any
// HUD Layout PauseRow (PosCoreX..PosGearOnlyScale).
struct HudLayoutRowStrings {
    std::string section;
    std::string label;
    std::string help;
};

[[nodiscard]] std::optional<HudLayoutRowStrings> localized_hud_layout_row(Lang lang, PauseRow row);

// Per-language static table accessors (implemented in settings_lang_<cc>.cpp).
namespace detail {
[[nodiscard]] const SettingsStrings& settings_lang_en() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_fr() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_de() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_it() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_es() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_pt() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_pl() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_ru() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_ko() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_ja() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_zh() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_zh_tw() noexcept;
[[nodiscard]] const SettingsStrings& settings_lang_tr() noexcept;
}  // namespace detail

}  // namespace mt
