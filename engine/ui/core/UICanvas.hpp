#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <vector>

namespace Zhenzhu {

// Root of a UI tree. Covers the whole screen (UI units), lays the tree out, routes pointer
// input to it and renders it.
//
// Per frame, from the scene:
//   Update(ctx, dt)  — layout → pointer dispatch → widget Update → posted callbacks
//   Render(ctx)      — call from Scene::RenderUI() (UI pass, native resolution)
//
// Direct children are placed inside the safe area (notch / camera hole) unless they set
// `ignoreSafeArea` (full-screen backgrounds, edge decorations).
//
// Several canvases may coexist (HUD + popup). Update the front-most one first: a finger
// captured by one canvas is ignored by the others.
class UIPopupLayer;
class UIToastLayer;

class UICanvas : public UINode {
public:
    UICanvas();
    ~UICanvas() override;

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    void Layout(const Rect& parentRect, const UIContext& ctx) override;

    bool useSafeArea = true;
    bool debugDraw   = false;   // outline every node's rect + the safe area

    Rect FullRect() const { return m_FullRect; }
    Rect SafeRect() const { return m_SafeRect; }
    Rect GetBounds() const { return m_SafeRect; }   // original API

    UINode* Focused() const { return m_Focus; }
    void    SetFocus(UINode* node, const UIContext& ctx);

    // Cancel every finger this canvas holds (scene paused, popup closed, …).
    void CancelPointers(const UIContext& ctx);

    // True if any finger is currently held by a node of this canvas.
    bool HasCapturedPointers() const { return !m_Captures.empty(); }

    // Modal popups and toasts, drawn above every other child (created on first use).
    UIPopupLayer& Popups();
    UIToastLayer& Toasts();
    void          Toast(const std::string& text, float seconds = 2.f);

    // Android Back (scenes forward their HandleBack() here): closes the top popup, else lets the
    // front-most UIScreenStack go back. False = nothing here handled it.
    bool HandleBack();

private:
    struct Capture {
        int     id;
        UINode* node;   // nullptr: swallowed by a blocksInput node, nobody gets events
    };

    UIContext WithCanvas(const UIContext& ctx);
    void      CollectLive(const UINode* node);
    bool      IsLive(const UINode* node) const;
    void      Validate(const UIContext& ctx);
    void      Dispatch(const UIContext& ctx);
    UINode*   HitTestDeep(UINode* node, Vec2 p, const UIContext& ctx);
    UINode*   InteractiveAt(Vec2 p, const UIContext& ctx);
    void      DrawDebug(const UINode* node, const UIContext& ctx, int depth);
    bool      OwnsChild(const UINode* n) const;
    void      KeepLayersOnTop();

    std::vector<Capture>               m_Captures;
    std::vector<const UINode*>         m_Live;      // sorted, rebuilt each layout
    UINode*                            m_Hover = nullptr;
    UINode*                            m_Focus = nullptr;
    std::vector<std::function<void()>> m_Deferred;
    std::vector<UINode*>               m_Overlays;
    UITweener                          m_Tweens;
    UIPopupLayer*                      m_PopupLayer = nullptr;
    UIToastLayer*                      m_ToastLayer = nullptr;
    Rect                               m_FullRect{};
    Rect                               m_SafeRect{};
};

} // namespace Zhenzhu
