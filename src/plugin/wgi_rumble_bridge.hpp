#pragma once

#include <cstdint>

namespace mt::plugin {

// Windows.Gaming.Input (WinRT) four-motor impulse-trigger + grip rumble bridge.
// Hooks IGamepad::put_Vibration to merge our trigger/rev-limiter haptics with host
// vibration so neither overwrites the other. Returns true if an active WGI gamepad
// was found and handled the demand.
bool wgi_rumble_bridge_update(float grip_low, float grip_high, float trig_left, float trig_right,
                              std::uint64_t now_ms) noexcept;

// Called from the per-frame render callback (which keeps running while paused or unfocused).
// Immediately zeroes latched WGI trigger/grip motors if paused/unfocused or if the script
// fiber has not refreshed haptics within 120 ms. Returns true if vibration was silenced.
bool wgi_rumble_bridge_watchdog(std::uint64_t now_ms, bool force_silence) noexcept;

void wgi_rumble_bridge_shutdown() noexcept;

}  // namespace mt::plugin
