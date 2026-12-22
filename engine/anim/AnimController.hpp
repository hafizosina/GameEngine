#pragma once
#include "anim/Skeleton2D.hpp"

namespace Zhenzhu {

// Animation controller logic (the component is AnimController in Skeleton2D.hpp, the data
// AnimControllerData in AnimControllerData.hpp). Pure functions: no ECS, no allocation, no
// string lookups. The system is AnimControllerSystem (SkeletonSystems.hpp).
namespace AnimControllers {

// Binds `data`, resets every parameter to its default, sets each layer's track up (weight, mask,
// additive) and enters the start states. data == nullptr clears the component (the tracks are left alone).
void Init(AnimController& ctrl, const AnimControllerData* data, AnimTracks& tracks);

// Parameters by index (AnimControllerData::FindParam, resolved once). Out-of-range indices are
// ignored (reads return 0). Bool / trigger store 0 or 1; int stores a whole number.
void  SetFloat(AnimController& ctrl, int param, float value);
void  SetInt(AnimController& ctrl, int param, int value);
void  SetBool(AnimController& ctrl, int param, bool value);
void  SetTrigger(AnimController& ctrl, int param);      // set until a transition testing it fires
void  ResetTrigger(AnimController& ctrl, int param);
float Get(const AnimController& ctrl, int param);

// How far the current state has played, in passes of its animation (1 = one full pass, a
// looping state keeps counting: 2.5 = halfway through the third pass). Read from the layer's track.
float NormalizedTime(const AnimController& ctrl, const AnimTracks& tracks, const SkeletonData& skeleton,
                     int layer = 0);

// Enters `state` of `layer` now: its track starts the state's animation (`startTime` s into it),
// crossfading over `mix` s. Counts as a change.
void EnterState(AnimController& ctrl, int state, AnimTracks& tracks, int layer = 0, float mix = 0.f,
                float startTime = 0.f);

// One evaluation (AnimControllerSystem calls it once per frame, before sampling):
//   1. per layer, take at most one transition — candidates in data order (priority, any-state first, file
//      order); the first whose exit time has passed and whose conditions all hold wins, unless
//      the current state may not be interrupted then (AnimInterrupt) and the transition has no
//      exit time and no `force`. It crossfades over its mix time. Triggers are reset after
//      every layer has been evaluated, so one trigger can move several layers.
//   2. each track's speed ← state speed × speed param.
//   3. facing param → Skeletons::SetFacing (rebuilds the skin table only when it changed).
// Returns the transition index layer 0 took, -1 if none.
int Update(AnimController& ctrl, AnimTracks& tracks, Skeleton2D& skeleton);

} // namespace AnimControllers

} // namespace Zhenzhu
