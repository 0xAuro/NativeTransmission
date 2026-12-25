// Non-blocking startup GitHub release check + remote vise-compat.json VISE version check,
// rendered with the shared 0xAuro cross-mod VISE overlay toast protocol.
#pragma once

#include <vise.h>

#include <string>

namespace mt::plugin {

void update_check_start(const vise_host_api_v1* host, bool overlay_draw, const std::wstring& ini_path);
void update_check_shutdown(const vise_host_api_v1* host);

}  // namespace mt::plugin
