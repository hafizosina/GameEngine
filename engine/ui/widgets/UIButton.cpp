#include "ui/widgets/UIButton.hpp"
#include <cstdio>
#include "platform/AndroidBridge.hpp"
#include "ui/style/UITheme.hpp"
#include "renderer/Renderer2D.hpp"
#include "resources/ResourceManager.hpp"
#include "audio/AudioManager.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UIButton::UIButton(const std::string& l) : label(l) {
    name         = "Button";
    size         = { 160.f, 48.f };
    interactable = true;
}

Rect UIButton::TouchRect(const UIContext& ctx, float extra) const {
    float minSz = ctx.theme ? ctx.theme->TouchMinSize() : 0.f;
    Rect  r     = m_ScreenRect;
    float w     = std::max(r.w, minSz) + extra * 2.f;
    float h     = std::max(r.h, minSz) + extra * 2.f;
    return { r.x + (r.w - w) * 0.5f, r.y + (r.h - h) * 0.5f, w, h };
}

bool UIButton::HitTest(Vec2 p, const UIContext& ctx) const {
    if (circular) {
        float minSz = ctx.theme ? ctx.theme->TouchMinSize() : 0.f;
        float r     = std::max(std::max(m_ScreenRect.w, m_ScreenRect.h), minSz) * 0.5f;
        Vec2  c     = { m_ScreenRect.x + m_ScreenRect.w * 0.5f, m_ScreenRect.y + m_ScreenRect.h * 0.5f };
        return Math2D::Distance(p, c) <= r;
    }
    return Math2D::PointInRect(p, TouchRect(ctx, 0.f));
}

// ── Input ────────────────────────────────────────────────────────────────────

bool UIButton::OnPointerDown(const PointerEvent& e, const UIContext& ctx) {
    if (m_PointerId != kNoPointer) return false;      // already held by another finger
    m_PointerId = e.id;
    m_Inside    = true;
    m_HoldTime  = 0.f;
    m_LongFired = false;
    if (repeatInterval > 0.f) {
        Fire(ctx);
        m_RepeatTimer = std::max(repeatInterval, ctx.theme ? ctx.theme->LongPressTime() : 0.4f);
    }
    SetHeld(true, ctx);
    if (haptic && !IsCoolingDown()) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);
    return true;
}

void UIButton::StartCooldown(float seconds) {
    cooldownTotal = std::max(0.f, seconds);
    cooldownLeft  = cooldownTotal;
}

void UIButton::OnPointerMove(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    // A little tolerance (touch slop) so a finger rolling on the edge does not cancel.
    float slop = ctx.theme ? ctx.theme->TouchSlop() : 8.f;
    bool inside = circular
        ? Math2D::Distance(e.pos, { m_ScreenRect.x + m_ScreenRect.w * 0.5f,
                                    m_ScreenRect.y + m_ScreenRect.h * 0.5f })
              <= std::max(m_ScreenRect.w, std::max(m_ScreenRect.h, ctx.theme ? ctx.theme->TouchMinSize() : 0.f)) * 0.5f + slop
        : Math2D::PointInRect(e.pos, TouchRect(ctx, slop));
    m_Inside = inside;
    SetHeld(inside, ctx);
}

void UIButton::OnPointerUp(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    bool click = m_Inside && repeatInterval <= 0.f && !(m_LongFired && onLongPress);
    if (click) Fire(ctx);
    Reset(ctx);
}

void UIButton::OnPointerCancel(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    Reset(ctx);
}

void UIButton::OnHoverChanged(bool hovered) {
    if (hovered) m_PlayHover = true;
}

void UIButton::Fire(const UIContext& ctx) {
    if (IsCoolingDown()) { ++m_Blocked; return; }
    if (!soundClick.empty() && ctx.audio && ctx.resources) {
        Sound snd = ctx.resources->LoadSound(soundClick);
        ctx.audio->PlaySound(snd);
    }
    if (toggle) {
        toggled = !toggled;
        if (onToggle) ctx.Post([cb = onToggle, v = toggled] { cb(v); });
    }
    if (onClick) ctx.Post(onClick);
}

