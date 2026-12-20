// The gauge (Phase 4): a rev counter in the style of Manual-6's larp-gauge,
// drawn with VISE's register_hud beside the minimap while the player drives:
// ticks every 200 rpm, a red zone, an eased needle, the gear in a ring (green
// in manual, yellow with the clutch, white in automatic) and the speed. Needs
// VISE's overlay ("overlay_draw"); without it, one log line and nothing is
// drawn. The draw callback runs on the overlay render thread: it reads
// SharedState's atomics only and never calls the game.
#pragma once

#include <string>

#include <vise.h>

#include "core/config.hpp"

namespace mt::plugin {

// `ini_path`: ManualTransmission.ini; VISE's scripts folder is beside its
// folder. Saving the ini applies hud_size, hud_x, hud_y, prompt_x, prompt_y and
// speed_unit at once (watched from a script tick).
void hud_install(const vise_host_api_v1* host, bool overlay_draw, const std::wstring& ini_path);
void hud_shutdown(const vise_host_api_v1* host);
void hud_apply_live_config(const Config& c);
void hud_mark_ini_synced();

// For the gauge button's prompt (game_prompt.*): the screen as the overlay
// last saw it and the live prompt_x / prompt_y. Any thread.
struct PromptPlace {
    float vw = 0, vh = 0, x_pct = 0, y_pct = 0;
};
PromptPlace hud_prompt_place();

}  // namespace mt::plugin
