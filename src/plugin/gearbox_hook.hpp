// The gearbox update hook (D4, docs/decisions/0004-gearbox-hook-shape.md).
// For every geared car it looks for the player's (PlayerDetect); for the
// player's car in manual it holds the driver's gear through the gear limits
// and applies the clutch, both undone so the game's own logic never keeps them.
#pragma once

#include <vise.h>

#include <cstddef>
#include <cstdint>

namespace mt::plugin {

// Registers the hook and its logging tick. Logs one line and returns false on
// any failure (the plugin then stays idle).
bool gearbox_install(const vise_host_api_v1* host, std::uintptr_t image_base, std::size_t image_size);

// Unregisters the tick and puts back a drive state the clutch replaced. VISE
// removes the hook itself before shutdown.
void gearbox_shutdown(const vise_host_api_v1* host);

}  // namespace mt::plugin
