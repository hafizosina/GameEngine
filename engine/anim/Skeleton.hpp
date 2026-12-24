#pragma once
#include "anim/Skeleton2D.hpp"

namespace Zhenzhu {

// Skeleton math and track logic. Pure functions over SkeletonData + pose: no raylib, no ECS,
// no allocation except in Init. The systems (SkeletonSystems.hpp) call these per entity.
namespace Skeletons {

// Sizes the pose buffers for `data` (the only allocation), sets the setup pose and computes world
// matrices. data == nullptr clears the component.
void Init(Skeleton2D& skeleton, const SkeletonData* data);

// Starts `animation` (index; -1 empties the track) on track 0 from time 0.
// Cuts: a running crossfade is dropped.
void Play(AnimTracks& tracks, int animation, AnimPlayMode mode = AnimPlayMode::Loop, float speed = 1.f);

// Starts `animation` (-1 = nothing) on `track`, crossfading over `mix` seconds from whatever the
// track shows now; 0 cuts. An empty side of the fade is the pose of the tracks below, so this also
// fades a track in or out. Interrupting a running crossfade fades from the pose shown at that
// moment. `startTime` = seconds into the new animation (clamped to ≥ 0). The track's weight, mask
// and additive flag are left alone.
void PlayMixed(AnimTracks& tracks, int track, int animation, AnimPlayMode mode, float speed,
               float mix, float startTime = 0.f);
inline void Stop(AnimTracks& tracks, int track, float mix = 0.f) {
    PlayMixed(tracks, track, -1, AnimPlayMode::Loop, 1.f, mix);
}

// One frame of every track: advance (events, exactly once), sample, crossfade, and lay the tracks
// over each other bottom to top on the setup pose → pose.local, slots, drawOrder.
//   replace:   pose ← lerp(pose, track, weight × mask weight); bones the animation doesn't key
//              keep what the tracks below gave them
//   additive:  pose ← pose + (animation - setup) × weight × mask (scale multiplies, slot colour
//              multiplies; attachments and draw order are ignored)
// Rotation goes the short way round and keeps its side for the whole mix. Attachments and draw
// order can't blend: a crossfade takes the incoming ones at once, a partial weight from 0.5.
// No allocation.
void UpdateTracks(const SkeletonData& data, SkeletonPose& pose, AnimTracks& tracks, float dt,
                  AnimEvents* events);

// Local pose ← setup pose (bones, slot attachments and colours, draw order).
void SetToSetupPose(const SkeletonData& data, SkeletonPose& pose);

// Writes `anim` sampled at `time` (seconds, 0..duration) over the pose. Timelines replace the
// setup values they key; untouched bones / slots keep what the pose had.
void ApplyAnimation(const SkeletonData& data, const AnimationData& anim, float time, SkeletonPose& pose);
// The same into a side buffer. `delta`: relative to no change (rotation 0, position 0, scale 1)
// instead of the setup pose, for additive tracks.
void ApplyAnimation(const SkeletonData& data, const AnimationData& anim, float time, PoseBuffer& pose,
                    bool delta = false);

// Advances a track by dt (scaled by its speed) and handles the end (loop / once / hold). Every
// event key passed is added to `events` (may be null) exactly once, also across a loop wrap or a
// long frame. Returns false if the track is empty.
bool AdvanceTrack(AnimTrack& track, const SkeletonData& data, float dt, AnimEvents* events,
                  int trackIndex = 0);

// One bone's world matrix from its parent's (nullptr = root: parent is identity), honouring the
// inherit mode. Exposed for tests.
Affine2 BoneWorld(const Affine2* parent, const BoneTransform& local, BoneInherit inherit);

// The world pass, in this order:
//   1. pose.applied ← pose.local, then the procedural layer (`overrides`, may be null)
//   2. pose.world   ← every bone from pose.applied, parent-first (one linear pass)
//   3. each IK constraint in SkeletonData::ik order (runtime `targets` override point / mix /
//      bend; may be null): rewrites the constrained bones in pose.applied, then recomputes the
//      world of every bone from the constraint's first bone on.
// pose.local is never modified, so calling it repeatedly gives the same result. No allocation.
void UpdateWorld(const SkeletonData& data, SkeletonPose& pose,
                 const BoneOverrides* overrides = nullptr, const SkeletonTargets* targets = nullptr);

// Step 1 alone: pose.applied ← pose.local × overrides.
void ApplyOverrides(SkeletonPose& pose, const BoneOverrides* overrides);

// Step 3 for one constraint (world matrices must be current). `target` is in skeleton space,
// `mix` 0..1, `bendPositive` for two-bone. Returns false if nothing was applied (mix 0,
// degenerate bones). Exposed for tests and tools.
bool ApplyIk(const SkeletonData& data, const IkConstraintData& ik, Vec2 target, float mix,
             bool bendPositive, SkeletonPose& pose);

// The local 2×3 matrix of a bone transform (rotation, scale, shear, position).
Affine2 LocalMatrix(const BoneTransform& t);

// ── Meshes ────────────────────────────────────────────────────────────────────────────────────
// Skins a mesh with the current pose (pose.world, pose.deform): put(i, position) for every vertex,
// in order, with `root` applied. Weights are linear blend; the matrices live on the stack.
template<typename Put>
void SkinMesh(const MeshData& mesh, const SkeletonPose& pose, const Affine2& root, Put&& put) {
    Affine2 m[MeshData::kMaxBones];
    for (size_t b = 0; b < mesh.bones.size(); ++b)
        m[b] = root * pose.world[mesh.bones[b].bone] * mesh.bones[b].bind;
    const Vec2* offsets = mesh.deformStart >= 0
        && (size_t)mesh.deformStart + mesh.vertices.size() <= pose.deform.size()
        ? pose.deform.data() + mesh.deformStart : nullptr;
    for (size_t v = 0; v < mesh.vertices.size(); ++v) {
        Vec2 p = mesh.vertices[v];
        if (offsets) { p.x += offsets[v].x; p.y += offsets[v].y; }
        Vec2 out{};
        for (uint32_t k = mesh.influenceStart[v]; k < mesh.influenceStart[v + 1]; ++k) {
            const Vec2  q = m[mesh.influences[k].bone].Apply(p);
            const float w = mesh.influences[k].weight;
            out.x += q.x * w;
            out.y += q.y * w;
        }
        put(v, out);
    }
}

// ── Skins and facing ──────────────────────────────────────────────────────────────────────────
// The attachment a slot draws = the default skin, then each active skin in order (a later one
// wins), each with its entries for the current facing over its facing-neutral ones. The result
// is the per-instance table pose.attachments, rebuilt by these calls only (never per frame, no
// allocation: Init sized it).

// Active skins on top of the default skin, back to front (e.g. { outfit, hat }). Indices into
// data->skins; 0 (default) and invalid indices are skipped; at most Skeleton2D::kMaxSkins.
void SetSkins(Skeleton2D& skeleton, const int* skins, int count);
inline void SetSkin(Skeleton2D& skeleton, int skin) { SetSkins(skeleton, &skin, skin > 0 ? 1 : 0); }
// A named combination from the JSON "skinSets" (index into data->skinSets; -1 = default only).
void SetSkinSet(Skeleton2D& skeleton, int skinSet);
// Facing index into data->facings (clamped; 0 when the skeleton declares none). Rebuilds only if
// it changed. Mirroring (left = side + Transform2D::scale.x = -1) stays on the root.
void SetFacing(Skeleton2D& skeleton, int facing);
// Rebuilds pose.attachments from skins + facing (SetSkins / SetFacing call it).
void RebuildAttachments(Skeleton2D& skeleton);
// Attachment index the slot draws now (its pose attachment name through the table), -1 = none.
int  SlotAttachment(const Skeleton2D& skeleton, int slot);

// ── Sockets ───────────────────────────────────────────────────────────────────────────────────
// A socket's transform with the entity root applied. `rotation` is the direction of the socket's
// X axis (degrees, clockwise on screen); scale.y < 0 and `mirrored` when the skeleton is mirrored
// (draw an attached sprite with flipY).
struct SocketPose {
    Affine2 matrix;
    Vec2    position;
    float   rotation = 0.f;
    Vec2    scale    = { 1.f, 1.f };
    bool    mirrored = false;
    bool    valid    = false;
};
SocketPose SocketWorld(const Skeleton2D& skeleton, int socket, const Affine2& root);
// Decomposes any world matrix the same way (position, X-axis rotation, signed scale).
SocketPose DecomposeSocket(const Affine2& m);

// Sample value helpers (tests): eased value of a 1-channel key list at `time`.
float SampleKeys(const float* times, const float* values, int stride, const AnimCurve* curves,
                 int keyCount, float time, int channel);

} // namespace Skeletons

} // namespace Zhenzhu
