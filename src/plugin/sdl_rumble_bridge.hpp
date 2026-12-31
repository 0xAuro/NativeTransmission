#pragma once

#include <cstdint>

namespace mt::plugin {

// Routes grip rumble (rev limiter vibration) and impulse trigger haptics directly through
// the runner's loaded SDL3.dll (when present), hooking SDL_RumbleGamepad /
// SDL_RumbleGamepadTriggers to merge non-destructively with native game rumble so the
// runner never overwrites our feedback. Returns true when SDL3 handled the output.
bool sdl_rumble_bridge_update(float grip_low, float grip_high, float trig_left, float trig_right,
                              std::uint64_t now_ms) noexcept;

// Sends impulse-trigger rumble only via SDL_RumbleGamepadTriggers (never calls SDL_RumbleGamepad),
// for hosts whose HLE GameInput::SetRumbleState forwards grip motors but ignores trigger motors.
void sdl_trigger_rumble_update(float trig_left, float trig_right, std::uint64_t now_ms) noexcept;

// Unhooks SDL3 rumble detours cleanly during plugin shutdown.
void sdl_rumble_bridge_shutdown() noexcept;

}  // namespace mt::plugin
