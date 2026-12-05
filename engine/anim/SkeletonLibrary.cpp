#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonLoader.hpp"
#include "resources/ResourceManager.hpp"
#include "utils/Logger.hpp"

namespace Zhenzhu {

const SkeletonData* SkeletonLibrary::Get(const std::string& id) {
    if (auto it = m_Cache.find(id); it != m_Cache.end()) return it->second.get();
    if (!m_Resources) {
        LOG_ERROR("SkeletonLibrary: no ResourceManager, cannot load '" + id + "'");
        m_Cache[id] = nullptr;
        return nullptr;
    }

    ResourceManager* rm = m_Resources;
    SkeletonLoadResult res = LoadSkeletonJson(rm->LoadData(id), id, [rm](const std::string& tex) {
        SkeletonTexture t;
        t.handle = rm->LoadTexture(tex);
        TextureInfo info = rm->GetTextureInfo(t.handle);
        t.size    = { (float)info.width, (float)info.height };
        t.missing = info.fallback;
        return t;
    });
    for (const std::string& w : res.warnings) LOG_WARN(w);
    for (const std::string& e : res.errors)   LOG_ERROR(e);
    if (res.data) {
        LOG_INFO("SkeletonLibrary: loaded '" + id + "' (" + std::to_string(res.data->bones.size())
                 + " bones, " + std::to_string(res.data->slots.size()) + " slots, "
                 + std::to_string(res.data->animations.size()) + " animations)");
    } else {
        LOG_ERROR("SkeletonLibrary: '" + id + "' rejected (" + std::to_string(res.errors.size())
                  + " error(s))");
    }
    const SkeletonData* out = res.data.get();
    m_Cache[id] = std::move(res.data);
    return out;
}

} // namespace Zhenzhu
