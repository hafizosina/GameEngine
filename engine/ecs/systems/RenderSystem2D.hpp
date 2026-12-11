#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Interpolation.hpp"
#include "ecs/systems/EffectsSystem.hpp"
#include "renderer/RenderQueue.hpp"
#include "resources/ResourceManager.hpp"
#include "core/ServiceLocator.hpp"

namespace Zhenzhu {

// Submits every visible Transform2D + Sprite into a RenderQueue; the queue culls, sorts
// (Sprite::layer → y + sortOffset → texture → entity id) and draws on Flush. Effect components
// on the entity (ecs/components/Effects.hpp) add flash, alpha and a render offset / scale /
// rotation to the submitted draw; nothing is written back.
class RenderSystem2D {
public:
    // alpha = Timer::GetAlpha(): entities with Interpolation are drawn between their last two
    // fixed-step positions. 1 = draw the latest simulated position. The sort y uses the same
    // interpolated position, so order and image always agree.
    // A Sprite with src {0,0,0,0} draws its whole texture; the size comes from the
    // ResourceManager (ServiceLocator), so culling sees the real extent.
    void Submit(Registry& reg, RenderQueue& queue, float alpha = 1.f) {
        ResourceManager* resources = nullptr;   // looked up on the first full-texture sprite only
        bool looked = false;
        auto view = reg.View<Transform2D, Sprite>();
        for (auto [entity, transform, sprite] : view.each()) {
            if (!sprite.visible) continue;

            Vec2  pos = transform.position;
            float rot = transform.rotation;
            if (const auto* in = reg.Raw().try_get<Interpolation>(entity)) {
                pos = Math2D::LerpV(in->prevPos, transform.position, alpha);
                rot = Math2D::Lerp(in->prevRotation, transform.rotation, alpha);
            }

            Rect src = sprite.src;
            if (src.w == 0.f && src.h == 0.f && !looked) {
                resources = ServiceLocator::Get<ResourceManager>();
                looked    = true;
            }
            if (src.w == 0.f && src.h == 0.f && resources) {
                TextureInfo info = resources->GetTextureInfo(sprite.texture);
                src = {0.f, 0.f, (float)info.width, (float)info.height};
            }

            // Effects (HitFlash, Blink, AlphaFade, TweenTransform): render-only, the components stay as
            // authored. The sort y keeps the un-offset position, so a bobbing sprite never re-sorts.
            const RenderFx fx = Effects::Resolve(reg.Raw(), entity);

            SpriteDraw d;
            d.texture  = sprite.texture;
            d.src      = src;
            d.pos      = pos + fx.offset;
            // The origin is in drawn pixels: scaling it with the effect keeps the pivot in place.
            d.origin   = sprite.origin * fx.scale;
            d.rotation = rot + sprite.rotation + fx.rotation;
            d.scale    = sprite.scale * fx.scale;
            d.tint     = sprite.tint;
            d.tint.a   = (unsigned char)std::lround((float)sprite.tint.a * std::clamp(fx.alpha, 0.f, 1.f));
            d.flipX    = sprite.flipX;
            d.flipY    = sprite.flipY;
            d.flash    = fx.flash;
            queue.SubmitSprite(d, sprite.layer, pos.y + sprite.sortOffset,
                               (uint32_t)entt::to_integral(entity));
        }
    }
};

} // namespace Zhenzhu
