// Skeletal animation stage 1: bone world transforms per inherit mode, curve sampling, track
// timing and events, JSON validation, mesh submission and allocation. Headless: no window, no GPU.
#include "Test.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonLoader.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "anim/SkeletonSystems.hpp"
#include <cmath>
#include <string>
#include <vector>

using namespace Zhenzhu;

namespace {

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

bool MatrixNear(const Affine2& m, float a, float b, float c, float d, float x, float y,
                float eps = 1e-4f) {
    return Near(m.a, a, eps) && Near(m.b, b, eps) && Near(m.c, c, eps) && Near(m.d, d, eps) &&
           Near(m.x, x, eps) && Near(m.y, y, eps);
}

std::string Show(const Affine2& m) {
    return "{" + std::to_string(m.a) + ", " + std::to_string(m.b) + ", " + std::to_string(m.c) + ", "
         + std::to_string(m.d) + " | " + std::to_string(m.x) + ", " + std::to_string(m.y) + "}";
}

#define CHECK_MATRIX(m, a, b, c, d, x, y)                                                     \
    do {                                                                                      \
        if (!MatrixNear((m), (a), (b), (c), (d), (x), (y)))                                   \
            ZhenzhuTest::ReportFailure(__FILE__, __LINE__, std::string(#m " = ") + Show(m)   \
                + " want {" #a ", " #b ", " #c ", " #d " | " #x ", " #y "}");                 \
    } while (0)

SkeletonTexture FakeTexture(const std::string&) {
    SkeletonTexture t;
    t.handle = { 1, 1 };
    t.size   = { 64.f, 32.f };
    return t;
}

SkeletonLoadResult Load(const std::string& text) {
    return LoadSkeletonJsonText(text, "test.rig", FakeTexture);
}

bool HasError(const SkeletonLoadResult& r, const std::string& needle) {
    for (const auto& e : r.errors)
        if (e.find(needle) != std::string::npos && e.find("test.rig") != std::string::npos) return true;
    return false;
}

BoneTransform Local(float x, float y, float rot, float sx = 1.f, float sy = 1.f) {
    BoneTransform t;
    t.x = x; t.y = y; t.rotation = rot; t.scaleX = sx; t.scaleY = sy;
    return t;
}

// One bone, one 1 s animation "loop" with events at 0, 0.3 and 0.95 and a 0→90° rotation.
const char* kEventRig = R"({
  "bones": [ { "name": "root" } ],
  "events": { "hit": { "int": 7 }, "step": {} },
  "animations": {
    "loop": {
      "duration": 1.0,
      "bones": { "root": { "rotate": [ { "time": 0, "value": 0 }, { "time": 1, "value": 90 } ] } },
      "events": [ { "time": 0.0, "name": "step" },
                  { "time": 0.3, "name": "hit", "string": "left" },
                  { "time": 0.95, "name": "step" } ]
    }
  }
})";

struct EventRig {
    std::unique_ptr<SkeletonData> data;
    Registry   reg;
    Entity     e{};
    SkeletonAnimSystem  anim;
    SkeletonWorldSystem world;
    int        fired = 0;   // events seen so far

    explicit EventRig(AnimPlayMode mode = AnimPlayMode::Loop) {
        auto r = Load(kEventRig);
        data = std::move(r.data);
        e = reg.CreateEntity();
        Skeletons::Init(reg.Emplace<Skeleton2D>(e), data.get());
        Skeletons::Play(reg.Emplace<AnimTracks>(e), data ? data->FindAnimation("loop") : -1, mode);
        reg.Emplace<AnimEvents>(e);
    }
    int Step(float dt) {   // events fired by this update
        anim.Update(reg, dt);
        world.Update(reg, dt);
        int n = reg.Get<AnimEvents>(e).count;
        fired += n;
        return n;
    }
    AnimTrack& Track() { return reg.Get<AnimTracks>(e).track[0]; }
    const BoneTransform& Root() { return reg.Get<Skeleton2D>(e).pose.local[0]; }
};

} // namespace

