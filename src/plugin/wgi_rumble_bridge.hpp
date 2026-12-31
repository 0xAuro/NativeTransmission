#pragma once

#include <cstdint>

namespace mt::plugin {

// Windows.Gaming.Input (WinRT) four-motor impulse-trigger + grip rumble bridge.
// Hooks IGamepad::put_Vibration to merge our trigger/rev-limiter haptics with host
// vibration so neither overwrites the other. Returns true if an active WGI gamepad
// was found and handled the demand.
bool wgi_rumble_bridge_update(float grip_low, float grip_high, float trig_left, float trig_right,
                              std::uint64_t now_ms) noexcept;

void wgi_rumble_bridge_shutdown() noexcept;

}  // namespace mt::plugin
