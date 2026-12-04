#include "input/VirtualJoystick.hpp"
#include "renderer/Renderer2D.hpp"
#include <raylib.h>
#include <cmath>
#include <algorithm>

namespace Zhenzhu {

void VirtualJoystick::Update()
{
    int count = GetTouchPointCount();

    // Find or claim a touch point in the LEFT half of the screen.
    if (!m_Active) {
        for (int i = 0; i < count; ++i) {
            Vector2 p = GetTouchPosition(i);
            if (p.x < (float)GetScreenWidth() * 0.5f) {
                m_Active     = true;
                m_TouchIndex = i;
                m_Origin     = {p.x, p.y};
                m_Current    = m_Origin;
                break;
            }
        }
    } else {
        // Release detection: index-based, not ID-based.
        // Raylib reindexes touch points sequentially (0..count-1) each frame, so
        // m_TouchIndex is only reliable when the joystick touch is the lowest-indexed
        // active touch (i.e. the first finger down on the left half).
        // Proper fix: use GetTouchPointId() to track by OS touch ID across frames.
        bool found = (m_TouchIndex < count);
        if (!found) {
            m_Active     = false;
            m_TouchIndex = -1;
            m_Axis       = {};
            return;
        }
        Vector2 p = GetTouchPosition(m_TouchIndex);
        m_Current = {p.x, p.y};
    }

    if (!m_Active) { m_Axis = {}; return; }

    // Compute axis: offset from origin, clamped to outer radius.
    Vec2  delta  = m_Current - m_Origin;
    float dist   = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    float clamped = std::min(dist, outerRadius);

    Vec2 dir = (dist > 0.f) ? (delta / dist) : Vec2{};
    m_Axis = dir * (clamped / outerRadius);

    // Apply deadzone.
    float axisLen = std::sqrt(m_Axis.x * m_Axis.x + m_Axis.y * m_Axis.y);
    if (axisLen < deadzone) m_Axis = {};
}

void VirtualJoystick::Render(Renderer2D& r)
{
    if (!m_Active) return;

    Vec2 originG  = ScreenToGame(m_Origin,  r);
    Vec2 currentG = ScreenToGame(m_Current, r);

    // Clamp thumb draw position to outer radius in game space.
    Vec2  delta = currentG - originG;
    float dist  = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (dist > outerRadius) {
        Vec2 dir  = delta / dist;
        currentG  = originG + dir * outerRadius;
    }

    // Outer ring.
    r.DrawCircleLines(originG, outerRadius, 2.f, {255, 255, 255, 80});
    // Inner thumb.
    r.DrawCircle(currentG, innerRadius, {255, 255, 255, 120});
}

Vec2 VirtualJoystick::ScreenToGame(Vec2 screen, const Renderer2D& r) const
{
    Vec2  offset    = r.GetViewportOffset();
    float renderedW = (float)GetScreenWidth()  - 2.f * offset.x;
    float renderedH = (float)GetScreenHeight() - 2.f * offset.y;
    float scaleX    = (float)r.GetGameWidth()  / renderedW;
    float scaleY    = (float)r.GetGameHeight() / renderedH;
    return {
        (screen.x - offset.x) * scaleX,
        (screen.y - offset.y) * scaleY,
    };
}

} // namespace Zhenzhu
