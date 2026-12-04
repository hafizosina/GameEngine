#include "resources/SoundLoader.hpp"
#include "utils/Logger.hpp"
#include "platform/FileSystem.hpp"

namespace Zhenzhu {

Sound SoundLoader::Load(const std::string& path) {
    if (!FileSystem::Exists(path)) {
        LOG_WARN("SoundLoader: not found: " + path);
        return FallbackSound();
    }
    Sound sound = LoadSound(path.c_str());
    LOG_DEBUG("SoundLoader: loaded " + path);
    return sound;
}

void SoundLoader::Unload(Sound sound) {
    UnloadSound(sound);
}

Sound SoundLoader::FallbackSound() {
    return Sound{};
}

} // namespace Zhenzhu
