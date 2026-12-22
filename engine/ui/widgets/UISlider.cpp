#include "ui/widgets/UISlider.hpp"
#include "ui/style/UITheme.hpp"
#include "renderer/Renderer2D.hpp"
#include "platform/AndroidBridge.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UISlider::UISlider(float min, float max) : minVal(min), maxVal(max), value(min) {
    name         = "Slider";
    size         = { 240.f, 32.f };
    interactable = true;
}

bool UISlider::HitTest(Vec2 p, const UIContext& ctx) const {
    // Thin visual, finger-sized hit area.
    float minH = ctx.theme ? ctx.theme->TouchMinSize() : 0.f;
    float h    = std::max(m_ScreenRect.h, minH);
    Rect  r    = { m_ScreenRect.x - h * 0.25f, m_ScreenRect.y + (m_ScreenRect.h - h) * 0.5f,
                   m_ScreenRect.w + h * 0.5f, h };
    return Math2D::PointInRect(p, r);
}

void UISlider::SetFromPos(Vec2 p, const UIContext& ctx) {
    float t = (m_ScreenRect.w > 0.f) ? (p.x - m_ScreenRect.x) / m_ScreenRect.w : 0.f;
    t = std::clamp(t, 0.f, 1.f);
    float v = minVal + t * (maxVal - minVal);
    if (step > 0.f) v = minVal + std::round((v - minVal) / step) * step;
    v = std::clamp(v, std::min(minVal, maxVal), std::max(minVal, maxVal));
    if (std::abs(v - value) > 1e-5f) {
        value = v;
        if (onChange) ctx.Post([cb = onChange, v] { cb(v); });
    }
}

bool UISlider::OnPointerDown(const PointerEvent& e, const UIContext& ctx) {
    if (m_PointerId != kNoPointer) return false;
    m_PointerId = e.id;
    if (haptic) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);
    SetFromPos(e.pos, ctx);
    return true;
}

void UISlider::OnPointerMove(const PointerEvent& e, const UIContext& ctx) {
    if (e.id == m_PointerId) SetFromPos(e.pos, ctx);
}

void UISlider::OnPointerUp(const PointerEvent& e, const UIContext&) {
    if (e.id == m_PointerId) m_PointerId = kNoPointer;
}

void UISlider::OnPointerCancel(const PointerEvent& e, const UIContext&) {
    if (e.id == m_PointerId) m_PointerId = kNoPointer;
}

void UISlider::Render(const UIContext& ctx) {
    if (!visible) return;
    const UITheme* th = ctx.theme;
    float trackH = std::max(6.f, m_ScreenRect.h * 0.25f);
    Rect  track  = { m_ScreenRect.x, m_ScreenRect.y + (m_ScreenRect.h - trackH) * 0.5f,
                     m_ScreenRect.w, trackH };
    // Empty track: translucent secondary text colour, visible on panels and plain backgrounds.
    Color4 empty = th ? th->TextSecondary() : Color4{160, 160, 160, 255};
    empty.a      = 70;
    ctx.renderer->DrawRectRounded(track, trackH * 0.5f, empty);

    float range = maxVal - minVal;
    float t     = (range != 0.f) ? std::clamp((value - minVal) / range, 0.f, 1.f) : 0.f;
    Rect  fill  = track;
    fill.w *= t;
    if (fill.w > 0.f)
        ctx.renderer->DrawRectRounded(fill, trackH * 0.5f, th ? th->Primary() : Color4{70, 130, 180, 255});

    float thumbR = m_ScreenRect.h * (IsDragging() ? 0.6f : 0.5f);
    Vec2  thumb  = { track.x + track.w * t, track.y + track.h * 0.5f };
    ctx.renderer->DrawCircle(thumb, thumbR, th ? th->TextPrimary() : Color4{240, 240, 240, 255});

    UINode::Render(ctx);
}

} // namespace Zhenzhu