// ── World transforms ─────────────────────────────────────────────────────────────────────────

TEST(AnimBoneWorldRoot) {
    // Root: rotation 90°, scale (2, 1) at (5, 7). X axis = (cos 90, sin 90)·2, Y axis = (cos 180, sin 180)·1.
    Affine2 w = Skeletons::BoneWorld(nullptr, Local(5.f, 7.f, 90.f, 2.f, 1.f), BoneInherit::Normal);
    CHECK_MATRIX(w, 0.f, -1.f, 2.f, 0.f, 5.f, 7.f);
    // Shear: shearX tilts the X axis, shearY the Y axis.
    BoneTransform s = Local(0.f, 0.f, 0.f);
    s.shearY = 45.f;
    Affine2 sh = Skeletons::BoneWorld(nullptr, s, BoneInherit::Normal);
    CHECK_MATRIX(sh, 1.f, std::cos(135.f * 3.14159265f / 180.f), 0.f, std::sin(135.f * 3.14159265f / 180.f), 0.f, 0.f);
}

TEST(AnimBoneWorldNormalNonUniformParent) {
    // Parent scale (2, 1), child at x = 10 rotated 90°: child X axis = P·(0, 1) = (0, 1),
    // Y axis = P·(-1, 0) = (-2, 0); position = P·(10, 0) = (20, 0).
    const Affine2 P = { 2.f, 0.f, 0.f, 1.f, 0.f, 0.f };
    Affine2 w = Skeletons::BoneWorld(&P, Local(10.f, 0.f, 90.f), BoneInherit::Normal);
    CHECK_MATRIX(w, 0.f, -2.f, 1.f, 0.f, 20.f, 0.f);
    // Rotated non-uniform parent (rotation 30, scale (2, 1)), child rotated 60: Normal = P · L.
    const Affine2 P2 = Skeletons::BoneWorld(nullptr, Local(3.f, 4.f, 30.f, 2.f, 1.f), BoneInherit::Normal);
    const Affine2 L  = Skeletons::BoneWorld(nullptr, Local(5.f, 0.f, 60.f), BoneInherit::Normal);
    const Affine2 want = P2 * L;
    Affine2 w2 = Skeletons::BoneWorld(&P2, Local(5.f, 0.f, 60.f), BoneInherit::Normal);
    CHECK_MATRIX(w2, want.a, want.b, want.c, want.d, want.x, want.y);
    // Skewed: the axes are no longer perpendicular (that is what the other modes avoid).
    CHECK(std::fabs(w2.a * w2.b + w2.c * w2.d) > 0.1f);
}

TEST(AnimBoneWorldOnlyTranslation) {
    const Affine2 P = { 0.f, -1.f, 2.f, 0.f, 5.f, 7.f };   // rotation 90, scale (2, 1), at (5, 7)
    Affine2 w = Skeletons::BoneWorld(&P, Local(10.f, 0.f, 90.f), BoneInherit::OnlyTranslation);
    // Own rotation only; position through the parent: (5, 7) + 10·(0, 2) = (5, 27).
    CHECK_MATRIX(w, 0.f, -1.f, 1.f, 0.f, 5.f, 27.f);
}

