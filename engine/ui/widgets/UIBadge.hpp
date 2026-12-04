#pragma once
#include "ui/core/UINode.hpp"

namespace Zhenzhu {

// Red counter on a corner of another node (unread mail, new items). Hidden at 0, "99+" above
// 99, pops when the count goes up. dotOnly: a plain dot while count > 0.
//
//   auto* b = UIBadge::Attach(*mailButton);
//   b->SetCount(3);
class UIBadge : public UINode {
public:
    UIBadge();
    static UIBadge* Attach(UINode& target);    // child pinned to the target's top-right corner

    void SetCount(int n);
    int  Count() const { return m_Count; }
    std::string Text() const;                  // what it shows ("" when hidden)

    bool   dotOnly = false;
    Color4 color   = { 226, 60, 60, 255 };
    int    maxShown = 99;

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;

private:
    int  m_Count = 0;
    bool m_Pop   = false;
};

} // namespace Zhenzhu
