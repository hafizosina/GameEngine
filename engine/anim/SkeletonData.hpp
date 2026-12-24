#pragma once
#include "anim/Affine2.hpp"
#include "anim/AnimControllerData.hpp"
#include "anim/AnimCurve.hpp"
#include "resources/Handle.hpp"
#include "utils/Math2D.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Zhenzhu {

// ── SkeletonData ──────────────────────────────────────────────────────────────────────────────
// A skeleton definition: bones, slots, attachments, skins, events and animations. Immutable and
// shared: loaded once per asset ID (SkeletonLibrary) and pointed at by every Skeleton2D using it.
//
// Format-neutral: this is the engine's internal model, not a file format. Our JSON
// (docs/guide/animation.md) loads into it; a later importer (e.g. Spine JSON) would too.
// Every name is resolved to an index at load — nothing looks up a string per frame.
//
// Space: engine space — y down, angles in degrees growing clockwise on screen, key times in
// SECONDS. Bones are stored parent-first, so world transforms are one linear pass.

// Local transform of a bone (setup pose, or the animated pose).
struct BoneTransform {
    float x = 0.f, y = 0.f;            // position in the parent bone's space
    float rotation = 0.f;              // degrees
    float scaleX = 1.f, scaleY = 1.f;  // X = along the bone (stretch), Y = across it
    float shearX = 0.f, shearY = 0.f;  // degrees
};

// What a bone takes from its parent's world transform.
enum class BoneInherit : uint8_t {
    Normal,               // everything: translation, rotation, scale, shear, reflection
    OnlyTranslation,      // position only; own rotation / scale are world values
    NoRotation,           // parent's scale (and shear-free part), not its rotation or reflection
    NoScale,              // parent's rotation (and reflection), not its scale or shear
    NoScaleOrReflection,  // parent's rotation only
};

struct BoneData {
    std::string   name;
    int16_t       parent  = -1;        // index into bones (always < own index), -1 = root
    float         length  = 0.f;       // for the debug overlay and future IK; not a transform
    BoneTransform setup;
    BoneInherit   inherit = BoneInherit::Normal;
};

// A draw-order position on a bone. Slot index order = setup draw order (first = back).
struct SlotData {
    std::string name;
    uint16_t    bone       = 0;
    int16_t     attachment = -1;                    // setup attachment: index into attachmentNames, -1 = none
    Color4      color      = { 255, 255, 255, 255 };
};

// What a slot draws. A region is one textured quad, rigid on its slot's bone (drawn as a 4-vertex
// mesh, so shear and non-uniform scale of the bone draw correctly). With `mesh` >= 0 it is a
// deformable mesh instead: only name, texture, src and color apply, the rest is in MeshData.
struct AttachmentData {
    std::string   name;                 // attachment name (as keyed in the skin)
    int16_t       mesh = -1;            // index into SkeletonData::meshes, -1 = region
    TextureHandle texture;
    Rect          src;                  // texture pixels
    float         x = 0.f, y = 0.f;     // pivot position in bone space
    float         rotation = 0.f;       // degrees, in bone space
    float         scaleX = 1.f, scaleY = 1.f;
    float         width = 0.f, height = 0.f;   // drawn size before scale (defaults to src size)
    Vec2          pivot = { 0.5f, 0.5f };      // 0..1 inside the rect: the point placed at (x, y)
    Color4        color = { 255, 255, 255, 255 };
    // Derived at load: corners in bone space and their texture-pixel UVs, in the order
    // top-left, top-right, bottom-right, bottom-left (of the src rect).
    Vec2          corners[4] = {};
    Vec2          uvs[4]     = {};
};

// Textured triangles that bend with several bones (linear blend skinning, on the CPU at submit).
// Vertices are drawn in one picture space: the slot bone's space at bind time. Each mesh bone has
// a bind matrix (picture space → that bone's space), so at runtime
//     p = Σ weight · World(bone) · bind(bone) · (vertex + deform offset)
// The bind pose is the setup pose unless the file places a bone explicitly: a limb is drawn
// straight even when the setup pose has the knee bent.
struct MeshData {
    static constexpr int kMaxBones      = 16;     // per mesh (the skinning matrices sit on the stack)
    static constexpr int kMaxInfluences = 4;      // per vertex
    static constexpr int kMaxVertices   = 2048;
    static constexpr int kMaxTriangles  = 4096;

