#include "ui/style/TextureFill.hpp"
#include "renderer/Renderer2D.hpp"
#include "resources/ResourceManager.hpp"
#include "utils/Logger.hpp"
#include <algorithm>

namespace Zhenzhu {

namespace {
    struct ModeInfo { TextureFill::Mode mode; const char* name; };
    constexpr ModeInfo kModes[] = {
        { TextureFill::Mode::Stretch,        "stretch" },
        { TextureFill::Mode::NineSlice,      "nine_slice" },
        { TextureFill::Mode::NineSliceTiled, "nine_slice_tiled" },
        { TextureFill::Mode::ThreeSliceH,    "three_slice_h" },
        { TextureFill::Mode::ThreeSliceV,    "three_slice_v" },
        { TextureFill::Mode::Tile,           "tile" },
        { TextureFill::Mode::Contain,        "contain" },
        { TextureFill::Mode::Cover,          "cover" },
        { TextureFill::Mode::Center,         "center" },
    };
}

const char* TextureFill::ModeName(Mode m) {
    for (const auto& i : kModes) if (i.mode == m) return i.name;
    return "?";
}

TextureFill::Mode TextureFill::ParseMode(const std::string& s, Mode fallback) {
    if (s.empty()) return fallback;
    for (const auto& i : kModes) if (s == i.name) return i.mode;
    LOG_WARN("TextureFill: unknown mode '" + s + "'");
    return fallback;
}

bool TextureFill::Draw(Renderer2D& r, ResourceManager& rm, const std::string& textureId, Rect dest) const {
    if (textureId.empty() || dest.w <= 0.f || dest.h <= 0.f) return false;
    TextureHandle tex  = rm.LoadTexture(textureId);
    TextureInfo   info = rm.GetTextureInfo(tex);
    if (info.width <= 0 || info.height <= 0) return false;

    const float tw = (float)info.width, th = (float)info.height;
    const Rect  full = { 0.f, 0.f, tw, th };
    const Edges& b = border;

    switch (mode) {
        case Mode::Stretch:
            r.DrawTexture(tex, dest, tint);
            break;
        case Mode::NineSlice:
        case Mode::NineSliceTiled:
            r.DrawNineSlice(tex, b.left, b.top, b.right, b.bottom, dest, scale, tint, fillCenter,
                            mode == Mode::NineSliceTiled);
            break;
        // Caps scale with the bar's thickness, so a pill stays round at any height.
        case Mode::ThreeSliceH:
            r.DrawNineSlice(tex, b.left, 0.f, b.right, 0.f, dest, dest.h / th, tint, fillCenter);
            break;
        case Mode::ThreeSliceV:
            r.DrawNineSlice(tex, 0.f, b.top, 0.f, b.bottom, dest, dest.w / tw, tint, fillCenter);
            break;
        case Mode::Tile:
            r.DrawTextureTiled(tex, full, dest, tw * scale, th * scale, tint);
            break;
        case Mode::Contain: {
            float k = std::min(dest.w / tw, dest.h / th);
            float w = tw * k, h = th * k;
            r.DrawTexture(tex, { dest.x + (dest.w - w) * align.x, dest.y + (dest.h - h) * align.y, w, h }, tint);
            break;
        }
        case Mode::Cover: {
            // Crop the source to the box's aspect ratio instead of drawing outside the box.
            float k  = std::max(dest.w / tw, dest.h / th);
            float sw = dest.w / k, sh = dest.h / k;
            Rect  src = { (tw - sw) * align.x, (th - sh) * align.y, sw, sh };
            r.DrawTextureRegion(tex, src, dest, tint);
            break;
        }
        case Mode::Center: {
            float w = tw * scale, h = th * scale;
            float x = dest.x + (dest.w - w) * align.x, y = dest.y + (dest.h - h) * align.y;
            // Crop whatever falls outside the box.
            float x0 = std::max(x, dest.x), y0 = std::max(y, dest.y);
            float x1 = std::min(x + w, dest.x + dest.w), y1 = std::min(y + h, dest.y + dest.h);
            if (x1 <= x0 || y1 <= y0) break;
            Rect src = { (x0 - x) / scale, (y0 - y) / scale, (x1 - x0) / scale, (y1 - y0) / scale };
            r.DrawTextureRegion(tex, src, { x0, y0, x1 - x0, y1 - y0 }, tint);
            break;
        }
    }
    return true;
}

} // namespace Zhenzhu
