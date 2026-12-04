#include "ui/widgets/UIScrollView.hpp"
#include "ui/style/UITheme.hpp"
#include "renderer/Renderer2D.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UIScrollView::UIScrollView() {
    name         = "ScrollView";
    size         = { 300.f, 400.f };
    interactable = true;
    clipChildren = true;
}

float UIScrollView::MaxScroll()  const { return std::max(0.f, contentSize.y - m_ScreenRect.h); }
float UIScrollView::MaxScrollX() const { return std::max(0.f, contentSize.x - m_ScreenRect.w); }

void UIScrollView::ClampScroll() {
    scrollX = Horizontal() ? std::clamp(scrollX, 0.f, MaxScrollX()) : 0.f;
    scrollY = Vertical()   ? std::clamp(scrollY, 0.f, MaxScroll())  : 0.f;
}

float UIScrollView::PageLen() const {
    if (pageSize > 0.f) return pageSize;
    return direction == ScrollAxis::Horizontal ? m_ScreenRect.w : m_ScreenRect.h;
}

int UIScrollView::PageCount() const {
    float len = PageLen();
    if (len <= 0.f) return 1;
    float content = direction == ScrollAxis::Horizontal ? contentSize.x : contentSize.y;
    return std::max(1, (int)std::ceil(content / len - 0.01f));
}

int UIScrollView::Page() const {
    float len = PageLen();
    if (len <= 0.f) return 0;
    return std::clamp((int)std::lround(PagedScroll() / len), 0, PageCount() - 1);
}

void UIScrollView::SetPagedScroll(float v) {
    if (direction == ScrollAxis::Horizontal) scrollX = v; else scrollY = v;
}

void UIScrollView::ScrollToPage(int page, bool animate) {
    page = std::clamp(page, 0, PageCount() - 1);
    m_SnapTarget = page * PageLen();
    m_Velocity   = {};
    if (animate) m_Snapping = true;
    else { SetPagedScroll(m_SnapTarget); m_Snapping = false; ClampScroll(); }
}

void UIScrollView::LayoutChildren(const UIContext& ctx) {
    const Rect& r = m_ScreenRect;
    if (childPages) {
        // Pages side by side (or stacked), each exactly the view's size.
        bool  h = direction != ScrollAxis::Vertical;
        int   n = 0;
        for (auto& c : m_Children) if (c->visible && !c->ignoreLayout) ++n;
        contentSize   = h ? Vec2{ r.w * (float)std::max(1, n), r.h } : Vec2{ r.w, r.h * (float)std::max(1, n) };
        contentHeight = contentSize.y;
        ClampScroll();
        int i = 0;
        for (auto& c : m_Children) {
            if (!c->visible) continue;
            if (c->ignoreLayout) { c->Layout(r, ctx); continue; }
            Rect pr = h ? Rect{ r.x + r.w * (float)i - scrollX, r.y, r.w, r.h }
                        : Rect{ r.x, r.y + r.h * (float)i - scrollY, r.w, r.h };
            c->SetRect(pr, ctx);
            ++i;
        }
        return;
    }
    if (useLayout) {
        Vec2 content  = MeasureFlexContent(ctx);
        contentSize   = { Horizontal() ? std::max(content.x, r.w) : r.w,
                          Vertical()   ? std::max(content.y, r.h) : r.h };
        contentHeight = contentSize.y;
        ClampScroll();
        const Edges& pad = layout.padding;
        Rect area = { r.x - scrollX + pad.left, r.y - scrollY + pad.top,
                      std::max(0.f, contentSize.x - pad.Horizontal()),
                      std::max(0.f, contentSize.y - pad.Vertical()) };
        LayoutFlex(area, ctx);
        for (auto& child : m_Children)
            if (child->visible && child->ignoreLayout) child->Layout(r, ctx);
        return;
    }
    // Free placement: content is as big as the children reach.
    auto place = [&] {
        Rect  area = { r.x - scrollX, r.y - scrollY, r.w, r.h };
        float right = 0.f, bottom = 0.f;
        for (auto& child : m_Children) {
            if (!child->visible) continue;
            child->Layout(area, ctx);
            const Rect& cr = child->ScreenRect();
            right  = std::max(right,  cr.x + cr.w - area.x);
            bottom = std::max(bottom, cr.y + cr.h - area.y);
        }
        contentSize   = { std::max(right, r.w), std::max(bottom, r.h) };
        contentHeight = contentSize.y;
    };
    place();
    float sx = scrollX, sy = scrollY;
    ClampScroll();
    if (sx != scrollX || sy != scrollY) place();     // content shrank: re-layout at the clamped offset
}

// ── Input ────────────────────────────────────────────────────────────────────

void UIScrollView::BeginDrag(const PointerEvent& e) {
    m_PointerId   = e.id;
    m_DragStart   = e.pos;
    m_DragScroll0 = { scrollX, scrollY };
    m_Velocity    = {};
    m_PrevScroll  = { scrollX, scrollY };
    m_DragPage    = Page();
    m_Snapping    = false;
}

bool UIScrollView::OnPointerDown(const PointerEvent& e, const UIContext&) {
    if (m_PointerId != kNoPointer) return false;
    BeginDrag(e);
    return true;
}

