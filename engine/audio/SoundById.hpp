#pragma once
#include <string>

namespace Zhenzhu {

// Plays a one-shot sound by asset ID (ResourceManager caches it) on a bus. Lets game code play
// sounds without touching raylib's Sound type. False when the audio or resource service is
// missing (headless) or the ID is empty.
bool PlaySoundById(const std::string& assetId, const std::string& bus = "sfx");

} // namespace Zhenzhu
