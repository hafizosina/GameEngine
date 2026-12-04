#include "ui/core/UICanvas.hpp"
#include "input/PointerTracker.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/screens/UIPopupLayer.hpp"
#include "ui/screens/UIScreen.hpp"
#include "ui/screens/UIToast.hpp"
#include <algorithm>

namespace Zhenzhu {

UICanvas::UICanvas() {
    name = "RootCanvas";
}

UICanvas::~UICanvas() {
    // Children (and with them the pointer owners) are destroyed by ~UINode.
    m_Captures.clear();
}

UIContext UICanvas::WithCanvas(const UIContext& ctx) {
    UIContext c = ctx;
    c.deferred  = &m_Deferred;
    c.overlays  = &m_Overlays;
    c.tweens    = &m_Tweens;
    c.canvas    = this;
    return c;
}

// ── Layers / back ────────────────────────────────────────────────────────────

bool UICanvas::OwnsChild(const UINode* n) const {
    return n && std::any_of(m_Children.begin(), m_Children.end(),
                            [n](const auto& c) { return c.get() == n; });
}

UIPopupLayer& UICanvas::Popups() {
    if (!OwnsChild(m_PopupLayer)) m_PopupLayer = static_cast<UIPopupLayer*>(AddChild(std::make_unique<UIPopupLayer>()));
    KeepLayersOnTop();
    return *m_PopupLayer;
}

UIToastLayer& UICanvas::Toasts() {
    if (!OwnsChild(m_ToastLayer)) m_ToastLayer = static_cast<UIToastLayer*>(AddChild(std::make_unique<UIToastLayer>()));
    KeepLayersOnTop();
    return *m_ToastLayer;
}

void UICanvas::Toast(const std::string& text, float seconds) {
    Toasts().Show(text, seconds);
}

void UICanvas::KeepLayersOnTop() {
    // Children added after the layers would draw above them and get touches first: keep the
    // popup layer, then the toast layer, at the end of the child list.
    auto moveToEnd = [this](UINode* layer) {
        if (!layer) return;
        auto it = std::find_if(m_Children.begin(), m_Children.end(),
                               [layer](const auto& c) { return c.get() == layer; });
        if (it != m_Children.end() && it + 1 != m_Children.end()) std::rotate(it, it + 1, m_Children.end());
    };
    if (OwnsChild(m_PopupLayer)) moveToEnd(m_PopupLayer); else m_PopupLayer = nullptr;
    if (OwnsChild(m_ToastLayer)) moveToEnd(m_ToastLayer); else m_ToastLayer = nullptr;
}

namespace {
    void FindStacks(UINode* n, UIScreenStack*& best) {
        if (!n->visible || !n->enabled) return;
        if (auto* s = dynamic_cast<UIScreenStack*>(n)) best = s;   // later in draw order = in front
        for (const auto& c : n->Children()) FindStacks(c.get(), best);
    }
}

bool UICanvas::HandleBack() {
    if (OwnsChild(m_PopupLayer) && m_PopupLayer->HandleBack()) return true;
    UIScreenStack* stack = nullptr;
    FindStacks(this, stack);
    return stack && stack->HandleBack();
}

// ── Layout ───────────────────────────────────────────────────────────────────

void UICanvas::Layout(const Rect&, const UIContext& ctx) {
    KeepLayersOnTop();
    m_FullRect = { 0.f, 0.f, ctx.screenSize.x, ctx.screenSize.y };
    m_SafeRect = m_FullRect;
    if (useSafeArea) {
        const Edges& s = ctx.safeInsets;
        m_SafeRect = { s.left, s.top,
                       std::max(0.f, m_FullRect.w - s.Horizontal()),
                       std::max(0.f, m_FullRect.h - s.Vertical()) };
    }
    m_ScreenRect = m_FullRect;

    if (useLayout) {
        Rect saved   = m_ScreenRect;
        m_ScreenRect = m_SafeRect;            // flex inside the safe area
        UINode::LayoutChildren(ctx);
        m_ScreenRect = saved;
        for (auto& child : m_Children)
            if (child->visible && child->ignoreSafeArea && child->ignoreLayout)
                child->Layout(m_FullRect, ctx);
    } else {
        for (auto& child : m_Children)
            if (child->visible)
                child->Layout(child->ignoreSafeArea ? m_FullRect : m_SafeRect, ctx);
    }

    m_Live.clear();
    CollectLive(this);
    std::sort(m_Live.begin(), m_Live.end());
}

void UICanvas::CollectLive(const UINode* node) {
    m_Live.push_back(node);
    for (const auto& c : node->m_Children) CollectLive(c.get());
}

bool UICanvas::IsLive(const UINode* node) const {
    return std::binary_search(m_Live.begin(), m_Live.end(), node);
}

// ── Update ───────────────────────────────────────────────────────────────────

void UICanvas::Update(const UIContext& ctx, float dt) {
    UIContext c = WithCanvas(ctx);

    Layout(m_FullRect, c);
    Validate(c);
    Dispatch(c);
    m_Tweens.Update(dt, [this](const UINode* n) { return IsLive(n); },
                    [this](std::function<void()> fn) { m_Deferred.push_back(std::move(fn)); });
    UINode::Update(c, dt);

    // Callbacks posted during dispatch / update run last: they may rebuild the tree.
    // Anything they post in turn runs next frame.
    std::vector<std::function<void()>> run;
    run.swap(m_Deferred);
    for (auto& fn : run) fn();
}

void UICanvas::Validate(const UIContext& ctx) {
    if (m_Hover && !IsLive(m_Hover)) m_Hover = nullptr;
    if (m_Focus && !IsLive(m_Focus)) m_Focus = nullptr;

    PointerTracker* pt = ctx.pointers;
    for (size_t i = 0; i < m_Captures.size();) {
        Capture& cap = m_Captures[i];
        bool nodeAlive = !cap.node || IsLive(cap.node);
        const Pointer* p = pt ? pt->Find(cap.id) : nullptr;

        if (!nodeAlive) {                         // node was removed from the tree
            if (pt) pt->Release(cap.id);
            m_Captures.erase(m_Captures.begin() + (long)i);
            continue;
        }
        if (!p) {                                 // finger vanished without an Up we saw
            if (cap.node) {
                PointerEvent e;
                e.id    = cap.id;
                e.phase = PointerPhase::Cancel;
                cap.node->OnPointerCancel(e, ctx);
            }
            m_Captures.erase(m_Captures.begin() + (long)i);
            continue;
        }
        if (cap.node && p->owner != cap.node && p->owner != this) {
            // The tracker forgot the capture (e.g. node released it) — re-assert it.
            pt->Capture(cap.id, cap.node);
        }
        ++i;
    }
}

void UICanvas::Dispatch(const UIContext& c) {
    PointerTracker* pt = c.pointers;
    if (!pt) return;

    for (const PointerEvent& ev : pt->Events()) {
        if (ev.phase == PointerPhase::Down) {
            if (pt->OwnerOf(ev.id)) continue;          // another canvas took it

            UINode* hit = HitTestDeep(this, ev.pos, c);
            if (!hit) {
                SetFocus(nullptr, c);
                continue;
            }

            UINode* captured = nullptr;
            for (UINode* n = hit; n && n != this; n = n->m_Parent) {
                if (n->interactable && n->enabled && n->OnPointerDown(ev, c)) {
                    captured = n;
                    break;
                }
            }
            if (captured) {
                pt->Capture(ev.id, captured);
                m_Captures.push_back({ ev.id, captured });
            } else {
                pt->Capture(ev.id, this);              // swallowed by a blocking panel
                m_Captures.push_back({ ev.id, nullptr });
            }
            SetFocus((captured && captured->IsFocusable()) ? captured : nullptr, c);
            continue;
        }

        auto it = std::find_if(m_Captures.begin(), m_Captures.end(),
                               [&](const Capture& cap) { return cap.id == ev.id; });
        if (it == m_Captures.end()) continue;

        UINode* node = it->node;
        bool    ends = (ev.phase == PointerPhase::Up || ev.phase == PointerPhase::Cancel);

        if (node) {
            if (ev.phase == PointerPhase::Move) {
                for (UINode* a = node->m_Parent; a && a != this && !node->LocksPointer(); a = a->m_Parent) {
                    if (a->interactable && a->enabled && a->InterceptPointer(ev, c)) {
                        PointerEvent cancel = ev;
                        cancel.phase = PointerPhase::Cancel;
                        node->OnPointerCancel(cancel, c);
                        node     = a;
                        it->node = a;
                        pt->Capture(ev.id, a);
                        break;
                    }
                }
                node->OnPointerMove(ev, c);
            } else if (ev.phase == PointerPhase::Up) {
                node->OnPointerUp(ev, c);
            } else if (ev.phase == PointerPhase::Cancel) {
                node->OnPointerCancel(ev, c);
            }
        }

        if (ends) {
            pt->Release(ev.id);
            m_Captures.erase(it);
        }
    }

    // Desktop hover + mouse wheel.
    UINode* hover = pt->HasMouse() ? InteractiveAt(pt->MousePos(), c) : nullptr;
    if (hover != m_Hover) {
        if (m_Hover) { m_Hover->m_Hovered = false; m_Hover->OnHoverChanged(false); }
        m_Hover = hover;
        if (m_Hover) { m_Hover->m_Hovered = true; m_Hover->OnHoverChanged(true); }
    }
    if (pt->WheelDelta() != 0.f && pt->HasMouse()) {
        for (UINode* n = HitTestDeep(this, pt->MousePos(), c); n && n != this; n = n->m_Parent)
            if (n->enabled && n->OnScroll(pt->WheelDelta(), c)) break;
    }
}

UINode* UICanvas::HitTestDeep(UINode* node, Vec2 p, const UIContext& ctx) {
    if (!node->visible || !node->enabled) return nullptr;

    bool descend = !node->clipChildren || Math2D::PointInRect(p, node->m_ScreenRect);
    if (descend) {
        for (auto it = node->m_Children.rbegin(); it != node->m_Children.rend(); ++it)
            if (UINode* r = HitTestDeep(it->get(), p, ctx)) return r;
    }
    if (node != this && (node->interactable || node->blocksInput) && node->HitTest(p, ctx))
        return node;
    return nullptr;
}

UINode* UICanvas::InteractiveAt(Vec2 p, const UIContext& ctx) {
    for (UINode* n = HitTestDeep(this, p, ctx); n && n != this; n = n->m_Parent)
        if (n->interactable) return n;
    return nullptr;
}

void UICanvas::SetFocus(UINode* node, const UIContext& ctx) {
    if (node == m_Focus) return;
    UINode* old = m_Focus;
    m_Focus = node;
    if (old && IsLive(old)) old->OnFocusChanged(false, ctx);
    if (m_Focus) m_Focus->OnFocusChanged(true, ctx);
}

void UICanvas::CancelPointers(const UIContext& ctx) {
    for (const Capture& cap : m_Captures) {
        if (cap.node && IsLive(cap.node)) {
            PointerEvent e;
            e.id    = cap.id;
            e.phase = PointerPhase::Cancel;
            cap.node->OnPointerCancel(e, ctx);
        }
        if (ctx.pointers) ctx.pointers->Release(cap.id);
    }
    m_Captures.clear();
}

// ── Render ───────────────────────────────────────────────────────────────────

void UICanvas::Render(const UIContext& ctx) {
    if (!visible) return;
    UIContext c = WithCanvas(ctx);

    m_Overlays.clear();
    RenderChildren(c);

    std::vector<UINode*> overlays;
    overlays.swap(m_Overlays);
    for (UINode* n : overlays) {
        // An overlay (radial ring, drag ghost) fades with its node and the node's parents.
        float a = n->EffectiveOpacity();
        if (a <= 0.002f) continue;
        bool push = c.renderer && a < 1.f;
        if (push) c.renderer->PushAlpha(a);
        n->RenderOverlay(c);
        if (push) c.renderer->PopAlpha();
    }

    if (debugDraw && c.renderer) {
        DrawDebug(this, c, 0);
        c.renderer->DrawRectLines(m_SafeRect, 2.f, { 255, 220, 0, 200 });
    }
}

void UICanvas::DrawDebug(const UINode* node, const UIContext& ctx, int depth) {
    if (!node->visible) return;
    static const Color4 kColors[] = {
        { 0, 200, 255, 140 }, { 120, 255, 120, 140 }, { 255, 120, 220, 140 }, { 255, 170, 60, 140 },
    };
    if (node != this)
        ctx.renderer->DrawRectLines(node->m_ScreenRect, 1.f, kColors[depth % 4]);
    for (const auto& c : node->m_Children) DrawDebug(c.get(), ctx, depth + 1);
}

} // namespace Zhenzhu
