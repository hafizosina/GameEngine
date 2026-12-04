#pragma once
#include "resources/Handle.hpp"
#include <cstdint>
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// Drawn by RenderSystem2D through the scene's RenderQueue. Draw order (back to front):
// `layer`, then world y (interpolated position.y + `sortOffset`; larger y = in front), then
// texture, then entity id, so equal keys never swap from one frame to the next.
struct Sprite {
    TextureHandle texture;                    // ResourceManager::LoadTexture; null/stale = fallback
    Rect      src        = {0, 0, 0, 0};      // {0,0,0,0} = use full texture
    Vec2      origin     = {0.f, 0.f};         // pivot for rotation/scale
    float     rotation   = 0.f;               // degrees, added to Transform2D rotation
    float     scale      = 1.f;
    Color4    tint       = {255, 255, 255, 255};
    int16_t   layer      = 0;                 // draw layer within the entity pass; higher = in front
    float     sortOffset = 0.f;               // added to y for sorting only (e.g. +h/2 = sort by feet)
    bool      flipX      = false;
    bool      flipY      = false;
    bool      visible    = true;
};

} // namespace Zhenzhu
