#include "anim/Skeleton.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {
namespace Skeletons {

namespace {

constexpr float kDegToRad = 3.14159265358979f / 180.f;
constexpr float kRadToDeg = 180.f / 3.14159265358979f;
// A loop that wraps more often than this in one update skips firing the middle passes' events
// (a multi-second hitch on a very short animation); the passes still count in `loops`.
constexpr int   kMaxWrapsPerUpdate = 8;

inline float CosDeg(float d) { return std::cos(d * kDegToRad); }
inline float SinDeg(float d) { return std::sin(d * kDegToRad); }

// Index of the last key with times[i] <= time, or -1 if time is before the first key.
int KeyIndex(const float* times, int count, float time) {
    if (count == 0 || time < times[0]) return -1;
    const float* it = std::upper_bound(times, times + count, time);
    return (int)(it - times) - 1;
}

inline unsigned char ToByte(float v) {
    return (unsigned char)std::lround(std::clamp(v, 0.f, 1.f) * 255.f);
}

// Fires event keys with time in [from, to) — or [from, to] when `inclusiveEnd`.
void FireRange(const AnimationData& anim, int animIndex, float from, float to, bool inclusiveEnd,
               AnimEvents* out) {
    if (!out) return;
    for (const EventKey& k : anim.events) {
        if (k.time < from) continue;
        if (inclusiveEnd ? k.time > to : k.time >= to) break;   // sorted by time
        AnimEvent e;
        e.event       = k.event;
        e.animation   = (int16_t)animIndex;
        e.time        = k.time;
        e.intValue    = k.intValue;
        e.floatValue  = k.floatValue;
        e.stringValue = k.stringValue.c_str();
        out->Add(e);
    }
}

} // namespace

void Init(Skeleton2D& skeleton, const SkeletonData* data) {
    skeleton.data = data;
    SkeletonPose& p = skeleton.pose;
    if (!data) {
        p.local.clear(); p.applied.clear(); p.world.clear(); p.slots.clear(); p.drawOrder.clear();
        return;
    }
    p.local.resize(data->bones.size());
    p.applied.resize(data->bones.size());
    p.world.resize(data->bones.size());
    p.slots.resize(data->slots.size());
    p.drawOrder.resize(data->slots.size());
    SetToSetupPose(*data, p);
    UpdateWorld(*data, p);
}

void Play(AnimTracks& tracks, int animation, AnimPlayMode mode, float speed) {
    AnimTrack& t = tracks.track[0];
    t.animation = (int16_t)animation;
    t.time      = 0.f;
    t.speed     = std::max(0.f, speed);
    t.mode      = mode;
    t.paused    = false;
    t.finished  = false;
    t.loops     = 0;
}

void SetToSetupPose(const SkeletonData& data, SkeletonPose& pose) {
    const size_t nb = std::min(pose.local.size(), data.bones.size());
    for (size_t i = 0; i < nb; ++i) pose.local[i] = data.bones[i].setup;
    const size_t ns = std::min(pose.slots.size(), data.slots.size());
    for (size_t i = 0; i < ns; ++i) {
        pose.slots[i].attachment = data.slots[i].attachment;
        pose.slots[i].color      = data.slots[i].color;
    }
    for (size_t i = 0; i < pose.drawOrder.size(); ++i) pose.drawOrder[i] = (uint16_t)i;
}

float SampleKeys(const float* times, const float* values, int stride, const AnimCurve* curves,
                 int keyCount, float time, int channel) {
    const int i = KeyIndex(times, keyCount, time);
    if (i < 0) return values[channel];
    const float v0 = values[i * stride + channel];
    if (i == keyCount - 1) return v0;
    const float t0 = times[i], t1 = times[i + 1];
    const float f  = AnimCurves::Apply(curves[i], (time - t0) / (t1 - t0));
    return v0 + (values[(i + 1) * stride + channel] - v0) * f;
}

void ApplyAnimation(const SkeletonData& data, const AnimationData& anim, float time, SkeletonPose& pose) {
    for (const BoneTimeline& tl : anim.bones) {
        const int n = (int)tl.times.size();
        if (tl.bone >= pose.local.size() || KeyIndex(tl.times.data(), n, time) < 0) continue;
        const BoneTransform& setup = data.bones[tl.bone].setup;
        BoneTransform&       b     = pose.local[tl.bone];
        auto ch = [&](int c) {
            return SampleKeys(tl.times.data(), tl.values.data(), 2, tl.curves.data(), n, time, c);
        };
        switch (tl.type) {
            case BoneTimelineType::Rotate:    b.rotation = setup.rotation + ch(0); break;
            case BoneTimelineType::Translate: b.x = setup.x + ch(0);           b.y = setup.y + ch(1);           break;
            case BoneTimelineType::Scale:     b.scaleX = setup.scaleX * ch(0); b.scaleY = setup.scaleY * ch(1); break;
            case BoneTimelineType::Shear:     b.shearX = setup.shearX + ch(0); b.shearY = setup.shearY + ch(1); break;
        }
    }

    for (const SlotAttachmentTimeline& tl : anim.attachments) {
        const int i = KeyIndex(tl.times.data(), (int)tl.times.size(), time);
        if (i < 0 || tl.slot >= pose.slots.size()) continue;
        pose.slots[tl.slot].attachment = tl.names[(size_t)i];
    }

    for (const SlotColorTimeline& tl : anim.colors) {
        const int n = (int)tl.times.size();
        if (tl.slot >= pose.slots.size() || KeyIndex(tl.times.data(), n, time) < 0) continue;
        Color4& c = pose.slots[tl.slot].color;
        auto ch = [&](int k) {
            return SampleKeys(tl.times.data(), tl.rgba.data(), 4, tl.curves.data(), n, time, k);
        };
        c = { ToByte(ch(0)), ToByte(ch(1)), ToByte(ch(2)), ToByte(ch(3)) };
    }

    if (!anim.drawOrder.empty()) {
        const DrawOrderKey* key = nullptr;
        for (const DrawOrderKey& k : anim.drawOrder) {
            if (k.time > time) break;
            key = &k;
        }
        if (key) {
            if (key->order.empty() || key->order.size() != pose.drawOrder.size()) {
                for (size_t i = 0; i < pose.drawOrder.size(); ++i) pose.drawOrder[i] = (uint16_t)i;
            } else {
                std::copy(key->order.begin(), key->order.end(), pose.drawOrder.begin());
            }
        }
    }
}

bool AdvanceTrack(AnimTrack& track, const SkeletonData& data, float dt, AnimEvents* events) {
    if (track.animation < 0 || track.animation >= (int)data.animations.size()) return false;
    if (track.paused || track.finished) return true;
    const AnimationData& anim = data.animations[(size_t)track.animation];
    const int   index = track.animation;
    const float D     = anim.duration;
    const float prev  = track.time;
    float       cur   = prev + std::max(0.f, dt) * std::max(0.f, track.speed);

    if (track.mode == AnimPlayMode::Loop) {
        if (D <= 0.f) {   // nothing to loop over: a pose; its time-0 events fire on the first update
            if (track.loops == 0) FireRange(anim, index, 0.f, 0.f, true, events);
            track.loops = 1;
            track.time  = 0.f;
            return true;
        }
        if (cur < D) {
            FireRange(anim, index, prev, cur, false, events);
        } else {
            FireRange(anim, index, prev, D, true, events);   // to the end of this pass
            cur -= D;
            ++track.loops;
            int wraps = 0;
            while (cur >= D) {                                 // whole passes inside one update
                if (++wraps <= kMaxWrapsPerUpdate) FireRange(anim, index, 0.f, D, true, events);
                cur -= D;
                ++track.loops;
            }
            FireRange(anim, index, 0.f, cur, false, events);
        }
        track.time = cur;
        return true;
    }

    // Once / Hold
    if (cur < D) {
        FireRange(anim, index, prev, cur, false, events);
        track.time = cur;
        return true;
    }
    FireRange(anim, index, prev, D, true, events);
    track.time     = D;
    track.finished = true;
    if (track.mode == AnimPlayMode::Once) track.animation = -1;
    return true;
}

Affine2 BoneWorld(const Affine2* parent, const BoneTransform& l, BoneInherit inherit) {
    Affine2 w;
    if (!parent) {
        const float rx = l.rotation + l.shearX, ry = l.rotation + 90.f + l.shearY;
        w.a = CosDeg(rx) * l.scaleX;  w.b = CosDeg(ry) * l.scaleY;
        w.c = SinDeg(rx) * l.scaleX;  w.d = SinDeg(ry) * l.scaleY;
        w.x = l.x;                    w.y = l.y;
        return w;
    }

    float pa = parent->a, pb = parent->b, pc = parent->c, pd = parent->d;
    w.x = pa * l.x + pb * l.y + parent->x;
    w.y = pc * l.x + pd * l.y + parent->y;

    switch (inherit) {
        case BoneInherit::Normal: {
            const float rx = l.rotation + l.shearX, ry = l.rotation + 90.f + l.shearY;
            const float la = CosDeg(rx) * l.scaleX, lb = CosDeg(ry) * l.scaleY;
            const float lc = SinDeg(rx) * l.scaleX, ld = SinDeg(ry) * l.scaleY;
            w.a = pa * la + pb * lc;  w.b = pa * lb + pb * ld;
            w.c = pc * la + pd * lc;  w.d = pc * lb + pd * ld;
            break;
        }
        case BoneInherit::OnlyTranslation: {
            const float rx = l.rotation + l.shearX, ry = l.rotation + 90.f + l.shearY;
            w.a = CosDeg(rx) * l.scaleX;  w.b = CosDeg(ry) * l.scaleY;
            w.c = SinDeg(rx) * l.scaleX;  w.d = SinDeg(ry) * l.scaleY;
            break;
        }
        case BoneInherit::NoRotation: {
            // Keep the parent's scale but drop its rotation (and reflection): rebuild the parent
            // as its X axis plus a perpendicular Y axis of the same area, then undo its angle.
            float s = pa * pa + pc * pc, prx;
            if (s > 0.0001f) {
                s   = std::fabs(pa * pd - pb * pc) / s;
                pb  = pc * s;
                pd  = pa * s;
                prx = std::atan2(pc, pa) * kRadToDeg;
            } else {
                pa = 0.f; pc = 0.f;
                prx = 90.f - std::atan2(pd, pb) * kRadToDeg;
            }
            const float rx = l.rotation + l.shearX - prx, ry = l.rotation + l.shearY - prx + 90.f;
            const float la = CosDeg(rx) * l.scaleX, lb = CosDeg(ry) * l.scaleY;
            const float lc = SinDeg(rx) * l.scaleX, ld = SinDeg(ry) * l.scaleY;
            w.a = pa * la - pb * lc;  w.b = pa * lb - pb * ld;
            w.c = pc * la + pd * lc;  w.d = pc * lb + pd * ld;
            break;
        }
        case BoneInherit::NoScale:
        case BoneInherit::NoScaleOrReflection: {
            // Direction of the bone's X axis under the parent, normalised (scale and shear
            // dropped); Y axis perpendicular to it (mirrored for NoScale under a reflected parent).
            const float r  = l.rotation * kDegToRad;
            const float cs = std::cos(r), sn = std::sin(r);
            float za = pa * cs + pb * sn;
            float zc = pc * cs + pd * sn;
            float s  = std::sqrt(za * za + zc * zc);
            if (s > 0.00001f) s = 1.f / s;
            za *= s; zc *= s;
            s = std::sqrt(za * za + zc * zc);
            if (inherit == BoneInherit::NoScale && (pa * pd - pb * pc < 0.f)) s = -s;
            const float rot = 3.14159265358979f * 0.5f + std::atan2(zc, za);
            const float zb = std::cos(rot) * s;
            const float zd = std::sin(rot) * s;
            const float shx = l.shearX * kDegToRad, shy = (90.f + l.shearY) * kDegToRad;
            const float la = std::cos(shx) * l.scaleX, lb = std::cos(shy) * l.scaleY;
            const float lc = std::sin(shx) * l.scaleX, ld = std::sin(shy) * l.scaleY;
            w.a = za * la + zb * lc;  w.b = za * lb + zb * ld;
            w.c = zc * la + zd * lc;  w.d = zc * lb + zd * ld;
            break;
        }
    }
    return w;
}

Affine2 LocalMatrix(const BoneTransform& l) {
    return BoneWorld(nullptr, l, BoneInherit::Normal);
}

void ApplyOverrides(SkeletonPose& pose, const BoneOverrides* overrides) {
    if (pose.applied.size() != pose.local.size()) pose.applied.resize(pose.local.size());   // Init sizes it; only a hand-built pose lands here
    std::copy(pose.local.begin(), pose.local.end(), pose.applied.begin());
    if (!overrides) return;
    for (int i = 0; i < overrides->count; ++i) {
        const BoneOverride& o = overrides->entries[i];
        if (o.bone < 0 || o.bone >= (int)pose.applied.size()) continue;
        BoneTransform& b = pose.applied[(size_t)o.bone];
        b.scaleX   *= o.scaleX;
        b.scaleY   *= o.scaleY;
        b.rotation += o.rotation;
    }
}

namespace {

// pose.world for bones [from, n) from pose.applied.
void WorldPass(const SkeletonData& data, SkeletonPose& pose, size_t from) {
    const size_t n = std::min(data.bones.size(), std::min(pose.applied.size(), pose.world.size()));
    for (size_t i = from; i < n; ++i) {
        const BoneData& b = data.bones[i];
        const Affine2* parent = b.parent >= 0 ? &pose.world[(size_t)b.parent] : nullptr;
        pose.world[i] = BoneWorld(parent, pose.applied[i], b.inherit);
    }
}

} // namespace

void UpdateWorld(const SkeletonData& data, SkeletonPose& pose, const BoneOverrides* overrides,
                 const SkeletonTargets* targets) {
    ApplyOverrides(pose, overrides);
    WorldPass(data, pose, 0);

    for (size_t c = 0; c < data.ik.size(); ++c) {
        const IkConstraintData& ik = data.ik[c];
        const IkTarget* rt = targets ? targets->Find((int)c) : nullptr;
        float mix  = rt ? rt->mix : ik.mix;
        bool  bend = ik.bendPositive;
        if (rt && rt->bend != 0) bend = rt->bend > 0;
        Vec2 target;
        if (rt && rt->hasPoint) {
            target = rt->point;
        } else if (ik.target >= 0 && ik.target < (int)pose.world.size()) {
            const Affine2& t = pose.world[(size_t)ik.target];
            target = { t.x, t.y };
        } else {
            continue;   // nothing to reach for
        }
        mix = std::clamp(mix, 0.f, 1.f);
        if (mix <= 0.f) continue;
        if (ApplyIk(data, ik, target, mix, bend, pose)) WorldPass(data, pose, (size_t)ik.bones[0]);
    }
}

} // namespace Skeletons
} // namespace Zhenzhu
