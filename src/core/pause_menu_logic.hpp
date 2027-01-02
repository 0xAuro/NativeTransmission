// Pure 5-tab pause-menu settings page logic (no Win32 / VISE / I/O):
// Hick's Law (5 top-level tabs), Miller's Law & Gestalt section chunking,
// Progressive Disclosure (dependent sliders/options expand only when enabled),
// stepping, slider fractions, display strings, and comment-preserving INI updates.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/config.hpp"

namespace mt {

enum class PauseTab : std::size_t {
    Transmission = 0,
    Performance = 1,
    Exhaust = 2,
    Assists = 3,
    HudGauges = 4,
    System = 5,
};

inline constexpr std::size_t kPauseTabCount = 6;

std::string_view pause_tab_label(PauseTab tab);

enum class PauseRow : std::size_t {
    // Tab 0: TRANSMISSION
    StartManual = 0,
    RealAutoMode,
    StartGear,
    RequireClutchToShift,
    AutoDownshiftFirst,
    ReverseLockoutMoving,
    AutoParkServiceMenu,
    ClutchBite,
    RevRetention,
    OverRevLimit,
    AutoFastShifts,
    AutoTempManual,
    AutoHoldGear,
    AutoSportMode,
    IdleCreep,
    CreepStrength,
    ShiftThrottleCut,
    ShiftThrottleCutMs,
    FastManualShifts,
    EngineBraking,
    EngineBrakingInAutoD,
    AutoBrakeLights,

    // Tab 1: PERFORMANCE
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
    ExhaustVolumeBoost,
    ExhaustOpenValvesManual,
    ExhaustOnStock,
    ExhaustDynamics,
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

    // Tab 2: ASSISTS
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

    // Tab 3: HUD & GAUGES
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
    HudEditPositions,

    // Submenu: HUD LAYOUT & POSITIONS (opened via X on HUD & GAUGES or HudEditPositions)
    PosCoreX,
    PosCoreY,
    PosCoreScale,
    PosSpeedMode,
    PosSpeedX,
    PosSpeedY,
    PosSpeedScale,
    PosSpeedUnitMode,
    PosSpeedUnitX,
    PosSpeedUnitY,
    PosSpeedUnitScale,
    PosShiftLightMode,
    PosShiftLightX,
    PosShiftLightY,
    PosShiftLightScale,
    PosPedalsMode,
    PosPedalsX,
    PosPedalsY,
    PosPedalsScale,
    PosBadgesMode,
    PosBadgesX,
    PosBadgesY,
    PosBadgesScale,
    PosTelemetryMode,
    PosTelemetryX,
    PosTelemetryY,
    PosBoostMode,
    PosBoostX,
    PosBoostY,
    PosBoostScale,
    PosFuelMode,
    PosFuelX,
    PosFuelY,
    PosFuelScale,
    PosSensorsMode,
    PosSensorsX,
    PosSensorsY,
    PosSensorsScale,
    PosDriftMode,
    PosDriftX,
    PosDriftY,
    PosDriftScale,
    PosGforceMode,
    PosGforceX,
    PosGforceY,
    PosGforceScale,
    PosDragMode,
    PosDragX,
    PosDragY,
    PosDragScale,
    PosGearOnlyMode,
    PosGearOnlyX,
    PosGearOnlyY,
    PosGearOnlyScale,
    PosResetAll,

    // Tab 4: CONTROLS & SYSTEM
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
    ResetDefaults,

    Count
};

inline constexpr std::size_t kPauseRowCount = static_cast<std::size_t>(PauseRow::Count);

enum class PauseActionKind : std::uint8_t {
    Up,
    Down,
    Left,
    Right,
    Accept,
    Back,
    PrevTab,
    NextTab,
    HudPositions,
    ResetRow
};

struct PauseAction {
    PauseActionKind kind = PauseActionKind::Up;
    bool fast = false;  // Shift larger step
};

struct PauseRowMeta {
    std::string_view label;
    std::string_view title;
    std::string_view desc1;
    std::string_view desc2;
    std::string_view section;  // non-empty on the first row of a Gestalt section
    bool is_slider = false;
    bool is_toggle = false;
    bool is_selector = false;
    bool is_nested = false;  // visually indented child option revealed by a parent toggle
};

PauseRowMeta pause_row_meta(PauseRow row);
bool is_pixel_stepper_row(PauseRow row);
bool is_drivelab_deferred_row(PauseRow row) noexcept;

struct PauseMenuState {
    bool open = false;
    bool hud_layout_mode = false;
    bool drivelab_detected = false;
    std::size_t active_tab = 0;  // 0..kPauseTabCount-1
    std::size_t selected = 0;    // index into visible_rows()
    std::size_t saved_hud_selected = 0;
    float view_w = 1920.0f;
    float view_h = 1080.0f;
    bool dirty = false;
    bool close_requested = false;