TEST(AnimBoneWorldNoRotation) {
    // Uniform parent: rotation 90, scale 2. The child keeps its own (zero) rotation, takes scale 2.
    const Affine2 P = { 0.f, -2.f, 2.f, 0.f, 0.f, 0.f };
    Affine2 w = Skeletons::BoneWorld(&P, Local(0.f, 0.f, 0.f), BoneInherit::NoRotation);
    CHECK_MATRIX(w, 2.f, 0.f, 0.f, 2.f, 0.f, 0.f);
    // Non-uniform parent (rotation 90, scale (2, 1)): the parent rebuilt without rotation is
    // X = |X_p| = 2 along the parent's old X, Y = det / |X_p| = 1. Undoing the 90° maps the child's
    // world X onto the parent's Y length: {1, 0, 0, 2}.
    const Affine2 Q = { 0.f, -1.f, 2.f, 0.f, 0.f, 0.f };
    Affine2 w2 = Skeletons::BoneWorld(&Q, Local(0.f, 0.f, 0.f), BoneInherit::NoRotation);
    CHECK_MATRIX(w2, 1.f, 0.f, 0.f, 2.f, 0.f, 0.f);
    // Child rotation survives: rotation 30 under any rotated uniform parent = rotation 30, scale 2.
    Affine2 w3 = Skeletons::BoneWorld(&P, Local(0.f, 0.f, 30.f), BoneInherit::NoRotation);
    const float c30 = std::cos(30.f * 3.14159265f / 180.f), s30 = 0.5f;
    CHECK_MATRIX(w3, 2.f * c30, -2.f * s30, 2.f * s30, 2.f * c30, 0.f, 0.f);
}

TEST(AnimBoneWorldNoScale) {
    // Parent scale (2, 1), child rotated 45 with NoScale: direction = normalised P·(cos 45, sin 45)
    // = (2, 1)/√5, unit length, Y perpendicular: a pure rotation by atan(1/2).
    const Affine2 P = { 2.f, 0.f, 0.f, 1.f, 0.f, 0.f };
    Affine2 w = Skeletons::BoneWorld(&P, Local(10.f, 0.f, 45.f), BoneInherit::NoScale);
    const float c = 2.f / std::sqrt(5.f), s = 1.f / std::sqrt(5.f);
    CHECK_MATRIX(w, c, -s, s, c, 20.f, 0.f);
    // Mirrored parent (scale.x = -1): NoScale keeps the reflection, NoScaleOrReflection drops it.
    const Affine2 M = { -1.f, 0.f, 0.f, 1.f, 0.f, 0.f };
    Affine2 keep = Skeletons::BoneWorld(&M, Local(0.f, 0.f, 0.f), BoneInherit::NoScale);
    CHECK_MATRIX(keep, -1.f, 0.f, 0.f, 1.f, 0.f, 0.f);
    CHECK(keep.Determinant() < 0.f);
    Affine2 drop = Skeletons::BoneWorld(&M, Local(0.f, 0.f, 0.f), BoneInherit::NoScaleOrReflection);
    CHECK_MATRIX(drop, -1.f, 0.f, 0.f, -1.f, 0.f, 0.f);
    CHECK(drop.Determinant() > 0.f);
    // Own scale still applies: scaleX 1.5 along the direction.
    Affine2 own = Skeletons::BoneWorld(&P, Local(0.f, 0.f, 0.f, 1.5f, 1.f), BoneInherit::NoScale);
    CHECK_MATRIX(own, 1.5f, 0.f, 0.f, 1.f, 0.f, 0.f);
}

TEST(AnimUpdateWorldParentFirstChain) {
    // root → arm (x 10, rot 90) → hand (x 5): hand at (0, 0) + 10·(1,0) then 5·(0,1) = (10, 5).
    auto r = Load(R"({ "bones": [ { "name": "hand", "parent": "arm", "x": 5 },
                                  { "name": "root" },
                                  { "name": "arm", "parent": "root", "x": 10, "rotation": 90 } ] })");
    CHECK(r.errors.empty());
    if (!r.data) return;
    // Stored parent-first even though the file lists the hand first.
    CHECK_EQ(r.data->bones[0].name, std::string("root"));
    CHECK_EQ(r.data->FindBone("hand"), 2);
    Skeleton2D sk;
    Skeletons::Init(sk, r.data.get());
    const Affine2& hand = sk.pose.world[2];
    CHECK(Near(hand.x, 10.f) && Near(hand.y, 5.f));
}

// ── Curves ───────────────────────────────────────────────────────────────────────────────────

