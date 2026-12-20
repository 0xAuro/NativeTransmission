// The gauge button's row in the game's hold-DOWN view ("CAR GAUGE" and the
// button), drawn in the game's own look: its font and controller picture from
// VISE's game atlas (docs/VISE-UI.md), as script sprites from a script tick
// every frame while the view is up. Without the atlas there is no prompt (the
// button still works). Script thread only; never on the gearbox hook.
#pragma once

#include <vise.h>

namespace mt::plugin {

// After hud_install: only with a gauge (shared().gauge_ready).
void game_prompt_install(const vise_host_api_v1* host);
void game_prompt_shutdown(const vise_host_api_v1* host);

}  // namespace mt::plugin
