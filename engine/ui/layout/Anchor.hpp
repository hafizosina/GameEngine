#pragma once
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// Anchor presets. Each preset is shorthand for an (anchorMin, anchorMax, pivot) triple —
// see UINode::SetAnchors() for the general form.
//
//   Point presets: the node keeps its `size`; `position` offsets it from the anchor point.
//   Fill:          the node stretches over the parent; `position` is an inset on all four
//                  sides (x = left/right, y = top/bottom). Prefer SetStretch() + margin.
enum class Anchor {
    TopLeft,    TopCenter,    TopRight,
    MiddleLeft, Center,       MiddleRight,
    BottomLeft, BottomCenter, BottomRight,
    Fill
};

struct AnchorSpec {
    Vec2 min   = {0.f, 0.f};   // 0..1 of the parent rect
    Vec2 max   = {0.f, 0.f};
    Vec2 pivot = {0.f, 0.f};   // 0..1 of the node itself
};

inline AnchorSpec AnchorPreset(Anchor a) {
    auto point = [](float x, float y) { return AnchorSpec{{x, y}, {x, y}, {x, y}}; };
    switch (a) {
        case Anchor::TopLeft:      return point(0.f,  0.f);
        case Anchor::TopCenter:    return point(0.5f, 0.f);
        case Anchor::TopRight:     return point(1.f,  0.f);
        case Anchor::MiddleLeft:   return point(0.f,  0.5f);
        case Anchor::Center:       return point(0.5f, 0.5f);
        case Anchor::MiddleRight:  return point(1.f,  0.5f);
        case Anchor::BottomLeft:   return point(0.f,  1.f);
        case Anchor::BottomCenter: return point(0.5f, 1.f);
        case Anchor::BottomRight:  return point(1.f,  1.f);
        case Anchor::Fill:         return {{0.f, 0.f}, {1.f, 1.f}, {0.f, 0.f}};
    }
    return {};
}

} // namespace Zhenzhu
