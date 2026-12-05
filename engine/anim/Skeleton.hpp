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
void Play(AnimTracks& tracks, int animation, AnimPlayMode mode = AnimPlayMode::Loop, float speed = 1.f);

// Local pose ← setup pose (bones, slot attachments and colours, draw order).
void SetToSetupPose(const SkeletonData& data, SkeletonPose& pose);

// Writes `anim` sampled at `time` (seconds, 0..duration) over the pose. Timelines replace the
// setup values they key; untouched bones / slots keep what the pose had.
void ApplyAnimation(const SkeletonData& data, const AnimationData& anim, float time, SkeletonPose& pose);

// Advances a track by dt (scaled by its speed) and handles the end (loop / once / hold). Every
// event key passed is added to `events` (may be null) exactly once, also across a loop wrap or a
// long frame. Returns false if the track is empty.
bool AdvanceTrack(AnimTrack& track, const SkeletonData& data, float dt, AnimEvents* events);

// One bone's world matrix from its parent's (nullptr = root: parent is identity), honouring the
// inherit mode. Exposed for tests.
Affine2 BoneWorld(const Affine2* parent, const BoneTransform& local, BoneInherit inherit);

// pose.world ← every bone, parent-first (one linear pass).
void UpdateWorld(const SkeletonData& data, SkeletonPose& pose);

// Sample value helpers (tests): eased value of a 1-channel key list at `time`.
float SampleKeys(const float* times, const float* values, int stride, const AnimCurve* curves,
                 int keyCount, float time, int channel);

} // namespace Skeletons

} // namespace Zhenzhu
