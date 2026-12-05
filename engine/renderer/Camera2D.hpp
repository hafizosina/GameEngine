#pragma once
#include <raylib.h>
#include "utils/Math2D.hpp"
#include <algorithm>

namespace Zhenzhu {

class Camera2D {
public:
    void Init(Vec2 target, Vec2 offset, float zoom = 1.0f) {
        m_Cam.target   = {target.x, target.y};
        m_BaseOffset   = {offset.x, offset.y};
        m_Shake        = {};
        m_Cam.offset   = m_BaseOffset;
        m_Cam.rotation = 0.0f;
        m_Cam.zoom     = zoom;
    }

    // Smooth follow — call every frame
    void Follow(Vec2 worldPos, float lerpSpeed, float dt) {
        m_Cam.target.x = Math2D::Lerp(m_Cam.target.x, worldPos.x, lerpSpeed * dt);
        m_Cam.target.y = Math2D::Lerp(m_Cam.target.y, worldPos.y, lerpSpeed * dt);
    }

    // Screen shake: a render offset (game-space px) added to the camera's offset. The follow
    // target is not moved, so following and aiming are unaffected. The value comes from a
    // CameraShake component (EffectsSystem) — Effects::ShakeOffset — set once per frame.
    void SetShakeOffset(Vec2 shake) {
        m_Shake      = {shake.x, shake.y};
        m_Cam.offset = {m_BaseOffset.x + m_Shake.x, m_BaseOffset.y + m_Shake.y};
    }
    Vec2 GetShakeOffset() const { return {m_Shake.x, m_Shake.y}; }

    void SetZoom(float z)       { m_Cam.zoom = z; }
    void SetRotation(float deg) { m_Cam.rotation = deg; }
    void SetOffset(Vec2 offset) {
        m_BaseOffset   = {offset.x, offset.y};
        m_Cam.offset   = {m_BaseOffset.x + m_Shake.x, m_BaseOffset.y + m_Shake.y};
    }
    void SetTarget(Vec2 target) { m_Cam.target = {target.x, target.y}; }

    float GetZoom()     const { return m_Cam.zoom; }
    float GetRotation() const { return m_Cam.rotation; }
    Vec2  GetTarget()   const { return {m_Cam.target.x, m_Cam.target.y}; }

    Vec2 ScreenToWorld(Vec2 screen) const {
        Vector2 w = GetScreenToWorld2D({screen.x, screen.y}, m_Cam);
        return {w.x, w.y};
    }
    Vec2 WorldToScreen(Vec2 world) const {
        Vector2 s = GetWorldToScreen2D({world.x, world.y}, m_Cam);
        return {s.x, s.y};
    }

    // World-space rectangle visible through a game-space viewport of gameW × gameH (includes zoom,
    // shake offset and rotation: with rotation it is the bounding box of the rotated view).
    // Used for culling tiles and sprites.
    Rect GetWorldRect(int gameW, int gameH) const {
        const float w = (float)gameW, h = (float)gameH;
        const Vec2 c[4] = { ScreenToWorld({0.f, 0.f}), ScreenToWorld({w, 0.f}),
                            ScreenToWorld({0.f, h}),   ScreenToWorld({w, h}) };
        float minX = c[0].x, maxX = c[0].x, minY = c[0].y, maxY = c[0].y;
        for (const Vec2& p : c) {
            minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
        }
        return {minX, minY, maxX - minX, maxY - minY};
    }

    const ::Camera2D& GetRaylibCamera() const { return m_Cam; }

private:
    ::Camera2D m_Cam{};
    Vector2    m_BaseOffset{};
    Vector2    m_Shake{};
};

} // namespace Zhenzhu
