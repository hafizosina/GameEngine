#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <memory>

namespace Zhenzhu {

struct PopupOptions {
    bool                  closeOnBackdrop = true;   // tap the dimmed area to close
    bool                  closeOnBack     = true;   // Android Back closes (false: Back is swallowed)
    float                 dim             = 0.55f;  // backdrop darkness 0..1
    std::function<void()> onClosed;                 // after the close animation
};

// Modal popups above everything in a canvas (get it with UICanvas::Popups()). Each popup has a
// dimmed backdrop that swallows touches, and pops in / out. Popups stack: the newest is on top.
// The content is laid out inside the safe area; give it anchors (default: centred).
class UIPopupLayer : public UINode {
public:
    UIPopupLayer();

    UINode* Show(std::unique_ptr<UINode> content, PopupOptions options = {});
    template <class T, class... Args>
    T* Show(PopupOptions options, Args&&... args) {
        auto c = std::make_unique<T>(std::forward<Args>(args)...);
        T*   raw = c.get();
        Show(std::move(c), std::move(options));
        return raw;
    }

    bool Close(UINode* content);   // animates out, then removes; false if not open
    bool CloseTop();
    void CloseAll();
    int  Count() const;            // open popups (not counting ones closing)
    UINode* TopContent() const;

    // Back: the top popup closes (or swallows Back if closeOnBack is false). False = no popup.
    bool HandleBack();
};

} // namespace Zhenzhu