    struct Bone      { uint16_t bone = 0; Affine2 bind; };
    struct Influence { uint16_t bone = 0; float weight = 0.f; };   // bone = index into `bones`

    std::vector<Vec2>      vertices;          // picture space
    std::vector<Vec2>      uvs;               // texture pixels
    std::vector<uint16_t>  triangles;         // 3 per triangle
    std::vector<Bone>      bones;
    std::vector<uint32_t>  influenceStart;    // vertex count + 1: vertex v uses [v, v + 1)
    std::vector<Influence> influences;        // weights of a vertex add up to 1
    int                    deformStart = -1;  // first offset in SkeletonPose::deform, -1 = never deformed
};

// The vertex offsets of one deformable (slot, attachment name): a span of SkeletonPose::deform.
// Every mesh a skin puts there has the same vertex count, so an outfit deforms like the original.
struct DeformSpan {
    uint16_t slot  = 0;
    uint16_t name  = 0;     // attachment name index
    uint32_t start = 0;
    uint32_t count = 0;     // vertices
};

// A set of attachments per slot. perSlot[slot] maps attachment name index → attachment index.
// Lookups are a short scan of ints (a slot holds a handful of attachments).
// `attachment == kHidden` (a JSON null) means "this skin hides that attachment".
//
// Facing variants (top-down front / back / side): `facingEntries` replace the facing-neutral
// entries while that facing is active (Skeletons::SetFacing). Several skins combine per instance
// (base outfit + hat layer): see Skeleton2D::skins and Skeletons::SetSkins.
struct SkinData {
    static constexpr uint16_t kHidden = 0xFFFF;
    struct Entry       { uint16_t name; uint16_t attachment; };
    struct FacingEntry { uint16_t facing; uint16_t slot; uint16_t name; uint16_t attachment; };
    std::string                     name;
    std::vector<std::vector<Entry>> perSlot;         // size = slot count; facing-neutral
    std::vector<FacingEntry>        facingEntries;   // per facing (index into SkeletonData::facings)

    // Attachment index, -1 = this skin has nothing for (slot, name), -2 = it hides it.
    int Find(uint16_t slot, int nameIndex) const {
        if (nameIndex < 0 || slot >= perSlot.size()) return -1;
        for (const Entry& e : perSlot[slot])
            if (e.name == nameIndex) return e.attachment == kHidden ? -2 : (int)e.attachment;
        return -1;
    }
    // True if the skin names (slot, name) in any facing (also as hidden).
    bool Mentions(uint16_t slot, int nameIndex) const {
        if (Find(slot, nameIndex) != -1) return true;
        for (const FacingEntry& e : facingEntries)
            if (e.slot == slot && e.name == nameIndex) return true;
        return false;
    }
};

// A named combination of skins (outfit + hat ...), applied with Skeletons::SetSkinSet.
struct SkinSetData {
    static constexpr int kMaxSkins = 4;     // = Skeleton2D::kMaxSkins
    std::string          name;
    std::vector<int16_t> skins;             // indices into SkeletonData::skins, back to front
};

// A named point on a bone (hand, muzzle, hat anchor): where game code attaches a weapon sprite,
// spawns a muzzle flash or a bullet. Skeletons::SocketWorld gives its world position / rotation.
struct SocketData {
    std::string name;
    uint16_t    bone = 0;
    float       x = 0.f, y = 0.f;   // in bone space
    float       rotation = 0.f;     // degrees, in bone space
};

// Which bones a track or controller layer affects, and how much ("upper body").
struct BoneMaskData {
    std::string        name;
    std::vector<float> weights;     // per bone, 0..1
};

// Defaults for an event; keys may override the values.
struct EventData {
    std::string name;
    int         intValue   = 0;
    float       floatValue = 0.f;
    std::string stringValue;
};

// ── Animation timelines ───────────────────────────────────────────────────────────────────────
// Keys in seconds, strictly increasing. curves[i] shapes the move from key i to key i + 1.
// Before the first key a timeline does nothing (setup pose); after the last key it holds it.

