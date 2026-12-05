#pragma once
#include <cmath>
#include <cstdint>

namespace Zhenzhu {

// How a key's value moves to the next key's value.
//   Linear  — straight line.
//   Stepped — holds the key's value until the next key (no interpolation).
//   Bezier  — cubic bezier easing in normalised space, like CSS cubic-bezier(cx1, cy1, cx2, cy2):
//             x = fraction of the time between the keys (0..1), y = fraction of the value change.
//             cx1 / cx2 are clamped to 0..1 at load so x is monotonic; cy may overshoot (anticipation).
struct AnimCurve {
    enum class Type : uint8_t { Linear, Stepped, Bezier };
    Type  type = Type::Linear;
    float cx1 = 0.f, cy1 = 0.f, cx2 = 1.f, cy2 = 1.f;

    static AnimCurve Linear()  { return {}; }
    static AnimCurve Stepped() { AnimCurve c; c.type = Type::Stepped; return c; }
    static AnimCurve Bezier(float x1, float y1, float x2, float y2) {
        AnimCurve c;
        c.type = Type::Bezier;
        c.cx1 = x1; c.cy1 = y1; c.cx2 = x2; c.cy2 = y2;
        return c;
    }
};

namespace AnimCurves {

inline float BezierAxis(float s, float p1, float p2) {   // one axis, endpoints 0 and 1
    const float u = 1.f - s;
    return 3.f * u * u * s * p1 + 3.f * u * s * s * p2 + s * s * s;
}
inline float BezierAxisSlope(float s, float p1, float p2) {
    const float u = 1.f - s;
    return 3.f * u * u * p1 + 6.f * u * s * (p2 - p1) + 3.f * s * s * (1.f - p2);
}

// Eased fraction for `t` (0..1, fraction of the time between two keys). No allocation.
inline float Apply(const AnimCurve& c, float t) {
    if (t <= 0.f) return 0.f;
    if (c.type == AnimCurve::Type::Stepped) return t >= 1.f ? 1.f : 0.f;
    if (t >= 1.f) return 1.f;
    if (c.type == AnimCurve::Type::Linear) return t;

    // Bezier: solve x(s) = t for s (Newton, bisection fallback), then y(s).
    float s = t;
    for (int i = 0; i < 8; ++i) {
        const float err = BezierAxis(s, c.cx1, c.cx2) - t;
        if (std::fabs(err) < 1e-6f) return BezierAxis(s, c.cy1, c.cy2);
        const float slope = BezierAxisSlope(s, c.cx1, c.cx2);
        if (std::fabs(slope) < 1e-6f) break;
        s -= err / slope;
        if (s < 0.f || s > 1.f) break;
    }
    float lo = 0.f, hi = 1.f;
    s = t;
    for (int i = 0; i < 32; ++i) {
        const float x = BezierAxis(s, c.cx1, c.cx2);
        if (std::fabs(x - t) < 1e-6f) break;
        if (x < t) lo = s; else hi = s;
        s = 0.5f * (lo + hi);
    }
    return BezierAxis(s, c.cy1, c.cy2);
}

} // namespace AnimCurves

} // namespace Zhenzhu
