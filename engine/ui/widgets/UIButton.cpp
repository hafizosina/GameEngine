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

// ── Label fitting ────────────────────────────────────────────────────────────

namespace {
constexpr float kLabelPadX = 8.f;    // each side
constexpr float kLabelPadY = 4.f;
constexpr float kMinScale  = 0.5f;   // shrink at most to half the font size
constexpr float kMinFont   = 10.f;

// Best break into two lines: the split whose wider half is narrowest.
bool SplitTwo(const std::string& s, Font font, Renderer2D& r, float sz, std::string& a,
              std::string& b, float& wider) {
    wider = -1.f;
    for (size_t i = s.find(' '); i != std::string::npos; i = s.find(' ', i + 1)) {
        std::string l = s.substr(0, i), rgt = s.substr(i + 1);
        if (l.empty() || rgt.empty()) continue;
        float w = std::max(r.MeasureText(font, l, sz, 1.f).x, r.MeasureText(font, rgt, sz, 1.f).x);
        if (wider < 0.f || w < wider) { wider = w; a = l; b = rgt; }
    }
    return wider >= 0.f;
}

// Cut whole UTF-8 characters off the end until text + "…" fits.
std::string Ellipsize(std::string s, Font font, Renderer2D& r, float sz, float room) {
    static const std::string kDots = "\xE2\x80\xA6";   // …
    while (!s.empty() && r.MeasureText(font, s + kDots, sz, 1.f).x > room) {
        s.pop_back();
        while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
        if (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0xC0) s.pop_back();
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + kDots;
}
} // namespace

const UIButton::LabelFit& UIButton::FitLabel(const UIContext& ctx, float base) {
    const Rect& R = m_ScreenRect;
    LabelFit&   f = m_Fit;
    if (f.label == label && f.w == R.w && f.h == R.h && f.base == base) return f;
    f = { label, R.w, R.h, base, base, { label } };

    Renderer2D& r    = *ctx.renderer;
    Font        font = ctx.theme->GetFont();
    float roomW = R.w - 2.f * kLabelPadX;
    float roomH = R.h - 2.f * kLabelPadY;
    if (roomW <= 0.f || roomH <= 0.f) return f;
    float floorSz = std::min(base, std::max(kMinFont, std::floor(base * kMinScale)));

    for (float sz = base; sz >= floorSz; sz -= 1.f) {
        if (r.MeasureText(font, label, sz, 1.f).x <= roomW) { f.size = sz; f.lines = { label }; return f; }
        std::string a, b;
        float wider;
        if (sz * (2.f + kLineGap) <= roomH && SplitTwo(label, font, r, sz, a, b, wider) && wider <= roomW) {
            f.size = sz; f.lines = { a, b }; return f;
        }
    }
    f.size  = floorSz;
    f.lines = { Ellipsize(label, font, r, floorSz, roomW) };
    return f;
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
        const LabelFit& f = FitLabel(ctx, (float)(fontSize > 0 ? fontSize : th->FontSizeNormal()));
        float  sz = f.size * s;
        Color4 tc = textColor.a ? textColor : th->TextPrimary();
        if (!enabled) tc.a = 120;
        if (f.lines.size() == 1) {
            ctx.renderer->DrawTextAligned(th->GetFont(), f.lines[0], draw, sz, 1.f, tc);
        } else {
            float gap   = sz * kLineGap;
            float total = sz * (float)f.lines.size() + gap * (float)(f.lines.size() - 1);
            float y     = draw.y + (draw.h - total) * 0.5f;
            for (const auto& l : f.lines) {
                ctx.renderer->DrawTextAligned(th->GetFont(), l, { draw.x, y, draw.w, sz }, sz, 1.f, tc);
                y += sz + gap;
            }
        }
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
