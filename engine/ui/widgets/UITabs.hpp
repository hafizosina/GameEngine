#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Zhenzhu {

class UIButton;

// Tab bar + pages: tapping a tab shows its page (only one page is visible at a time); an
// underline slides to the selected tab. Pages fill the area under the bar.
class UITabs : public UINode {
public:
    UITabs();

    UINode* AddTab(const std::string& title);                                   // new empty page
    UINode* AddPage(const std::string& title, std::unique_ptr<UINode> page);    // your page
    void    Select(int index);
    int     Selected() const { return m_Selected; }
    int     Count()    const { return (int)m_Pages.size(); }
    UINode* PageAt(int i) const { return (i >= 0 && i < Count()) ? m_Pages[(size_t)i] : nullptr; }

    float barHeight = 60.f;
    std::function<void(int)> onChange;

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;

protected:
    void LayoutChildren(const UIContext& ctx) override;

private:
    UINode*                m_Bar   = nullptr;
    UINode*                m_Body  = nullptr;
    std::vector<UIButton*> m_Buttons;
    std::vector<UINode*>   m_Pages;
    int                    m_Selected = 0;
    float                  m_LineX = -1.f, m_LineW = 0.f;
};

} // namespace Zhenzhu
