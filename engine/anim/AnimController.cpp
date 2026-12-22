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
    for (int l = 0; l < data->LayerCount(); ++l) {
        const AnimLayerData& L = data->Layer(l);
        AnimTrack& track = tracks.track[l];
        track.weight   = L.weight;
        track.mask     = L.mask;
        track.additive = L.additive;
        if (L.states.empty()) continue;
        EnterState(ctrl, L.start, tracks, l);
        AnimLayerState& ls = ctrl.Layer(l);
        ls.changes = 0;   // entering the start state is not a transition
        ls.changed = false;
        ls.previous = -1;
    }
}

void SetFloat(AnimController& c, int p, float v)  { if (Valid(c, p)) c.params[p] = v; }
void SetInt(AnimController& c, int p, int v)      { if (Valid(c, p)) c.params[p] = (float)v; }
void SetBool(AnimController& c, int p, bool v)    { if (Valid(c, p)) c.params[p] = v ? 1.f : 0.f; }
void SetTrigger(AnimController& c, int p)         { if (Valid(c, p)) c.params[p] = 1.f; }
void ResetTrigger(AnimController& c, int p)       { if (Valid(c, p)) c.params[p] = 0.f; }
float Get(const AnimController& c, int p)         { return Valid(c, p) ? c.params[p] : 0.f; }

float NormalizedTime(const AnimController& ctrl, const AnimTracks& tracks, const SkeletonData& sd, int layer) {
    if (!ctrl.data || layer < 0 || layer >= ctrl.data->LayerCount()) return 0.f;
    const AnimLayerData& L = ctrl.data->Layer(layer);
    const int state = ctrl.Layer(layer).state;
    if (state < 0 || state >= (int)L.states.size()) return 0.f;
    const AnimStateData& s = L.states[(size_t)state];
    const AnimTrack& t = tracks.track[layer];
    const float D = (s.animation >= 0 && s.animation < (int)sd.animations.size())
                  ? sd.animations[(size_t)s.animation].duration : 0.f;
    if (D <= 0.f) return (t.finished || t.loops > 0) ? 1.f : 0.f;
    if (t.finished) return std::max(1.f, (float)t.loops + t.time / D);
    return (float)t.loops + t.time / D;
}

void EnterState(AnimController& ctrl, int state, AnimTracks& tracks, int layer, float mix, float startTime) {
    if (!ctrl.data || layer < 0 || layer >= ctrl.data->LayerCount()) return;
    const AnimLayerData& L = ctrl.data->Layer(layer);
    if (state < 0 || state >= (int)L.states.size()) return;
    const AnimStateData& s = L.states[(size_t)state];
    AnimLayerState& ls = ctrl.Layer(layer);
    ls.previous = ls.state;
    ls.state    = (int16_t)state;
    ls.changed  = true;
    ++ls.changes;
    Skeletons::PlayMixed(tracks, layer, s.animation, s.mode, StateSpeed(ctrl, s),
                         ctrl.mixing ? mix : 0.f, startTime);
}

namespace {

// At most one transition of one layer. Returns its index (-1 = none) and adds the triggers it
// tested to `consumed`: they are reset once every layer has looked at them.
int UpdateLayer(AnimController& ctrl, AnimTracks& tracks, const SkeletonData& sd, int layer,
                uint32_t& consumed) {
    const AnimLayerData& d  = ctrl.data->Layer(layer);
    AnimLayerState&      ls = ctrl.Layer(layer);
    if (ls.state < 0 || ls.state >= (int)d.states.size()) return -1;

    const AnimStateData& cur = d.states[(size_t)ls.state];
    const float t = NormalizedTime(ctrl, tracks, sd, layer);
    const bool interruptible = cur.interrupt == AnimInterrupt::Always
                            || (cur.interrupt == AnimInterrupt::AfterTime && t >= cur.interruptTime);
    const size_t s = (size_t)ls.state;
    for (uint16_t i = d.candidateStart[s]; i < d.candidateStart[s + 1]; ++i) {
        const uint16_t ti = d.candidates[i];
        const AnimTransitionData& tr = d.transitions[ti];
        const bool hasExit = tr.exitTime >= 0.f;
        if (!interruptible && !hasExit && !tr.force) continue;
        if (tr.from < 0 && tr.to == ls.state && !tr.toSelf) continue;
        if (hasExit && t < tr.exitTime) continue;
        bool ok = true;
        for (uint16_t c = 0; c < tr.conditionCount && ok; ++c)
            ok = Holds(d.conditions[(size_t)tr.firstCondition + c], ctrl.params);
        if (!ok) continue;
        consumed |= tr.triggerMask;
        ls.lastTransition = (int16_t)ti;
        ls.pendingMix     = tr.mix;
        float start = 0.f;
        if (tr.sync) {   // same phase: a step goes on where it was
            const int a = d.states[(size_t)tr.to].animation;
            if (a >= 0 && a < (int)sd.animations.size())
                start = (t - std::floor(t)) * sd.animations[(size_t)a].duration;
        }
        EnterState(ctrl, tr.to, tracks, layer, tr.mix, start);
        return ti;
    }
    return -1;
}

} // namespace

int Update(AnimController& ctrl, AnimTracks& tracks, Skeleton2D& sk) {
    const AnimControllerData* d = ctrl.data;
    if (!d || !sk.data || ctrl.state < 0 || ctrl.state >= (int)d->states.size()) return -1;

    uint32_t consumed = 0;
    int taken = -1;
    for (int l = 0; l < d->LayerCount(); ++l) {
        const int ti = UpdateLayer(ctrl, tracks, *sk.data, l, consumed);
        if (l == 0) taken = ti;
        const int st = ctrl.Layer(l).state;
        if (st >= 0) tracks.track[l].speed = StateSpeed(ctrl, d->Layer(l).states[(size_t)st]);
    }
    for (int p = 0; p < AnimController::kMaxParams; ++p)
        if (consumed & (1u << p)) ctrl.params[p] = 0.f;

    if (d->facingParam >= 0) {
        const int n = (int)sk.data->facings.size();
        const int f = n > 0 ? std::clamp((int)std::lround(ctrl.params[d->facingParam]), 0, n - 1) : 0;
        if (f != sk.facing) Skeletons::SetFacing(sk, f);
    }
    return taken;
}

} // namespace AnimControllers
} // namespace Zhenzhu
