#include "resources/ResourceManager.hpp"
#include "utils/Logger.hpp"
#include "platform/FileSystem.hpp"

namespace Zhenzhu {

// The fallback slot holds a placeholder: its GPU texture lives in TextureLoader (created lazily,
// recreated after Clear), and ResolveTexture special-cases the handle. It is never removed.
ResourceManager::ResourceManager() : m_FallbackHandle(m_Textures.Add(Texture2D{})) {}

void ResourceManager::Init(AssetTracker* tracker, AsyncManager* async) {
    m_Tracker = tracker;
    m_Async = async;
}

// Pixel art keeps raylib's default point filter. UI skins and pictures that are drawn scaled set
// "filter": "bilinear" (or "trilinear" when they are often drawn much smaller) in assets.json.
void ResourceManager::ApplyFilter(const std::string& id, Texture2D& texture) {
    std::string f = m_Tracker ? m_Tracker->GetFilter(id) : "";
    if (f.empty() || f == "point") return;
    if (f == "bilinear") {
        SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
    } else if (f == "trilinear") {
        GenTextureMipmaps(&texture);
        SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
    } else {
        LOG_WARN("ResourceManager: unknown filter '" + f + "' for " + id);
    }
}

// ── Textures ────────────────────────────────────────────────────────────────────────────────

TextureHandle ResourceManager::LoadTexture(const std::string& id) {
    auto it = m_TextureCache.find(id);
    if (it != m_TextureCache.end()) return it->second;

    std::string path = m_Tracker->Resolve(id);
    if (path.empty()) {
        LOG_WARN("ResourceManager: missing " + id + " -> fallback");
        return m_FallbackHandle;
    }

    TextureHandle h = Store(id, m_TextureLoader.Load(path));
    LOG_DEBUG("ResourceManager: cached texture " + id);
    return h;
}

TextureHandle ResourceManager::Store(const std::string& id, Texture2D texture) {
    TextureHandle h = m_FallbackHandle;   // TextureLoader hands out the fallback on failure
    if (texture.id != 0 && !m_TextureLoader.IsFallback(texture)) {
        ApplyFilter(id, texture);
        h = m_Textures.Add(texture);
    }
    m_TextureCache[id] = h;
    return h;
}

void ResourceManager::ReleaseTexture(TextureHandle h) {
    if (h == m_FallbackHandle) return;   // permanent; several IDs may map to it
    Texture2D texture{};
    if (m_Textures.Remove(h, &texture)) m_TextureLoader.Unload(texture);
}

bool ResourceManager::IsAlive(TextureHandle h) const {
    return m_Textures.IsAlive(h);
}

Texture2D ResourceManager::ResolveTexture(TextureHandle h) {
    if (h == m_FallbackHandle) return m_TextureLoader.FallbackTexture();
    if (const Texture2D* t = m_Textures.Resolve(h)) return *t;
    const uint64_t key = ((uint64_t)h.index << 32) | h.generation;
    if (m_ReportedStale.insert(key).second)
        LOG_WARN("ResourceManager: " + std::string(h.IsValid() ? "stale" : "null") +
                 " texture handle (index " + std::to_string(h.index) + ", generation " +
                 std::to_string(h.generation) + ") -> fallback");
    return m_TextureLoader.FallbackTexture();
}

TextureInfo ResourceManager::GetTextureInfo(TextureHandle h) {
    Texture2D t = ResolveTexture(h);
    return { t.width, t.height, m_TextureLoader.IsFallback(t) };
}

bool ResourceManager::ReloadTexture(const std::string& id) {
    auto it = m_TextureCache.find(id);
    if (it == m_TextureCache.end()) return false;
    std::string path = m_Tracker->Resolve(id);
    if (path.empty()) return false;
    Texture2D fresh = m_TextureLoader.Load(path);
    if (fresh.id == 0 || m_TextureLoader.IsFallback(fresh)) {
        LOG_WARN("ResourceManager: reload failed for " + id + ", keeping the old texture");
        return false;
    }
    ApplyFilter(id, fresh);
    if (it->second == m_FallbackHandle) {
        // Was missing: holders of the shared fallback handle can't be redirected; loads from
        // now on get the real texture.
        it->second = m_Textures.Add(fresh);
    } else {
        Texture2D old{};
        m_Textures.Replace(it->second, fresh, &old);
        m_TextureLoader.Unload(old);
    }
    LOG_INFO("ResourceManager: reloaded texture " + id);
    return true;
}

// ── Other assets (still by value) ─────────────────────────────────────────────────────────

Font ResourceManager::LoadFont(const std::string& id, int size) {
    auto it = m_FontCache.find(id);
    if (it != m_FontCache.end()) return it->second;

    std::string path = m_Tracker->Resolve(id);
    Font font = m_FontLoader.Load(path, size);
    m_FontCache[id] = font;
    return font;
}

Sound ResourceManager::LoadSound(const std::string& id) {
    auto it = m_SoundCache.find(id);
    if (it != m_SoundCache.end()) return it->second;

    std::string path = m_Tracker->Resolve(id);
    Sound sound = m_SoundLoader.Load(path);
    m_SoundCache[id] = sound;
    return sound;
}

Music ResourceManager::LoadMusic(const std::string& id) {
    auto it = m_MusicCache.find(id);
    if (it != m_MusicCache.end()) return it->second;

    std::string path = m_Tracker->Resolve(id);
    Music music = m_MusicLoader.Load(path);
    m_MusicCache[id] = music;
    return music;
}

Json ResourceManager::LoadData(const std::string& id) {
    auto it = m_DataCache.find(id);
    if (it != m_DataCache.end()) return it->second;

    std::string path = m_Tracker->Resolve(id);
    Json data = m_DataLoader.Load(path);
    m_DataCache[id] = data;
    return data;
}

struct RawBytes {
    std::vector<unsigned char> data;
    std::string ext; // Needs extension for LoadImageFromMemory
};

void ResourceManager::LoadTextureAsync(const std::string& id, std::function<void(TextureHandle)> onDone) {
    auto it = m_TextureCache.find(id);
    if (it != m_TextureCache.end()) {
        onDone(it->second);
        return;
    }

    // Already loading: join that request instead of uploading a second copy (which would leak).
    auto pending = m_PendingTextures.find(id);
    if (pending != m_PendingTextures.end()) {
        pending->second.push_back(std::move(onDone));
        return;
    }

    std::string path = m_Tracker->Resolve(id);
    if (path.empty()) {
        LOG_WARN("ResourceManager: missing " + id + " -> fallback async");
        m_TextureCache[id] = m_FallbackHandle;
        onDone(m_FallbackHandle);
        return;
    }

    m_PendingTextures[id].push_back(std::move(onDone));

    // Worker thread: bytes only. FileSystem::ReadFile works inside the APK too.
    auto payload = [path]() -> std::any {
        RawBytes result;
        size_t dot = path.find_last_of('.');
        if (dot != std::string::npos) result.ext = path.substr(dot);
        std::string bytes = FileSystem::ReadFile(path);
        result.data.assign(bytes.begin(), bytes.end());
        return result;
    };

    // Main thread: GPU upload, cache, then every waiting callback.
    auto callback = [this, id](RawBytes bytes) {
        TextureHandle handle;
        auto cached = m_TextureCache.find(id);
        if (cached != m_TextureCache.end()) {
            handle = cached->second;    // a sync LoadTexture got there first; keep that one
        } else if (bytes.data.empty()) {
            LOG_ERROR("ResourceManager async: file empty or not found for " + id);
            handle = m_FallbackHandle;
            m_TextureCache[id] = handle;
        } else {
            Image img = LoadImageFromMemory(bytes.ext.c_str(), bytes.data.data(), (int)bytes.data.size());
            Texture2D texture = LoadTextureFromImage(img);
            UnloadImage(img);
            if (texture.id == 0) LOG_ERROR("ResourceManager async: decode/upload failed for " + id);
            handle = Store(id, texture);   // id 0 → fallback handle
            LOG_DEBUG("ResourceManager: async loaded and cached texture " + id);
        }

        auto node = m_PendingTextures.extract(id);   // callbacks may start new loads; detach first
        if (!node.empty())
            for (auto& cb : node.mapped()) cb(handle);
    };

    m_Async->SubmitWithCallback<RawBytes>(payload, JobPriority::NORMAL, callback);
}

void ResourceManager::Unload(const std::string& id) {
    {
        auto it = m_TextureCache.find(id);
        if (it != m_TextureCache.end()) {
            ReleaseTexture(it->second);   // every copy of the handle is stale from here on
            m_TextureCache.erase(it);
            LOG_DEBUG("ResourceManager: unloaded texture " + id);
            return;
        }
    }
    {
        auto it = m_FontCache.find(id);
        if (it != m_FontCache.end()) {
            m_FontLoader.Unload(it->second);
            m_FontCache.erase(it);
            LOG_DEBUG("ResourceManager: unloaded font " + id);
            return;
        }
    }
    {
        auto it = m_SoundCache.find(id);
        if (it != m_SoundCache.end()) {
            m_SoundLoader.Unload(it->second);
            m_SoundCache.erase(it);
            LOG_DEBUG("ResourceManager: unloaded sound " + id);
            return;
        }
    }
    {
        auto it = m_MusicCache.find(id);
        if (it != m_MusicCache.end()) {
            m_MusicLoader.Unload(it->second);
            m_MusicCache.erase(it);
            LOG_DEBUG("ResourceManager: unloaded music " + id);
            return;
        }
    }
    {
        auto it = m_DataCache.find(id);
        if (it != m_DataCache.end()) {
            m_DataCache.erase(it);
            LOG_DEBUG("ResourceManager: unloaded data " + id);
            return;
        }
    }
}

void ResourceManager::UnloadUnused(const std::unordered_set<std::string>& activeIds) {
    std::vector<std::string> toRemove;

    for (const auto& pair : m_TextureCache) {
        if (activeIds.find(pair.first) == activeIds.end()) toRemove.push_back(pair.first);
    }
    for (const auto& pair : m_FontCache) {
        if (activeIds.find(pair.first) == activeIds.end()) toRemove.push_back(pair.first);
    }
    for (const auto& pair : m_SoundCache) {
        if (activeIds.find(pair.first) == activeIds.end()) toRemove.push_back(pair.first);
    }
    for (const auto& pair : m_MusicCache) {
        if (activeIds.find(pair.first) == activeIds.end()) toRemove.push_back(pair.first);
    }
    for (const auto& pair : m_DataCache) {
        if (activeIds.find(pair.first) == activeIds.end()) toRemove.push_back(pair.first);
    }

    for (const auto& id : toRemove) {
        Unload(id);
    }

    LOG_INFO("ResourceManager: unloaded unused assets");
}

void ResourceManager::Clear() {
    for (auto& pair : m_TextureCache) {
        ReleaseTexture(pair.second);   // handles go stale; the fallback handle stays valid
    }
    for (auto& pair : m_FontCache) {
        m_FontLoader.Unload(pair.second);
    }
    for (auto& pair : m_SoundCache) {
        m_SoundLoader.Unload(pair.second);
    }
    for (auto& pair : m_MusicCache) {
        m_MusicLoader.Unload(pair.second);
    }

    m_TextureCache.clear();
    m_TextureLoader.ReleaseFallback();   // GPU copy only; recreated on the next resolve
    m_PendingTextures.clear();
    m_FontCache.clear();
    m_SoundCache.clear();
    m_MusicCache.clear();
    m_DataCache.clear();

    LOG_INFO("ResourceManager: all assets cleared");
}

void ResourceManager::GetCacheStats() const {
    LOG_INFO("ResourceManager Cache:");
    LOG_INFO("  Textures : " + std::to_string(m_TextureCache.size()) + " IDs, " +
             std::to_string(m_Textures.AliveCount() - 1) + " live of " +
             std::to_string(m_Textures.SlotCount() - 1) + " slots");
    LOG_INFO("  Fonts    : " + std::to_string(m_FontCache.size()));
    LOG_INFO("  Sounds   : " + std::to_string(m_SoundCache.size()));
    LOG_INFO("  Music    : " + std::to_string(m_MusicCache.size()));
    LOG_INFO("  Data     : " + std::to_string(m_DataCache.size()));
}

} // namespace Zhenzhu
