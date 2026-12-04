#pragma once
#include "text/Localization.hpp"
#include "text/RichText.hpp"
#include "ui/core/UINode.hpp"
#include <string>
#include <vector>

namespace Zhenzhu {

// Text. By default it sizes itself to its text (autoSize), so it can sit in a flex container
// without a hand-set size. With `wrap`, lines break at the node's width.
//
// Translations: SetTextKey("menu.play") (JSON "textKey") — the text follows the current
// language and updates when it changes.
// Shrink to fit: fit = Fit::Shrink makes the font smaller (down to minFontSize) until the text
// fits the node's rect; give the node a size or anchors, it does not auto-size then.
// Rich text: rich = true enables [color=…] [size=…] [img=…] markup (see text/RichText.hpp).
class UILabel : public UINode {
public:
    enum class Fit { None, Shrink };

    explicit UILabel(const std::string& text = "");
    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    Vec2 PreferredSize(const UIContext& ctx) const override;

    void SetTextKey(const std::string& key, TrParams params = {});

    std::string text;
    std::string textKey;                 // non-empty: text = Tr(textKey, textParams)
    TrParams    textParams;
    int         fontSize = 0;            // 0 = theme normal
    Color4      color    = {0, 0, 0, 0}; // a == 0 → theme textPrimary
    float       spacing  = 1.f;
    float       alignX   = 0.f;          // 0 left, 0.5 centre, 1 right (inside the node rect)
    float       alignY   = 0.f;          // 0 top,  0.5 centre, 1 bottom
    bool        autoSize = true;         // preferred size = text size
    bool        wrap     = false;        // break lines at the node width
    float       lineGap  = 0.25f;        // extra line spacing, fraction of font size
    Fit         fit      = Fit::None;
    int         minFontSize = 12;
    bool        rich     = false;

    float ShownFontSize() const { return m_Shown; }   // after shrink-to-fit (last frame)

private:
    float FontSize(const UIContext& ctx) const;
    std::vector<std::string> Lines(const UIContext& ctx, float maxWidth, float size) const;
    Vec2  Measure(const UIContext& ctx, float size, float maxWidth) const;   // text block size
    float FitSize(const UIContext& ctx) const;
    const RichLayout& Rich(const UIContext& ctx, float size, float maxWidth) const;
    void  RefreshText();

    int   m_TrVersion = 0;
    mutable float m_Shown = 0.f;

    struct FitCache  { std::string text; float w = -1.f, h = -1.f, base = -1.f, result = 0.f; };
    struct RichCache { std::string text; float w = -1.f, size = -1.f, align = -1.f; RichLayout layout; };
    mutable FitCache  m_FitCache;
    mutable RichCache m_RichCache;
};

} // namespace Zhenzhu
