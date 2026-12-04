#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Interpolation.hpp"
#include "renderer/Renderer2D.hpp"

namespace Zhenzhu {

class RenderSystem2D {
public:
    // alpha = Timer::GetAlpha(): entities with Interpolation are drawn between their last two
    // fixed-step positions. 1 = draw the latest simulated position.
    void Render(Registry& reg, Renderer2D& renderer, float alpha = 1.f) {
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
            if (src.w == 0.f && src.h == 0.f)
                src = {0.f, 0.f,
                       (float)sprite.texture.width,
                       (float)sprite.texture.height};

            if (sprite.flipX) { src.x += src.w; src.w = -src.w; }
            if (sprite.flipY) { src.y += src.h; src.h = -src.h; }

            renderer.DrawSpriteEx(
                sprite.texture, src,
                pos, sprite.origin,
                rot + sprite.rotation,
                sprite.scale, sprite.tint
            );
        }
    }
};

} // namespace Zhenzhu
