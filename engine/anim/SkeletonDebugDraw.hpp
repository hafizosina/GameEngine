#pragma once
#include "anim/SkeletonRenderSystem.hpp"
#include "renderer/Renderer2D.hpp"
#include <algorithm>
#include <cstdio>

namespace Zhenzhu {

// Bone overlay: each bone as a line from its origin along its X axis (length × scaleX, so a
// stretch shows) plus a joint dot; the root joint is larger. Renderer2D calls only.
//   F4 (Application, debug builds): DrawAll over the top scene's registry.
//   Rig Lab: DrawSkeleton for its own skeleton, inside its view transform.
namespace SkeletonDebugDraw {

inline constexpr Color4 kBoneColor  = { 255, 210, 60, 230 };
inline constexpr Color4 kJointColor = { 255, 90, 60, 255 };
inline constexpr Color4 kTextColor  = { 255, 255, 255, 230 };
inline constexpr float  kLineWidth  = 2.f;
inline constexpr float  kJointSize  = 3.f;

// `unit` = how big one pixel of line / joint is in the current space (1 in game space).
inline void DrawSkeleton(Renderer2D& r, const Skeleton2D& sk, const Affine2& root, float unit = 1.f) {
    if (!sk.data) return;
    const SkeletonData& d = *sk.data;
    const size_t n = std::min(d.bones.size(), sk.pose.world.size());
    for (size_t i = 0; i < n; ++i) {
        const Affine2 w = root * sk.pose.world[i];
        const Vec2 a = w.Apply({ 0.f, 0.f });
        if (d.bones[i].length > 0.f)
            r.DrawLine(a, w.Apply({ d.bones[i].length, 0.f }), kLineWidth * unit, kBoneColor);
        r.DrawCircle(a, (d.bones[i].parent < 0 ? 2.f : 1.f) * kJointSize * unit, kJointColor);
    }
}

// Every Transform2D + Skeleton2D, with the playing animation and its time under the root.
inline void DrawAll(Renderer2D& r, Registry& reg, float alpha = 1.f) {
    for (auto [e, t, sk] : reg.View<Transform2D, Skeleton2D>().each()) {
        if (!sk.data) continue;
        const Affine2 root = Skeletons::RootMatrix(t, reg.Raw().try_get<Interpolation>(e), alpha);
        DrawSkeleton(r, sk, root);
        if (const auto* tracks = reg.Raw().try_get<AnimTracks>(e)) {
            const AnimTrack& tr = tracks->track[0];
            if (tr.animation >= 0 && tr.animation < (int)sk.data->animations.size()) {
                char buf[96];
                std::snprintf(buf, sizeof buf, "%s %.2fs",
                              sk.data->animations[(size_t)tr.animation].name.c_str(), (double)tr.time);
                r.DrawTextSimple(buf, { root.x + 6.f, root.y + 4.f }, 10, kTextColor);
            }
        }
    }
}

} // namespace SkeletonDebugDraw

} // namespace Zhenzhu
