#include "ui/widgets/UIRadialMenu.hpp"
#include "platform/AndroidBridge.hpp"
#include "ui/style/UITheme.hpp"
#include "renderer/Renderer2D.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

namespace {
    constexpr float kDeg = 3.14159265f / 180.f;

    float Wrap360(float a) {
        a = std::fmod(a, 360.f);
        return a < 0.f ? a + 360.f : a;
    }
    // Our angle (0 = up, clockwise) → point on a circle.
    Vec2 Polar(Vec2 c, float r, float deg) {
        return { c.x + std::sin(deg * kDeg) * r, c.y - std::cos(deg * kDeg) * r };
    }
}

UIRadialMenu::UIRadialMenu() {
    name         = "RadialMenu";
    size         = { 96.f, 96.f };
    interactable = true;
}

Vec2 UIRadialMenu::TriggerCenter() const {
    return { m_ScreenRect.x + m_ScreenRect.w * 0.5f, m_ScreenRect.y + m_ScreenRect.h * 0.5f };
}

bool UIRadialMenu::HitTest(Vec2 p, const UIContext& ctx) const {
    float minSz = ctx.theme ? ctx.theme->TouchMinSize() : 0.f;
    float r     = std::max(std::max(m_ScreenRect.w, m_ScreenRect.h), minSz) * 0.5f;
    return Math2D::Distance(p, TriggerCenter()) <= r;
}

float UIRadialMenu::SliceStep() const {
    return options.empty() ? 360.f : std::clamp(arc, 1.f, 360.f) / (float)options.size();
}

float UIRadialMenu::FirstEdge() const {
    return (arc >= 360.f) ? startAngle - SliceStep() * 0.5f : startAngle;
}

int UIRadialMenu::OptionAt(Vec2 p) const {
    if (options.empty()) return -1;
    Vec2  d    = p - m_Center;
    float dist = d.Length();
    if (dist < innerRadius) return -1;

    float angle = Wrap360(std::atan2(d.x, -d.y) / kDeg);
    float rel   = Wrap360(angle - FirstEdge());
    float span  = std::clamp(arc, 1.f, 360.f);
    if (rel > span) return -1;                                  // outside a fan
    int idx = std::min((int)(rel / SliceStep()), (int)options.size() - 1);
    return options[(size_t)idx].enabled ? idx : -1;
}

// ── Input ────────────────────────────────────────────────────────────────────

bool UIRadialMenu::OnPointerDown(const PointerEvent& e, const UIContext& ctx) {
    if (m_PointerId != kNoPointer) return false;
    m_PointerId = e.id;
    m_Finger    = e.pos;
    m_Held      = 0.f;
    if (openDelay <= 0.f) Open(ctx);
    return true;
}

void UIRadialMenu::OnPointerMove(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    m_Finger = e.pos;
    if (m_Open) SetHighlight(OptionAt(m_Finger), ctx);
}

void UIRadialMenu::OnPointerUp(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    m_Finger = e.pos;
    if (m_Open) {
        int pick = OptionAt(m_Finger);
        if (pick >= 0) { if (onSelect) ctx.Post([cb = onSelect, pick] { cb(pick); }); }
        else           { if (onCancel) ctx.Post(onCancel); }
    } else if (onTap) {
        ctx.Post(onTap);
    }
    Close();
}

void UIRadialMenu::OnPointerCancel(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    if (m_Open && onCancel) ctx.Post(onCancel);
    Close();
}

void UIRadialMenu::Open(const UIContext& ctx) {
    if (haptic) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);
    m_Open      = true;
    m_Highlight = -1;
    m_Center    = (openAt == OpenAt::Finger) ? m_Finger : TriggerCenter();
    if (clampToScreen && ctx.screenSize.x > 0.f) {
        // Keep the slices (plus room for labels) on screen. Only the part of the circle the
        // arc covers counts: a fan at the right edge that opens to the left must not be pushed
        // away from the edge (and from the finger) by a full radius.
        float m = radius + 8.f;
        float lo_x = 0.f, hi_x = 0.f, lo_y = 0.f, hi_y = 0.f;
        float span = std::clamp(arc, 1.f, 360.f);
        constexpr int kSamples = 72;
        for (int i = 0; i <= kSamples; ++i) {
            Vec2 o = Polar({ 0.f, 0.f }, m, FirstEdge() + span * (float)i / (float)kSamples);
            lo_x = std::min(lo_x, o.x); hi_x = std::max(hi_x, o.x);
            lo_y = std::min(lo_y, o.y); hi_y = std::max(hi_y, o.y);
        }
        float x0 = ctx.safeInsets.left - lo_x, x1 = ctx.screenSize.x - ctx.safeInsets.right - hi_x;
        float y0 = ctx.safeInsets.top  - lo_y, y1 = ctx.screenSize.y - ctx.safeInsets.bottom - hi_y;
        if (x0 < x1) m_Center.x = std::clamp(m_Center.x, x0, x1);
        if (y0 < y1) m_Center.y = std::clamp(m_Center.y, y0, y1);
    }
    SetHighlight(OptionAt(m_Finger), ctx);
}

void UIRadialMenu::Close() {
    m_PointerId = kNoPointer;
    m_Open      = false;
    m_Highlight = -1;
}

