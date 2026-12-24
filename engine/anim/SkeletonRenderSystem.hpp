#pragma once
#include "anim/Skeleton.hpp"
#include "anim/Skeleton2D.hpp"
#include "ecs/Registry.hpp"
#include "ecs/components/Interpolation.hpp"
#include "ecs/components/Transform2D.hpp"
#include "renderer/RenderQueue.hpp"

namespace Zhenzhu {

namespace Skeletons {

// Entity root of a skeleton: Transform2D (position / rotation lerped with Interpolation, like
// sprites) as translate · rotate · scale. scale.x = -1 mirrors the whole skeleton.
inline Affine2 RootMatrix(const Transform2D& t, const Interpolation* in, float alpha) {
    Vec2  pos = t.position;
    float rot = t.rotation;
    if (in) {
        pos = Math2D::LerpV(in->prevPos, t.position, alpha);
        rot = Math2D::Lerp(in->prevRotation, t.rotation, alpha);
    }
    return Affine2::FromTRS(pos, rot, t.scale);
}

// Socket helper: a bone's world position (entity root applied).
inline Vec2 BoneWorldPosition(const Skeleton2D& sk, int bone, const Affine2& root) {
    if (bone < 0 || bone >= (int)sk.pose.world.size()) return root.Apply({ 0.f, 0.f });
    const Affine2& w = sk.pose.world[(size_t)bone];
    return root.Apply({ w.x, w.y });
}

// World point → skeleton space of an entity (for SkeletonTargets): the inverse of its root.
// A mirrored root (scale.x = -1) mirrors the point, so IK targets work on both facings.
inline Vec2 WorldToSkeleton(const Affine2& root, Vec2 worldPoint) {
    return root.Inverse().Apply(worldPoint);
}

// A socket of an entity's skeleton in world space: its Transform2D root (lerped with
// Interpolation by `alpha`, like the render) ∘ bone world ∘ socket offset. Uses the pose of the
// last SkeletonWorldSystem run; call after it (FrameAnimation, later phases, or Render).
//   const SocketPose s = Skeletons::SocketWorld(reg, hero, m_MuzzleSocket);
//   spawn.position = s.position;  spawn.rotation = s.rotation;
inline SocketPose SocketWorld(const Registry& reg, Entity e, int socket, float alpha = 1.f) {
    if (!reg.IsValid(e)) return {};
    const auto* sk = reg.Raw().try_get<Skeleton2D>(e);
    const auto* t  = reg.Raw().try_get<Transform2D>(e);
    if (!sk || !t) return {};
    return SocketWorld(*sk, socket, RootMatrix(*t, reg.Raw().try_get<Interpolation>(e), alpha));
}

inline Color4 Modulate(Color4 a, Color4 b) {
    return { (unsigned char)(a.r * b.r / 255), (unsigned char)(a.g * b.g / 255),
             (unsigned char)(a.b * b.b / 255), (unsigned char)(a.a * b.a / 255) };
}

// Submits one skeleton: every slot with an attachment, in pose draw order: a region as a 4-vertex
// mesh, a mesh attachment skinned straight into the queue's arena.
// All parts share (layer, sortY, tiebreak); the slot's draw-order position is the sub-index.
// Returns the number of parts submitted (culled ones excluded).
inline int SubmitSkeleton(const Skeleton2D& sk, const Affine2& root, RenderQueue& queue,
                          float sortY, uint32_t tiebreak) {
    static constexpr uint16_t kQuad[6] = { 0, 1, 2, 2, 3, 0 };
    if (!sk.data || !sk.visible) return 0;
    const SkeletonData& d = *sk.data;
    int submitted = 0;
    for (size_t i = 0; i < sk.pose.drawOrder.size(); ++i) {
        const uint16_t slot = sk.pose.drawOrder[i];
        if (slot >= sk.pose.slots.size()) continue;
        const SlotPose& sp = sk.pose.slots[slot];
        const int att = SlotAttachment(sk, slot);
        if (att < 0) continue;
        const AttachmentData& r = d.attachments[(size_t)att];
        const Color4 tint = Modulate(Modulate(sp.color, r.color), sk.tint);
        if (tint.a == 0) continue;
        if (r.mesh >= 0) {
            const MeshData& mesh = d.meshes[(size_t)r.mesh];
            const uint32_t  n    = (uint32_t)mesh.vertices.size();
            MeshVertex*     out  = queue.BeginMesh(n);
            SkinMesh(mesh, sk.pose, root, [&](size_t k, Vec2 p) { out[k] = { p, mesh.uvs[k] }; });
            if (queue.EndMesh(r.texture, n, mesh.triangles.data(), (uint32_t)mesh.triangles.size(), tint,
                              sk.layer, sortY, tiebreak, (uint32_t)i))
                ++submitted;
            continue;
        }
        const Affine2 m = root * sk.pose.world[d.slots[slot].bone];
        MeshVertex v[4];
        for (int k = 0; k < 4; ++k) v[k] = { m.Apply(r.corners[k]), r.uvs[k] };
        if (queue.SubmitMesh(r.texture, v, 4, kQuad, 6, tint, sk.layer, sortY, tiebreak, (uint32_t)i))
            ++submitted;
    }
    return submitted;
}

} // namespace Skeletons

// Submits every visible Transform2D + Skeleton2D into a RenderQueue. The whole skeleton sorts at
// its entity's (Skeleton2D::layer, interpolated y + sortOffset); slots keep their draw order inside.
class SkeletonRenderSystem {
public:
    // alpha = Timer::GetAlpha() (World::Alpha()), as for RenderSystem2D.
    void Submit(Registry& reg, RenderQueue& queue, float alpha = 1.f) {
        for (auto [e, transform, sk] : reg.View<Transform2D, Skeleton2D>().each()) {
            if (!sk.visible || !sk.data) continue;
            const Interpolation* in = reg.Raw().try_get<Interpolation>(e);
            const Affine2 root = Skeletons::RootMatrix(transform, in, alpha);
            Skeletons::SubmitSkeleton(sk, root, queue, root.y + sk.sortOffset,
                                      (uint32_t)entt::to_integral(e));
        }
    }
};

} // namespace Zhenzhu
