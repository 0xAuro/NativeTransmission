// Pure pause-menu settings page logic (no Win32 / VISE / I/O): rows, stepping,
// slider fractions, display strings, and comment-preserving INI updates.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "core/config.hpp"

namespace mt {

enum class PauseRow : std::size_t {
    StartManual = 0,
    SpeedUnit = 1,
    HudStartMode = 2,
    AutoBrakeLights = 3,
    IdleCreep = 4,
    CreepStrength = 5,
    ShiftThrottleCut = 6,
    ShiftThrottleCutMs = 7,
    AutoClutchArmed = 8,
    StallEngine = 9,
    EngineDamage = 10,
    EngineDamageScale = 11,
    OverRevLimit = 12,
    HudSize = 13,
    PauseMenuEntry = 14,
    ResetDefaults = 15,
};

inline constexpr std::size_t kPauseRowCount = 16;

enum class PauseActionKind : std::uint8_t { Up, Down, Left, Right, Accept, Back };

struct PauseAction {
    PauseActionKind kind = PauseActionKind::Up;
    bool fast = false;  // Shift / LB / RB larger step
};

struct PauseRowMeta {
    std::string_view label;
    std::string_view title;
    std::string_view desc1;
    std::string_view desc2;
    bool is_slider = false;
    bool is_toggle = false;
    bool is_selector = false;
};

PauseRowMeta pause_row_meta(PauseRow row);

struct PauseMenuState {
    bool open = false;
    std::size_t selected = 0;
    bool dirty = false;
    bool close_requested = false;

    bool start_manual = false;
    SpeedUnit speed_unit = SpeedUnit::Mph;
    GaugeMode hud_start_mode = GaugeMode::Full;
    bool auto_brake_lights = true;
    bool idle_creep = true;
    float creep_strength = 1.0f;
    bool shift_throttle_cut = true;
    std::uint32_t shift_throttle_cut_ms = 120;
    bool auto_clutch_when_armed = true;
    bool stall_engine = false;
    bool engine_damage = true;
    float engine_damage_scale = 1.0f;
    float over_rev_limit = game::kOverRevLimit;  // 0 = off, else 1.0..2.0
    float hud_size = 150.0f;
    bool pause_menu = true;

    void load_from(const Config& c);
    void apply_to(Config& c) const;
    void open_with(const Config& c);
    void close();
    void apply(PauseAction action);
    void set_slider_fraction(std::size_t row_idx, float frac);
    float slider_fraction(std::size_t row_idx) const;
    bool toggle_value(std::size_t row_idx) const;
    std::pair<std::size_t, std::size_t> selector_position(std::size_t row_idx) const;
    std::string value_label(std::size_t row_idx, bool is_gamepad) const;
};

// Updates existing key = value lines in-place (preserving comments, blank lines,
// and formatting) and appends any missing keys under [NativeTransmission].
std::string update_ini_from_pause_state(std::string_view ini_text, const PauseMenuState& st);

}  // namespace mt