void UIRadialMenu::SetHighlight(int idx, const UIContext& ctx) {
    if (idx == m_Highlight) return;
    m_Highlight = idx;
    if (haptic && idx >= 0) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tick);
    if (onHighlight) ctx.Post([cb = onHighlight, idx] { cb(idx); });
}

// ── Update / Render ──────────────────────────────────────────────────────────

void UIRadialMenu::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    if (m_PointerId != kNoPointer && !m_Open) {
        m_Held += dt;
        if (m_Held >= openDelay) Open(ctx);
    }
    float target = m_Open ? 1.f : 0.f;
    m_Anim += (target - m_Anim) * (1.f - std::exp(-20.f * dt));
    if (!m_Open && m_Anim < 0.01f) m_Anim = 0.f;
    UINode::Update(ctx, dt);
}

void UIRadialMenu::Render(const UIContext& ctx) {
    if (!visible) return;
    const UITheme* th = ctx.theme;
    Vec2  c    = TriggerCenter();
    float r    = std::min(m_ScreenRect.w, m_ScreenRect.h) * 0.5f;
    bool  held = m_PointerId != kNoPointer;

    Color4 bg = held ? (th ? th->PrimaryPress() : Color4{42, 90, 138, 255})
                     : (th ? th->Primary()      : Color4{70, 130, 180, 255});
    ctx.renderer->DrawCircle(c, r, bg);
    ctx.renderer->DrawCircleLines(c, r, 2.f, { 255, 255, 255, 90 });
    // Small ticks around the trigger hint that it opens a ring.
    for (size_t i = 0; i < options.size(); ++i) {
        float a = FirstEdge() + SliceStep() * ((float)i + 0.5f);
        ctx.renderer->DrawCircle(Polar(c, r - 7.f, a), 3.f, { 255, 255, 255, 150 });
    }
    if (!label.empty() && th)
        ctx.renderer->DrawTextAligned(th->GetFont(), label, m_ScreenRect,
                                      (float)th->FontSizeSmall(), 1.f, th->TextPrimary());

    if (m_Anim > 0.f) ctx.PushOverlay(this);
    UINode::Render(ctx);
}

void UIRadialMenu::RenderOverlay(const UIContext& ctx) {
    const UITheme* th = ctx.theme;
    if (!th || options.empty()) return;
    float a   = m_Anim;
    auto  fade = [a](Color4 col) { col.a = (unsigned char)((float)col.a * a); return col; };

    if (dimBackground)
        ctx.renderer->DrawRect({ 0.f, 0.f, ctx.screenSize.x, ctx.screenSize.y }, fade({ 0, 0, 0, 110 }));

    float outer = innerRadius + (radius - innerRadius) * (0.6f + 0.4f * a);
    float step  = SliceStep();
    float gap   = std::min(2.f, step * 0.1f);
    float sz    = (float)th->FontSizeNormal();

    for (size_t i = 0; i < options.size(); ++i) {
        float s0 = FirstEdge() + step * (float)i + gap;
        float s1 = FirstEdge() + step * (float)(i + 1) - gap;
        bool  hi = ((int)i == m_Highlight);
        bool  en = options[i].enabled;
        Color4 col = hi ? th->Primary() : (en ? th->Surface() : th->Background());
        col.a = 235;
        // Our 0° is up; raylib's is +x → subtract 90.
        ctx.renderer->DrawRing(m_Center, innerRadius + 4.f, hi ? outer + 10.f : outer,
                               s0 - 90.f, s1 - 90.f, fade(col));

        float mid = (s0 + s1) * 0.5f;
        Vec2  lp  = Polar(m_Center, (innerRadius + outer) * 0.5f + 4.f, mid);
        Rect  box = { lp.x - 70.f, lp.y - sz, 140.f, sz * 2.f };
        Color4 tc = en ? th->TextPrimary() : th->TextSecondary();
        ctx.renderer->DrawTextAligned(th->GetFont(), options[i].label, box, sz, 1.f, fade(tc));
    }

    // Centre: name of the highlighted option, or a cancel cross.
    ctx.renderer->DrawCircle(m_Center, innerRadius, fade({ 20, 20, 24, 235 }));
    ctx.renderer->DrawCircleLines(m_Center, innerRadius, 2.f, fade({ 255, 255, 255, 90 }));
    if (m_Highlight >= 0) {
        Rect box = { m_Center.x - innerRadius, m_Center.y - innerRadius, innerRadius * 2.f, innerRadius * 2.f };
        ctx.renderer->DrawTextAligned(th->GetFont(), options[(size_t)m_Highlight].label, box,
                                      (float)th->FontSizeSmall(), 1.f, fade(th->TextPrimary()));
    } else {
        float k = innerRadius * 0.35f;
        Color4 xc = fade({ 255, 255, 255, 170 });
        ctx.renderer->DrawLine({ m_Center.x - k, m_Center.y - k }, { m_Center.x + k, m_Center.y + k }, 3.f, xc);
        ctx.renderer->DrawLine({ m_Center.x - k, m_Center.y + k }, { m_Center.x + k, m_Center.y - k }, 3.f, xc);
    }

    // Line from the centre to the finger: shows which way is being read.
    if (m_Open) ctx.renderer->DrawLine(m_Center, m_Finger, 2.f, fade({ 255, 255, 255, 70 }));
}

} // namespace Zhenzhu
