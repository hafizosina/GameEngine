#pragma once
#include "ui/widgets/UIScrollView.hpp"
#include <functional>
#include <memory>
#include <vector>

namespace Zhenzhu {

// A vertical list or grid of `itemCount` items where only the visible rows exist as nodes:
// scrolling re-binds the same few nodes to new indices, so 10 000 items cost what 20 do.
//
//   list->itemCount = 1000;
//   list->itemSize  = { 0, 72 };                   // width 0 = full width (one column)
//   list->makeItem  = [] { return std::make_unique<MyRow>(); };
//   list->bindItem  = [](UINode& n, int i) { static_cast<MyRow&>(n).Show(i); };
//
// bindItem runs whenever a node shows a different index; keep it cheap and don't keep the
// node pointer for a given index (it moves on). Call Refresh() when the data changes.
class UIRecycleList : public UIScrollView {
public:
    UIRecycleList();

    int   itemCount = 0;
    Vec2  itemSize  = { 0.f, 64.f };
    int   columns   = 1;
    float spacing   = 8.f;
    Edges padding   = Edges(8.f);
    std::function<std::unique_ptr<UINode>()> makeItem;
    std::function<void(UINode&, int)>        bindItem;

    void ScrollTo(int index, bool center = false);
    void Refresh();                         // re-bind every visible item
    int  NodesCreated() const { return (int)m_Pool.size(); }
    int  IndexOf(const UINode* node) const; // index a node currently shows, -1 if hidden
    int  FirstVisible() const { return m_First; }

protected:
    void LayoutChildren(const UIContext& ctx) override;

private:
    struct Slot { UINode* node; int index; };
    std::vector<Slot> m_Pool;
    int  m_First = 0;
    bool m_Dirty = false;
    float RowStep() const { return itemSize.y + spacing; }
};

} // namespace Zhenzhu
