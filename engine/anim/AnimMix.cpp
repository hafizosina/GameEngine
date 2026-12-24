// Tracks: play / stop with a crossfade, and one frame of mixing (Skeletons::UpdateTracks).
#include "anim/Skeleton.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {
namespace Skeletons {

namespace {

constexpr float kNoTurn = 1e9f;   // no angle remembered yet: take the short way

float Smooth(float t) { return t * t * (3.f - 2.f * t); }   // a mix starts and ends gently

unsigned char LerpByte(unsigned char a, unsigned char b, float t) {
    return (unsigned char)std::lround((float)a + ((float)b - (float)a) * t);
}
Color4 LerpColor(Color4 a, Color4 b, float t) {
    return { LerpByte(a.r, b.r, t), LerpByte(a.g, b.g, t), LerpByte(a.b, b.b, t), LerpByte(a.a, b.a, t) };
}
unsigned char MulByte(unsigned char a, unsigned char b) { return (unsigned char)((a * b + 127) / 255); }

// Signed angle from → to: the short way the first time, afterwards the equivalent angle closest to
// the last one, so the direction holds even when the two poses drift past 180° or a spin wraps.
float Turn(float from, float to, float& last) {
    const float d = to - from;
    last = last == kNoTurn ? std::remainder(d, 360.f) : last + std::remainder(d - last, 360.f);
    return last;
}

BoneTransform LerpBone(const BoneTransform& a, const BoneTransform& b, float t, float& turn) {
    BoneTransform r;
    r.x        = a.x      + (b.x      - a.x)      * t;
    r.y        = a.y      + (b.y      - a.y)      * t;
    r.scaleX   = a.scaleX + (b.scaleX - a.scaleX) * t;
    r.scaleY   = a.scaleY + (b.scaleY - a.scaleY) * t;
    r.shearX   = a.shearX + (b.shearX - a.shearX) * t;
    r.shearY   = a.shearY + (b.shearY - a.shearY) * t;
    r.rotation = a.rotation + Turn(a.rotation, b.rotation, turn) * t;
    return r;
}

void Copy(const PoseBuffer& a, PoseBuffer& b) {   // same sizes: no allocation
    std::copy(a.bones.begin(), a.bones.end(), b.bones.begin());
    std::copy(a.slots.begin(), a.slots.end(), b.slots.begin());
    std::copy(a.drawOrder.begin(), a.drawOrder.end(), b.drawOrder.begin());
    std::copy(a.deform.begin(), a.deform.end(), b.deform.begin());
}

// What an empty side shows: the pose below the track, or "no change" for an additive one.
void Base(const SkeletonPose& below, bool additive, PoseBuffer& out) {
    if (additive) {
        std::fill(out.bones.begin(), out.bones.end(), BoneTransform{});
        std::fill(out.slots.begin(), out.slots.end(), SlotPose{});
        std::fill(out.deform.begin(), out.deform.end(), Vec2{});
    } else {
        std::copy(below.local.begin(), below.local.end(), out.bones.begin());
        std::copy(below.slots.begin(), below.slots.end(), out.slots.begin());
        std::copy(below.deform.begin(), below.deform.end(), out.deform.begin());
    }
    std::copy(below.drawOrder.begin(), below.drawOrder.end(), out.drawOrder.begin());
}

const AnimationData* Anim(const SkeletonData& d, int a) {
    return a >= 0 && a < (int)d.animations.size() ? &d.animations[(size_t)a] : nullptr;
}

void AdvanceOutgoing(AnimTrack::Outgoing& o, const SkeletonData& data, float dt) {
    AnimTrack t;
    t.animation = o.animation;
    t.time      = o.time;
    t.speed     = o.speed;
    t.mode      = o.mode == AnimPlayMode::Once ? AnimPlayMode::Hold : o.mode;   // hold while fading
    if (AdvanceTrack(t, data, dt, nullptr)) o.time = t.time;                    // silent
}

// Lays a sampled track over the pose of the tracks below it.
void Compose(const SkeletonData& data, const AnimTrack& t, const PoseBuffer& track,
             std::vector<float>& turn, SkeletonPose& pose) {
    const std::vector<float>* mask =
        t.mask >= 0 && t.mask < (int)data.masks.size() ? &data.masks[(size_t)t.mask].weights : nullptr;
    const float weight = std::clamp(t.weight, 0.f, 1.f);
    auto weightOf = [&](size_t bone) { return mask ? weight * (*mask)[bone] : weight; };

    for (size_t i = 0; i < pose.local.size(); ++i) {
        const float w = weightOf(i);
        if (w <= 0.f) continue;
        BoneTransform&       b = pose.local[i];
        const BoneTransform& s = track.bones[i];
        if (t.additive) {
            b.x        += s.x * w;
            b.y        += s.y * w;
            b.rotation += s.rotation * w;
            b.shearX   += s.shearX * w;
            b.shearY   += s.shearY * w;
            b.scaleX   *= 1.f + (s.scaleX - 1.f) * w;
            b.scaleY   *= 1.f + (s.scaleY - 1.f) * w;
        } else if (w >= 1.f) {
            b = s;
        } else {
            b = LerpBone(b, s, w, turn[i]);
        }
    }

    for (size_t i = 0; i < pose.slots.size(); ++i) {
        const float w = weightOf(data.slots[i].bone);
        if (w <= 0.f) continue;
        SlotPose& p = pose.slots[i];
        if (t.additive) {
            const Color4 c = LerpColor({ 255, 255, 255, 255 }, track.slots[i].color, w);
            p.color = { MulByte(p.color.r, c.r), MulByte(p.color.g, c.g),
                        MulByte(p.color.b, c.b), MulByte(p.color.a, c.a) };
        } else {
            p.color = LerpColor(p.color, track.slots[i].color, w);
            if (w >= 0.5f) p.attachment = track.slots[i].attachment;
        }
    }

    for (const DeformSpan& span : data.deforms) {   // a mesh goes with its slot's bone
        const float w = weightOf(data.slots[span.slot].bone);
        if (w <= 0.f) continue;
        for (uint32_t v = span.start; v < span.start + span.count; ++v) {
            Vec2&      p = pose.deform[v];
            const Vec2 s = track.deform[v];
            p = t.additive ? Vec2{ p.x + s.x * w, p.y + s.y * w }
                           : Vec2{ p.x + (s.x - p.x) * w, p.y + (s.y - p.y) * w };
        }
    }

    if (!t.additive && weight >= 0.5f)
        std::copy(track.drawOrder.begin(), track.drawOrder.end(), pose.drawOrder.begin());
}

} // namespace

void Play(AnimTracks& tracks, int animation, AnimPlayMode mode, float speed) {
    PlayMixed(tracks, 0, animation, mode, speed, 0.f);
}

void PlayMixed(AnimTracks& tracks, int track, int animation, AnimPlayMode mode, float speed,
               float mix, float startTime) {
    if (track < 0 || track >= AnimTracks::kMaxTracks) return;
    AnimTrack& t = tracks.track[track];

    if (mix > 0.f) {
        if (t.IsMixing() && t.mixStarted) {
            // Changed again before the last change was ever drawn: keep fading from the same pose.
        } else if (t.IsMixing()) {
            t.from = {};
            t.from.fromSnapshot = true;
            t.takeSnapshot      = true;
        } else {
            t.from = { t.animation, t.time, t.paused ? 0.f : t.speed, t.mode, false };
        }
        t.mixStarted  = true;
        t.mixDuration = mix;
    } else {
        t.from = {};
        t.mixStarted = t.takeSnapshot = false;
        t.mixDuration = 0.f;
    }
    t.mixTime = 0.f;

    t.animation = (int16_t)animation;
    t.time      = std::max(0.f, startTime);
    t.speed     = std::max(0.f, speed);
    t.mode      = mode;
    t.paused    = false;
    t.finished  = false;
    t.loops     = 0;
}

void UpdateTracks(const SkeletonData& data, SkeletonPose& pose, AnimTracks& tracks, float dt,
                  AnimEvents* events) {
    SetToSetupPose(data, pose);
    AnimMixBuffers& mb = pose.mix;

    for (int i = 0; i < AnimTracks::kMaxTracks; ++i) {
        AnimTrack& t = tracks.track[i];

        if (t.takeSnapshot) {   // before `shown` is overwritten below
            Copy(mb.shown[i], mb.snapshot[i]);
            t.takeSnapshot = false;
        }
        if (t.mixStarted) {
            std::fill(mb.mixTurn[i].begin(), mb.mixTurn[i].end(), kNoTurn);
            t.mixStarted = false;
        }
        if (t.mixDuration > 0.f && !t.paused) {
            t.mixTime += std::max(0.f, dt);
            if (!t.from.fromSnapshot) AdvanceOutgoing(t.from, data, dt);
        }
        const bool mixing = t.IsMixing();
        if (!mixing && t.mixDuration > 0.f) { t.mixDuration = 0.f; t.mixTime = 0.f; t.from = {}; }

        AdvanceTrack(t, data, dt, events, i);
        const AnimationData* anim = Anim(data, t.animation);

        const bool partial = t.weight < 1.f || t.mask >= 0;
        if ((!anim && !mixing) || t.weight <= 0.f) {
            if (partial) std::fill(mb.weightTurn[i].begin(), mb.weightTurn[i].end(), kNoTurn);
            continue;
        }
        if (!mixing && !partial && !t.additive) {   // the plain case: straight onto the pose
            ApplyAnimation(data, *anim, t.time, pose);
            continue;
        }

        Base(pose, t.additive, mb.to);
        if (anim) ApplyAnimation(data, *anim, t.time, mb.to, t.additive);

        if (mixing) {
            const PoseBuffer* from = &mb.snapshot[i];
            if (!t.from.fromSnapshot) {
                Base(pose, t.additive, mb.from);
                if (const AnimationData* old = Anim(data, t.from.animation))
                    ApplyAnimation(data, *old, t.from.time, mb.from, t.additive);
                from = &mb.from;
            }
            const float p = Smooth(t.MixProgress());
            for (size_t b = 0; b < mb.to.bones.size(); ++b)
                mb.to.bones[b] = LerpBone(from->bones[b], mb.to.bones[b], p, mb.mixTurn[i][b]);
            for (size_t s = 0; s < mb.to.slots.size(); ++s)
                mb.to.slots[s].color = LerpColor(from->slots[s].color, mb.to.slots[s].color, p);
            for (size_t v = 0; v < mb.to.deform.size(); ++v) {
                const Vec2 a = from->deform[v], b = mb.to.deform[v];
                mb.to.deform[v] = { a.x + (b.x - a.x) * p, a.y + (b.y - a.y) * p };
            }
            Copy(mb.to, mb.shown[i]);   // in case the next frame interrupts this mix
        }
        Compose(data, t, mb.to, mb.weightTurn[i], pose);
    }
}

} // namespace Skeletons
} // namespace Zhenzhu
