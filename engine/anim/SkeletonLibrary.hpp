#pragma once
#include "anim/SkeletonData.hpp"
#include <memory>
#include <string>
#include <unordered_map>

namespace Zhenzhu {

class ResourceManager;

// Skeletons by asset ID. Get(id) loads the DATA asset through ResourceManager::LoadData, resolves
// its textures through ResourceManager::LoadTexture, validates it and caches the result — also a
// failure, so a broken file is reported once (with the asset ID), not every frame.
//
//   auto* lib  = ServiceLocator::Get<SkeletonLibrary>();
//   const SkeletonData* hero = lib->Get(Assets::RIG_HERO);   // nullptr if missing / invalid
//
// The returned pointer stays valid until Clear() / Unload(id): entities point at it.
class SkeletonLibrary {
public:
    explicit SkeletonLibrary(ResourceManager* resources = nullptr) : m_Resources(resources) {}
    void SetResources(ResourceManager* resources) { m_Resources = resources; }

    const SkeletonData* Get(const std::string& id);
    bool   IsLoaded(const std::string& id) const { return m_Cache.count(id) != 0; }
    void   Unload(const std::string& id) { m_Cache.erase(id); }   // entities using it must be gone
    void   Clear() { m_Cache.clear(); }
    size_t Count() const { return m_Cache.size(); }

private:
    ResourceManager* m_Resources = nullptr;
    std::unordered_map<std::string, std::unique_ptr<SkeletonData>> m_Cache;   // null = failed
};

} // namespace Zhenzhu
