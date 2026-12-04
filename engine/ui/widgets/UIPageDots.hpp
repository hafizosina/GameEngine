#pragma once
#include "ui/core/UINode.hpp"
#include <string>

namespace Zhenzhu {

class UIScrollView;

// Dots under a paged UIScrollView: the current page is highlighted, tapping a dot goes there.
class UIPageDots : public UINode {
public:
    explicit UIPageDots(UIScrollView* view = nullptr);

    UIScrollView* view = nullptr;
    std::string   targetName;     // JSON: found by name in the tree when `view` is unset
    float dotSize = 12.f;
    float gap     = 14.f;

    bool OnPointerDown(const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp  (const PointerEvent& e, const UIContext& ctx) override;
    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;

private:
    float DotX(int i, int n) const;
};

} // namespace Zhenzhu
