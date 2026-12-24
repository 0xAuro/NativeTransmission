// ManualTransmission.ini → Config. The ini replaces Manual-6's VICTORY_MANUAL_*
// environment variables (D6: docs/decisions/0006-settings-ini.md).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/game_facts.hpp"
#include "core/keyboard.hpp"
#include "core/pad.hpp"
#include "core/shared_state.hpp"

namespace mt {

// The unit road speed is shown in (the gauge and the log). The game gives m/s.
enum class SpeedUnit : std::uint8_t { Kmh, Mph };

inline float speed_in(SpeedUnit u, float metres_per_second) {
    return metres_per_second * (u == SpeedUnit::Mph ? 2.2369363f : 3.6f);
}
inline std::string_view speed_unit_name(SpeedUnit u) { return u == SpeedUnit::Mph ? "mph" : "km/h"; }

struct Config {
    bool start_manual = false;              // VICTORY_MANUAL=1
    InputMode input = InputMode::Auto;      // auto (gamepad + keyboard), gamepad, or keyboard
    KeyBindings keys;                       // input = keyboard: [ up, ] down, - clutch, = manual/auto
    // input = gamepad: shift_up, shift_down, clutch (hands_off and gauge_toggle work in both modes)
    std::uint32_t shift_up = button::kX;    // VICTORY_MANUAL_KEYS=up,down (Manual-6: B up, X down)
    std::uint32_t shift_down = button::kB;
    std::uint32_t clutch = button::kLB;     // VICTORY_MANUAL_CLUTCH; 0 = off
    std::uint32_t hands_off = button::kDown;  // held: all buttons are the game's; 0 = off (not in Manual-6)
    float over_rev_limit = game::kOverRevLimit;  // 1.0..2.0, or 0 ("off") to disable downshift guard
    bool hud = true;                        // on-screen gauge
    GaugeMode hud_start_mode = GaugeMode::Full;  // initial gauge phase at startup: verbose (Full), minimal (GearOnly), or off
    bool pause_menu = true;                 // register Native Transmission settings page in Pause Menu (default on)
    float hud_size = 150.0f;                // the gauge's dial in pixels on a 1080p screen (scales with height)
    float hud_x = 18.5f;                    // the gauge's left edge, % of the screen's width (beside the minimap)
    float hud_y = 96.5f;                    // the gauge's bottom edge, % of the screen's height
    std::uint32_t gauge_toggle = button::kB;  // in the hold-hands-off view, in a car: shows/hides the gauge; 0 = off
    SpeedUnit speed_unit = SpeedUnit::Mph;  // not in Manual-6
    bool auto_brake_lights = true;          // keep brake lights lit while fully stopped in automatic mode
    bool idle_creep = true;                 // gentle idle creep in 1st, 2nd, and Reverse when off brakes/clutch
    float creep_strength = 1.0f;            // multiplier (0.2..2.0) for idle creep pull
    bool shift_throttle_cut = true;         // brief throttle cut on upshifts for crisp rev drop
    std::uint32_t shift_throttle_cut_ms = 120;  // upshift throttle cut duration in ms (20..500)
    bool auto_clutch_when_armed = true;     // return clutch button (LB) to game when driver holds a weapon
    bool stall_engine = false;              // opt-in: stall engine if lugged to a stop in 2nd+ gear without clutch
    bool engine_damage = true;              // light engine wear from sustained redlining and bad downshifts
    float engine_damage_scale = 1.0f;       // multiplier (0.1..5.0); 1.0 is light/realistic wear
    bool check_updates = true;              // one-shot startup GitHub release check
    bool warn_outdated_vise = true;         // startup VISE version check against vise-compat.json
    bool log = false;                       // VICTORY_MANUAL_LOG=1
};

struct ConfigResult {
    Config config;
    std::vector<std::string> warnings;  // one line per ignored key or bad value
};

// Parses ini text: `key = value`, `;`/`#` comments, [sections] ignored,
// keys case-insensitive. Unknown keys and bad values keep the default and
// add a warning; parsing never fails.
ConfigResult parse_config(std::string_view text);

struct IniAppendResult {
    std::string text;
    std::vector<std::string_view> added_keys;
    std::vector<std::string_view> removed_keys;
};

// Returns the full default NativeTransmission.ini template text.
std::string default_ini_text();

// Returns a new file body with any missing template keys inserted in canonical order
// and explicitly deprecated keys pruned (preserving all existing lines, comments, values,
// and CRLF/LF line endings), or std::nullopt when already up to date.
std::optional<IniAppendResult> append_missing_ini_keys(std::string_view existing);

inline constexpr float kDefaultPromptX = 98.0f;   // button column right edge, % of screen width
inline constexpr float kDefaultPromptY = 86.4f;   // base anchor (row 4), % of screen height

inline constexpr std::wstring_view kIniFileName = L"NativeTransmission.ini";

// Where the ini is, given the full path of the loaded .asi: ManualTransmission.ini
// in the same folder. With VISE's hot reload the .asi runs from a numbered shadow
// copy in plugins\.vise-hot\ (e.g. .vise-hot\ManualTransmission.1.22620.asi), so
// a module in a folder named .vise-hot looks in its parent: the real plugins folder.
std::wstring ini_path_for_module(std::wstring_view module_path);

}  // namespace mt
