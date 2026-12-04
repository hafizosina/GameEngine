#pragma once
#include "utils/Math2D.hpp"
#include <functional>
#include <memory>
#include <vector>

namespace Zhenzhu {

class UINode;

enum class Ease { Linear, InCubic, OutCubic, InOutQuad, OutBack };
float ApplyEase(Ease e, float t);   // t in 0..1

// One running animation of a float (or of the two floats of a Vec2).
struct UITweenItem {
    UINode*               owner    = nullptr;   // dropped when the owner leaves the tree
    float*                target   = nullptr;
    float                 from     = 0.f;
    float                 to       = 0.f;
    float                 duration = 0.25f;
    float                 delay    = 0.f;
    float                 time     = 0.f;
    bool                  hasFrom  = false;
    bool                  started  = false;
    Ease                  ease     = Ease::OutCubic;
    std::function<void()> onDone;
};

// Chained settings for the tween(s) just created:
//   ctx.Tween(node, &node->opacity, 0.f, 0.2f).Ease(Ease::InCubic).Then([]{ … });
class UITweenRef {
public:
    UITweenRef() = default;
    explicit UITweenRef(std::vector<UITweenItem*> items) : m_Items(std::move(items)) {}
    UITweenRef& Ease(Zhenzhu::Ease e)  { for (auto* i : m_Items) i->ease = e; return *this; }
    UITweenRef& Delay(float s)         { for (auto* i : m_Items) i->delay = s; return *this; }
    UITweenRef& From(float v)          { for (auto* i : m_Items) { i->from = v; i->hasFrom = true; } return *this; }
    UITweenRef& From(Vec2 v);
    UITweenRef& Then(std::function<void()> fn) {        // runs once, after the last one ends
        if (!m_Items.empty()) m_Items.back()->onDone = std::move(fn);
        return *this;
    }
private:
    std::vector<UITweenItem*> m_Items;
};

// Owned by UICanvas; widgets reach it through UIContext::Tween. A new tween on a value that is
// already animating replaces the old one (no fighting). onDone callbacks are posted like
// widget callbacks, so they may change the tree.
class UITweener {
public:
    UITweenRef Tween(UINode* owner, float* target, float to, float duration);
    UITweenRef Tween(UINode* owner, Vec2* target, Vec2 to, float duration);
    void Stop(UINode* owner);        // every tween of this node (values stay where they are)
    void Stop(const float* target);
    bool IsAnimating(const UINode* owner) const;
    size_t Count() const { return m_Items.size(); }

    // isLive(owner) false → dropped. post(fn) queues completion callbacks.
    void Update(float dt, const std::function<bool(const UINode*)>& isLive,
                const std::function<void(std::function<void()>)>& post);

private:
    std::vector<std::unique_ptr<UITweenItem>> m_Items;
};

} // namespace Zhenzhu
