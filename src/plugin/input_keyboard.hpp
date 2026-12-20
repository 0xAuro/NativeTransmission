// The PC-key input mode (input = keyboard): a VISE script tick reads the bound
// keys (GetAsyncKeyState, only while the game's window has focus) and turns them
// into shifts, the clutch, the manual/auto switch and the gauge's show/hide
// through core KeyboardInput.
// The keys are never hidden from the game; the pad's buttons all stay the game's.
// The SDL3 path still runs in this mode, for the right trigger (finding the car)
// and the gauge prompt in the game's hold-DOWN view.
#pragma once

#include <vise.h>

namespace mt::plugin {

void keyboard_install(const vise_host_api_v1* host);
void keyboard_shutdown(const vise_host_api_v1* host);

}  // namespace mt::plugin