TEST(AnimCurveSampling) {
    CHECK(Near(AnimCurves::Apply(AnimCurve::Linear(), 0.5f), 0.5f));
    CHECK(Near(AnimCurves::Apply(AnimCurve::Linear(), 0.f), 0.f));
    CHECK(Near(AnimCurves::Apply(AnimCurve::Linear(), 1.f), 1.f));
    CHECK(Near(AnimCurves::Apply(AnimCurve::Stepped(), 0.99f), 0.f));
    CHECK(Near(AnimCurves::Apply(AnimCurve::Stepped(), 1.f), 1.f));

    const AnimCurve ease = AnimCurve::Bezier(0.42f, 0.f, 0.58f, 1.f);   // symmetric ease-in-out
    CHECK(Near(AnimCurves::Apply(ease, 0.f), 0.f));
    CHECK(Near(AnimCurves::Apply(ease, 1.f), 1.f));
    CHECK(Near(AnimCurves::Apply(ease, 0.5f), 0.5f, 1e-3f));
    CHECK(AnimCurves::Apply(ease, 0.2f) < 0.2f);   // slow start
    const AnimCurve easeIn = AnimCurve::Bezier(0.42f, 0.f, 1.f, 1.f);
    CHECK(AnimCurves::Apply(easeIn, 0.5f) < 0.5f);
    bool monotonic = true;
    float prev = -1.f;
    for (int i = 0; i <= 100; ++i) {
        float v = AnimCurves::Apply(ease, (float)i / 100.f);
        if (v < prev - 1e-6f) monotonic = false;
        prev = v;
    }
    CHECK(monotonic);

    // Keys: stepped holds, linear interpolates, before the first key = first value, after = last.
    const float times[]  = { 0.f, 1.f, 2.f };
    const float values[] = { 0.f, 10.f, 30.f };
    const AnimCurve curves[] = { AnimCurve::Stepped(), AnimCurve::Linear(), AnimCurve::Linear() };
    CHECK(Near(Skeletons::SampleKeys(times, values, 1, curves, 3, 0.9f, 0), 0.f));
    CHECK(Near(Skeletons::SampleKeys(times, values, 1, curves, 3, 1.5f, 0), 20.f));
    CHECK(Near(Skeletons::SampleKeys(times, values, 1, curves, 3, 5.f, 0), 30.f));
}

TEST(AnimTimelinesRelativeToSetup) {
    auto r = Load(R"({
      "bones": [ { "name": "root", "rotation": 10, "scaleX": 2, "x": 1 } ],
      "slots": [ { "name": "s", "bone": "root", "attachment": "a", "color": "#ffffffff" } ],
      "skins": [ { "name": "default", "attachments": { "s": {
          "a": { "texture": "tex" }, "b": { "texture": "tex", "src": [0, 0, 8, 8] } } } } ],
      "animations": { "x": {
        "bones": { "root": {
            "rotate":    [ { "time": 0, "value": 5 } ],
            "translate": [ { "time": 0, "x": 3, "y": 4 } ],
            "scale":     [ { "time": 0, "x": 1.5, "y": 0.5 } ],
            "shear":     [ { "time": 0, "x": 0, "y": 20 } ] } },
        "slots": { "s": { "attachment": [ { "time": 0.5, "name": "b" } ],
                          "color": [ { "time": 0, "color": "#ff000080" } ] } } } }
    })");
    CHECK(r.errors.empty());
    if (!r.data) return;
    Skeleton2D sk;
    Skeletons::Init(sk, r.data.get());
    const AnimationData& a = r.data->animations[0];
    Skeletons::SetToSetupPose(*r.data, sk.pose);
    Skeletons::ApplyAnimation(*r.data, a, 0.25f, sk.pose);
    const BoneTransform& b = sk.pose.local[0];
    CHECK(Near(b.rotation, 15.f));
    CHECK(Near(b.x, 4.f) && Near(b.y, 4.f));
    CHECK(Near(b.scaleX, 3.f) && Near(b.scaleY, 0.5f));
    CHECK(Near(b.shearY, 20.f));
    CHECK_EQ(sk.pose.slots[0].attachment, (int16_t)r.data->FindAttachmentName("a"));   // before 0.5
    CHECK_EQ((int)sk.pose.slots[0].color.r, 255);
    CHECK_EQ((int)sk.pose.slots[0].color.g, 0);
    CHECK_EQ((int)sk.pose.slots[0].color.a, 128);
    Skeletons::SetToSetupPose(*r.data, sk.pose);
    Skeletons::ApplyAnimation(*r.data, a, 0.5f, sk.pose);
    CHECK_EQ(sk.pose.slots[0].attachment, (int16_t)r.data->FindAttachmentName("b"));
    // Region defaults: src = whole texture (64×32), size = src size, pivot centred.
    const RegionAttachment& ra = r.data->attachments[0];
    CHECK(Near(ra.corners[0].x, -32.f) && Near(ra.corners[0].y, -16.f));
    CHECK(Near(ra.corners[2].x, 32.f) && Near(ra.corners[2].y, 16.f));
    CHECK(Near(ra.uvs[2].x, 64.f) && Near(ra.uvs[2].y, 32.f));
}

