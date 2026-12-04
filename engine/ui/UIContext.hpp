#pragma once
#include "utils/Math2D.hpp"
#include "ui/layout/FlexLayout.hpp"
#include "ui/animation/UITween.hpp"
#include <functional>
#include <vector>

namespace Zhenzhu {

class Renderer2D;
class InputManager;
class ResourceManager;
class UITheme;
class AudioManager;
class PointerTracker;
class UINode;
class UICanvas;

// Everything a widget needs during Layout / Update / Render. Built by UISystem::MakeContext()
// and extended by UICanvas for the duration of its passes.
//
// Coordinates are UI units: the screen is `screenSize` units big, its height is the theme's
// reference height (720 by default) and the width follows the device aspect ratio.
struct UIContext {
    Renderer2D*      renderer  = nullptr;
    InputManager*    input     = nullptr;
    ResourceManager* resources = nullptr;
    AudioManager*    audio     = nullptr;
    const UITheme*   theme     = nullptr;
    PointerTracker*  pointers  = nullptr;

    float uiScale    = 1.f;   // device pixels per UI unit
    Vec2  screenSize = {};    // UI units
    Edges safeInsets = {};    // UI units (notch, rounded corners, camera hole)

    // ── Filled in by UICanvas ────────────────────────────────────────────────
    std::vector<std::function<void()>>* deferred = nullptr;
    std::vector<UINode*>*               overlays = nullptr;
    UITweener*                          tweens   = nullptr;
    UICanvas*                           canvas   = nullptr;   // popups, toasts, back

    // Run `fn` after this frame's input dispatch. Use for user callbacks (onClick, onSelect…):
    // a callback may rebuild the UI tree, which must not happen while the tree is iterated.
    void Post(std::function<void()> fn) const {
        if (!fn) return;
        if (deferred) deferred->push_back(std::move(fn));
        else          fn();
    }

    // Animate a value of `owner` (dropped if the node leaves the tree). Without a canvas the
    // value jumps to `to` at once.
    UITweenRef Tween(UINode* owner, float* value, float to, float duration) const {
        if (tweens) return tweens->Tween(owner, value, to, duration);
        if (value) *value = to;
        return {};
    }
    UITweenRef Tween(UINode* owner, Vec2* value, Vec2 to, float duration) const {
        if (tweens) return tweens->Tween(owner, value, to, duration);
        if (value) *value = to;
        return {};
    }

    // Ask for node->RenderOverlay() after the whole tree has rendered (draws on top of
    // everything: open radial menus, drag ghosts, tooltips).
    void PushOverlay(UINode* node) const {
        if (overlays) overlays->push_back(node);
    }
};

} // namespace Zhenzhu
