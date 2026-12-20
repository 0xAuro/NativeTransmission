// Opt-in native Pause Menu settings page for NativeTransmission, styled after
// NativeFirstPerson's Vice City two-column Settings UI.
#pragma once

#include <string>

#include <vise.h>

namespace mt::plugin {

void pause_menu_install(const vise_host_api_v1* host, bool overlay_draw, const std::wstring& ini_path);
void pause_menu_shutdown(const vise_host_api_v1* host);

}  // namespace mt::plugin
