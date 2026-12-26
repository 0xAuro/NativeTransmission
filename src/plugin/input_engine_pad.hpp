// Input path B: SafetyHook inline hooks on the game engine's CPad button and
// trigger setters (build 1.0.2.1 RVAs 0x439EEB0 / 0x439EEF0). Activated only
// when GameInput is absent so runtimes that feed the engine's pad object
// directly (including native DualSense/DS4/Switch/XInput paths) work without
// relying on SDL3 gamepad visibility.
#pragma once

#include <cstddef>
#include <cstdint>

#include "plugin/input_source.hpp"

namespace mt::plugin {

class EnginePadInputSource final : public InputSource {
public:
    void set_target_image(std::uintptr_t base, std::size_t size) {
        image_base_ = base;
        image_size_ = size;
    }

    InstallResult install() override;
    void uninstall() override;
    const char* name() const override { return "EnginePad"; }

private:
    std::uintptr_t image_base_ = 0;
    std::size_t image_size_ = 0;
};

}  // namespace mt::plugin