// ── Tracks and events ────────────────────────────────────────────────────────────────────────

TEST(AnimEventsExactlyOnceFixedDt) {
    // 3.1667 s of a 1 s loop with events at 0, 0.3, 0.95: passes 0-2 give 3 each, pass 3 gives
    // the one at 3.0 → 10, whatever the frame rate.
    for (int hz : { 60, 144 }) {
        EventRig rig;
        CHECK(rig.data != nullptr);
        if (!rig.data) return;
        const float dt = 1.f / (float)hz;
        const int steps = 3 * hz + hz / 6;
        for (int i = 0; i < steps; ++i) rig.Step(dt);
        CHECK_EQ(rig.fired, 10);
        CHECK_EQ(rig.Track().loops, 3u);
    }
}

TEST(AnimEventsExactlyOnceAcrossHitch) {
    EventRig rig;
    if (!rig.data) { CHECK(false); return; }
    int before = 0;
    for (int i = 0; i < 42; ++i) before += rig.Step(1.f / 60.f);   // t = 0.7: events 0 and 0.3
    CHECK_EQ(before, 2);
    CHECK(rig.Track().time > 0.69f && rig.Track().time < 0.71f);
    // 0.5 s hitch across the loop boundary: 0.95 (this pass) and 0 (next pass), each once.
    const int n = rig.Step(0.5f);
    CHECK_EQ(n, 2);
    const AnimEvents& ev = rig.reg.Get<AnimEvents>(rig.e);
    if (n == 2) {
        CHECK(Near(ev.events[0].time, 0.95f));
        CHECK(Near(ev.events[1].time, 0.f));
    }
    CHECK_EQ(rig.Track().loops, 1u);
    CHECK(Near(rig.Track().time, 0.2f, 1e-3f));
    // Next frames continue normally: 0.3 fires once, nothing twice.
    int after = 0;
    for (int i = 0; i < 12; ++i) after += rig.Step(1.f / 60.f);   // to t = 0.4
    CHECK_EQ(after, 1);
    // A huge frame spanning two whole passes: [0.4, 1] + [0, 1] + [0, 0.9): 1 + 3 + 2 = 6.
    CHECK_EQ(rig.Step(2.5f), 6);
    CHECK_EQ(rig.Track().loops, 3u);
}

TEST(AnimEventValues) {
    EventRig rig2;
    if (!rig2.data) { CHECK(false); return; }
    rig2.Step(0.f);
    rig2.Step(0.31f);   // [0, 0.31): step at 0, hit at 0.3
    const AnimEvents& e2 = rig2.reg.Get<AnimEvents>(rig2.e);
    CHECK_EQ(e2.count, 2);
    if (e2.count == 2) {
        CHECK_EQ((int)e2.events[1].event, rig2.data->FindEvent("hit"));
        CHECK_EQ(e2.events[1].intValue, 7);                      // default from "events"
        CHECK_EQ(std::string(e2.events[1].stringValue), std::string("left"));   // key override
    }
}