bool UIScrollView::InterceptPointer(const PointerEvent& e, const UIContext& ctx) {
    if (m_PointerId != kNoPointer) return false;
    float slop = ctx.theme ? ctx.theme->TouchSlop() : 10.f;
    float dx   = std::abs(e.pos.x - e.startPos.x);
    float dy   = std::abs(e.pos.y - e.startPos.y);
    bool  take = false;
    switch (direction) {
        case ScrollAxis::Vertical:   take = MaxScroll()  > 0.f && dy > slop && dy > dx; break;
        case ScrollAxis::Horizontal: take = MaxScrollX() > 0.f && dx > slop && dx > dy; break;
        case ScrollAxis::Both:       take = (MaxScroll() > 0.f || MaxScrollX() > 0.f) && std::max(dx, dy) > slop; break;
    }
    if (take) BeginDrag(e);          // continue from here: no jump by the slop distance
    return take;
}

void UIScrollView::OnPointerMove(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    scrollX = m_DragScroll0.x - (e.pos.x - m_DragStart.x);
    scrollY = m_DragScroll0.y - (e.pos.y - m_DragStart.y);
    ClampScroll();
    LayoutChildren(ctx);
}

void UIScrollView::OnPointerUp(const PointerEvent& e, const UIContext&) {
    if (e.id != m_PointerId) return;
    m_PointerId = kNoPointer;                 // keep velocity → fling
    if (paging || childPages) {
        // Snap: a flick moves one page from where the drag began, else the nearest page.
        float v   = direction == ScrollAxis::Horizontal ? m_Velocity.x : m_Velocity.y;
        int   pg  = Page();
        if (v > 450.f)       pg = std::max(pg, m_DragPage + 1);
        else if (v < -450.f) pg = std::min(pg, m_DragPage - 1);
        ScrollToPage(pg, true);
    }
}

void UIScrollView::OnPointerCancel(const PointerEvent& e, const UIContext&) {
    if (e.id != m_PointerId) return;
    m_PointerId = kNoPointer;
    m_Velocity  = {};
    if (paging || childPages) ScrollToPage(Page(), true);
}

bool UIScrollView::OnScroll(float wheel, const UIContext& ctx) {
    if (paging || childPages) {
        ScrollToPage(Page() + (wheel < 0.f ? 1 : -1), true);
        return true;
    }
    if (direction == ScrollAxis::Horizontal) {
        if (MaxScrollX() <= 0.f) return false;
        scrollX -= wheel * scrollSpeed;
    } else {
        if (MaxScroll() <= 0.f) return false;
        scrollY -= wheel * scrollSpeed;
    }
    m_Velocity = {};
    ClampScroll();
    LayoutChildren(ctx);
    return true;
}

// ── Update / Render ──────────────────────────────────────────────────────────

void UIScrollView::Update(const UIContext& ctx, float dt) {
    if (!visible) return;

    if (IsDragging()) {
        if (dt > 0.f) {
            Vec2 v = { (scrollX - m_PrevScroll.x) / dt, (scrollY - m_PrevScroll.y) / dt };
            m_Velocity = m_Velocity * 0.6f + v * 0.4f;       // smoothed release velocity
        }
    } else if (m_Snapping) {
        float cur = PagedScroll();
        float nxt = cur + (m_SnapTarget - cur) * (1.f - std::exp(-14.f * dt));
        if (std::abs(m_SnapTarget - nxt) < 0.5f) { nxt = m_SnapTarget; m_Snapping = false; }
        SetPagedScroll(nxt);
        ClampScroll();
        LayoutChildren(ctx);
    } else if (std::abs(m_Velocity.x) > 5.f || std::abs(m_Velocity.y) > 5.f) {
        Vec2 before = { scrollX, scrollY };
        scrollX += m_Velocity.x * dt;
        scrollY += m_Velocity.y * dt;
        ClampScroll();
        float k = std::exp(-friction * dt);
        m_Velocity = m_Velocity * k;
        if (scrollX == before.x) m_Velocity.x = 0.f;           // hit an end
        if (scrollY == before.y) m_Velocity.y = 0.f;
        LayoutChildren(ctx);
    } else {
        m_Velocity = {};
    }
    m_PrevScroll = { scrollX, scrollY };

    if ((paging || childPages) && !IsDragging() && !m_Snapping) {
        int p = Page();
        if (p != m_LastPage) {
            if (m_LastPage >= 0 && onPageChanged) ctx.Post([cb = onPageChanged, p] { cb(p); });
            m_LastPage = p;
        }
    }

    UINode::Update(ctx, dt);
}

void UIScrollView::Render(const UIContext& ctx) {
    if (!visible) return;
    RenderChildren(ctx);

    if (!showScrollbar || !ctx.renderer || childPages) return;
    const Rect& r = m_ScreenRect;
    Color4 c = IsDragging() ? Color4{255, 255, 255, 160} : Color4{255, 255, 255, 80};
    if (Vertical() && MaxScroll() > 0.f) {
        float barH = std::max(24.f, r.h * (r.h / contentSize.y));
        float barY = r.y + (r.h - barH) * (scrollY / MaxScroll());
        ctx.renderer->DrawRectRounded({ r.x + r.w - 6.f, barY, 4.f, barH }, 2.f, c);
    }
    if (Horizontal() && MaxScrollX() > 0.f) {
        float barW = std::max(24.f, r.w * (r.w / contentSize.x));
        float barX = r.x + (r.w - barW) * (scrollX / MaxScrollX());
        ctx.renderer->DrawRectRounded({ barX, r.y + r.h - 6.f, barW, 4.f }, 2.f, c);
    }
}

} // namespace Zhenzhu
