#include "ui/core/UICanvas.hpp"
#include "core/ServiceLocator.hpp"
#include "core/Window.hpp"
#include "renderer/Renderer2D.hpp"
#include <raylib.h>

namespace Zhenzhu {

UICanvas::UICanvas() {
    name = "RootCanvas";
}

void UICanvas::Update(const UIContext& ctx, float dt) {
    // 1. Layout pass: Start recursion from screen bounds
    UICanvas::Layout(GetBounds());

    // 2. Update logic recursion
    UINode::Update(ctx, dt);
}

void UICanvas::Layout(const Rect& parentRect) {
    m_ScreenRect = parentRect;
    for (auto& child : m_Children) {
        child->Layout(m_ScreenRect);
    }
}

void UICanvas::Render(const UIContext& ctx) {
    if (!visible) return;

    // Canvas itself has no visual, just draws children
    UINode::Render(ctx);
}

Rect UICanvas::GetBounds() const {
    auto* r = ServiceLocator::Get<Renderer2D>();
    float w = r ? (float)r->GetGameWidth()  : (float)GetScreenWidth();
    float h = r ? (float)r->GetGameHeight() : (float)GetScreenHeight();

    // On Android the device safe area (notch / nav bar) is non-zero.
    // Convert screen-pixel insets → game-pixel insets using the render scale.
    auto* win = ServiceLocator::Get<Window>();
    if (win && r) {
        SafeArea sa = win->GetSafeArea();
        if (sa.top || sa.bottom || sa.left || sa.right) {
            float scale = r->GetScale();
            return {
                sa.left   / scale,
                sa.top    / scale,
                w - (float)(sa.left + sa.right)  / scale,
                h - (float)(sa.top  + sa.bottom) / scale
            };
        }
    }
    return { 0.f, 0.f, w, h };
}

} // namespace Zhenzhu
