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
    Assists = 2,
    HudGauges = 3,
    System = 4,
};

inline constexpr std::size_t kPauseTabCount = 5;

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
    IdleCreep,
    CreepStrength,
    ShiftThrottleCut,
    ShiftThrottleCutMs,
    EngineBraking,
    AutoBrakeLights,

    // Tab 1: PERFORMANCE
    LaunchControl,
    LaunchRpmPct,
    LaunchTurboSpool,
    BurnoutMode,
    RevLimiter,
    FreeRevAudio,
    ExhaustPops,
    ExhaustPopMin,
    ExhaustPopMax,
    ExhaustPopIntervalMs,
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
    PowerSlideProtection,
    AutoClutchArmed,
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
    HudSpeedometer,
    HudSize,
    HudWidgetScale,
    HudPassengerMode,
    HudBoostGauge,
    HudFuelGauge,
    HudFuelWarnPct,
    HudEngineSensors,
    TempUnitRow,
    HudShiftLight,
    HudPedalBars,
    HudGforceGlobe,
    HudDriftTelemetry,
    HudShiftPreview,
    HudDragTimers,
    HudEditPositions,

    // Submenu: HUD LAYOUT & POSITIONS (opened via X on HUD & GAUGES or HudEditPositions)
    PosCoreX,
    PosCoreY,
    PosSpeedMode,
    PosSpeedX,
    PosSpeedY,
    PosSpeedUnitMode,
    PosSpeedUnitX,
    PosSpeedUnitY,
    PosShiftLightMode,
    PosShiftLightX,
    PosShiftLightY,
    PosPedalsMode,
    PosPedalsX,
    PosPedalsY,
    PosBoostMode,
    PosBoostX,
    PosBoostY,
    PosFuelMode,
    PosFuelX,
    PosFuelY,
    PosPreviewMode,
    PosPreviewX,
    PosPreviewY,
    PosSensorsMode,
    PosSensorsX,
    PosSensorsY,
    PosDriftMode,
    PosDriftX,
    PosDriftY,
    PosGforceMode,
    PosGforceX,
    PosGforceY,
    PosDragMode,
    PosDragX,
    PosDragY,
    PosResetAll,

    // Tab 4: CONTROLS & SYSTEM
    InputModeRow,
    PadShiftUp,
    PadShiftDown,
    PadClutch,
    PadHandsOff,
    PadGaugeToggle,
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

struct PauseMenuState {
    bool open = false;
    bool hud_layout_mode = false;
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
};

// Updates existing key = value lines in-place (preserving comments, blank lines,
// and formatting) and appends any missing keys under [NativeTransmission].
std::string update_ini_from_pause_state(std::string_view ini_text, const PauseMenuState& st);

}  // namespace mt
