#pragma once
#include "ui/core/UINode.hpp"
#include "ui/style/TextureFill.hpp"
#include <string>

namespace Zhenzhu {

// Texture by asset id. `fill.mode` picks how it covers the box: stretch (default), contain,
// cover, center, tile, nine_slice, … (see TextureFill). `tint` multiplies the colour.
class UIImage : public UINode {
public:
    explicit UIImage(const std::string& assetId = "");
    void Render(const UIContext& ctx) override;

    std::string assetId;
    Color4      tint = {255, 255, 255, 255};
    TextureFill fill = { TextureFill::Mode::Stretch };
};

} // namespace Zhenzhu
