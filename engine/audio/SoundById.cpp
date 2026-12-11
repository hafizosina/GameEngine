#include "audio/SoundById.hpp"
#include "audio/AudioManager.hpp"
#include "core/ServiceLocator.hpp"
#include "resources/ResourceManager.hpp"

namespace Zhenzhu {

bool PlaySoundById(const std::string& assetId, const std::string& bus) {
    if (assetId.empty()) return false;
    auto* rm = ServiceLocator::Get<ResourceManager>();
    auto* am = ServiceLocator::Get<AudioManager>();
    if (!rm || !am) return false;
    Sound s = rm->LoadSound(assetId);
    am->PlaySound(s, bus);
    return true;
}

} // namespace Zhenzhu
