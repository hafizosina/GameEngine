#include "resources/FontLoader.hpp"
#include "utils/Logger.hpp"
#include "platform/FileSystem.hpp"

#include <vector>

namespace Zhenzhu {

namespace {
    // Characters baked into the font atlas. raylib's default (nullptr) is ASCII 32..126 only,
    // so "é", "€", "→", "•" drew as '?'. Ranges are kept moderate: every glyph is rasterised at
    // the base size (64 px), and the atlas must stay small enough for phones (~2048×1024).
    // Glyphs the font file itself lacks still fall back to '?'. No emoji: they need a
    // colour emoji font, which raylib 5.0 cannot render.
    const std::vector<int>& UICodepoints() {
        static const std::vector<int> cps = [] {
            struct Range { int first, last; };
            const Range ranges[] = {
                { 0x0020, 0x007E },   // ASCII
                { 0x00A0, 0x017F },   // Latin-1 Supplement + Latin Extended-A
                { 0x2010, 0x205E },   // General Punctuation (dashes, quotes, bullet, ellipsis)
                { 0x20A0, 0x20BF },   // Currency symbols
                { 0x2190, 0x21FF },   // Arrows
                { 0x2212, 0x2212 }, { 0x2264, 0x2265 },   // minus, ≤ ≥
                { 0x25A0, 0x25FF },   // Geometric shapes (■ □ ▲ ▼ ◆ ○ ●)
                { 0x2713, 0x2713 }, { 0x2717, 0x2717 },   // ✓ ✗
            };
            std::vector<int> v;
            for (const Range& r : ranges)
                for (int c = r.first; c <= r.last; ++c) v.push_back(c);
            return v;
        }();
        return cps;
    }
}

Font FontLoader::Load(const std::string& path, int fontSize) {
    if (!FileSystem::Exists(path)) {
        LOG_WARN("FontLoader: not found, using default: " + path);
        return GetFontDefault();
    }
    const auto& cps = UICodepoints();
    Font font = LoadFontEx(path.c_str(), fontSize, const_cast<int*>(cps.data()), (int)cps.size());
    // The UI draws text at native resolution, scaled from this atlas — keep it smooth.
    GenTextureMipmaps(&font.texture);
    SetTextureFilter(font.texture, TEXTURE_FILTER_TRILINEAR);
    LOG_DEBUG("FontLoader: loaded " + path + " @" + std::to_string(fontSize) + "px");
    return font;
}

void FontLoader::Unload(Font font) {
    UnloadFont(font);
}

} // namespace Zhenzhu
