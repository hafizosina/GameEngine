#include "ui/widgets/UIBadge.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/style/UITheme.hpp"
#include <algorithm>

namespace Zhenzhu {

UIBadge::UIBadge() {
    name         = "Badge";
    ignoreLayout = true;
    size         = { 30.f, 30.f };
    SetAnchors({ 1.f, 0.f }, { 1.f, 0.f }, { 0.5f, 0.5f });
    position     = { -6.f, 6.f };
}

UIBadge* UIBadge::Attach(UINode& target) { return target.Add<UIBadge>(); }

void UIBadge::SetCount(int n) {
    n = std::max(0, n);
    if (n > m_Count) m_Pop = true;
    m_Count = n;
}

std::string UIBadge::Text() const {
    if (m_Count <= 0) return "";
    if (dotOnly) return "*";
    return m_Count > maxShown ? std::to_string(maxShown) + "+" : std::to_string(m_Count);
}

void UIBadge::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    // Width follows the text ("7" round, "99+" a pill).
    if (ctx.renderer && ctx.theme && !dotOnly && m_Count > 0) {
        float w = ctx.renderer->MeasureText(ctx.theme->GetFont(), Text(), 20.f, 1.f).x + 16.f;
        size = { std::max(30.f, w), 30.f };
    } else if (dotOnly) {
        size = { 18.f, 18.f };
    }
    if (m_Pop) {
        m_Pop = false;
        ctx.Tween(this, &renderScale, 1.f, 0.3f).From(1.45f).Ease(Ease::OutBack);
    }
    UINode::Update(ctx, dt);
}

void UIBadge::Render(const UIContext& ctx) {
    if (!visible || m_Count <= 0 || !ctx.renderer) return;
    const Rect& r = m_ScreenRect;
    float rad = r.h * 0.5f;
    ctx.renderer->DrawRectRounded({ r.x - 2.f, r.y - 2.f, r.w + 4.f, r.h + 4.f }, rad + 2.f, { 255, 255, 255, 230 });
    ctx.renderer->DrawRectRounded(r, rad, color);
    if (!dotOnly && ctx.theme)
        ctx.renderer->DrawTextAligned(ctx.theme->GetFont(), Text(), r, 20.f, 1.f, { 255, 255, 255, 255 });
    UINode::Render(ctx);
}

} // namespace Zhenzhu
