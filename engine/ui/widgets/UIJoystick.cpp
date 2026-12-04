#include "ui/widgets/UIJoystick.hpp"
#include "platform/AndroidBridge.hpp"
#include "ui/style/UITheme.hpp"
#include "input/InputManager.hpp"
#include "renderer/Renderer2D.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UIJoystick::UIJoystick() {
    name         = "Joystick";
    size         = { 240.f, 240.f };
    interactable = true;
}

UIJoystick::~UIJoystick() {
    // Don't leave the character walking after the HUD is gone.
    if (m_Input && !axisName.empty()) m_Input->SetVirtualAxis(axisName, {});
}

Vec2 UIJoystick::RestCenter() const {
    const Rect& r = m_ScreenRect;
    if (mode == Mode::Fixed) return { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
    return { r.x + r.w * idlePosition.x, r.y + r.h * idlePosition.y };
}

bool UIJoystick::HitTest(Vec2 p, const UIContext& ctx) const {
    if (mode == Mode::Fixed) {
        float minR = ctx.theme ? ctx.theme->TouchMinSize() * 0.5f : 0.f;
        return Math2D::Distance(p, RestCenter()) <= std::max(radius * 1.25f, minR);
    }
    return Math2D::PointInRect(p, m_ScreenRect);
}

bool UIJoystick::OnPointerDown(const PointerEvent& e, const UIContext& ctx) {
    if (IsActive()) return false;                 // already steered by another finger
    m_PointerId = e.id;
    m_Origin    = (mode == Mode::Fixed) ? RestCenter() : e.pos;
    m_Finger    = e.pos;
    Recompute(ctx);
    return true;
}

void UIJoystick::OnPointerMove(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    m_Finger = e.pos;
    if (followFinger && mode == Mode::Floating) {
        Vec2  d   = m_Finger - m_Origin;
        float len = d.Length();
        if (len > radius) m_Origin = m_Finger - d * (radius / len);
    }
    Recompute(ctx);
}

void UIJoystick::OnPointerUp(const PointerEvent& e, const UIContext& ctx) {
    if (e.id == m_PointerId) Release(ctx);
}

void UIJoystick::OnPointerCancel(const PointerEvent& e, const UIContext& ctx) {
    if (e.id == m_PointerId) Release(ctx);
}

void UIJoystick::Release(const UIContext& ctx) {
    m_PointerId = kNoPointer;
    m_Finger    = m_Origin;
    m_Returning = true;
    Recompute(ctx);
}

void UIJoystick::Recompute(const UIContext& ctx) {
    Vec2 axis = {};
    if (IsActive() && radius > 0.f) {
        Vec2  d   = m_Finger - m_Origin;
        float len = d.Length();
        float mag = std::min(len / radius, 1.f);
        if (mag > deadzone && len > 0.f) {
            float scaled = (mag - deadzone) / (1.f - deadzone);   // full range outside deadzone
            axis = d / len * scaled;
        }
    }
    if (axis.x != m_Axis.x || axis.y != m_Axis.y) {
        bool wasIdle = (m_Axis.x == 0.f && m_Axis.y == 0.f);
        bool nowIdle = (axis.x == 0.f && axis.y == 0.f);
        if (wasIdle && !nowIdle) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tick);   // left the deadzone
        m_Axis = axis;
        if (onChange) ctx.Post([cb = onChange, axis] { cb(axis); });
    }
}

void UIJoystick::Update(const UIContext& ctx, float dt) {
    if (!visible) return;

    m_Input = ctx.input;
    if (m_Input && !axisName.empty()) m_Input->SetVirtualAxis(axisName, m_Axis);

    // Knob: follows the finger (clamped to the ring) while held, eases back when released.
    Vec2 target = RestCenter();
    if (IsActive()) {
        Vec2  d   = m_Finger - m_Origin;
        float len = d.Length();
        target    = (len > radius) ? m_Origin + d * (radius / len) : m_Finger;
        m_KnobDraw  = target;
        m_Returning = false;
    } else if (m_Returning) {
        // Spring back after a release. Only then: an idle knob sits exactly at rest, so it never
        // slides in from (0, 0) on the first frame or after a layout change.
        float k = 1.f - std::exp(-18.f * dt);
        m_KnobDraw = Math2D::LerpV(m_KnobDraw, target, k);
        if ((m_KnobDraw - target).Length() < 0.5f) m_Returning = false;
    } else {
        m_KnobDraw = target;
    }

    UINode::Update(ctx, dt);
}

void UIJoystick::Render(const UIContext& ctx) {
    if (!visible) return;
    const UITheme* th = ctx.theme;
    Color4 accent = th ? th->Primary() : Color4{70, 130, 180, 255};

    if (IsActive()) {
        ctx.renderer->DrawCircle(m_Origin, radius, { 0, 0, 0, 70 });
        ctx.renderer->DrawCircleLines(m_Origin, radius, 3.f, { 255, 255, 255, 140 });
        Color4 knob = { accent.r, accent.g, accent.b, 220 };
        ctx.renderer->DrawCircle(m_KnobDraw, knobRadius, knob);
        ctx.renderer->DrawCircleLines(m_KnobDraw, knobRadius, 2.f, { 255, 255, 255, 200 });
    } else if (showWhenIdle) {
        Vec2 c = RestCenter();
        ctx.renderer->DrawCircleLines(c, radius, 2.f, { 255, 255, 255, 50 });
        ctx.renderer->DrawCircle(m_Returning ? m_KnobDraw : c, knobRadius, { 255, 255, 255, 60 });
    }

    UINode::Render(ctx);
}

} // namespace Zhenzhu
