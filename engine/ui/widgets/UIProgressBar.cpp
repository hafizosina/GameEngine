#include "ui/widgets/UIProgressBar.hpp"
#include "renderer/Renderer2D.hpp"
#include "resources/ResourceManager.hpp"
#include "ui/style/UITheme.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

UIProgressBar::UIProgressBar() {
    name = "ProgressBar";
    size = { 320.f, 28.f };
}

void UIProgressBar::SetValue(float v, bool instant) {
    value = std::clamp(v, 0.f, 1.f);
    if (instant) m_Snap = true;
}

void UIProgressBar::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    float v = std::clamp(value, 0.f, 1.f);
    if (!m_Init || m_Snap) { m_Shown = m_Trail = v; m_Init = true; m_Snap = false; }

    float before = m_Shown;
    m_Shown += (v - m_Shown) * (1.f - std::exp(-speed * dt));
    if (std::abs(v - m_Shown) < 0.0005f) m_Shown = v;

    if (!trail || m_Shown >= m_Trail) {
        m_Trail = m_Shown;                       // healing: no trail
        m_TrailWait = trailDelay;
    } else {
        if (m_Shown < before - 1e-4f) m_TrailWait = trailDelay;   // hit again: wait again
        m_TrailWait -= dt;
        if (m_TrailWait <= 0.f) {
            m_Trail += (m_Shown - m_Trail) * (1.f - std::exp(-6.f * dt));
            if (m_Trail - m_Shown < 0.001f) m_Trail = m_Shown;
        }
    }
    UINode::Update(ctx, dt);
}

Rect UIProgressBar::Part(float from, float to) const {
    const Rect& b = m_ScreenRect;
    if (vertical) {
        float y0 = b.y + b.h * (1.f - to), y1 = b.y + b.h * (1.f - from);
        return { b.x, y0, b.w, y1 - y0 };
    }
    return { b.x + b.w * from, b.y, b.w * (to - from), b.h };
}

void UIProgressBar::Render(const UIContext& ctx) {
    if (!visible || !ctx.renderer) return;
    Renderer2D*    r  = ctx.renderer;
    const UITheme* th = ctx.theme;
    const Rect&    b  = m_ScreenRect;
    float radius = cornerRadius >= 0.f ? cornerRadius : (vertical ? b.w : b.h) * 0.5f;

    // Draws the whole bar shape (texture or rounded rect) clipped to [from, to]: rounded ends
    // and texture caps keep their shape at any value.
    auto shape = [&](const std::string& tex, Color4 col, float from, float to) {
        if (to <= from) return;
        r->PushClip(Part(from, to));
        bool drawn = false;
        if (!tex.empty() && ctx.resources) {
            TextureFill f = texFill;
            f.tint = col.a ? col : Color4{ 255, 255, 255, 255 };
            drawn = f.Draw(*r, *ctx.resources, tex, b);
        }
        if (!drawn) r->DrawRectRounded(b, radius, col);
        r->PopClip();
    };

    Color4 track = trackColor.a ? trackColor : Color4{ 20, 22, 28, 200 };
    Color4 fill  = fillColor.a ? fillColor : (th ? th->Success() : Color4{ 80, 200, 120, 255 });
    shape(trackTexture, trackTexture.empty() ? track : trackColor, 0.f, 1.f);
    if (trail && m_Trail > m_Shown) shape(fillTexture, trailColor, m_Shown, m_Trail);
    shape(fillTexture, fillTexture.empty() ? fill : fillColor, 0.f, m_Shown);

    if (!text.empty() && th) {
        std::string s = text;
        auto rep = [&s](const std::string& key, const std::string& v) {
            for (size_t p; (p = s.find(key)) != std::string::npos;) s.replace(p, key.size(), v);
        };
        rep("{percent}", std::to_string((int)std::lround(value * 100.f)) + "%");
        rep("{value}",   std::to_string((int)std::lround(value * maxValue)));
        rep("{max}",     std::to_string((int)std::lround(maxValue)));
        float sz = (float)(fontSize > 0 ? fontSize : th->FontSizeSmall());
        r->DrawTextAligned(th->GetFont(), s, b, sz, 1.f, { 255, 255, 255, 235 });
    }
    UINode::Render(ctx);
}

} // namespace Zhenzhu