void UIButton::SetHeld(bool held, const UIContext& ctx) {
    if (held == m_WasHeld) return;
    m_WasHeld = held;
    if (onHeldChanged) ctx.Post([cb = onHeldChanged, held] { cb(held); });
}

void UIButton::Reset(const UIContext& ctx) {
    SetHeld(false, ctx);
    m_PointerId = kNoPointer;
    m_Inside    = false;
    m_HoldTime  = 0.f;
}

// ── Update / Render ──────────────────────────────────────────────────────────

void UIButton::SetLabelKey(const std::string& key, TrParams params) {
    labelKey      = key;
    m_LabelParams = std::move(params);
    m_TrVersion   = 0;
    label         = Tr(labelKey, m_LabelParams);
}

void UIButton::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    if (!labelKey.empty()) {
        int v = Localization::Instance() ? Localization::Instance()->Version() : 1;
        if (v != m_TrVersion) { m_TrVersion = v; label = Tr(labelKey, m_LabelParams); }
    }

    if (m_PlayHover) {
        m_PlayHover = false;
        if (!soundHover.empty() && ctx.audio && ctx.resources) {
            Sound snd = ctx.resources->LoadSound(soundHover);
            ctx.audio->PlaySound(snd);
        }
    }

    if (IsHeld()) {
        m_HoldTime += dt;
        float longTime = ctx.theme ? ctx.theme->LongPressTime() : 0.5f;
        if (onLongPress && !m_LongFired && m_HoldTime >= longTime) {
            m_LongFired = true;
            ctx.Post(onLongPress);
        }
        if (repeatInterval > 0.f) {
            m_RepeatTimer -= dt;
            while (m_RepeatTimer <= 0.f) {
                Fire(ctx);
                m_RepeatTimer += repeatInterval;
            }
        }
    }

    if (cooldownLeft > 0.f) {
        cooldownLeft -= dt;
        if (cooldownLeft <= 0.f) { cooldownLeft = 0.f; m_ReadyFlash = 1.f; }
    }
    if (m_ReadyFlash > 0.f) m_ReadyFlash = std::max(0.f, m_ReadyFlash - dt * 3.f);

    float target = IsHeld() ? 0.94f : (m_Hovered && ctx.theme ? ctx.theme->HoverScale() : 1.f);
    m_PressScale += (target - m_PressScale) * (1.f - std::exp(-40.f * dt));

    UINode::Update(ctx, dt);
}

