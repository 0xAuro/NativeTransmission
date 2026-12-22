// The gauge button's row in the game's hold-DOWN view ("CAR GAUGE" and the
// button), registered directly with the game's native UI prompt manager so the
// game itself lays it out, stacks it dynamically, and renders its font/icon.
// Falls back to VISE's game atlas only for non-ABXY bindings or when the native
// prompt builder is unavailable. Script thread only; never on the gearbox hook.
#pragma once

#include <vise.h>

namespace mt::plugin {

// After hud_install: only with a gauge (shared().gauge_ready).
void game_prompt_install(const vise_host_api_v1* host);
void game_prompt_shutdown(const vise_host_api_v1* host);

}  // namespace mt::plugin
