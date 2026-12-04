#include "ui/widgets/UITabs.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/style/UITheme.hpp"
#include "ui/widgets/UIButton.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UITabs::UITabs() {
    name = "Tabs";
    size = { 600.f, 400.f };
    m_Bar  = Add<UINode>();
    m_Bar->name             = "TabBar";
    m_Bar->useLayout        = true;
    m_Bar->layout.direction = FlexDirection::Row;
    m_Bar->layout.spacing   = 6.f;
    m_Bar->layout.align     = Align::Stretch;
    m_Body = Add<UINode>();
    m_Body->name = "TabBody";
}

UINode* UITabs::AddTab(const std::string& title) {
    auto page = std::make_unique<UINode>();
    page->name = "page_" + title;
    return AddPage(title, std::move(page));
}

UINode* UITabs::AddPage(const std::string& title, std::unique_ptr<UINode> page) {
    int index = Count();
    auto* b = m_Bar->Add<UIButton>(title);
    b->name  = "tab_" + title;
    b->size  = { 60.f, 0.f };
    b->grow  = 1.f;
    b->color = { 0, 0, 0, 0 };
    b->onClick = [this, index] { Select(index); };
    m_Buttons.push_back(b);

    UINode* p = m_Body->AddChild(std::move(page));
    p->SetStretch();
    p->visible = (index == m_Selected);
    m_Pages.push_back(p);
    return p;
}

void UITabs::Select(int index) {
    if (index < 0 || index >= Count() || index == m_Selected) return;
    m_Selected = index;
    for (int i = 0; i < Count(); ++i) m_Pages[(size_t)i]->visible = (i == index);
    if (onChange) onChange(index);
}

void UITabs::LayoutChildren(const UIContext& ctx) {
    const Rect& r = m_ScreenRect;
    m_Bar->SetRect({ r.x, r.y, r.w, barHeight }, ctx);
    m_Body->SetRect({ r.x, r.y + barHeight + 4.f, r.w, std::max(0.f, r.h - barHeight - 4.f) }, ctx);
}

void UITabs::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    // Selected tab text bright, others dim; underline eases to the selected tab.
    for (int i = 0; i < Count(); ++i) {
        UIButton* b = m_Buttons[(size_t)i];
        b->textColor = (i == m_Selected) ? Color4{ 255, 255, 255, 255 } : Color4{ 160, 168, 182, 255 };
        b->color     = (i == m_Selected) ? Color4{ 255, 255, 255, 18 } : Color4{ 255, 255, 255, 6 };
    }
    if (m_Selected < (int)m_Buttons.size()) {
        const Rect& br = m_Buttons[(size_t)m_Selected]->ScreenRect();
        if (m_LineX < 0.f) { m_LineX = br.x; m_LineW = br.w; }
        float k = 1.f - std::exp(-16.f * dt);
        m_LineX += (br.x - m_LineX) * k;
        m_LineW += (br.w - m_LineW) * k;
    }
    UINode::Update(ctx, dt);
}

void UITabs::Render(const UIContext& ctx) {
    if (!visible) return;
    UINode::Render(ctx);
    if (ctx.renderer && m_LineX >= 0.f) {
        Color4 c = ctx.theme ? ctx.theme->Primary() : Color4{ 70, 130, 220, 255 };
        float  y = m_ScreenRect.y + barHeight - 2.f;
        ctx.renderer->DrawRectRounded({ m_LineX + 8.f, y, std::max(0.f, m_LineW - 16.f), 4.f }, 2.f, c);
    }
}

} // namespace Zhenzhu
