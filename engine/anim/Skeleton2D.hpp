#pragma once
#include "anim/Affine2.hpp"
#include "anim/SkeletonData.hpp"
#include <cstdint>
#include <vector>

namespace Zhenzhu {

// ── Components for skeletal animation ─────────────────────────────────────────────────────────
// Pure data. Logic: Skeletons:: helpers (setup, play) and the systems in SkeletonSystems.hpp.
//
//   Skeleton2D  — which skeleton, its current pose, how it draws
//   AnimTracks  — what plays (track 0 only for now)
//   AnimEvents  — events fired this frame, polled like Contacts (fixed buffer, no allocation)
//   BoneOverrides   — procedural layer: per-bone scale / rotation on top of the animation
//   SkeletonTargets — runtime IK targets (point + mix + bend per constraint)
//
// Spawn:  auto& sk = reg.Emplace<Skeleton2D>(e);  Skeletons::Init(sk, library.Get(id));
//         auto& tr = reg.Emplace<AnimTracks>(e);  Skeletons::Play(tr, anim, AnimPlayMode::Loop);
//         reg.Emplace<AnimEvents>(e);              (only if something polls events)

// Per-slot state of the pose.
struct SlotPose {
    int16_t attachment = -1;                    // attachment name index (SkeletonData::attachmentNames), -1 = none
    Color4  color      = { 255, 255, 255, 255 };
};

// The pose of one skeleton instance. Buffers are sized once by Skeletons::Init (bone / slot count)
// and only overwritten afterwards: no allocation per frame.
struct SkeletonPose {
    std::vector<BoneTransform> local;       // per bone: animated local transform (sampling writes it)
    std::vector<BoneTransform> applied;     // per bone: what the world pass used — local × procedural
                                            // layer, then IK-corrected. Rewritten every world pass.
    std::vector<Affine2>       world;       // per bone: skeleton space (root of the entity = identity)
    std::vector<SlotPose>      slots;       // per slot
    std::vector<uint16_t>      drawOrder;   // slot indices, back to front
};

struct Skeleton2D {
    const SkeletonData* data = nullptr;     // SkeletonLibrary owns it; must outlive the entity
    SkeletonPose        pose;
    int16_t             skin       = 0;     // index into data->skins (0 = default)
    Color4              tint       = { 255, 255, 255, 255 };
    int16_t             layer      = 0;     // same meaning as Sprite::layer
    float               sortOffset = 0.f;   // added to the root y for sorting (like Sprite)
    bool                visible    = true;
};

// What a track does at the end of its animation.
enum class AnimPlayMode : uint8_t {
    Loop,   // wraps to the start; events fire once per pass
    Once,   // plays once, then the track empties (pose returns to setup)
    Hold,   // plays once, then holds the last frame
};

struct AnimTrack {
    int16_t      animation = -1;   // index into SkeletonData::animations, -1 = empty track
    float        time      = 0.f;  // seconds into the animation (0..duration)
    float        speed     = 1.f;  // ≥ 0
    AnimPlayMode mode      = AnimPlayMode::Loop;
    bool         paused    = false;
    bool         finished  = false; // Once / Hold reached the end
    uint32_t     loops     = 0;     // completed passes (Loop)
};

struct AnimTracks {
    static constexpr int kMaxTracks = 1;   // stage 2 (mixing) raises this
    AnimTrack track[kMaxTracks];
};

struct AnimEvent {
    uint16_t    event      = 0;      // index into SkeletonData::events
    int16_t     animation  = -1;
    float       time       = 0.f;    // key time in the animation
    int         intValue   = 0;
    float       floatValue = 0.f;
    const char* stringValue = "";    // points into the (immutable) SkeletonData
};

// Cleared and refilled every frame by SkeletonAnimSystem.
//   for (auto [e, ev] : reg.View<AnimEvents>().each())
//       for (int i = 0; i < ev.count; ++i) if (ev.events[i].event == m_FootstepEvent) ...
struct AnimEvents {
    static constexpr int MAX = 16;
    AnimEvent events[MAX];
    int       count   = 0;
    int       dropped = 0;           // events that did not fit this frame

    void Add(const AnimEvent& e) {
        if (count < MAX) events[count++] = e;
        else ++dropped;
    }
    void Clear() { count = 0; dropped = 0; }
};

// ── Procedural layer ──────────────────────────────────────────────────────────────────────────
// Applied by the world pass on top of the sampled pose, before IK (order: sample → procedural →
// world + IK → render). Each entry multiplies a bone's scaleX / scaleY and adds to its rotation.
// It never touches `pose.local`, so setting the same values every frame does not accumulate.
// Game code drives it (landing squash from velocity, breathing, jiggle with a SpringFloat); the
// engine only applies it.
//   auto& o = reg.Emplace<BoneOverrides>(e);
//   o.SetSquash(m_RootBone, s);                 // s = 0.3: 30 % flatter, wider by the same area
struct BoneOverride {
    int16_t bone     = -1;
    float   scaleX   = 1.f;   // × along the bone
    float   scaleY   = 1.f;   // × across the bone
    float   rotation = 0.f;   // degrees added
};

struct BoneOverrides {
    static constexpr int   MAX        = 8;
    static constexpr float kMaxSquash = 0.9f;   // 1 - s stays ≥ 0.1

