#pragma once
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "anim/Skeleton2D.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "ecs/Registry.hpp"
#include "ecs/components/Sprite.hpp"
#include <cmath>

namespace Zhenzhu {

// ── Skeleton systems (World phase FrameAnimation, in this order) ──────────────────────────────
//   world.Add<AnimControllerSystem>(Phase::FrameAnimation);   // only with AnimController
//   world.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
//   world.Add<SkeletonWorldSystem>(Phase::FrameAnimation);
//   world.Add<SocketFollowSystem>(Phase::FrameAnimation);     // only with SocketFollow
// then SkeletonRenderSystem::Submit in the scene's Render, like RenderSystem2D.
// Both run once per frame with the frame dt; no allocation.

// Evaluates every AnimController (one transition at most per frame) and sets track 0's animation
// and speed before SkeletonAnimSystem samples it. A state change restarts the track at time 0, so
// the new animation's events fire from its start in the same frame's advance, and the old one's
// already fired events are never repeated: events stay exactly-once across state changes.
class AnimControllerSystem {
public:
    void Update(Registry& reg, float /*dt*/) {
        for (auto [e, ctrl, sk, tracks] : reg.View<AnimController, Skeleton2D, AnimTracks>().each()) {
            ctrl.changed = false;
            AnimControllers::Update(ctrl, tracks, sk);
        }
    }
};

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

// Moves every SocketFollow entity onto its target's socket (after SkeletonWorldSystem). Writes
// Transform2D position / rotation (+ rotationOffset) and scale (absolute socket scale, for
// reference — RenderSystem2D draws Sprite::scale); with Interpolation on the follower its
// previous position is the socket under the target's previous root, so it draws in step with the
// interpolated skeleton. Render-only: no physics body is moved. Invalid targets are skipped.
class SocketFollowSystem {
public:
    void Update(Registry& reg, float /*dt*/) {
        auto& raw = reg.Raw();
        for (auto [e, f, t] : reg.View<SocketFollow, Transform2D>().each()) {
            if (!reg.IsValid(f.target)) continue;
            const auto* sk = raw.try_get<Skeleton2D>(f.target);
            const auto* rt = raw.try_get<Transform2D>(f.target);
            if (!sk || !rt) continue;
            const Skeletons::SocketPose cur = Skeletons::SocketWorld(*sk, f.socket, Skeletons::RootMatrix(*rt, nullptr, 1.f));
            if (!cur.valid) continue;
            t.position = cur.position;
            if (f.followRotation) t.rotation = cur.rotation + f.rotationOffset;
            t.scale = { std::fabs(cur.scale.x), std::fabs(cur.scale.y) };
            if (auto* fi = raw.try_get<Interpolation>(e)) {
                fi->prevPos      = t.position;
                fi->prevRotation = t.rotation;
                if (const auto* ti = raw.try_get<Interpolation>(f.target)) {
                    const Skeletons::SocketPose prev = Skeletons::SocketWorld(*sk, f.socket, Skeletons::RootMatrix(*rt, ti, 0.f));
                    fi->prevPos = prev.position;
                    if (f.followRotation) {   // nearest equivalent angle: the lerp never spins
                        const float d = std::remainder(prev.rotation + f.rotationOffset - t.rotation, 360.f);
                        fi->prevRotation = t.rotation + d;
                    }
                }
            }
            if (f.flipSprite)
                if (auto* sp = raw.try_get<Sprite>(e)) sp->flipY = cur.mirrored;
        }
    }
};

} // namespace Zhenzhu
