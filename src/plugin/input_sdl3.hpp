// Input path B (D3): MinHook on the runner's SDL3.dll SDL_GetGamepadButton and
// SDL_GetGamepadAxis. Works on the larp family (VODKA, LarpCity, CNF-Larp),
// where one runner thread polls SDL every ~1 ms (spike S3).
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
