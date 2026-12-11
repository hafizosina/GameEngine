#pragma once
#include "anim/Skeleton.hpp"
#include "anim/Skeleton2D.hpp"
#include "ecs/Registry.hpp"

namespace Zhenzhu {

// ── Skeleton systems (World phase FrameAnimation, in this order) ──────────────────────────────
//   world.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
//   world.Add<SkeletonWorldSystem>(Phase::FrameAnimation);
// then SkeletonRenderSystem::Submit in the scene's Render, like RenderSystem2D.
// Both run once per frame with the frame dt; no allocation.

// Clears AnimEvents, advances each track (events exactly once), then writes the local pose:
// setup pose + the track's animation sampled at its time. Skeletons without AnimTracks keep
// whatever pose they have (set by hand, or the setup pose from Skeletons::Init).
class SkeletonAnimSystem {
public:
    void Update(Registry& reg, float dt) {
        for (auto [e, ev] : reg.View<AnimEvents>().each()) ev.Clear();

        auto view = reg.View<Skeleton2D, AnimTracks>();
        for (auto [e, sk, tracks] : view.each()) {
            if (!sk.data) continue;
            AnimEvents* events = reg.Raw().try_get<AnimEvents>(e);
            Skeletons::SetToSetupPose(*sk.data, sk.pose);
            for (AnimTrack& t : tracks.track) {
                if (!Skeletons::AdvanceTrack(t, *sk.data, dt, events)) continue;
                if (t.animation >= 0)
                    Skeletons::ApplyAnimation(*sk.data, sk.data->animations[(size_t)t.animation],
                                              t.time, sk.pose);
            }
        }
    }
};

// World matrices for every skeleton, in skeleton space (the entity's Transform2D is applied at
// render time, interpolated): local pose × BoneOverrides (procedural layer, if present) → one
// parent-first pass → IK constraints (SkeletonTargets override their targets, if present).
// Order inside a frame: sample (SkeletonAnimSystem) → procedural → world + IK → render.
// Game code that drives BoneOverrides / SkeletonTargets writes them before this system runs
// (FrameInput, or earlier in FrameAnimation).
class SkeletonWorldSystem {
public:
    void Update(Registry& reg, float /*dt*/) {
        for (auto [e, sk] : reg.View<Skeleton2D>().each()) {
            if (!sk.data) continue;
            Skeletons::UpdateWorld(*sk.data, sk.pose, reg.Raw().try_get<BoneOverrides>(e),
                                   reg.Raw().try_get<SkeletonTargets>(e));
        }
    }
};

} // namespace Zhenzhu
