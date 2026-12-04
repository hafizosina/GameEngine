#pragma once
#include "assets/AssetTracker.hpp"
#include "async/AsyncManager.hpp"
#include "resources/TextureLoader.hpp"
#include "resources/FontLoader.hpp"
#include "resources/SoundLoader.hpp"
#include "resources/MusicLoader.hpp"
#include "resources/DataLoader.hpp"
#include "resources/Handle.hpp"
#include "resources/ResourceSlots.hpp"
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <functional>
#include <vector>

namespace Zhenzhu {

// Size of the texture a handle draws (the fallback's for a stale or null handle).
struct TextureInfo {
    int  width    = 0;
    int  height   = 0;
    bool fallback = false;   // the handle draws the shared magenta checker (missing / stale / null)
};

class ResourceManager {
public:
    ResourceManager();
    void Init(AssetTracker* tracker, AsyncManager* async);

    // ── Textures: by handle ──────────────────────────────────────────────────────────────────
    // LoadTexture returns a TextureHandle, cached by asset ID (same ID → same handle until it is
    // unloaded). Unload / UnloadUnused / Clear free the GPU texture and make every copy of the
    // handle stale: a stale handle draws the fallback checker (logged once), never a texture
    // that later reuses the GPU id. A missing asset gets FallbackTexture(), a permanent handle.
    TextureHandle LoadTexture(const std::string& id);
    TextureHandle FallbackTexture() const { return m_FallbackHandle; }
    // False for null and stale handles (the fallback handle is always alive).
    bool          IsAlive(TextureHandle h) const;
    TextureInfo   GetTextureInfo(TextureHandle h);
    // Renderer layer only (Renderer2D's handle overloads): the raylib texture to draw. Never
    // fails: stale / null → the fallback texture, reported once per handle.
    Texture2D     ResolveTexture(TextureHandle h);
    // Hot reload: re-reads the file into the same slot, so existing handles stay valid and draw
    // the new pixels. False if the ID isn't loaded or the new file fails (old texture kept).
    bool          ReloadTexture(const std::string& id);
    size_t        TextureSlotCount() const { return m_Textures.SlotCount(); }

    // Sync Load (blocks main thread)
    // size: px the glyph atlas is rasterised at (first load of an id wins; cached by id).
    Font LoadFont(const std::string& id, int size = 64);
    Sound LoadSound(const std::string& id);
    Music LoadMusic(const std::string& id);
    Json LoadData(const std::string& id);

    // Async Load (non-blocking)
    void LoadTextureAsync(const std::string& id, std::function<void(TextureHandle)> onDone);

    // Cache Management
    void Unload(const std::string& id);
    void UnloadUnused(const std::unordered_set<std::string>& activeIds);
    void Clear();
    void GetCacheStats() const;

private:
    void ApplyFilter(const std::string& id, Texture2D& texture);
    // Caches a freshly loaded texture under `id` (the fallback is mapped, never stored twice).
    TextureHandle Store(const std::string& id, Texture2D texture);
    void ReleaseTexture(TextureHandle h);
    AssetTracker* m_Tracker{nullptr};
    AsyncManager* m_Async{nullptr};

    ResourceSlots<Texture2D, TextureTag>           m_Textures;
    TextureHandle                                  m_FallbackHandle;   // permanent slot
    std::unordered_map<std::string, TextureHandle> m_TextureCache;
    std::unordered_set<uint64_t>                   m_ReportedStale;    // log a bad handle once
    std::unordered_map<std::string, Font> m_FontCache;
    std::unordered_map<std::string, Sound> m_SoundCache;
    std::unordered_map<std::string, Music> m_MusicCache;
    std::unordered_map<std::string, Json> m_DataCache;
    // Async texture loads in flight: id → callbacks waiting for it.
    std::unordered_map<std::string, std::vector<std::function<void(TextureHandle)>>> m_PendingTextures;

    TextureLoader m_TextureLoader;
    FontLoader m_FontLoader;
    SoundLoader m_SoundLoader;
    MusicLoader m_MusicLoader;
    DataLoader m_DataLoader;
};

} // namespace Zhenzhu
