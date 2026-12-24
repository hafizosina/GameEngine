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
    m_MeshVertices.clear();
    m_MeshIndices.clear();
    m_HasView = false;
    m_Culled  = 0;
    m_MeshesCulled = 0;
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

bool RenderQueue::SubmitMesh(TextureHandle texture, const MeshVertex* verts, uint32_t vertexCount,
                             const uint16_t* indices, uint32_t indexCount, Color4 tint,
                             int16_t layer, float sortY, uint32_t tiebreak, uint32_t sub) {
    if (!verts || !indices || vertexCount == 0 || indexCount < 3) return false;
    std::copy(verts, verts + vertexCount, BeginMesh(vertexCount));
    return EndMesh(texture, vertexCount, indices, indexCount, tint, layer, sortY, tiebreak, sub);
}

MeshVertex* RenderQueue::BeginMesh(uint32_t vertexCount) {
    const size_t first = m_MeshVertices.size();
    m_MeshVertices.resize(first + vertexCount);
    return m_MeshVertices.data() + first;
}

bool RenderQueue::EndMesh(TextureHandle texture, uint32_t vertexCount, const uint16_t* indices,
                          uint32_t indexCount, Color4 tint, int16_t layer, float sortY,
                          uint32_t tiebreak, uint32_t sub) {
    const size_t first = m_MeshVertices.size() - vertexCount;
    if (!indices || vertexCount == 0 || indexCount < 3) { m_MeshVertices.resize(first); return false; }
    if (m_HasView) {
        const MeshVertex* verts = &m_MeshVertices[first];
        float x0 = verts[0].pos.x, x1 = x0, y0 = verts[0].pos.y, y1 = y0;
        for (uint32_t i = 1; i < vertexCount; ++i) {
            x0 = std::min(x0, verts[i].pos.x); x1 = std::max(x1, verts[i].pos.x);
            y0 = std::min(y0, verts[i].pos.y); y1 = std::max(y1, verts[i].pos.y);
        }
        if (x1 < m_View.x || x0 > m_View.x + m_View.w || y1 < m_View.y || y0 > m_View.y + m_View.h) {
            m_MeshVertices.resize(first);
            ++m_Culled;
            ++m_MeshesCulled;
            return false;
        }
    }
    const uint32_t index = (uint32_t)m_Commands.size();
    DrawCommand cmd;
    cmd.kind = DrawKind::Mesh;
    MeshDraw& m   = cmd.payload.mesh;
    m.texture     = texture;
    m.firstVertex = (uint32_t)first;
    m.vertexCount = vertexCount;
    m.firstIndex  = (uint32_t)m_MeshIndices.size();
    m.indexCount  = indexCount;
    m.tint        = tint;
    m_MeshIndices.insert(m_MeshIndices.end(), indices, indices + indexCount);
    m_Commands.push_back(cmd);
    m_Order.push_back(DrawSortKey::MakeGrouped(layer, sortY, tiebreak, sub, index));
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
            if (s.flash.a > 0) {
                // The flash follows the sprite's own opacity (a blinking sprite flashes faintly).
                Color4 c = s.flash;
                c.a = (unsigned char)((int)c.a * (int)s.tint.a / 255);
                if (c.a > 0)
                    renderer.DrawSpriteSilhouette(s.texture, src, s.pos, s.origin, s.rotation, s.scale, c);
            }
            break;
        }
        case DrawKind::Mesh: {
            const MeshDraw& m = cmd.payload.mesh;
            renderer.DrawTexturedMesh(m.texture, &m_MeshVertices[m.firstVertex], (int)m.vertexCount,
                                      &m_MeshIndices[m.firstIndex], (int)m.indexCount, m.tint);
            break;
        }
    }
}

void RenderQueue::Flush(Renderer2D& renderer) {
    Sort();
    int meshes = 0;
    for (const DrawSortKey& k : m_Order) {
        const DrawCommand& cmd = m_Commands[k.index];
        if (cmd.kind == DrawKind::Mesh) ++meshes;
        Draw(cmd, renderer);
    }

    auto& stats = renderer.Stats();
    stats.spritesDrawn  += (int)m_Order.size() - meshes;
    stats.spritesCulled += m_Culled - m_MeshesCulled;
    stats.meshesDrawn   += meshes;
    stats.meshesCulled  += m_MeshesCulled;
    Begin();
}

} // namespace Zhenzhu
