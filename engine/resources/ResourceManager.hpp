#pragma once
#include "assets/AssetTracker.hpp"
#include "async/AsyncManager.hpp"
#include "resources/TextureLoader.hpp"
#include "resources/FontLoader.hpp"
#include "resources/SoundLoader.hpp"
#include "resources/MusicLoader.hpp"
#include "resources/DataLoader.hpp"
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <functional>
#include <vector>

namespace Zhenzhu {

class ResourceManager {
public:
    void Init(AssetTracker* tracker, AsyncManager* async);

    // Sync Load (blocks main thread)
    Texture2D LoadTexture(const std::string& id);
    // size: px the glyph atlas is rasterised at (first load of an id wins; cached by id).
    Font LoadFont(const std::string& id, int size = 64);
    Sound LoadSound(const std::string& id);
    Music LoadMusic(const std::string& id);
    Json LoadData(const std::string& id);

    // Async Load (non-blocking)
    void LoadTextureAsync(const std::string& id, std::function<void(Texture2D)> onDone);

    // Cache Management
    void Unload(const std::string& id);
    void UnloadUnused(const std::unordered_set<std::string>& activeIds);
    void Clear();
    void GetCacheStats() const;

private:
    void ApplyFilter(const std::string& id, Texture2D& texture);
    AssetTracker* m_Tracker{nullptr};
    AsyncManager* m_Async{nullptr};

    std::unordered_map<std::string, Texture2D> m_TextureCache;
    std::unordered_map<std::string, Font> m_FontCache;
    std::unordered_map<std::string, Sound> m_SoundCache;
    std::unordered_map<std::string, Music> m_MusicCache;
    std::unordered_map<std::string, Json> m_DataCache;
    // Async texture loads in flight: id → callbacks waiting for it.
    std::unordered_map<std::string, std::vector<std::function<void(Texture2D)>>> m_PendingTextures;

    TextureLoader m_TextureLoader;
    FontLoader m_FontLoader;
    SoundLoader m_SoundLoader;
    MusicLoader m_MusicLoader;
    DataLoader m_DataLoader;
};

} // namespace Zhenzhu
