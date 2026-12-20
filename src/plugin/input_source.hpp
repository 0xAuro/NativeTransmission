// One way of reading the pad and hiding single buttons from the game (D3,
// docs/decisions/0003-input-path.md). Implementations run ShiftInput on every
// reading of the shift and clutch buttons and give the game ShiftOutput's buttons.
#pragma once

namespace mt::plugin {

enum class InstallResult {
    Installed,  // reading the pad; SharedState::input_ready is set
    NotYet,     // what it hooks isn't loaded yet: try again from the script tick
    Failed,     // can't work here (logged): try the next one
};

class InputSource {
public:
    virtual ~InputSource() = default;
    virtual InstallResult install() = 0;
    virtual void uninstall() = 0;  // safe to call when not installed
    virtual const char* name() const = 0;
};

}  // namespace mt::plugin