void UIButton::Render(const UIContext& ctx) {
    if (!visible) return;
    const UITheme* th = ctx.theme;

    bool   held = IsHeld();
    Color4 bg;
    std::string tex;
    if (held) {
        bg  = colorPressed.a ? colorPressed : (th ? th->PrimaryPress() : Color4{42, 90, 138, 255});
        tex = texturePressed;
    } else if (toggle && toggled) {
        bg  = colorPressed.a ? colorPressed : (th ? th->PrimaryPress() : Color4{42, 90, 138, 255});
        tex = texturePressed;
    } else if (m_Hovered) {
        bg  = color.a ? color : (th ? th->PrimaryHover() : Color4{106, 170, 212, 255});
        tex = textureHover;
    } else {
        bg  = color.a ? color : (th ? th->Primary() : Color4{70, 130, 180, 255});
        tex = textureNormal;
    }
    if (!enabled) bg = { (unsigned char)(bg.r / 2), (unsigned char)(bg.g / 2), (unsigned char)(bg.b / 2), bg.a };
    if (tex.empty()) tex = textureNormal;

    float s    = m_PressScale;
    Rect  draw = m_ScreenRect;
    if (std::abs(s - 1.f) > 0.001f) {
        draw.w *= s; draw.h *= s;
        draw.x -= (draw.w - m_ScreenRect.w) * 0.5f;
        draw.y -= (draw.h - m_ScreenRect.h) * 0.5f;
    }

    if (circular) {
        Vec2  c = { draw.x + draw.w * 0.5f, draw.y + draw.h * 0.5f };
        float r = std::min(draw.w, draw.h) * 0.5f;
        ctx.renderer->DrawCircle(c, r, bg);
        ctx.renderer->DrawCircleLines(c, r, 2.f, { 255, 255, 255, 60 });
    } else if (!tex.empty() && ctx.resources) {
        TextureFill sl = fill;
        if (!enabled) sl.tint.a = (unsigned char)(sl.tint.a / 2);
        if (!sl.Draw(*ctx.renderer, *ctx.resources, tex, draw)) {
            float radius = (cornerRadius >= 0.f) ? cornerRadius : (th ? th->CornerRadius() : 0.f);
            ctx.renderer->DrawRectRounded(draw, radius, bg);
        }
    } else {
        float radius = (cornerRadius >= 0.f) ? cornerRadius : (th ? th->CornerRadius() : 0.f);
        ctx.renderer->DrawRectRounded(draw, radius, bg);
    }

    if (!label.empty() && th && cooldownLeft <= 0.f) {   // cooling: the countdown replaces it
        float  sz = (float)(fontSize > 0 ? fontSize : th->FontSizeNormal()) * s;
        Color4 tc = textColor.a ? textColor : th->TextPrimary();
        if (!enabled) tc.a = 120;
        // Longer text (other languages): shrink to the button width, at most to 60 %.
        float room = draw.w - 16.f;
        float w    = ctx.renderer->MeasureText(th->GetFont(), label, sz, 1.f).x;
        if (w > room && room > 0.f) sz = std::max(sz * 0.6f, std::floor(sz * room / w));
        ctx.renderer->DrawTextAligned(th->GetFont(), label, draw, sz, 1.f, tc);
    }

    // Cooldown: dark part = time left (sweeps clockwise from 12 o'clock / drains downward).
    if ((cooldownLeft > 0.f && cooldownTotal > 0.f) || m_ReadyFlash > 0.f) {
        Renderer2D* r = ctx.renderer;
        if (cooldownLeft > 0.f) {
            float  frac = std::clamp(cooldownLeft / cooldownTotal, 0.f, 1.f);
            Color4 dark = { 0, 0, 0, 150 };
            if (circular) {
                Vec2  c   = { draw.x + draw.w * 0.5f, draw.y + draw.h * 0.5f };
                float rad = std::min(draw.w, draw.h) * 0.5f;
                // 12 o'clock = 270° in raylib (0° = right, clockwise); keep angles positive.
                r->DrawCircleSector(c, rad, 270.f + 360.f * (1.f - frac), 630.f, dark);
            } else {
                float radius = (cornerRadius >= 0.f) ? cornerRadius : (th ? th->CornerRadius() : 0.f);
                r->PushClip({ draw.x, draw.y, draw.w, draw.h * frac });
                r->DrawRectRounded(draw, radius, dark);
                r->PopClip();
            }
            if (th) {
                char buf[16];
                if (cooldownLeft >= 1.f) std::snprintf(buf, sizeof(buf), "%d", (int)std::ceil(cooldownLeft));
                else                     std::snprintf(buf, sizeof(buf), "%.1f", (double)cooldownLeft);
                r->DrawTextAligned(th->GetFont(), buf, draw, (float)th->FontSizeLarge(), 1.f, { 255, 255, 255, 240 });
            }
        }
        if (m_ReadyFlash > 0.f) {
            Color4 w = { 255, 255, 255, (unsigned char)(120.f * m_ReadyFlash) };
            if (circular) r->DrawCircle({ draw.x + draw.w * 0.5f, draw.y + draw.h * 0.5f }, std::min(draw.w, draw.h) * 0.5f, w);
            else          r->DrawRectRounded(draw, (cornerRadius >= 0.f) ? cornerRadius : (th ? th->CornerRadius() : 0.f), w);
        }
    }

    UINode::Render(ctx);
}

} // namespace Zhenzhu
