#pragma once
#include "ui/layout/FlexLayout.hpp"   // Edges
#include "utils/Math2D.hpp"
#include <string>

namespace Zhenzhu {

class Renderer2D;
class ResourceManager;

// How a texture covers a box. Used by UIPanel backgrounds, UIButton skins and UIImage.
//
//   Stretch         whole texture stretched to the box (aspect ratio not kept)
//   NineSlice       corners fixed, edges stretch along their length, centre fills
//   NineSliceTiled  like NineSlice, but edges and centre repeat (patterned frames)
//   ThreeSliceH     left/right caps keep their shape (scaled to the box height), middle
//                   stretches (pills, progress bars); `scale` is not used
//   ThreeSliceV     same turned: top/bottom caps scaled to the box width
//   Tile            whole texture repeated at its size × scale
//   Contain         fits inside, aspect kept, empty space around it (aligned by `align`)
//   Cover           fills the box, aspect kept, overflow cropped (around `align`)
//   Center          native size × scale, placed by `align`, cropped if larger than the box
//
//   border  slice lines in TEXTURE pixels per side ({l, t, r, b}; one number = all sides)
//   scale   drawn size of one texture pixel in UI units for the slice borders, tiles and
//           Center. 1 = one texture px per UI unit; 0.5 for art authored at 2×.
//   A box smaller than its borders shrinks the borders proportionally (no overlap).
struct TextureFill {
    enum class Mode { Stretch, NineSlice, NineSliceTiled, ThreeSliceH, ThreeSliceV,
                      Tile, Contain, Cover, Center };

    Mode   mode       = Mode::NineSlice;
    Edges  border     = Edges(16.f);
    float  scale      = 1.f;
    bool   fillCenter = true;                    // slice modes: draw the middle part
    Vec2   align      = { 0.5f, 0.5f };          // Contain / Cover / Center: 0 = left/top
    Color4 tint       = { 255, 255, 255, 255 };

    // Draws asset `textureId` into `dest`. False if there is nothing to draw.
    bool Draw(Renderer2D& r, ResourceManager& rm, const std::string& textureId, Rect dest) const;

    static const char* ModeName(Mode m);
    static Mode        ParseMode(const std::string& s, Mode fallback);   // "nine_slice", "tile", …
};

} // namespace Zhenzhu