TEST(AnimPlayModesAtEnd) {
    {   // Loop: wraps, keeps sampling.
        EventRig rig(AnimPlayMode::Loop);
        rig.Step(1.25f);
        CHECK(Near(rig.Track().time, 0.25f));
        CHECK(Near(rig.Root().rotation, 22.5f));
        CHECK(!rig.Track().finished);
    }
    {   // Hold: stops on the last frame.
        EventRig rig(AnimPlayMode::Hold);
        rig.Step(0.5f);
        rig.Step(1.0f);
        CHECK(rig.Track().finished);
        CHECK(Near(rig.Track().time, 1.f));
        CHECK(Near(rig.Root().rotation, 90.f));
        CHECK_EQ(rig.fired, 3);
        rig.Step(1.0f);                       // nothing more fires
        CHECK_EQ(rig.fired, 3);
        CHECK(Near(rig.Root().rotation, 90.f));
    }
    {   // Once: track empties at the end, pose back to setup.
        EventRig rig(AnimPlayMode::Once);
        rig.Step(0.5f);
        CHECK(Near(rig.Root().rotation, 45.f));
        rig.Step(1.0f);
        CHECK(rig.Track().finished);
        CHECK_EQ((int)rig.Track().animation, -1);
        CHECK(Near(rig.Root().rotation, 0.f));
        CHECK_EQ(rig.fired, 3);
    }
    {   // Paused: time and pose stay.
        EventRig rig;
        rig.Step(0.5f);
        rig.Track().paused = true;
        rig.Step(0.3f);
        CHECK(Near(rig.Track().time, 0.5f));
        CHECK(Near(rig.Root().rotation, 45.f));
    }
}

// ── JSON validation ──────────────────────────────────────────────────────────────────────────

TEST(AnimJsonRejectsCycle) {
    auto r = Load(R"({ "bones": [ { "name": "root" },
                                  { "name": "a", "parent": "b" },
                                  { "name": "b", "parent": "a" } ] })");
    CHECK(r.data == nullptr);
    CHECK(HasError(r, "cycle"));
    auto self = Load(R"({ "bones": [ { "name": "a", "parent": "a" } ] })");
    CHECK(self.data == nullptr);
    CHECK(HasError(self, "own parent"));
}

TEST(AnimJsonRejectsMissingParent) {
    auto r = Load(R"({ "bones": [ { "name": "root" }, { "name": "arm", "parent": "torso" } ] })");
    CHECK(r.data == nullptr);
    CHECK(HasError(r, "parent 'torso' does not exist"));
}

TEST(AnimJsonRejectsBadReferences) {
    auto slot = Load(R"({ "bones": [ { "name": "root" } ],
                          "slots": [ { "name": "s", "bone": "nope" } ] })");
    CHECK(slot.data == nullptr);
    CHECK(HasError(slot, "unknown bone 'nope'"));

    auto att = Load(R"({ "bones": [ { "name": "root" } ],
                         "slots": [ { "name": "s", "bone": "root", "attachment": "ghost" } ] })");
    CHECK(att.data == nullptr);
    CHECK(HasError(att, "unknown attachment 'ghost'"));

    auto order = Load(R"({ "bones": [ { "name": "root" } ],
        "animations": { "a": { "bones": { "root": { "rotate": [
            { "time": 0.5, "value": 0 }, { "time": 0.2, "value": 1 } ] } } } } })");
    CHECK(order.data == nullptr);
    CHECK(HasError(order, "out of order"));

    auto ev = Load(R"({ "bones": [ { "name": "root" } ],
        "animations": { "a": { "events": [ { "time": 0, "name": "boom" } ] } } })");
    CHECK(ev.data == nullptr);
    CHECK(HasError(ev, "unknown event 'boom'"));

    auto bone = Load(R"({ "bones": [ { "name": "root" } ],
        "animations": { "a": { "bones": { "leg": { "rotate": [ { "time": 0 } ] } } } } })");
    CHECK(bone.data == nullptr);
    CHECK(HasError(bone, "unknown bone 'leg'"));

    auto parse = LoadSkeletonJsonText("{ not json", "test.rig", FakeTexture);
    CHECK(parse.data == nullptr);
    CHECK(HasError(parse, "parse error"));

    // Missing texture: a warning, not an error.
    auto missing = LoadSkeletonJsonText(R"({ "bones": [ { "name": "root" } ],
        "slots": [ { "name": "s", "bone": "root", "attachment": "a" } ],
        "skins": [ { "attachments": { "s": { "a": { "texture": "tex.none", "width": 4, "height": 4 } } } } ] })",
        "test.rig", [](const std::string&) { SkeletonTexture t; t.missing = true; return t; });
    CHECK(missing.data != nullptr);
    CHECK_EQ(missing.warnings.size(), (size_t)1);
}

