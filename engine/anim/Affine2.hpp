#pragma once
#include "utils/Math2D.hpp"
#include <cmath>

namespace Zhenzhu {

// 2×3 affine matrix (2D). Maps p → (a·x + b·y + x0, c·x + d·y + y0).
//   column (a, c) = the transformed X axis, column (b, d) = the transformed Y axis, (x, y) = origin.
// Engine space: y points down, angles in degrees grow clockwise on screen (raylib convention).
struct Affine2 {
    float a = 1.f, b = 0.f, c = 0.f, d = 1.f;
    float x = 0.f, y = 0.f;

    Vec2 Apply(Vec2 p) const { return { a * p.x + b * p.y + x, c * p.x + d * p.y + y }; }
    Vec2 ApplyVector(Vec2 v) const { return { a * v.x + b * v.y, c * v.x + d * v.y }; }   // no translation
    float Determinant() const { return a * d - b * c; }

    // this ∘ o: apply o first, then this.
    Affine2 operator*(const Affine2& o) const {
        return { a * o.a + b * o.c, a * o.b + b * o.d,
                 c * o.a + d * o.c, c * o.b + d * o.d,
                 a * o.x + b * o.y + x, c * o.x + d * o.y + y };
    }

    // Inverse (maps back: Inverse().Apply(Apply(p)) == p). A singular matrix (|det| < 1e-12)
    // returns identity — callers that care check Determinant() first.
    Affine2 Inverse() const {
        const float det = Determinant();
        if (std::fabs(det) < 1e-12f) return {};
        const float id = 1.f / det;
        const float ia = d * id, ib = -b * id, ic = -c * id, idd = a * id;
        return { ia, ib, ic, idd, -(ia * x + ib * y), -(ic * x + idd * y) };
    }

    // Translate · rotate (degrees) · scale — the transform of an entity root (Transform2D).
    static Affine2 FromTRS(Vec2 pos, float rotationDeg, Vec2 scale) {
        const float r = Math2D::DegreesToRad(rotationDeg);
        const float cs = std::cos(r), sn = std::sin(r);
        return { cs * scale.x, -sn * scale.y, sn * scale.x, cs * scale.y, pos.x, pos.y };
    }
};

} // namespace Zhenzhu
