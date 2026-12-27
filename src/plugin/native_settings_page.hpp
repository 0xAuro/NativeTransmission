// Native Settings Page integration via VISE `vise_core_get_gameui_api`.
// When the active VISE runtime exposes Native Settings Pages, NativeTransmission
// renders inside the game's own Settings screen (native tabs, section headers,
// toggles, int/float sliders, choice lists, descriptions, and Restore Default /
// Restore All). Older VISE runtimes cleanly fall back to the overlay pause page.
#pragma once

#include <vise.h>

#include <cstdint>
#include <functional>

#include "core/config.hpp"

namespace mt::plugin {

using NativeConfigApplyFn = std::function<void(const Config& updated)>;
using NativeIniFlushFn = std::function<void()>;

// Attempts to open NativeTransmission's native Settings page synced to `current`.
// Returns true if the native Settings screen open request was accepted (caller
// must NOT open the fallback overlay), or false on older VISE runtimes.
bool native_settings_try_open(const Config& current);

// Polls active native Settings rows on each DX12 HUD frame, invokes `on_apply`
// for any live change, draws a brief HUD preview overlay when a HUD setting is
// adjusted, and invokes `on_close_flush` once the player exits native Settings.
void native_settings_poll_and_draw_preview(const vise_draw_api_v1* d, const Config& current,
                                           const NativeConfigApplyFn& on_apply, const NativeIniFlushFn& on_close_flush);

// Called from the script tick callback when gameplay resumes after pause closes.
void native_settings_on_tick_resumed(const NativeIniFlushFn& on_close_flush);

// Destroys the registered native Settings page on plugin shutdown / hot-reload.
void native_settings_shutdown();

}  // namespace mt::plugin
