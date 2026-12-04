#include "ui/screens/UIScreen.hpp"
#include "ui/animation/UITween.hpp"
#include <algorithm>

namespace Zhenzhu {

UIScreenStack::UIScreenStack() {
    name = "ScreenStack";
    SetStretch();
    clipChildren = true;    // slides stay inside the stack's rect
}

void UIScreenStack::ResetVisual(UIScreen* s) {
    if (!s) return;
    s->opacity      = 1.f;
    s->renderOffset = {};
    s->renderScale  = 1.f;
    s->enabled      = true;
}

UIScreen* UIScreenStack::Push(std::unique_ptr<UIScreen> screen, ScreenTransition t) {
    if (!screen) return nullptr;
    if (m_Anim.active) Finish();
    UIScreen* out = Top();
    UIScreen* in  = static_cast<UIScreen*>(AddChild(std::move(screen)));
    m_Stack.push_back(in);
    if (out) out->OnHide();
    in->OnShow();
    Start(in, out, false, out ? t : ScreenTransition::None);
    if (onChanged) onChanged(Depth());
    return in;
}

bool UIScreenStack::Pop(ScreenTransition t) {
    if (m_Stack.size() <= 1) return false;
    if (m_Anim.active) Finish();
    UIScreen* out = m_Stack.back();
    m_Stack.pop_back();
    UIScreen* in = Top();
    in->visible = true;
    out->OnHide();
    in->OnShow();
    Start(in, out, true, t);
    if (onChanged) onChanged(Depth());
    return true;
}

UIScreen* UIScreenStack::Replace(std::unique_ptr<UIScreen> screen, ScreenTransition t) {
    if (!screen) return nullptr;
    if (m_Anim.active) Finish();
    UIScreen* out = Top();
    if (out) { m_Stack.pop_back(); out->OnHide(); }
    UIScreen* in = static_cast<UIScreen*>(AddChild(std::move(screen)));
    m_Stack.push_back(in);
    in->OnShow();
    Start(in, out, true, out ? t : ScreenTransition::None);
    if (onChanged) onChanged(Depth());
    return in;
}

void UIScreenStack::Clear() {
    m_Anim = {};
    m_Stack.clear();
    RemoveAllChildren();
}

void UIScreenStack::Start(UIScreen* in, UIScreen* out, bool removeOut, ScreenTransition t) {
    m_Anim = { true, in, out, removeOut, t, 0.f };
    if (in)  in->enabled  = false;
    if (out) out->enabled = false;
    if (t == ScreenTransition::None || duration <= 0.f) { Finish(); return; }
    Apply(0.f);
}

void UIScreenStack::Apply(float k) {
    const float w = m_ScreenRect.w, h = m_ScreenRect.h;
    UIScreen* in  = m_Anim.in;
    UIScreen* out = m_Anim.out;
    switch (m_Anim.kind) {
        case ScreenTransition::None: break;
        case ScreenTransition::Fade:
            if (in)  in->opacity  = k;
            if (out) out->opacity = 1.f - k;
            break;
        case ScreenTransition::SlideLeft:      // forward: new one comes from the right
            if (in)  in->renderOffset  = { (1.f - k) * w, 0.f };
            if (out) { out->renderOffset = { -0.3f * w * k, 0.f }; out->opacity = 1.f - 0.5f * k; }
            break;
        case ScreenTransition::SlideRight:     // back: the old one leaves to the right
            if (in)  { in->renderOffset = { -0.3f * w * (1.f - k), 0.f }; in->opacity = 0.5f + 0.5f * k; }
            if (out) out->renderOffset = { k * w, 0.f };
            break;
        case ScreenTransition::SlideUp:        // new one rises from the bottom
            if (in) { in->renderOffset = { 0.f, (1.f - k) * h }; }
            break;
        case ScreenTransition::SlideDown:      // old one drops away
            if (out) out->renderOffset = { 0.f, k * h };
            break;
    }
}

void UIScreenStack::Finish() {
    Anim a = m_Anim;
    m_Anim = {};
    ResetVisual(a.in);
    if (a.out) {
        if (a.removeOut) {
            RemoveChild(a.out);            // destroyed here
        } else {
            ResetVisual(a.out);
            a.out->visible = false;        // covered: not updated, drawn or touchable
        }
    }
    // The screen drawn last is on top: keep the top screen last in the child list
    // (a popped-back-to screen was added earlier than the ones above it).
    if (UIScreen* top = Top()) {
        auto it = std::find_if(m_Children.begin(), m_Children.end(),
                               [top](const auto& c) { return c.get() == top; });
        if (it != m_Children.end() && it + 1 != m_Children.end())
            std::rotate(it, it + 1, m_Children.end());
    }
}

void UIScreenStack::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    if (m_Anim.active) {
        m_Anim.t += dt / std::max(0.001f, duration);
        if (m_Anim.t >= 1.f) Finish();
        else                 Apply(ApplyEase(Ease::OutCubic, m_Anim.t));
    }
    UINode::Update(ctx, dt);
}

bool UIScreenStack::HandleBack() {
    if (m_Anim.active) return true;            // mid-transition: swallow
    UIScreen* top = Top();
    if (!top) return false;
    if (top->OnBack()) return true;
    if (top->closeOnBack && Depth() > 1) return Pop();
    return false;
}

} // namespace Zhenzhu