    BoneOverride entries[MAX];
    int          count   = 0;
    int          dropped = 0;   // Set calls that did not fit

    // Volume-preserving squash: scaleY = 1 - s, scaleX = 1 / (1 - s), so scaleX · scaleY = 1.
    // s > 0 flattens across the bone and widens along it; s < 0 does the opposite (stretch).
    static Vec2 Squash(float s) {
        if (s > kMaxSquash) s = kMaxSquash;
        const float y = 1.f - s;
        return { 1.f / y, y };
    }

    BoneOverride* Find(int bone) {
        for (int i = 0; i < count; ++i) if (entries[i].bone == bone) return &entries[i];
        return nullptr;
    }
    // Adds or replaces the entry for `bone`. False when full (counted in `dropped`).
    bool Set(int bone, float scaleX, float scaleY, float rotation = 0.f) {
        BoneOverride* o = Find(bone);
        if (!o) {
            if (count >= MAX) { ++dropped; return false; }
            o = &entries[count++];
        }
        *o = { (int16_t)bone, scaleX, scaleY, rotation };
        return true;
    }
    bool SetSquash(int bone, float s, float rotation = 0.f) {
        const Vec2 k = Squash(s);
        return Set(bone, k.x, k.y, rotation);
    }
    void Remove(int bone) {
        for (int i = 0; i < count; ++i)
            if (entries[i].bone == bone) { entries[i] = entries[--count]; return; }
    }
    void Clear() { count = 0; dropped = 0; }
};

// ── Runtime IK targets ────────────────────────────────────────────────────────────────────────
// Per constraint (index into SkeletonData::ik): a target point in SKELETON space (the entity root
// removed — Skeletons::WorldToSkeleton converts a world point), the mix, and optionally the bend
// side. Without an entry a constraint uses its data (target bone, mix, bendPositive); a constraint
// with neither a target bone nor a point does nothing.
//   auto& t = reg.Emplace<SkeletonTargets>(e);
//   t.Set(m_AimIk, Skeletons::WorldToSkeleton(root, aimPoint));   // aim the arm, mix 1
//   t.SetMix(m_FootIk, 0.f);                                      // turn a constraint off
struct IkTarget {
    int16_t constraint = -1;
    bool    hasPoint   = false;   // false: the data's target bone
    Vec2    point      = {};      // skeleton space
    float   mix        = 1.f;     // replaces the data mix (0..1)
    int8_t  bend       = 0;       // 0 = data bendPositive, +1 = positive, -1 = negative
};

struct SkeletonTargets {
    static constexpr int MAX = 4;
    IkTarget entries[MAX];
    int      count   = 0;
    int      dropped = 0;

    IkTarget* Find(int constraint) {
        for (int i = 0; i < count; ++i) if (entries[i].constraint == constraint) return &entries[i];
        return nullptr;
    }
    const IkTarget* Find(int constraint) const {
        for (int i = 0; i < count; ++i) if (entries[i].constraint == constraint) return &entries[i];
        return nullptr;
    }
    // Entry for `constraint`, created with the data's values (no point, mix 1) if absent.
    IkTarget* Get(int constraint) {
        if (IkTarget* t = Find(constraint)) return t;
        if (count >= MAX) { ++dropped; return nullptr; }
        IkTarget& t = entries[count++];
        t = {};
        t.constraint = (int16_t)constraint;
        return &t;
    }
    bool Set(int constraint, Vec2 point, float mix = 1.f) {
        IkTarget* t = Get(constraint);
        if (!t) return false;
        t->hasPoint = true;
        t->point    = point;
        t->mix      = mix;
        return true;
    }
    bool SetMix(int constraint, float mix) {
        IkTarget* t = Get(constraint);
        if (t) t->mix = mix;
        return t != nullptr;
    }
    bool SetBend(int constraint, bool positive) {
        IkTarget* t = Get(constraint);
        if (t) t->bend = positive ? 1 : -1;
        return t != nullptr;
    }
    void Remove(int constraint) {
        for (int i = 0; i < count; ++i)
            if (entries[i].constraint == constraint) { entries[i] = entries[--count]; return; }
    }
    void Clear() { count = 0; dropped = 0; }
};

} // namespace Zhenzhu
