#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {
namespace AnimControllers {

namespace {

bool Valid(const AnimController& c, int p) {
    return c.data && p >= 0 && p < (int)c.data->params.size() && p < AnimController::kMaxParams;
}

bool Holds(const AnimCondition& c, const float* params) {
    const float v = params[c.param];
    switch (c.op) {
        case AnimCompare::Greater:      return v >  c.value;
        case AnimCompare::GreaterEqual: return v >= c.value;
        case AnimCompare::Less:         return v <  c.value;
        case AnimCompare::LessEqual:    return v <= c.value;
        case AnimCompare::Equal:        return v == c.value;
        case AnimCompare::NotEqual:     return v != c.value;
        case AnimCompare::IsSet:        return v != 0.f;
    }
    return false;
}

float StateSpeed(const AnimController& c, const AnimStateData& s) {
    float speed = s.speed;
    if (s.speedParam >= 0 && s.speedParam < AnimController::kMaxParams) speed *= c.params[s.speedParam];
    return std::max(0.f, speed);
}

} // namespace

void Init(AnimController& ctrl, const AnimControllerData* data, AnimTracks& tracks) {
    ctrl = {};
    ctrl.data = data;
    if (!data) return;
    for (size_t i = 0; i < data->params.size() && i < (size_t)AnimController::kMaxParams; ++i)
        ctrl.params[i] = data->params[i].defaultValue;
    if (!data->states.empty()) {
        EnterState(ctrl, data->start, tracks);
        ctrl.changes = 0;   // entering the start state is not a transition
        ctrl.changed = false;
        ctrl.previous = -1;
    }
}

void SetFloat(AnimController& c, int p, float v)  { if (Valid(c, p)) c.params[p] = v; }
void SetInt(AnimController& c, int p, int v)      { if (Valid(c, p)) c.params[p] = (float)v; }
void SetBool(AnimController& c, int p, bool v)    { if (Valid(c, p)) c.params[p] = v ? 1.f : 0.f; }
void SetTrigger(AnimController& c, int p)         { if (Valid(c, p)) c.params[p] = 1.f; }
void ResetTrigger(AnimController& c, int p)       { if (Valid(c, p)) c.params[p] = 0.f; }
float Get(const AnimController& c, int p)         { return Valid(c, p) ? c.params[p] : 0.f; }

float NormalizedTime(const AnimController& ctrl, const AnimTracks& tracks, const SkeletonData& sd) {
    if (!ctrl.data || ctrl.state < 0 || ctrl.state >= (int)ctrl.data->states.size()) return 0.f;
    const AnimStateData& s = ctrl.data->states[(size_t)ctrl.state];
    const AnimTrack& t = tracks.track[0];
    const float D = (s.animation >= 0 && s.animation < (int)sd.animations.size())
                  ? sd.animations[(size_t)s.animation].duration : 0.f;
    if (D <= 0.f) return (t.finished || t.loops > 0) ? 1.f : 0.f;
    if (t.finished) return std::max(1.f, (float)t.loops + t.time / D);
    return (float)t.loops + t.time / D;
}

void EnterState(AnimController& ctrl, int state, AnimTracks& tracks) {
    if (!ctrl.data || state < 0 || state >= (int)ctrl.data->states.size()) return;
    const AnimStateData& s = ctrl.data->states[(size_t)state];
    ctrl.previous = ctrl.state;
    ctrl.state    = (int16_t)state;
    ctrl.changed  = true;
    ++ctrl.changes;
    Skeletons::Play(tracks, s.animation, s.mode, StateSpeed(ctrl, s));
}

int Update(AnimController& ctrl, AnimTracks& tracks, Skeleton2D& sk) {
    const AnimControllerData* d = ctrl.data;
    if (!d || !sk.data || ctrl.state < 0 || ctrl.state >= (int)d->states.size()) return -1;

    int taken = -1;
    const AnimStateData& cur = d->states[(size_t)ctrl.state];
    const float t = NormalizedTime(ctrl, tracks, *sk.data);
    const bool interruptible = cur.interrupt == AnimInterrupt::Always
                            || (cur.interrupt == AnimInterrupt::AfterTime && t >= cur.interruptTime);
    const size_t s = (size_t)ctrl.state;
    for (uint16_t i = d->candidateStart[s]; i < d->candidateStart[s + 1]; ++i) {
        const uint16_t ti = d->candidates[i];
        const AnimTransitionData& tr = d->transitions[ti];
        const bool hasExit = tr.exitTime >= 0.f;
        if (!interruptible && !hasExit && !tr.force) continue;
        if (tr.from < 0 && tr.to == ctrl.state && !tr.toSelf) continue;
        if (hasExit && t < tr.exitTime) continue;
        bool ok = true;
        for (uint16_t c = 0; c < tr.conditionCount && ok; ++c)
            ok = Holds(d->conditions[(size_t)tr.firstCondition + c], ctrl.params);
        if (!ok) continue;
        for (int p = 0; p < AnimController::kMaxParams; ++p)   // consume the triggers it tested
            if (tr.triggerMask & (1u << p)) ctrl.params[p] = 0.f;
        ctrl.lastTransition = (int16_t)ti;
        ctrl.pendingMix     = tr.mix;   // stage 2 crossfades over this; today the switch cuts
        EnterState(ctrl, tr.to, tracks);
        taken = ti;
        break;
    }

    tracks.track[0].speed = StateSpeed(ctrl, d->states[(size_t)ctrl.state]);
    if (d->facingParam >= 0) {
        const int n = (int)sk.data->facings.size();
        const int f = n > 0 ? std::clamp((int)std::lround(ctrl.params[d->facingParam]), 0, n - 1) : 0;
        if (f != sk.facing) Skeletons::SetFacing(sk, f);
    }
    return taken;
}

} // namespace AnimControllers
} // namespace Zhenzhu
