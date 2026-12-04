#include "ui/widgets/UIFloatingText.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/animation/UITween.hpp"
#include "ui/style/UITheme.hpp"
#include <algorithm>

namespace Zhenzhu {

UIFloatingText::UIFloatingText() {
    name           = "FloatingText";
    ignoreSafeArea = true;
    ignoreLayout   = true;
    SetStretch();
}

void UIFloatingText::Spawn(const std::string& text, Vec2 posUI, Color4 color, float fontSize) {
    m_Seed = m_Seed * 1664525u + 1013904223u;                         // tiny LCG: no <random> state
    float r = (float)((m_Seed >> 8) & 0xFFFF) / 65535.f * 2.f - 1.f;  // -1..1
    m_Items.push_back({ text, posUI, color, fontSize, 0.f, r * spread });
    ++spawnedTotal;
}

void UIFloatingText::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    for (auto& it : m_Items) it.t += dt;
    m_Items.erase(std::remove_if(m_Items.begin(), m_Items.end(),
                                 [this](const Item& i) { return i.t >= lifetime; }),
                  m_Items.end());
    UINode::Update(ctx, dt);
}

void UIFloatingText::Render(const UIContext& ctx) {
    if (!visible || !ctx.renderer || !ctx.theme) return;
    Font font = ctx.theme->GetFont();
    for (const auto& it : m_Items) {
        float k     = std::clamp(it.t / lifetime, 0.f, 1.f);
        float up    = ApplyEase(Ease::OutCubic, k) * rise;
        float pop   = 1.f + 0.35f * (1.f - std::min(1.f, it.t / 0.12f));      // quick pop-in
        float alpha = k < 0.6f ? 1.f : 1.f - (k - 0.6f) / 0.4f;               // fade last 40 %
        float sz    = it.size * pop;
        Vec2  p     = { it.pos.x + it.drift * k, it.pos.y - up };
        Rect  box   = { p.x - 300.f, p.y - sz * 0.5f, 600.f, sz };
        Color4 shadow = { 0, 0, 0, (unsigned char)(180.f * alpha) };
        Color4 col    = it.color;
        col.a = (unsigned char)((float)col.a * alpha);
        ctx.renderer->DrawTextAligned(font, it.text, { box.x + 2.f, box.y + 2.f, box.w, box.h }, sz, 1.f, shadow);
        ctx.renderer->DrawTextAligned(font, it.text, box, sz, 1.f, col);
    }
    UINode::Render(ctx);
}

} // namespace Zhenzhu
