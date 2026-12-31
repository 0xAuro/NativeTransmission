// Input path A: MinHook on IGameInputReading::GetGamepadState, resolved via
// gameinput.dll's GameInputCreate (native DLL or the game image's HLE IAT).
// Sees every controller the runner feeds to the game (PlayStation native HID,
// SDL3, XInput, and keyboard/mouse stand-ins) through a single atomic hook.
#pragma once

#include <cstddef>
#include <cstdint>

#include "core/shared_state.hpp"
#include "plugin/input_source.hpp"

namespace mt::plugin {

// Standalone GameInput rumble bridge for hosts where EnginePad handles input and SDL3.dll
// is not loaded (e.g. native GameInput runners). Hooks IGameInputDevice::SetRumbleState and
// merges grip + impulse-trigger haptics non-destructively with native game rumble.
void gameinput_rumble_bridge_set_image(std::uintptr_t base, std::size_t size) noexcept;
bool gameinput_rumble_bridge_update(const SharedState& s, float raw_lt_f, float raw_rt_f,
                                    std::uint64_t now_ms) noexcept;
void gameinput_rumble_bridge_silence() noexcept;
void gameinput_rumble_bridge_shutdown() noexcept;

class GameInputInputSource final : public InputSource {
public:
    void set_target_image(std::uintptr_t base, std::size_t size) {
        image_base_ = base;
        image_size_ = size;
        gameinput_rumble_bridge_set_image(base, size);
    }

    InstallResult install() override;
    void uninstall() override;
    InstallResult install_keyboard_only();
    void uninstall_keyboard_only();
    const char* name() const override { return "GameInput"; }

private:
    std::uintptr_t image_base_ = 0;
    std::size_t image_size_ = 0;
    void* cached_create_fn_ = nullptr;
    const char* create_origin_ = "unknown";
    bool create_resolved_ = false;
    std::uint64_t first_wait_ms_ = 0;
    std::uint64_t next_probe_ms_ = 0;
    bool logged_wait_ = false;
    std::uint64_t kb_first_wait_ms_ = 0;
    std::uint64_t kb_next_probe_ms_ = 0;
};

}  // namespace mt::plugin
