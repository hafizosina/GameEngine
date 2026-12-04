#pragma once
#include "ui/core/UINode.hpp"
#include <string>

namespace Zhenzhu {

// Short messages at the bottom of the screen ("Saved", "Not enough gold"). They fade in, stay
// `seconds`, fade out; a tap dismisses one. At most `maxVisible` at once (the oldest goes first).
// Get it with UICanvas::Toasts(), or just call UICanvas::Toast(text).
class UIToastLayer : public UINode {
public:
    UIToastLayer();

    void Show(const std::string& text, float seconds = 2.f, Color4 color = { 0, 0, 0, 0 });
    int  Count() const;          // toasts on screen (not counting ones fading out)
    int  shownTotal = 0;

    int   maxVisible   = 3;
    float bottomMargin = 48.f;   // above the safe area's bottom edge
    float spacing      = 10.f;

    void Update(const UIContext& ctx, float dt) override;

protected:
    void LayoutChildren(const UIContext& ctx) override;
};

} // namespace Zhenzhu
