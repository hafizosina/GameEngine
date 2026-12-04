#include "ui/screens/UIToast.hpp"
#include "ui/UIContext.hpp"
#include "ui/widgets/UILabel.hpp"
#include "ui/widgets/UIPanel.hpp"
#include <algorithm>

namespace Zhenzhu {

namespace {

class ToastNode : public UIPanel {
public:
    ToastNode(const std::string& text, float seconds, Color4 color) : left(seconds) {
        name             = "Toast";
        interactable     = true;
        useLayout        = true;
        fitContent       = true;
        layout.direction = FlexDirection::Row;
        layout.padding   = Edges(24.f, 14.f);
        backgroundColor  = color.a ? color : Color4{ 30, 33, 40, 235 };
        cornerRadius     = 26.f;
        opacity          = 0.f;
        renderOffset     = { 0.f, 24.f };
        auto* l = Add<UILabel>(text);
        l->color = { 240, 242, 246, 255 };
    }
    float left;
    bool  started = false, leaving = false;

    bool OnPointerDown(const PointerEvent&, const UIContext&) override { return true; }
    void OnPointerUp(const PointerEvent&, const UIContext&) override { left = 0.f; }   // tap: dismiss
};

} // namespace

UIToastLayer::UIToastLayer() {
    name           = "ToastLayer";
    ignoreSafeArea = true;
    ignoreLayout   = true;
    SetStretch();
}

void UIToastLayer::Show(const std::string& text, float seconds, Color4 color) {
    AddChild(std::make_unique<ToastNode>(text, seconds, color));
    ++shownTotal;
    // Too many: the oldest still-showing ones leave early.
    int over = Count() - std::max(1, maxVisible);
    for (auto& c : m_Children) {
        if (over <= 0) break;
        auto* t = static_cast<ToastNode*>(c.get());
        if (!t->leaving && t->left > 0.f) { t->left = 0.f; --over; }
    }
}

int UIToastLayer::Count() const {
    int n = 0;
    for (const auto& c : m_Children) if (!static_cast<const ToastNode*>(c.get())->leaving) ++n;
    return n;
}

void UIToastLayer::LayoutChildren(const UIContext& ctx) {
    // Newest at the bottom, older ones stacked above, centred, inside the safe area.
    const Edges& s = ctx.safeInsets;
    float cx = m_ScreenRect.x + s.left + (m_ScreenRect.w - s.Horizontal()) * 0.5f;
    float y  = m_ScreenRect.y + m_ScreenRect.h - s.bottom - bottomMargin;
    for (auto it = m_Children.rbegin(); it != m_Children.rend(); ++it) {
        UINode* t = it->get();
        Vec2 p = t->PreferredSize(ctx);
        p.x = std::min(p.x, m_ScreenRect.w - s.Horizontal() - 40.f);
        y -= p.y;
        t->SetRect({ cx - p.x * 0.5f, y, p.x, p.y }, ctx);
        y -= spacing;
    }
}

void UIToastLayer::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    for (auto& c : m_Children) {
        auto* t = static_cast<ToastNode*>(c.get());
        if (!t->started) {
            t->started = true;
            ctx.Tween(t, &t->opacity, 1.f, 0.2f);
            ctx.Tween(t, &t->renderOffset, Vec2{ 0.f, 0.f }, 0.25f);
        }
        if (t->leaving) continue;
        t->left -= dt;
        if (t->left <= 0.f) {
            t->leaving = true;
            ctx.Tween(t, &t->opacity, 0.f, 0.25f).Ease(Ease::InCubic).Then([this, t] { RemoveChild(t); });
        }
    }
    UINode::Update(ctx, dt);
}

} // namespace Zhenzhu
