#include "ui/widgets/UIPanel.hpp"
#include "ui/style/UITheme.hpp"
#include "renderer/Renderer2D.hpp"
#include "resources/ResourceManager.hpp"

namespace Zhenzhu {

UIPanel::UIPanel() {
    name        = "Panel";
    blocksInput = true;
}

void UIPanel::Render(const UIContext& ctx) {
    if (!visible) return;
    float radius = (cornerRadius >= 0.f) ? cornerRadius : (ctx.theme ? ctx.theme->CornerRadius() : 0.f);

    if (drawBackground) {
        bool textured = ctx.resources && !backgroundTexture.empty()
                     && fill.Draw(*ctx.renderer, *ctx.resources, backgroundTexture, m_ScreenRect);
        if (!textured) {
            Color4 bg = (backgroundColor.a > 0) ? backgroundColor
                                                : (ctx.theme ? ctx.theme->Surface() : Color4{45, 45, 52, 255});
            ctx.renderer->DrawRectRounded(m_ScreenRect, radius, bg);
        }
    }
    if (drawBorder)
        ctx.renderer->DrawRectRoundedLines(m_ScreenRect, radius, borderThick, borderColor);

    UINode::Render(ctx);
}

} // namespace Zhenzhu
