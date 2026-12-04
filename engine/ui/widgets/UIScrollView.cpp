#include "ui/widgets/UIScrollView.hpp"
#include "input/InputManager.hpp"
#include <raylib.h>
#include <algorithm>

namespace Zhenzhu {

UIScrollView::UIScrollView() {
    name = "ScrollView";
    size = { 300.f, 400.f };
}

void UIScrollView::Update(const UIContext& ctx, float dt) {
    if (!visible || !enabled) return;

    bool hovered = false;
    if (!ctx.touchPoints.empty()) {
        for (const Vec2& pt : ctx.touchPoints)
            if (Math2D::PointInRect(pt, m_ScreenRect)) { hovered = true; break; }
    } else {
        hovered = Math2D::PointInRect(ctx.mouseGame, m_ScreenRect);
    }

    if (hovered) {
        float wheel = GetMouseWheelMove();
        if (std::abs(wheel) > 0.001f) {
            scrollY -= wheel * scrollSpeed;
        }
    }

    // Auto-calculate content height if it's 0 or based on children
    float maxChildY = 0.f;
    for (auto& child : m_Children) {
        if (child->visible) {
            maxChildY = std::max(maxChildY, child->position.y + child->size.y);
        }
    }
    contentHeight = std::max(contentHeight, maxChildY);

    // Clamp scroll
    float maxScroll = std::max(0.f, contentHeight - m_ScreenRect.h);
    scrollY = std::clamp(scrollY, 0.f, maxScroll);

    // Apply scroll offset to children positions for their own Update/Render
    // Note: We don't want to permanently change their .position because that's relative to parent.
    // Instead, we'll override their Layout pass behavior.
    
    // Actually, UINode::Layout(parentRect) uses parentRect.
    // We can pass a "scrolled" rect to children's Layout.
    
    Rect scrolledRect = m_ScreenRect;
    scrolledRect.y -= scrollY;

    for (auto& child : m_Children) {
        child->Layout(scrolledRect);
        if (child->visible && child->enabled)
            child->Update(ctx, dt);
    }
}

void UIScrollView::Render(const UIContext& ctx) {
    if (!visible) return;

    // BeginScissorMode takes screen-space pixels; convert from game-space.
    Vec2  off   = ctx.renderer->GetViewportOffset();
    float scale = ctx.renderer->GetScale();
    BeginScissorMode(
        (int)(m_ScreenRect.x * scale + off.x),
        (int)(m_ScreenRect.y * scale + off.y),
        (int)(m_ScreenRect.w * scale),
        (int)(m_ScreenRect.h * scale));

    for (auto& child : m_Children) {
        if (child->visible)
            child->Render(ctx);
    }

    EndScissorMode();
}

} // namespace Zhenzhu
