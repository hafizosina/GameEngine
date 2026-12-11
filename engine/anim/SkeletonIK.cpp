// IK constraints (one-bone aim, two-bone with stretch). Called from Skeletons::UpdateWorld after
// the plain world pass; see IkConstraintData for the behaviour and docs/guide/animation.md.
//
// The solve happens in the space A's rotation lives in — "P space": M = world(A) · local(A)⁻¹,
// which is exactly A's parent world for `normal` inheritance (and the right basis for
// onlyTranslation / noRotation). Point coincidence survives any affine map, so a tip placed on the
// target in P space is on it in skeleton space too — also under a mirrored or non-uniformly
// scaled parent.
#include "anim/Skeleton.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {
namespace Skeletons {

namespace {

constexpr float kPi       = 3.14159265358979f;
constexpr float kRadToDeg = 180.f / kPi;
constexpr float kDegToRad = kPi / 180.f;
constexpr float kTiny     = 1e-5f;
constexpr int   kBisectIterations = 40;

inline float Length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline float AngleDeg(Vec2 v) { return std::atan2(v.y, v.x) * kRadToDeg; }
inline Vec2  Dir(float deg) { return { std::cos(deg * kDegToRad), std::sin(deg * kDegToRad) }; }

// Shortest signed difference, -180..180.
inline float WrapDeg(float d) { return d - 360.f * std::round(d / 360.f); }

inline bool NearRel(float a, float b, float scale) { return std::fabs(a - b) <= 1e-4f * scale; }

// Linear part of the bone's local matrix with rotation 0: rotation θ then gives R(θ)·K.
Affine2 BasisWithoutRotation(const BoneTransform& t) {
    BoneTransform k = t;
    k.rotation = 0.f;
    k.x = k.y = 0.f;
    return LocalMatrix(k);
}

// K = rotation (or reflection) × uniform scale: lengths scale by sqrt|det| in every direction.
bool IsSimilarity(const Affine2& K) {
    const float scale = std::fabs(K.a) + std::fabs(K.b) + std::fabs(K.c) + std::fabs(K.d);
    return (NearRel(K.a, K.d, scale) && NearRel(K.b, -K.c, scale))
        || (NearRel(K.a, -K.d, scale) && NearRel(K.b, K.c, scale));
}

bool ApplyOneBone(const SkeletonData& data, const IkConstraintData& ik, int a, Vec2 tp, float mix,
                  SkeletonPose& pose) {
    BoneTransform& A = pose.applied[(size_t)a];
    const Affine2 K  = BasisWithoutRotation(A);
    const Vec2    o  = { A.x, A.y };
    const Vec2    dv = { tp.x - o.x, tp.y - o.y };
    const float   d  = Length(dv);
    const Vec2    ax = { K.a, K.c };   // A's X axis (with scale) at rotation 0

    float rot = A.rotation, sx = A.scaleX, sy = A.scaleY;
    if (d > kTiny && Length(ax) > kTiny) rot = AngleDeg(dv) - AngleDeg(ax);
    const float len = data.bones[(size_t)a].length * Length(ax);
    if (len > kTiny && d > kTiny && ((ik.stretch && d > len) || (ik.compress && d < len))) {
        float s = d / len;
        if (ik.maxStretch > 0.f && s > ik.maxStretch) s = ik.maxStretch;
        sx *= s;
        if (ik.uniform) sy *= s;
    }
    A.rotation += WrapDeg(rot - A.rotation) * mix;
    A.scaleX   += (sx - A.scaleX) * mix;
    A.scaleY   += (sy - A.scaleY) * mix;
    return true;
}

bool ApplyTwoBone(const SkeletonData& data, const IkConstraintData& ik, int a, int b, Vec2 tp,
                  float mix, bool bendPositive, SkeletonPose& pose) {
    BoneTransform& A = pose.applied[(size_t)a];
    BoneTransform& B = pose.applied[(size_t)b];
    const Affine2 K  = BasisWithoutRotation(A);
    const Vec2    o  = { A.x, A.y };
    const Vec2    dv = { tp.x - o.x, tp.y - o.y };
    const float   d  = Length(dv);

    // In A's space B's tip is q(φ) = b0 + l2·dir(φ), φ = direction of B's X axis.
    const Vec2 b0 = { B.x, B.y };
    float l2   = data.bones[(size_t)b].length * B.scaleX;
    float flip = 0.f;                                   // a negative scaleX points the bone back
    if (l2 < 0.f) { l2 = -l2; flip = 180.f; }
    const float l1    = Length(b0);
    const float phiB  = B.rotation + B.shearX + flip;   // current φ
    const float beta0 = l1 > kTiny ? AngleDeg(b0) : phiB;
    const float bend  = bendPositive ? 1.f : -1.f;
    auto q = [&](float phi) { const Vec2 u = Dir(phi); return Vec2{ b0.x + l2 * u.x, b0.y + l2 * u.y }; };
    auto reachAt = [&](const Affine2& k, float phi) { return Length(k.ApplyVector(q(phi))); };

    float phi       = phiB;
    bool  outOfReach = false;
    if (l1 > kTiny && l2 > kTiny) {
        if (IsSimilarity(K)) {
            const float s = std::sqrt(std::fabs(K.Determinant()));
            const float r = d / s;   // distance in A units
            const float c = (r * r - l1 * l1 - l2 * l2) / (2.f * l1 * l2);
            if (c >= 1.f)       { phi = beta0; outOfReach = c > 1.f; }
            else if (c <= -1.f) { phi = beta0 + 180.f * bend; }
            else                { phi = beta0 + bend * std::acos(c) * kRadToDeg; }
        } else {
            // Non-uniform own scale / shear on A: reach is not a circle; bisect the bend side
            // (reach shrinks from straight to folded for any reasonable scale).
            const float g0 = reachAt(K, beta0) - d;
            const float g1 = reachAt(K, beta0 + 180.f * bend) - d;
            if (g0 <= 0.f)      { phi = beta0; outOfReach = g0 < 0.f; }
            else if (g1 >= 0.f) { phi = beta0 + 180.f * bend; }
            else {
                float lo = 0.f, hi = 180.f;   // degrees of fold
                for (int i = 0; i < kBisectIterations; ++i) {
                    const float mid = 0.5f * (lo + hi);
                    if (reachAt(K, beta0 + bend * mid) - d > 0.f) lo = mid; else hi = mid;
                }
                phi = beta0 + bend * 0.5f * (lo + hi);
            }
        }
    }

    // Stretch: lengthen the straight chain by scaling A along X (B and its children inherit it).
    // |a·X + Y| = d with X / Y = the straight tip's components along A's scaled X / Y axes.
    Affine2 Ks = K;
    float sxA = A.scaleX, syA = A.scaleY;
    if (outOfReach && ik.stretch) {
        const Vec2  qs = q(beta0);
        const Vec2  X  = { qs.x * K.a, qs.x * K.c }, Y = { qs.y * K.b, qs.y * K.d };
        float s = 1.f;
        if (ik.uniform) {
            const float v = reachAt(K, beta0);
            if (v > kTiny) s = d / v;
        } else {
            const float qa = X.x * X.x + X.y * X.y;
            const float qb = 2.f * (X.x * Y.x + X.y * Y.y);
            const float qc = Y.x * Y.x + Y.y * Y.y - d * d;
            const float disc = qb * qb - 4.f * qa * qc;
            if (qa > kTiny && disc >= 0.f) s = (-qb + std::sqrt(disc)) / (2.f * qa);
        }
        if (ik.maxStretch > 0.f && s > ik.maxStretch) s = ik.maxStretch;
        if (s > 1.f) {
            Ks.a *= s; Ks.c *= s; sxA *= s;
            if (ik.uniform) { Ks.b *= s; Ks.d *= s; syA *= s; }
        }
    }

    // A turns the tip vector (P frame, before A's rotation) onto the target direction.
    const Vec2 v    = Ks.ApplyVector(q(phi));
    float      rotA = A.rotation;
    if (d > kTiny && Length(v) > kTiny) rotA = AngleDeg(dv) - AngleDeg(v);
    const float rotB = phi - B.shearX - flip;

    A.rotation += WrapDeg(rotA - A.rotation) * mix;
    A.scaleX   += (sxA - A.scaleX) * mix;
    A.scaleY   += (syA - A.scaleY) * mix;
    B.rotation += WrapDeg(rotB - B.rotation) * mix;
    return true;
}

} // namespace

bool ApplyIk(const SkeletonData& data, const IkConstraintData& ik, Vec2 target, float mix,
             bool bendPositive, SkeletonPose& pose) {
    const int n = (int)std::min(pose.applied.size(), pose.world.size());
    const int a = ik.bones[0], b = ik.bones[1];
    if (mix <= 0.f || a < 0 || a >= n || (ik.IsTwoBone() && b >= n)) return false;
    mix = std::min(mix, 1.f);

    // P space (see the top of the file).
    const Affine2 La = LocalMatrix(pose.applied[(size_t)a]);
    if (std::fabs(La.Determinant()) < 1e-10f) return false;
    const Affine2 M = pose.world[(size_t)a] * La.Inverse();
    if (std::fabs(M.Determinant()) < 1e-10f) return false;
    const Vec2 tp = M.Inverse().Apply(target);

    return ik.IsTwoBone() ? ApplyTwoBone(data, ik, a, b, tp, mix, bendPositive, pose)
                          : ApplyOneBone(data, ik, a, tp, mix, pose);
}

} // namespace Skeletons
} // namespace Zhenzhu