enum class BoneTimelineType : uint8_t {
    Rotate,      // value[0]: degrees ADDED to the setup rotation
    Translate,   // value[0..1]: x, y ADDED to the setup position
    Scale,       // value[0..1]: x, y MULTIPLYING the setup scale
    Shear,       // value[0..1]: x, y degrees ADDED to the setup shear
};

struct BoneTimeline {
    BoneTimelineType       type = BoneTimelineType::Rotate;
    uint16_t               bone = 0;
    std::vector<float>     times;
    std::vector<float>     values;    // 2 per key (rotate uses the first)
    std::vector<AnimCurve> curves;
};

struct SlotAttachmentTimeline {   // always stepped
    uint16_t             slot = 0;
    std::vector<float>   times;
    std::vector<int16_t> names;    // attachment name index, -1 = hide
};

struct SlotColorTimeline {
    uint16_t               slot = 0;
    std::vector<float>     times;
    std::vector<float>     rgba;   // 4 per key, 0..1 (replaces the setup colour)
    std::vector<AnimCurve> curves;
};

// Moves single vertices of a mesh (a blink, a grimace, cloth): offsets in the mesh's picture space,
// added before skinning, so they turn and stretch with the bones.
struct DeformTimeline {
    uint16_t               span = 0;    // index into SkeletonData::deforms
    std::vector<float>     times;
    std::vector<Vec2>      offsets;     // span.count per key
    std::vector<AnimCurve> curves;
};

struct DrawOrderKey {              // stepped
    float                 time = 0.f;
    std::vector<uint16_t> order;   // slot indices back to front; empty = setup order
};

struct EventKey {
    float       time       = 0.f;
    uint16_t    event      = 0;    // index into SkeletonData::events
    int         intValue   = 0;
    float       floatValue = 0.f;
    std::string stringValue;
};

struct AnimationData {
    std::string                         name;
    float                               duration = 0.f;   // seconds (last key, or the file's "duration" if longer)
    std::vector<BoneTimeline>           bones;
    std::vector<SlotAttachmentTimeline> attachments;
    std::vector<SlotColorTimeline>      colors;
    std::vector<DeformTimeline>         deforms;
    std::vector<DrawOrderKey>           drawOrder;
    std::vector<EventKey>               events;           // sorted by time
};

// ── IK constraints ────────────────────────────────────────────────────────────────────────────
// Applied in the world pass, after the plain parent-first pass, in `SkeletonData::ik` order; each
// rewrites its bones' rotation (and scale, for stretch) and the bones from `bones[0]` on are
// recomputed, so children of the constrained bones follow the corrected transforms.
//
//   one bone  (bones = [A])     — aim: A's X axis points at the target; stretch / compress scale A
//                                 along X so its tip (length) lands on the target.
//   two bones (bones = [A, B])  — B must be a direct child of A. B's tip (B's length along its X)
//                                 lands on the target; the elbow bends to the bendPositive side
//                                 (positive = B rotated clockwise on screen from the straight
//                                 chain, in A's parent space — a mirrored parent mirrors it).
//                                 Out of reach: the chain points straight at the target, and with
//                                 `stretch` A scales along X (the whole straight chain lengthens)
//                                 until the tip reaches it, capped by maxStretch. `compress` is
//                                 one-bone only.
// The target is a bone (its world origin) or, at runtime, a point from SkeletonTargets. `mix`
// blends rotation and scale from the animated pose (0) to the solved one (1).
struct IkConstraintData {
    std::string name;
    int16_t     bones[2]     = { -1, -1 };   // [A] or [A, B]; bones[1] = -1 for one-bone
    int16_t     target       = -1;           // bone index, -1 = runtime target only
    float       mix          = 1.f;          // 0..1
    float       maxStretch   = 0.f;          // scale cap for stretch (e.g. 1.5); 0 = no cap
    bool        bendPositive = true;
    bool        stretch      = false;
    bool        compress     = false;        // one-bone only
    bool        uniform      = false;        // stretch / compress scale Y too (keeps proportions)
    int         order        = 0;            // load-time sort key (default: file position)

