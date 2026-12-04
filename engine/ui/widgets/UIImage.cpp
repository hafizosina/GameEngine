#include "ui/widgets/UIImage.hpp"
#include "resources/ResourceManager.hpp"
#include "renderer/Renderer2D.hpp"

namespace Zhenzhu {

UIImage::UIImage(const std::string& id) : assetId(id) {
    name = "Image";
}

void UIImage::Render(const UIContext& ctx) {
    if (!visible) return;
    if (!assetId.empty() && ctx.resources && ctx.renderer) {
        TextureFill f = fill;
        f.tint = tint;
        f.Draw(*ctx.renderer, *ctx.resources, assetId, m_ScreenRect);
    }
    UINode::Render(ctx);
}

} // namespace Zhenzhu
