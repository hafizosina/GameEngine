#pragma once
#include "anim/SkeletonData.hpp"
#include <nlohmann/json_fwd.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Zhenzhu {

// Reads our skeleton JSON (format: docs/guide/animation.md) into a SkeletonData and validates it.
// Engine-internal: game code loads skeletons by asset ID through SkeletonLibrary.
//
// Fatal problems (the skeleton is rejected, data == nullptr): unknown or cyclic bone parents,
// duplicate names, slots on unknown bones, unknown attachments / slots / bones / events in skins
// and animations, keys out of order, malformed values. Non-fatal ones (missing textures, clamped
// curve handles) are warnings. Every message names the asset ID.
struct SkeletonLoadResult {
    std::unique_ptr<SkeletonData> data;
    std::vector<std::string>      errors;
    std::vector<std::string>      warnings;
};

// Texture lookup for region attachments: asset ID → handle + size in pixels. Set `missing` when
// the ID is not a real texture (the handle should then draw a fallback).
struct SkeletonTexture {
    TextureHandle handle;
    Vec2          size;
    bool          missing = false;
};
using SkeletonTextureResolver = std::function<SkeletonTexture(const std::string& textureId)>;

SkeletonLoadResult LoadSkeletonJson(const nlohmann::json& root, const std::string& assetId,
                                    const SkeletonTextureResolver& textures);
// Same, from JSON text (tests, tools). A parse error is reported as an error.
SkeletonLoadResult LoadSkeletonJsonText(const std::string& text, const std::string& assetId,
                                        const SkeletonTextureResolver& textures);

} // namespace Zhenzhu