    bool IsTwoBone() const { return bones[1] >= 0; }
};

struct SkeletonData {
    std::string                     name;             // asset ID it was loaded from
    std::vector<BoneData>           bones;            // parent-first
    std::vector<IkConstraintData>   ik;               // application order
    std::vector<SlotData>           slots;            // setup draw order
    std::vector<std::string>        attachmentNames;  // interned; slots and keys refer by index
    std::vector<AttachmentData>     attachments;
    std::vector<MeshData>           meshes;
    std::vector<DeformSpan>         deforms;          // only what some animation deforms
    uint32_t                        deformVertices = 0;   // size of SkeletonPose::deform
    std::vector<SkinData>           skins;            // [0] = "default"
    std::vector<SkinSetData>        skinSets;
    std::vector<std::string>        facings;          // [0] = the default facing; empty = no facings
    std::vector<SocketData>         sockets;
    std::vector<BoneMaskData>       masks;
    std::vector<EventData>          events;
    std::vector<AnimationData>      animations;
    std::vector<AnimControllerData> controllers;

    // Every (slot, attachment name) pair any skin can fill, numbered: the per-instance attachment
    // table (SkeletonPose::attachments) has one entry per key. Keys of slot s are
    // [slotKeyStart[s], slotKeyStart[s + 1]), keyNames[k] = the name index. Built at load.
    std::vector<uint16_t>           slotKeyStart;     // slot count + 1
    std::vector<uint16_t>           keyNames;

    // Name → index (-1 if absent). Load-time / setup-time helpers: resolve once, keep the index.
    int FindBone(std::string_view n)       const { return Find(bones, n); }
    int FindSlot(std::string_view n)       const { return Find(slots, n); }
    int FindAnimation(std::string_view n)  const { return Find(animations, n); }
    int FindSkin(std::string_view n)       const { return Find(skins, n); }
    int FindEvent(std::string_view n)      const { return Find(events, n); }
    int FindIk(std::string_view n)         const { return Find(ik, n); }
    int FindSocket(std::string_view n)     const { return Find(sockets, n); }
    int FindMask(std::string_view n)       const { return Find(masks, n); }
    int FindSkinSet(std::string_view n)    const { return Find(skinSets, n); }
    int FindController(std::string_view n) const { return Find(controllers, n); }
    int FindFacing(std::string_view n) const {
        for (size_t i = 0; i < facings.size(); ++i)
            if (facings[i] == n) return (int)i;
        return -1;
    }
    int FindAttachmentName(std::string_view n) const {
        for (size_t i = 0; i < attachmentNames.size(); ++i)
            if (attachmentNames[i] == n) return (int)i;
        return -1;
    }

    // Key of (slot, attachment name index) in the attachment table, -1 if no skin has it.
    int AttachmentKey(uint16_t slot, int nameIndex) const {
        if (nameIndex < 0 || (size_t)slot + 1 >= slotKeyStart.size()) return -1;
        for (uint16_t k = slotKeyStart[slot]; k < slotKeyStart[(size_t)slot + 1]; ++k)
            if (keyNames[k] == nameIndex) return (int)k;
        return -1;
    }

    // Attachment drawn for (slot, attachment name index) with one `skin` over the default skin,
    // facing-neutral entries only (static lookups, tools). Instances draw from their attachment
    // table instead (Skeletons::SlotAttachment). -1 = nothing to draw.
    int ResolveAttachment(int skin, uint16_t slot, int nameIndex) const {
        if (nameIndex < 0 || skins.empty()) return -1;
        if (skin > 0 && skin < (int)skins.size()) {
            const int a = skins[(size_t)skin].Find(slot, nameIndex);
            if (a >= 0) return a;
            if (a == -2) return -1;
        }
        const int a = skins[0].Find(slot, nameIndex);
        return a >= 0 ? a : -1;
    }

private:
    template<typename V>
    static int Find(const V& v, std::string_view n) {
        for (size_t i = 0; i < v.size(); ++i)
            if (v[i].name == n) return (int)i;
        return -1;
    }
};

} // namespace Zhenzhu