// ── Rendering (submission only) and allocation ───────────────────────────────────────────────

namespace {
const char* kArmRig = R"({
  "bones": [ { "name": "root" },
             { "name": "arm", "parent": "root", "length": 20, "rotation": 90 } ],
  "slots": [ { "name": "back", "bone": "root", "attachment": "box" },
             { "name": "front", "bone": "arm", "attachment": "box" } ],
  "skins": [ { "name": "default", "attachments": {
      "back":  { "box": { "texture": "t", "src": [0, 0, 10, 4], "pivot": [0, 0.5] } },
      "front": { "box": { "texture": "t", "src": [0, 0, 10, 4], "pivot": [0, 0.5] } } } } ],
  "animations": { "swing": {
      "bones": { "arm": { "scale": [ { "time": 0, "x": 1 }, { "time": 1, "x": 2, "curve": [0.25, 0, 0.75, 1] } ] } },
      "drawOrder": [ { "time": 0.5, "order": ["front", "back"] } ] } }
})";
}

TEST(AnimSubmitSkeletonMeshes) {
    auto r = Load(kArmRig);
    CHECK(r.errors.empty());
    if (!r.data) return;
    Skeleton2D sk;
    Skeletons::Init(sk, r.data.get());
    RenderQueue q;
    q.Begin();
    const Affine2 root = Affine2::FromTRS({ 100.f, 50.f }, 0.f, { 1.f, 1.f });
    CHECK_EQ(Skeletons::SubmitSkeleton(sk, root, q, 50.f, 7u), 2);
    CHECK_EQ(q.MeshVertices().size(), (size_t)8);
    CHECK_EQ(q.MeshIndices().size(), (size_t)12);
    // "front" on the arm (rotated 90): the 10×4 box points down from (100, 50).
    const MeshDraw& front = q.Commands()[1].payload.mesh;
    const MeshVertex* v = &q.MeshVertices()[front.firstVertex];
    CHECK(Near(v[0].pos.x, 102.f) && Near(v[0].pos.y, 50.f));   // pivot (0, .5): corner (0, -2) rotated
    CHECK(Near(v[2].pos.x, 98.f) && Near(v[2].pos.y, 60.f));
    // Mirrored root (scale.x = -1): x flips around the root.
    q.Begin();
    Skeletons::SubmitSkeleton(sk, Affine2::FromTRS({ 100.f, 50.f }, 0.f, { -1.f, 1.f }), q, 50.f, 7u);
    const MeshVertex* m = &q.MeshVertices()[q.Commands()[1].payload.mesh.firstVertex];
    CHECK(Near(m[0].pos.x, 98.f) && Near(m[2].pos.x, 102.f));

    // Sorting: the skeleton's parts stay together in slot order; a sprite at the same y goes
    // first, one lower on screen goes after the whole skeleton.
    q.Begin();
    SpriteDraw s{};
    s.src = { 0.f, 0.f, 4.f, 4.f };
    s.scale = 1.f;
    s.texture = { 3, 1 };
    q.SubmitSprite(s, 0, 50.f, 1u);           // index 0
    Skeletons::SubmitSkeleton(sk, root, q, 50.f, 7u);   // 1, 2
    q.SubmitSprite(s, 0, 51.f, 2u);           // 3
    q.Sort();
    std::vector<uint32_t> order;
    for (const auto& k : q.Order()) order.push_back(k.index);
    CHECK((order == std::vector<uint32_t>{ 0, 1, 2, 3 }));
}

