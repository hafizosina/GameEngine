#include "ui/widgets/UIRecycleList.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UIRecycleList::UIRecycleList() {
    name      = "RecycleList";
    direction = ScrollAxis::Vertical;
}

void UIRecycleList::ScrollTo(int index, bool center) {
    int   cols = std::max(1, columns);
    float y    = padding.top + (float)(std::max(0, index) / cols) * RowStep();
    if (center) y -= (m_ScreenRect.h - itemSize.y) * 0.5f;
    scrollY = std::max(0.f, y);            // clamped during layout
}

void UIRecycleList::Refresh() { m_Dirty = true; }

int UIRecycleList::IndexOf(const UINode* node) const {
    for (const Slot& s : m_Pool) if (s.node == node) return s.node->visible ? s.index : -1;
    return -1;
}

void UIRecycleList::LayoutChildren(const UIContext& ctx) {
    const Rect& r    = m_ScreenRect;
    const int   cols = std::max(1, columns);
    const int   rows = (itemCount + cols - 1) / cols;
    const float step = RowStep();
    contentSize   = { r.w, std::max(r.h, padding.Vertical() + (float)rows * step - (rows > 0 ? spacing : 0.f)) };
    contentHeight = contentSize.y;
    scrollY = std::clamp(scrollY, 0.f, MaxScroll());
    scrollX = 0.f;

    // Visible rows (+1 partly visible at each edge).
    int firstRow = std::max(0, (int)std::floor((scrollY - padding.top) / step));
    int lastRow  = std::min(rows - 1, (int)std::floor((scrollY + r.h - padding.top) / step));
    int first    = firstRow * cols;
    int last     = std::min(itemCount - 1, (lastRow + 1) * cols - 1);
    m_First = first;

    float w = itemSize.x > 0.f ? itemSize.x
                               : (r.w - padding.Horizontal() - spacing * (float)(cols - 1)) / (float)cols;

    // Free the nodes whose index scrolled out; keep the ones still in range (no rebind).
    std::vector<bool> shown((size_t)std::max(0, last - first + 1), false);
    for (Slot& s : m_Pool) {
        bool keep = !m_Dirty && s.index >= first && s.index <= last && s.node->visible;
        if (keep) shown[(size_t)(s.index - first)] = true;
        else      { s.index = -1; s.node->visible = false; }
    }
    m_Dirty = false;

    auto freeSlot = [this]() -> Slot* {
        for (Slot& s : m_Pool) if (s.index < 0) return &s;
        if (!makeItem) return nullptr;
        auto n = makeItem();
        if (!n) return nullptr;
        UINode* raw = AddChild(std::move(n));
        m_Pool.push_back({ raw, -1 });
        return &m_Pool.back();
    };
    for (int i = first; i <= last; ++i) {
        if (shown[(size_t)(i - first)]) continue;
        Slot* s = freeSlot();
        if (!s) break;
        s->index = i;
        s->node->visible = true;
        if (bindItem) bindItem(*s->node, i);
    }

    for (Slot& s : m_Pool) {
        if (s.index < 0) continue;
        int row = s.index / cols, col = s.index % cols;
        Rect ir = { r.x + padding.left + (float)col * (w + spacing),
                    r.y + padding.top + (float)row * step - scrollY, w, itemSize.y };
        s.node->SetRect(ir, ctx);
    }
}

} // namespace Zhenzhu
