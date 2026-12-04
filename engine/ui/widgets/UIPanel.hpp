#pragma once
#include "ui/core/UINode.hpp"
#include "ui/style/TextureFill.hpp"
#include <string>

namespace Zhenzhu {

// Background container. Blocks input by default: a touch on a panel is not passed to the game
// (set blocksInput = false for decorative panels). Arrange children with useLayout + layout.
class UIPanel : public UINode {
public:
    UIPanel();
    void Render(const UIContext& ctx) override;

    Color4      backgroundColor   = {0, 0, 0, 0};   // a == 0 → theme Surface
    bool        drawBackground    = true;
    std::string backgroundTexture;                  // asset id, drawn as `fill` says
    TextureFill fill              = { TextureFill::Mode::NineSlice, Edges(32.f) };
    float       cornerRadius      = -1.f;           // < 0 → theme
    bool        drawBorder        = false;
    Color4      borderColor       = {255, 255, 255, 80};
    float       borderThick       = 1.f;
};

} // namespace Zhenzhu
