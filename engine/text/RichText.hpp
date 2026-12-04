#pragma once
#include "utils/Math2D.hpp"
#include <raylib.h>
#include <string>
#include <vector>

namespace Zhenzhu {

class Renderer2D;
class ResourceManager;

// Small markup for labels (UILabel::rich):
//   [color=#ffcc00]gold[/color]  [color=red]…[/color]  (#rgb, #rrggbb, #rrggbbaa or a name)
//   [size=28]big[/size]          [img=tex.coin]  (icon one line high, any texture asset id)
//   [[  → a literal "["
// Tags nest. An unknown or broken tag is drawn as plain text and reported in `warnings`.
struct RichSpan {
    std::string text;
    std::string image;          // non-empty: an icon, text unused
    Color4      color = {};
    bool        hasColor = false;
    float       size = 0.f;     // 0 = label size
    bool        newline = false;
};

std::vector<RichSpan> ParseRichText(const std::string& src, std::vector<std::string>* warnings = nullptr);
bool ParseColorName(const std::string& s, Color4& out);   // "#hex" or a few names

struct RichPiece {
    std::string text;
    std::string image;
    Color4      color;
    float       size;
    Rect        box;            // relative to the layout origin
};

struct RichLayout {
    std::vector<RichPiece> pieces;
    Vec2 size;                  // bounding size
};

// Wraps at maxWidth (0 = only at newlines), aligns lines by alignX (0 left .. 1 right).
RichLayout LayoutRichText(const std::vector<RichSpan>& spans, Font font, const Renderer2D& r,
                          float baseSize, Color4 baseColor, float spacing, float maxWidth,
                          float lineGap, float alignX);

void DrawRichText(const RichLayout& layout, Vec2 origin, Font font, Renderer2D& r,
                  ResourceManager* resources, float spacing);

} // namespace Zhenzhu
