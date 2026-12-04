#pragma once
#include "ui/core/UINode.hpp"
#include "ui/style/TextureFill.hpp"
#include <string>

namespace Zhenzhu {

// A bar showing 0..1 (health, XP, loading). The fill eases toward `value`. With `trail`, a light
// bar stays where the value was and catches up after `trailDelay`: the "damage taken" look.
// Colours from the theme, or textures (drawn with `fill`, e.g. three_slice_h; the fill texture
// is cut at the value, so its caps keep their shape).
class UIProgressBar : public UINode {
public:
    UIProgressBar();

    float value     = 1.f;         // target, 0..1
    bool  vertical  = false;       // fills bottom → top
    bool  trail     = false;
    float trailDelay = 0.45f;
    float speed     = 10.f;        // easing rate of the fill (higher = faster)
    float maxValue  = 100.f;       // for the "{value}" text
    std::string text;              // "" none; "{percent}", "{value}/{max}" or any text with them
    int   fontSize  = 0;           // 0 = theme small

    Color4 trackColor = { 0, 0, 0, 0 };      // a == 0 → dark default
    Color4 fillColor  = { 0, 0, 0, 0 };      // a == 0 → theme Success
    Color4 trailColor = { 255, 236, 190, 220 };
    std::string trackTexture, fillTexture;   // asset ids (optional)
    TextureFill texFill = { TextureFill::Mode::ThreeSliceH, Edges(16.f, 0.f) };
    float cornerRadius = -1.f;               // < 0 → half the thickness

    void  SetValue(float v, bool instant = false);
    float Shown() const { return m_Shown; }  // the animated value being drawn

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;

private:
    float m_Shown = 1.f, m_Trail = 1.f, m_TrailWait = 0.f;
    bool  m_Init  = false, m_Snap = false;
    Rect  Part(float from, float to) const;
};

} // namespace Zhenzhu
