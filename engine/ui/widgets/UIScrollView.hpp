#pragma once
#include "ui/core/UINode.hpp"
#include <functional>

namespace Zhenzhu {

enum class ScrollAxis { Vertical, Horizontal, Both };

// Scrolling container. Drag anywhere inside to scroll, also when the finger went down on a button
// inside: once the finger moves more than the touch slop along a scroll axis, the scroll view
// takes it over and the button is cancelled (it never clicks). Fling with momentum, mouse wheel
// on desktop. Children are clipped and only hit-testable inside the view.
//
// Nested views share fingers by axis: a horizontal pager holding vertical lists takes sideways
// drags, the lists take up/down drags. While a view is being dragged no other view can steal it.
//
// Paging: release snaps to the nearest page (a flick moves one page). With childPages, every
// visible child is one page the size of the view, laid side by side (carousels, tutorials).
class UIScrollView : public UINode {
public:
    UIScrollView();

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;

    bool OnPointerDown   (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerMove   (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp     (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerCancel (const PointerEvent& e, const UIContext& ctx) override;
    bool InterceptPointer(const PointerEvent& e, const UIContext& ctx) override;
    bool LocksPointer() const override { return IsDragging(); }
    bool OnScroll(float wheel, const UIContext& ctx) override;

    ScrollAxis direction = ScrollAxis::Vertical;
    float scrollX       = 0.f;
    float scrollY       = 0.f;
    Vec2  contentSize   = {};      // computed every layout
    float contentHeight = 0.f;     // = contentSize.y (original API)
    float scrollSpeed   = 60.f;    // UI units per wheel notch
    float friction      = 5.f;     // momentum decay per second
    bool  showScrollbar = true;

    bool  paging     = false;
    float pageSize   = 0.f;        // along the scroll axis; 0 = the view size
    bool  childPages = false;      // each visible child = one page (implies paging)
    std::function<void(int page)> onPageChanged;

    float MaxScroll()  const;      // vertical (original API)
    float MaxScrollX() const;
    bool  IsDragging() const { return m_PointerId != kNoPointer; }

    int  Page() const;
    int  PageCount() const;
    void ScrollToPage(int page, bool animate = true);

protected:
    void LayoutChildren(const UIContext& ctx) override;
    bool Horizontal() const { return direction != ScrollAxis::Vertical; }
    bool Vertical()   const { return direction != ScrollAxis::Horizontal; }
    float PageLen() const;
    float PagedScroll() const { return direction == ScrollAxis::Horizontal ? scrollX : scrollY; }

private:
    static constexpr int kNoPointer = -1000;
    void BeginDrag(const PointerEvent& e);
    void ClampScroll();
    void SetPagedScroll(float v);

    int   m_PointerId   = kNoPointer;
    Vec2  m_DragStart   = {};
    Vec2  m_DragScroll0 = {};
    Vec2  m_Velocity    = {};      // UI units / second (+ = moving further into the content)
    Vec2  m_PrevScroll  = {};
    int   m_DragPage    = 0;       // page when the drag began
    bool  m_Snapping    = false;
    float m_SnapTarget  = 0.f;
    int   m_LastPage    = -1;
};

} // namespace Zhenzhu
