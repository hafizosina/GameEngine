#include "renderer/RenderQueue.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

void RenderQueue::Begin(Rect view) {
    Begin();
    m_View    = view;
    m_HasView = true;
}

void RenderQueue::Begin() {
    m_Commands.clear();
    m_Order.clear();
    m_HasView = false;
    m_Culled  = 0;
}

bool RenderQueue::SpriteVisible(const SpriteDraw& s, const Rect& view) {
    // The drawn rect spans [-origin, size - origin] around `pos` before rotation; the farthest
    // corner from the pivot bounds it at any rotation.
    const float w  = std::fabs(s.src.w) * s.scale;
    const float h  = std::fabs(s.src.h) * s.scale;
    const float dx = std::max(std::fabs(s.origin.x), std::fabs(w - s.origin.x));
    const float dy = std::max(std::fabs(s.origin.y), std::fabs(h - s.origin.y));
    const float r  = std::sqrt(dx * dx + dy * dy);
    return s.pos.x + r >= view.x && s.pos.x - r <= view.x + view.w &&
           s.pos.y + r >= view.y && s.pos.y - r <= view.y + view.h;
}

bool RenderQueue::SubmitSprite(const SpriteDraw& sprite, int16_t layer, float sortY,
                               uint32_t tiebreak) {
    if (m_HasView && !SpriteVisible(sprite, m_View)) {
        ++m_Culled;
        return false;
    }
    const uint32_t index = (uint32_t)m_Commands.size();
    DrawCommand cmd;
    cmd.kind           = DrawKind::Sprite;
    cmd.payload.sprite = sprite;
    m_Commands.push_back(cmd);
    m_Order.push_back(DrawSortKey::Make(layer, sortY, sprite.texture.index, tiebreak, index));
    return true;
}

void RenderQueue::Sort() {
    std::sort(m_Order.begin(), m_Order.end());
}

void RenderQueue::Draw(const DrawCommand& cmd, Renderer2D& renderer) const {
    switch (cmd.kind) {
        case DrawKind::Sprite: {
            const SpriteDraw& s = cmd.payload.sprite;
            Rect src = s.src;
            // raylib flips on a negative source size (same region, mirrored); no x/y shift.
            if (s.flipX) src.w = -src.w;
            if (s.flipY) src.h = -src.h;
            renderer.DrawSpriteEx(s.texture, src, s.pos, s.origin, s.rotation, s.scale, s.tint);
            break;
        }
    }
}

void RenderQueue::Flush(Renderer2D& renderer) {
    Sort();
    for (const DrawSortKey& k : m_Order)
        Draw(m_Commands[k.index], renderer);

    auto& stats = renderer.Stats();
    stats.spritesDrawn  += (int)m_Order.size();
    stats.spritesCulled += m_Culled;
    Begin();
}

} // namespace Zhenzhu
