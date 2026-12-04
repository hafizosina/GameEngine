#include "ui/widgets/UIToggle.hpp"
#include "platform/AndroidBridge.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/style/UITheme.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UIToggle::UIToggle(const std::string& l, bool on) : label(l), isOn(on) {
    name         = "Toggle";
    interactable = true;
    size         = { 260.f, 56.f };
}

void UIToggle::SetOn(bool on, const UIContext*) { isOn = on; }

bool UIToggle::HitTest(Vec2 p, const UIContext& ctx) const {
    // At least the theme's minimum touch height, even for a slim row.
    Rect  r   = m_ScreenRect;
    float min = ctx.theme ? ctx.theme->TouchMinSize() : 48.f;
    if (r.h < min) { r.y -= (min - r.h) * 0.5f; r.h = min; }
    return Math2D::PointInRect(p, r);
}

bool UIToggle::OnPointerDown(const PointerEvent& e, const UIContext&) {
    if (m_Pointer != -1000) return false;
    m_Pointer = e.id;
    return true;
}

void UIToggle::OnPointerUp(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_Pointer) return;
    m_Pointer = -1000;
    if (!HitTest(e.pos, ctx)) return;            // slid off
    isOn = !isOn;
    AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);
    if (onChange) ctx.Post([cb = onChange, v = isOn] { cb(v); });
}

void UIToggle::OnPointerCancel(const PointerEvent& e, const UIContext&) {
    if (e.id == m_Pointer) m_Pointer = -1000;
}

void UIToggle::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    float target = isOn ? 1.f : 0.f;
    if (!m_Init) { m_Knob = target; m_Init = true; }
    m_Knob += (target - m_Knob) * (1.f - std::exp(-18.f * dt));
    UINode::Update(ctx, dt);
}

void UIToggle::Render(const UIContext& ctx) {
    if (!visible) return;
    const UITheme* th = ctx.theme;
    Renderer2D*    r  = ctx.renderer;
    const Rect&    b  = m_ScreenRect;
    Color4 on   = th ? th->Primary() : Color4{ 70, 130, 220, 255 };
    Color4 off  = { 90, 96, 110, 255 };
    auto   mix  = [](Color4 a, Color4 c, float k) {
        return Color4{ (unsigned char)(a.r + (c.r - a.r) * k), (unsigned char)(a.g + (c.g - a.g) * k),
                       (unsigned char)(a.b + (c.b - a.b) * k), (unsigned char)(a.a + (c.a - a.a) * k) };
    };
    float pressed = (m_Pointer != -1000) ? 0.85f : 1.f;
    bool  faded   = !enabled;
    if (faded) r->PushAlpha(0.4f);
    float ctrlW   = 0.f;

    if (style == Style::Switch) {
        float h = std::min(36.f, b.h), w = h * 1.8f;
        Rect  track = { b.x, b.y + (b.h - h) * 0.5f, w, h };
        r->DrawRectRounded(track, h * 0.5f, mix(off, on, m_Knob));
        float kr = h * 0.5f - 4.f;
        Vec2  kc = { track.x + h * 0.5f + (w - h) * m_Knob, track.y + h * 0.5f };
        r->DrawCircle(kc, kr * pressed + (1.f - pressed) * kr * 0.9f, { 245, 247, 250, 255 });
        ctrlW = w;
    } else {
        float s = std::min(34.f, b.h);
        Rect  box = { b.x, b.y + (b.h - s) * 0.5f, s, s };
        r->DrawRectRounded(box, 7.f, mix(off, on, m_Knob));
        if (m_Knob > 0.05f) {      // tick grows in
            Vec2 a = { box.x + s * 0.24f, box.y + s * 0.52f };
            Vec2 m = { box.x + s * 0.42f, box.y + s * 0.70f };
            Vec2 c = { box.x + s * 0.78f, box.y + s * 0.30f };
            Color4 w = { 255, 255, 255, (unsigned char)(255 * std::min(1.f, m_Knob)) };
            r->DrawLine(a, m, 4.f, w);
            r->DrawLine(m, c, 4.f, w);
        }
        ctrlW = s;
    }
    if (!label.empty() && th) {
        float sz = (float)(fontSize > 0 ? fontSize : th->FontSizeNormal());
        Rect  tr = { b.x + ctrlW + 14.f, b.y, std::max(0.f, b.w - ctrlW - 14.f), b.h };
        Color4 tc = enabled ? th->TextPrimary() : th->TextSecondary();
        r->DrawTextAligned(th->GetFont(), label, tr, sz, 1.f, tc, 0.f, 0.5f);
    }
    if (faded) r->PopAlpha();
    UINode::Render(ctx);
}

} // namespace Zhenzhu
