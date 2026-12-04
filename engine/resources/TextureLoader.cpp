#include "resources/TextureLoader.hpp"
#include "utils/Logger.hpp"
#include "platform/FileSystem.hpp"

namespace Zhenzhu {

Texture2D TextureLoader::Load(const std::string& path) {
    if (!FileSystem::Exists(path)) {
        LOG_ERROR("TextureLoader: file not found: " + path);
        return FallbackTexture();
    }
    Texture2D texture = LoadTexture(path.c_str());
    LOG_DEBUG("TextureLoader: loaded " + path);
    return texture;
}

void TextureLoader::Unload(Texture2D texture) {
    if (IsFallback(texture)) return;   // shared; several cache entries may point at it
    UnloadTexture(texture);
}

Texture2D TextureLoader::FallbackTexture() {
    if (m_Fallback.id == 0) {
        Image image = GenImageChecked(8, 8, 2, 2, MAGENTA, BLACK);
        m_Fallback = LoadTextureFromImage(image);
        UnloadImage(image);
    }
    return m_Fallback;
}

void TextureLoader::ReleaseFallback() {
    if (m_Fallback.id != 0) UnloadTexture(m_Fallback);
    m_Fallback = {};
}

} // namespace Zhenzhu
