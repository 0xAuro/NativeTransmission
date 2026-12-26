// Input path B (D3): MinHook on SDL3.dll SDL_GetGamepadButton and
// SDL_GetGamepadAxis for hosts that poll SDL3 gamepads directly.
#pragma once

#include "plugin/input_source.hpp"

namespace mt::plugin {

class Sdl3InputSource final : public InputSource {
public:
    InstallResult install() override;
    void uninstall() override;
    const char* name() const override { return "SDL3"; }

private:
    int not_ready_ticks_ = 0;
};

}  // namespace mt::plugin
