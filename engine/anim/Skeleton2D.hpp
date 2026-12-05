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
    std::vector<BoneTransform> local;       // per bone: animated local transform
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

} // namespace Zhenzhu