    // Live editable settings (mirrors Config)
    Config cfg{};

    // Legacy compatibility accessors for existing tests/callers
    void load_from(const Config& c);
    void apply_to(Config& c) const;
    void open_with(const Config& c);
    void close();

    // Progressive-disclosure list of rows visible in the current tab.
    std::vector<PauseRow> visible_rows() const;
    PauseRow current_row() const;

    void select_tab(std::size_t tab_idx);
    void apply(PauseAction action);
    void set_slider_fraction(PauseRow row, float frac);
    float slider_fraction(PauseRow row) const;
    bool toggle_value(PauseRow row) const;
    std::pair<std::size_t, std::size_t> selector_position(PauseRow row) const;
    std::string value_label(PauseRow row, bool is_gamepad, std::uint8_t gamepad_kind = 0) const;
    static bool is_pad_binding_row(PauseRow row);
    std::uint32_t pad_binding_button(PauseRow row) const;
    static bool is_key_binding_row(PauseRow row);
    std::uint8_t key_binding_vk(PauseRow row) const;
};

// Updates existing key = value lines in-place (preserving comments, blank lines,
// and formatting) and appends any missing keys under [NativeTransmission].
std::string update_ini_from_pause_state(std::string_view ini_text, const PauseMenuState& st);

// Overlay-aware focus policy for the Pause Menu: accepts input when our process is
// foreground, OR when the game window is visible & unminimized behind a transparent /
// tool-window / click-through overlay or the same external wrapper window that was
// active when the menu opened. Blocks Alt-Tabbing to unrelated desktop apps or minimized state.
inline constexpr bool is_menu_input_focused(bool own_foreground, std::uintptr_t fg_hwnd, std::uintptr_t opened_fg,
                                            bool fg_is_overlay, bool game_visible_unminimized) {
    if (own_foreground) return true;
    if (!game_visible_unminimized) return false;
    return fg_hwnd == 0u || fg_is_overlay || (opened_fg != 0u && fg_hwnd == opened_fg);
}

// Strict GameInput / EnginePad fallback filter for the Pause Menu: suppresses the
// hook-mirrored mask whenever a physical controller backend (SDL3, XInput, sony_hid)
// is already connected OR when tracked keyboard keys / Ctrl / Alt modifiers are held,
// preventing host virtual keyboard-to-pad mirrors from double-firing keys or flickering
// keyboard prompts to Xbox icons.
inline constexpr std::pair<std::uint16_t, bool> filter_gameinput_fallback(bool physical_connected,
                                                                          bool mods_or_kb_active, std::uint16_t gi_mask,
                                                                          bool gi_connected) {
    if (physical_connected || mods_or_kb_active) return {std::uint16_t{0}, false};
    return {gi_mask, gi_connected};
}

// Classifies SDL_GamepadType into icon kind (0=Xbox, 1=PlayStation, 2=Nintendo Switch).
[[nodiscard]] constexpr std::uint8_t classify_sdl3_gamepad_type(int sdl_type) noexcept {
    if (sdl_type == 4 || sdl_type == 5 || sdl_type == 6) return 1;
    if (sdl_type == 7 || sdl_type == 8 || sdl_type == 9 || sdl_type == 10) return 2;
    return 0;
}

struct InlineToken {
    std::string keycap;
    bool circle = false;
    bool ps = false;
    bool is_pad = false;
};

struct PauseRowDesc {
    std::string_view desc1;
    std::string_view desc2;
};

[[nodiscard]] InlineToken pad_badge_for_button(std::uint32_t bit, std::uint8_t gk);
[[nodiscard]] InlineToken key_badge_for_vk(std::uint8_t vk);
[[nodiscard]] bool is_known_inline_token(std::string_view tok) noexcept;
[[nodiscard]] InlineToken resolve_inline_token(std::string_view tok, bool is_pad, std::uint8_t gk, const Config& cfg);
[[nodiscard]] PauseRowDesc resolve_pause_row_desc(const Config& cfg, PauseRow row, bool is_pad);

}  // namespace mt