TEST(AnimDrawOrderTimeline) {
    auto r = Load(kArmRig);
    if (!r.data) { CHECK(false); return; }
    Registry reg;
    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e);
    Skeletons::Init(reg.Emplace<Skeleton2D>(e), r.data.get());
    Skeletons::Play(reg.Emplace<AnimTracks>(e), 0, AnimPlayMode::Hold);
    SkeletonAnimSystem anim;
    anim.Update(reg, 0.6f);
    const Skeleton2D& sk = reg.Get<Skeleton2D>(e);
    CHECK_EQ((int)sk.pose.drawOrder[0], r.data->FindSlot("front"));
    // Stretch: arm scaleX 1 → 2 (bezier ease, symmetric): 1.5 at the midpoint.
    Skeletons::SetToSetupPose(*r.data, reg.Get<Skeleton2D>(e).pose);
    Skeletons::ApplyAnimation(*r.data, r.data->animations[0], 0.5f, reg.Get<Skeleton2D>(e).pose);
    CHECK(Near(sk.pose.local[1].scaleX, 1.5f, 1e-3f));
}

TEST(AnimNoPerFrameAllocation) {
    auto r = Load(kArmRig);
    if (!r.data) { CHECK(false); return; }
    Registry reg;
    std::vector<Entity> ents;
    for (int i = 0; i < 20; ++i) {
        Entity e = reg.CreateEntity();
        reg.Emplace<Transform2D>(e).position = { (float)i * 10.f, (float)(i % 5) * 7.f };
        Skeletons::Init(reg.Emplace<Skeleton2D>(e), r.data.get());
        Skeletons::Play(reg.Emplace<AnimTracks>(e), 0, AnimPlayMode::Loop, 1.f + 0.1f * (float)i);
        reg.Emplace<AnimEvents>(e);
        ents.push_back(e);
    }
    SkeletonAnimSystem   anim;
    SkeletonWorldSystem  world;
    SkeletonRenderSystem render;
    RenderQueue          q;
    auto frame = [&](float dt) {
        anim.Update(reg, dt);
        world.Update(reg, dt);
        q.Begin(Rect{ -1000.f, -1000.f, 3000.f, 3000.f });
        render.Submit(reg, q, 1.f);
        q.Sort();
    };
    frame(1.f / 60.f);   // warm-up
    const size_t verts = q.ArenaVertexCapacity(), idx = q.ArenaIndexCapacity(), cmds = q.CommandCapacity();
    const Skeleton2D& sk0 = reg.Get<Skeleton2D>(ents[0]);
    const size_t poseCap = sk0.pose.local.capacity() + sk0.pose.world.capacity()
                         + sk0.pose.slots.capacity() + sk0.pose.drawOrder.capacity();
    const BoneTransform* localData = sk0.pose.local.data();
    for (int i = 0; i < 300; ++i) frame(i % 50 == 0 ? 0.5f : 1.f / 60.f);
    CHECK_EQ(q.SubmittedCount(), 40);
    CHECK_EQ(q.ArenaVertexCapacity(), verts);
    CHECK_EQ(q.ArenaIndexCapacity(), idx);
    CHECK_EQ(q.CommandCapacity(), cmds);
    const Skeleton2D& sk1 = reg.Get<Skeleton2D>(ents[0]);
    CHECK_EQ(sk1.pose.local.capacity() + sk1.pose.world.capacity() + sk1.pose.slots.capacity()
             + sk1.pose.drawOrder.capacity(), poseCap);
    CHECK(sk1.pose.local.data() == localData);
}
