#pragma once
#include "anim/SkeletonRenderSystem.hpp"
#include "renderer/Renderer2D.hpp"
#include <algorithm>
#include <cmath>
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
inline constexpr Color4 kSocketColor = { 90, 230, 140, 255 };
inline constexpr float  kSocketSize  = 4.f;
inline constexpr float  kSocketTick  = 12.f;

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
    // Sockets: a ring and a short tick along the socket's X axis (its rotation).
    for (size_t s = 0; s < d.sockets.size(); ++s) {
        const Skeletons::SocketPose p = Skeletons::SocketWorld(sk, (int)s, root);
        if (!p.valid) continue;
        const Affine2& m = p.matrix;
        const float len = std::sqrt(m.a * m.a + m.c * m.c);
        const Vec2 dir = len > 1e-6f ? Vec2{ m.a / len, m.c / len } : Vec2{ 1.f, 0.f };
        const float tick = kSocketTick * unit;
        r.DrawCircleLines(p.position, kSocketSize * unit, kLineWidth * unit, kSocketColor);
        r.DrawLine(p.position, { p.position.x + dir.x * tick, p.position.y + dir.y * tick },
                   kLineWidth * unit, kSocketColor);
    }
}

// Every Transform2D + Skeleton2D, with every active track under the root: its index,
// animation, time and, during a crossfade, how far the mix is.
inline void DrawAll(Renderer2D& r, Registry& reg, float alpha = 1.f) {
    for (auto [e, t, sk] : reg.View<Transform2D, Skeleton2D>().each()) {
        if (!sk.data) continue;
        const Affine2 root = Skeletons::RootMatrix(t, reg.Raw().try_get<Interpolation>(e), alpha);
        DrawSkeleton(r, sk, root);
        if (const auto* tracks = reg.Raw().try_get<AnimTracks>(e)) {
            float y = root.y + 4.f;
            for (int i = 0; i < kMaxAnimTracks; ++i) {
                const AnimTrack& tr = tracks->track[i];
                const bool playing = tr.animation >= 0 && tr.animation < (int)sk.data->animations.size();
                if (!playing && !tr.IsMixing()) continue;
                char buf[96];
                int  n = std::snprintf(buf, sizeof buf, "%d %s %.2fs", i,
                                       playing ? sk.data->animations[(size_t)tr.animation].name.c_str() : "-",
                                       playing ? (double)tr.time : 0.0);
                if (tr.IsMixing() && n > 0 && n < (int)sizeof buf)
                    std::snprintf(buf + n, sizeof buf - (size_t)n, " mix %d%%", (int)(tr.MixProgress() * 100.f));
                r.DrawTextSimple(buf, { root.x + 6.f, y }, 10, kTextColor);
                y += 11.f;
            }
        }
    }
}

} // namespace SkeletonDebugDraw

} // namespace Zhenzhu
