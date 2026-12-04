#include "ui/widgets/UIPageDots.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/style/UITheme.hpp"
#include "ui/widgets/UIScrollView.hpp"
#include <cmath>

namespace Zhenzhu {

UIPageDots::UIPageDots(UIScrollView* v) : view(v) {
    name         = "PageDots";
    interactable = true;
    size         = { 200.f, 40.f };
}

float UIPageDots::DotX(int i, int n) const {
    float total = (float)n * dotSize + (float)(n - 1) * gap;
    return m_ScreenRect.x + (m_ScreenRect.w - total) * 0.5f + (float)i * (dotSize + gap) + dotSize * 0.5f;
}

void UIPageDots::Update(const UIContext& ctx, float dt) {
    if (!view && !targetName.empty()) {
        UINode* root = this;
        while (root->Parent()) root = root->Parent();
        view = dynamic_cast<UIScrollView*>(root->FindByName(targetName));
    }
    UINode::Update(ctx, dt);
}

bool UIPageDots::OnPointerDown(const PointerEvent&, const UIContext&) { return view != nullptr; }

void UIPageDots::OnPointerUp(const PointerEvent& e, const UIContext&) {
    if (!view) return;
    int n = view->PageCount(), best = 0;
    float bestD = 1e9f;
    for (int i = 0; i < n; ++i) {
        float d = std::abs(e.pos.x - DotX(i, n));
        if (d < bestD) { bestD = d; best = i; }
    }
    view->ScrollToPage(best, true);
}

void UIPageDots::Render(const UIContext& ctx) {
    if (!visible || !view || !ctx.renderer) return;
    int   n   = view->PageCount();
    int   cur = view->Page();
    float cy  = m_ScreenRect.y + m_ScreenRect.h * 0.5f;
    Color4 on = ctx.theme ? ctx.theme->Primary() : Color4{ 70, 130, 220, 255 };
    for (int i = 0; i < n; ++i) {
        bool  sel = (i == cur);
        float rad = dotSize * (sel ? 0.6f : 0.42f);
        ctx.renderer->DrawCircle({ DotX(i, n), cy }, rad, sel ? on : Color4{ 255, 255, 255, 90 });
    }
    UINode::Render(ctx);
}

} // namespace Zhenzhu
