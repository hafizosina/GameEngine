#pragma once
#include "ui/UIContext.hpp"
#include "ui/layout/Anchor.hpp"
#include "ui/layout/FlexLayout.hpp"
#include "input/Pointer.hpp"
#include <memory>
#include <string>
#include <vector>

namespace Zhenzhu {

class UICanvas;

// Base of every UI element. A retained tree: build it once, the canvas lays it out, routes
// pointer input to it and renders it every frame.
//
// ── Placement ───────────────────────────────────────────────────────────────
// Each node is placed inside its parent's rect by anchors (Unity RectTransform model):
//   anchorMin / anchorMax  0..1 points of the parent rect, per axis
//   pivot                  0..1 point of the node that sits on the anchor point
// Per axis: if anchorMin == anchorMax the node has a fixed length (`size`, or the content
// size when fitContent) and `position` offsets its pivot from the anchor point; otherwise it
// stretches between the two anchor lines, inset by `margin`.
// The `anchor` preset enum fills these in; call SetAnchors()/SetStretch() for anything else.
// A parent with `useLayout` places its children itself (row / column, see FlexLayout).
//
// ── Input ───────────────────────────────────────────────────────────────────
// Set `interactable` and override the OnPointer* hooks. When a finger goes down, the canvas
// offers it to the front-most interactable node under it, then to its ancestors; the first
// OnPointerDown() that returns true captures the finger — every later Move / Up / Cancel of
// that finger goes to that node only, wherever the finger moves. A finger is owned by at most
// one node, so different controls can be used with different fingers at the same time.
// An ancestor can take over a captured finger by returning true from InterceptPointer()
// (a scroll view does that once the finger drags); the child then gets OnPointerCancel().
class UINode {
public:
    UINode() = default;
    virtual ~UINode();

    UINode(const UINode&)            = delete;
    UINode& operator=(const UINode&) = delete;

    // ── Tree ────────────────────────────────────────────────────────────────
    UINode* AddChild(std::unique_ptr<UINode> child);
    template <typename T, typename... Args>
    T* Add(Args&&... args) {
        auto node = std::make_unique<T>(std::forward<Args>(args)...);
        T*   raw  = node.get();
        AddChild(std::move(node));
        return raw;
    }
    std::unique_ptr<UINode> RemoveChild(UINode* child);   // returns ownership
    void    RemoveAllChildren();
    UINode* FindByName(const std::string& targetName);
    template <typename T>
    T* Find(const std::string& targetName) { return dynamic_cast<T*>(FindByName(targetName)); }

    UINode*       Parent()       { return m_Parent; }
    const UINode* Parent() const { return m_Parent; }
    const std::vector<std::unique_ptr<UINode>>& Children() const { return m_Children; }

    // ── Placement ───────────────────────────────────────────────────────────
    Anchor anchor   = Anchor::TopLeft;   // preset, ignored after SetAnchors()/SetStretch()
    Vec2   position {0.f, 0.f};
    Vec2   size     {100.f, 30.f};
    Vec2   minSize  {0.f, 0.f};
    Edges  margin   = {};                // inset on stretched axes

    void SetAnchors(Vec2 anchorMin, Vec2 anchorMax, Vec2 pivot);
    void SetAnchors(Vec2 point) { SetAnchors(point, point, point); }
    void SetStretch(Edges inset = {});   // fill the parent, inset by `inset`
    AnchorSpec Anchors() const;          // effective anchors (preset or custom)

    // As a child of a flex container:
    float grow         = 0.f;            // share of leftover main-axis space
    Align alignSelf    = Align::Auto;
    bool  ignoreLayout = false;          // placed by anchors even inside a flex container

    // As a container:
    bool       useLayout  = false;       // arrange children with `layout`
    FlexLayout layout;
    bool       fitContent = false;       // size = children's size (+ padding) on fixed axes

    // ── State ───────────────────────────────────────────────────────────────
    std::string name;
    bool visible        = true;
    bool enabled        = true;    // disabled nodes and their children get no input
    bool interactable   = false;   // receives pointer events
    bool blocksInput    = false;   // swallows touches that land on it (no game input below)
    bool clipChildren   = false;   // children are clipped and hit-tested only inside its rect
    bool ignoreSafeArea = false;   // direct canvas children only: use the full screen rect

    // ── Visual only (layout and hit-testing ignore these; animate them with ctx.Tween) ──
    float opacity      = 1.f;      // multiplies everything this node and its children draw
    Vec2  renderOffset = {};       // drawn moved by this many units
    float renderScale  = 1.f;      // drawn scaled around the rect centre
    float EffectiveOpacity() const;   // this × all parents

    // UI-space rect after layout (name kept from the original API).
    const Rect& ScreenRect() const { return m_ScreenRect; }
    const Rect& Bounds()     const { return m_ScreenRect; }
    bool        IsHovered()  const { return m_Hovered; }

    // ── Passes ──────────────────────────────────────────────────────────────
    virtual void Layout(const Rect& parentRect, const UIContext& ctx);
    virtual void Update(const UIContext& ctx, float dt);
    virtual void Render(const UIContext& ctx);          // base: renders children (with clip)
    // What parents call: applies opacity / renderOffset / renderScale, then Render().
    void         Draw(const UIContext& ctx);
    virtual void RenderOverlay(const UIContext&) {}     // after ctx.PushOverlay(this)

    // Size wanted when not stretched: `size`, or the content size when fitContent.
    virtual Vec2 PreferredSize(const UIContext& ctx) const;

    // ── Input hooks ─────────────────────────────────────────────────────────
    virtual bool HitTest(Vec2 p, const UIContext& ctx) const;
    virtual bool OnPointerDown  (const PointerEvent&, const UIContext&) { return false; }
    virtual void OnPointerMove  (const PointerEvent&, const UIContext&) {}
    virtual void OnPointerUp    (const PointerEvent&, const UIContext&) {}
    virtual void OnPointerCancel(const PointerEvent&, const UIContext&) {}
    // Called on ancestors while a descendant holds the finger. Return true to take it over
    // (the descendant receives OnPointerCancel). Set up your drag state before returning.
    virtual bool InterceptPointer(const PointerEvent&, const UIContext&) { return false; }
    // True while this node must keep its finger: ancestors may not steal it (a dragged item
    // inside a scroll view).
    virtual bool LocksPointer() const { return false; }
    virtual bool OnScroll(float /*wheel*/, const UIContext&) { return false; }
    virtual void OnHoverChanged(bool /*hovered*/) {}
    virtual bool IsFocusable() const { return false; }
    virtual void OnFocusChanged(bool /*focused*/, const UIContext&) {}

    // Place this node at an explicit rect and lay out its children (used by containers).
    void SetRect(const Rect& rect, const UIContext& ctx);

protected:
    void         ResolveOwnRect(const Rect& parentRect, const UIContext& ctx);
    virtual void LayoutChildren(const UIContext& ctx);
    void         LayoutFlex(const Rect& content, const UIContext& ctx);
    Vec2         MeasureFlexContent(const UIContext& ctx) const;
    void         RenderChildren(const UIContext& ctx);

    Rect                                 m_ScreenRect{};
    std::vector<std::unique_ptr<UINode>> m_Children;
    UINode*                              m_Parent        = nullptr;
    bool                                 m_CustomAnchors = false;
    AnchorSpec                           m_Anchors;
    bool                                 m_Hovered       = false;

    friend class UICanvas;
};

} // namespace Zhenzhu
