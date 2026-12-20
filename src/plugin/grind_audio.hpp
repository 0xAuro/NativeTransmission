// Procedural metallic gear-grind audio (Win32 PlaySoundW SND_MEMORY | SND_ASYNC)
// with optional custom gear_grind.wav override next to NativeTransmission.ini.
#pragma once

#include <string>

namespace mt::plugin {

void audio_init(const std::wstring& ini_path);
void audio_play_grind(bool heavy);
void audio_shutdown();

}  // namespace mt::plugin
