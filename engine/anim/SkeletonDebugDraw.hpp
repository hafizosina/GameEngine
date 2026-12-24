#pragma once
#include "anim/SkeletonRenderSystem.hpp"
#include "renderer/Renderer2D.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <vector>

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
inline constexpr float  kMeshLine    = 1.f;
inline constexpr float  kVertexSize  = 1.6f;
inline constexpr unsigned char kMeshAlpha = 150;

// One colour per mesh bone; a vertex shows its bones' colours blended by weight.
inline Color4 WeightColor(const MeshData& mesh, size_t vertex) {
    static constexpr Color4 kBones[] = { { 255, 80, 80, 255 }, { 80, 150, 255, 255 }, { 90, 230, 120, 255 },
                                         { 255, 200, 60, 255 }, { 220, 110, 255, 255 }, { 80, 230, 230, 255 } };
    float r = 0.f, g = 0.f, b = 0.f;
    for (uint32_t k = mesh.influenceStart[vertex]; k < mesh.influenceStart[vertex + 1]; ++k) {
        const Color4 c = kBones[mesh.influences[k].bone % std::size(kBones)];
        const float  w = mesh.influences[k].weight;
        r += (float)c.r * w; g += (float)c.g * w; b += (float)c.b * w;
    }
    return { (unsigned char)std::min(r, 255.f), (unsigned char)std::min(g, 255.f),
             (unsigned char)std::min(b, 255.f), 255 };
}

// Wireframe and weights of every mesh the skeleton draws now (debug only: it allocates).
inline void DrawMeshes(Renderer2D& r, const Skeleton2D& sk, const Affine2& root, float unit = 1.f) {
    if (!sk.data) return;
    std::vector<Vec2> p;
    for (uint16_t slot : sk.pose.drawOrder) {
        const int att = Skeletons::SlotAttachment(sk, slot);
        if (att < 0 || sk.data->attachments[(size_t)att].mesh < 0) continue;
        const MeshData& mesh = sk.data->meshes[(size_t)sk.data->attachments[(size_t)att].mesh];
        p.resize(mesh.vertices.size());
        Skeletons::SkinMesh(mesh, sk.pose, root, [&](size_t i, Vec2 q) { p[i] = q; });
        for (size_t t = 0; t + 2 < mesh.triangles.size(); t += 3)
            for (int e = 0; e < 3; ++e) {
                const uint16_t a = mesh.triangles[t + (size_t)e], b = mesh.triangles[t + (size_t)(e + 1) % 3];
                Color4 c = WeightColor(mesh, a);
                c.a = kMeshAlpha;
                r.DrawLine(p[a], p[b], kMeshLine * unit, c);
            }
        for (size_t i = 0; i < p.size(); ++i) r.DrawCircle(p[i], kVertexSize * unit, WeightColor(mesh, i));
    }
}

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
        DrawMeshes(r, sk, root);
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
