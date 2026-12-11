// Skeletal animation stage 4: IK constraints (two-bone with stretch, one-bone aim), runtime
// targets, the procedural layer (BoneOverrides, squash), the damped spring, JSON validation and
// allocation. Headless.
#include "Test.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonLoader.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "anim/SkeletonSystems.hpp"
#include "anim/Spring.hpp"
#include <cmath>
#include <string>
#include <vector>

using namespace Zhenzhu;

namespace {

constexpr float kPi = 3.14159265358979f;

SkeletonLoadResult LoadIkRig(const std::string& text) {
    return LoadSkeletonJsonText(text, "test.ik", [](const std::string&) {
        SkeletonTexture t;
        t.handle = { 1, 1 };
        t.size   = { 8.f, 8.f };
        return t;
    });
}

bool HasMessage(const std::vector<std::string>& v, const std::string& needle) {
    for (const auto& e : v)
        if (e.find(needle) != std::string::npos && e.find("test.ik") != std::string::npos) return true;
    return false;
}

float Dist(Vec2 a, Vec2 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }
float Cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
Vec2  Sub(Vec2 a, Vec2 b) { return { a.x - b.x, a.y - b.y }; }
Vec2  Norm(Vec2 v) { const float l = std::sqrt(v.x * v.x + v.y * v.y); return { v.x / l, v.y / l }; }
Vec2  Origin(const Affine2& m) { return { m.x, m.y }; }

// root → upper (len 30) → lower (len 28) → hand; goal and gun hang off root.
//   ik "arm": upper + lower, runtime target (no target bone).
//   ik "aim": one-bone on gun, runtime target.
const char* kChain = R"({
  "bones": [
    { "name": "root" },
    { "name": "upper", "parent": "root",  "length": 30 },
    { "name": "lower", "parent": "upper", "x": 30, "length": 28 },
    { "name": "hand",  "parent": "lower", "x": 28, "length": 6 },
    { "name": "goal",  "parent": "root",  "x": 40, "y": 10 },
    { "name": "gun",   "parent": "root",  "x": 5, "y": -5, "length": 10 }
  ],
  "ik": [
    { "name": "arm", "bones": ["upper", "lower"] },
    { "name": "aim", "bones": ["gun"] }
  ]
})";

struct Chain {
    std::unique_ptr<SkeletonData> data;
    Skeleton2D      sk;
    SkeletonTargets targets;
    int upper = -1, lower = -1, hand = -1, gun = -1, root = -1;
    int arm = -1, aim = -1;

    explicit Chain(const char* json = kChain) {
        auto r = LoadIkRig(json);
        data = std::move(r.data);
        if (!data) return;
        Skeletons::Init(sk, data.get());
        root  = data->FindBone("root");
        upper = data->FindBone("upper");
        lower = data->FindBone("lower");
        hand  = data->FindBone("hand");
        gun   = data->FindBone("gun");
        arm   = data->FindIk("arm");
        aim   = data->FindIk("aim");
    }
    IkConstraintData& Arm() { return data->ik[(size_t)arm]; }
    void Solve(const BoneOverrides* o = nullptr) { Skeletons::UpdateWorld(*data, sk.pose, o, &targets); }
    Vec2 Shoulder() const { return Origin(sk.pose.world[(size_t)upper]); }
    Vec2 Elbow()    const { return Origin(sk.pose.world[(size_t)lower]); }
    Vec2 Tip()      const { return sk.pose.world[(size_t)lower].Apply({ 28.f, 0.f }); }
    Vec2 Hand()     const { return Origin(sk.pose.world[(size_t)hand]); }
    // < 0: the elbow is on the "positive bend" side for a parent without reflection.
    float BendSide() const { return Cross(Sub(Tip(), Shoulder()), Sub(Elbow(), Shoulder())); }
};

} // namespace

// ── Two-bone IK ──────────────────────────────────────────────────────────────────────────────

TEST(AnimIkTwoBoneReachesAtAngles) {
    Chain c;
    if (!c.data) { CHECK(false); return; }
    int checked = 0;
    for (float radius : { 8.f, 25.f, 40.f, 57.f }) {
        for (int deg = 0; deg < 360; deg += 15) {
            const float r = (float)deg * kPi / 180.f;
            const Vec2 target = { radius * std::cos(r), radius * std::sin(r) };
            for (bool positive : { true, false }) {
                c.Arm().bendPositive = positive;
                c.targets.Set(c.arm, target);
                c.Solve();
                const float err = Dist(c.Tip(), target);
                if (err > 2e-3f) {
                    ZhenzhuTest::ReportFailure(__FILE__, __LINE__, "reach " + std::to_string(radius) + " @ "
                        + std::to_string(deg) + (positive ? " +" : " -") + ": error " + std::to_string(err));
                }
                // The bend side follows bendPositive (positive = elbow on the counter-clockwise side).
                CHECK(positive ? c.BendSide() < 0.f : c.BendSide() > 0.f);
                // Children follow the corrected chain: the hand sits on the tip.
                CHECK(Dist(c.Hand(), target) < 2e-3f);
                ++checked;
            }
        }
    }
    CHECK_EQ(checked, 4 * 24 * 2);
    // The animated (local) pose is untouched; the solve lives in `applied`.
    CHECK(c.sk.pose.local[(size_t)c.upper].rotation == 0.f);
    CHECK(c.sk.pose.local[(size_t)c.lower].rotation == 0.f);
}

TEST(AnimIkTwoBoneUnreachableStraight) {
    Chain c;
    if (!c.data) { CHECK(false); return; }
    const Vec2 dir = { std::cos(0.6f), std::sin(0.6f) };
    const Vec2 target = { dir.x * 100.f, dir.y * 100.f };
    c.targets.Set(c.arm, target);
    c.Solve();
    // No stretch: the straight chain (58 long) points at the target.
    CHECK(Dist(c.Tip(), { dir.x * 58.f, dir.y * 58.f }) < 1e-3f);
    const Affine2& u = c.sk.pose.world[(size_t)c.upper];
    const Affine2& l = c.sk.pose.world[(size_t)c.lower];
    CHECK(std::fabs(Cross(Norm({ u.a, u.c }), Norm({ l.a, l.c }))) < 1e-4f);   // bones aligned
    CHECK(c.sk.pose.applied[(size_t)c.upper].scaleX == 1.f);

    // Too close (inside |l1 - l2| = 2): folded fully, still pointing at the target.
    c.targets.Set(c.arm, { 0.5f, 0.f });
    c.Solve();
    CHECK(Dist(c.Tip(), { 2.f, 0.f }) < 1e-3f);
}

TEST(AnimIkTwoBoneStretch) {
    Chain c;
    if (!c.data) { CHECK(false); return; }
    c.Arm().stretch = true;
    const Vec2 dir = Norm({ 3.f, -4.f });
    const Vec2 far = { dir.x * 100.f, dir.y * 100.f };
    c.targets.Set(c.arm, far);
    c.Solve();
    CHECK(Dist(c.Tip(), far) < 1e-3f);
    CHECK(std::fabs(c.sk.pose.applied[(size_t)c.upper].scaleX - 100.f / 58.f) < 1e-4f);
    CHECK(c.sk.pose.applied[(size_t)c.upper].scaleY == 1.f);   // not uniform

    // Reachable target: stretch changes nothing.
    c.targets.Set(c.arm, { 30.f, 20.f });
    c.Solve();
    CHECK(Dist(c.Tip(), { 30.f, 20.f }) < 1e-3f);
    CHECK(c.sk.pose.applied[(size_t)c.upper].scaleX == 1.f);

    // Uniform: Y scales too.
    c.Arm().uniform = true;
    c.targets.Set(c.arm, far);
    c.Solve();
    CHECK(Dist(c.Tip(), far) < 1e-3f);
    CHECK(std::fabs(c.sk.pose.applied[(size_t)c.upper].scaleY - 100.f / 58.f) < 1e-4f);

    // Capped: maxStretch 1.2 → 69.6 long, still pointing at the target.
    c.Arm().uniform    = false;
    c.Arm().maxStretch = 1.2f;
    c.Solve();
    CHECK(Dist(c.Tip(), { dir.x * 58.f * 1.2f, dir.y * 58.f * 1.2f }) < 1e-3f);
}

TEST(AnimIkMix) {
    Chain c;
    if (!c.data) { CHECK(false); return; }
    // Mix 0 = the plain pose, bit for bit.
    Skeleton2D plain;
    Skeletons::Init(plain, c.data.get());
    c.targets.Set(c.arm, { 20.f, 30.f }, 0.f);
    c.Solve();
    for (size_t i = 0; i < c.sk.pose.world.size(); ++i) {
        const Affine2 &a = c.sk.pose.world[i], &b = plain.pose.world[i];
        CHECK(a.a == b.a && a.b == b.b && a.c == b.c && a.d == b.d && a.x == b.x && a.y == b.y);
    }
    // Mix 1 and 0.5: rotations halfway between the animated pose (0) and the solved one.
    c.targets.Set(c.arm, { 20.f, 30.f }, 1.f);
    c.Solve();
    const float fullA = c.sk.pose.applied[(size_t)c.upper].rotation;
    const float fullB = c.sk.pose.applied[(size_t)c.lower].rotation;
    CHECK(std::fabs(fullA) > 1.f && std::fabs(fullB) > 1.f);
    c.targets.Set(c.arm, { 20.f, 30.f }, 0.5f);
    c.Solve();
    CHECK(std::fabs(c.sk.pose.applied[(size_t)c.upper].rotation - fullA * 0.5f) < 1e-3f);
    CHECK(std::fabs(c.sk.pose.applied[(size_t)c.lower].rotation - fullB * 0.5f) < 1e-3f);
    // Data mix is used when the runtime entry has no mix override... the entry always carries
    // one; removing the entry falls back to the data (no target bone → nothing happens).
    c.targets.Remove(c.arm);
    c.Solve();
    CHECK(c.sk.pose.applied[(size_t)c.upper].rotation == 0.f);
}

TEST(AnimIkUnderMirroredAndScaledParent) {
    // Root: mirrored, rotated, and non-uniformly scaled. The target is in skeleton space.
    const struct { float sx, sy, rot; } parents[] = {
        { -1.f, 1.f, 0.f }, { 2.f, 0.5f, 0.f }, { -1.5f, 0.7f, 25.f }, { 1.f, -1.f, -40.f },
    };
    for (const auto& p : parents) {
        Chain c;
        if (!c.data) { CHECK(false); return; }
        BoneTransform& rt = c.data->bones[(size_t)c.root].setup;
        rt.scaleX = p.sx; rt.scaleY = p.sy; rt.rotation = p.rot; rt.x = 7.f; rt.y = -3.f;
        Skeletons::Init(c.sk, c.data.get());
        const bool mirrored = p.sx * p.sy < 0.f;
        for (int deg = 0; deg < 360; deg += 30) {
            // Reachable in the parent's space: 40 units from the shoulder, mapped to skeleton space.
            const float r = (float)deg * kPi / 180.f;
            const Affine2& W = c.sk.pose.world[(size_t)c.root];
            const Vec2 target = W.Apply({ 40.f * std::cos(r), 40.f * std::sin(r) });
            for (bool positive : { true, false }) {
                c.Arm().bendPositive = positive;
                c.targets.Set(c.arm, target);
                c.Solve();
                const float err = Dist(c.Tip(), target);
                if (err > 5e-3f)
                    ZhenzhuTest::ReportFailure(__FILE__, __LINE__, "parent (" + std::to_string(p.sx) + ", "
                        + std::to_string(p.sy) + ") @ " + std::to_string(deg) + ": error " + std::to_string(err));
                // A reflected parent mirrors the bend side.
                CHECK((positive != mirrored) ? c.BendSide() < 0.f : c.BendSide() > 0.f);
            }
        }
    }
}

TEST(AnimIkNonUniformConstrainedBone) {
    // The upper bone itself is squashed across (scaleY 0.5): reach is no longer a circle, the
    // bisection path solves it.
    Chain c;
    if (!c.data) { CHECK(false); return; }
    c.data->bones[(size_t)c.upper].setup.scaleY = 0.5f;
    c.data->bones[(size_t)c.upper].setup.shearY = 10.f;
    Skeletons::Init(c.sk, c.data.get());
    for (int deg = 0; deg < 360; deg += 45) {
        const float r = (float)deg * kPi / 180.f;
        const Vec2 target = { 35.f * std::cos(r), 35.f * std::sin(r) };
        c.targets.Set(c.arm, target);
        c.Solve();
        CHECK(Dist(c.Tip(), target) < 5e-2f);
    }
}

TEST(AnimIkTargetBoneAndOrder) {
    // Data target bone, and a second constraint whose target (the hand) is moved by the first:
    // listed first in the file but ordered after it.
    const char* json = R"({
      "bones": [
        { "name": "root" },
        { "name": "upper", "parent": "root",  "length": 30 },
        { "name": "lower", "parent": "upper", "x": 30, "length": 28 },
        { "name": "hand",  "parent": "lower", "x": 28 },
        { "name": "goal",  "parent": "root",  "x": 40, "y": 10 },
        { "name": "gun",   "parent": "root",  "x": -20, "length": 10 }
      ],
      "ik": [
        { "name": "aim", "bones": ["gun"], "target": "hand", "order": 2 },
        { "name": "arm", "bones": ["upper", "lower"], "target": "goal", "bendPositive": false, "order": 1 }
      ]
    })";
    auto r = LoadIkRig(json);
    CHECK(r.errors.empty());
    if (!r.data) return;
    const SkeletonData& d = *r.data;
    CHECK_EQ(d.FindIk("arm"), 0);   // sorted by order
    CHECK_EQ(d.FindIk("aim"), 1);
    Skeleton2D sk;
    Skeletons::Init(sk, &d);   // Init runs the world pass: no SkeletonTargets needed for bone targets
    const Vec2 hand = Origin(sk.pose.world[(size_t)d.FindBone("hand")]);
    CHECK(Dist(hand, { 40.f, 10.f }) < 1e-3f);
    // The gun aims at the corrected hand.
    const Affine2& g = sk.pose.world[(size_t)d.FindBone("gun")];
    const Vec2 toHand = Norm(Sub(hand, Origin(g)));
    const Vec2 axis   = Norm({ g.a, g.c });
    CHECK(std::fabs(Cross(axis, toHand)) < 1e-4f && axis.x * toHand.x + axis.y * toHand.y > 0.f);
    // A runtime point overrides the data target bone; a runtime bend flips the elbow.
    SkeletonTargets t;
    t.Set(0, { 20.f, -30.f });
    Skeletons::UpdateWorld(d, sk.pose, nullptr, &t);
    CHECK(Dist(Origin(sk.pose.world[(size_t)d.FindBone("hand")]), { 20.f, -30.f }) < 1e-3f);
    const Vec2 sh = Origin(sk.pose.world[1]), el = Origin(sk.pose.world[2]);
    const float sideData = Cross(Sub({ 20.f, -30.f }, sh), Sub(el, sh));
    t.SetBend(0, true);
    Skeletons::UpdateWorld(d, sk.pose, nullptr, &t);
    const Vec2 el2 = Origin(sk.pose.world[2]);
    const float sideFlipped = Cross(Sub({ 20.f, -30.f }, sh), Sub(el2, sh));
    CHECK(sideData > 0.f && sideFlipped < 0.f);
}

// ── One-bone IK (aim) ────────────────────────────────────────────────────────────────────────

TEST(AnimIkOneBoneAim) {
    Chain c;
    if (!c.data) { CHECK(false); return; }
    c.data->bones[(size_t)c.root].setup.rotation = 30.f;   // parent rotated
    Skeletons::Init(c.sk, c.data.get());
    IkConstraintData& aim = c.data->ik[(size_t)c.aim];
    auto gunAxis = [&] { const Affine2& g = c.sk.pose.world[(size_t)c.gun]; return Vec2{ g.a, g.c }; };
    auto gunPos  = [&] { return Origin(c.sk.pose.world[(size_t)c.gun]); };
    auto gunTip  = [&] { return c.sk.pose.world[(size_t)c.gun].Apply({ 10.f, 0.f }); };
    for (int deg = 0; deg < 360; deg += 40) {
        const float r = (float)deg * kPi / 180.f;
        const Vec2 target = { 50.f * std::cos(r), 50.f * std::sin(r) - 20.f };
        c.targets.Set(c.aim, target);
        c.Solve();
        const Vec2 want = Norm(Sub(target, gunPos())), got = Norm(gunAxis());
        CHECK(std::fabs(Cross(got, want)) < 1e-4f && got.x * want.x + got.y * want.y > 0.f);
        CHECK(std::fabs(std::sqrt(got.x * got.x + got.y * got.y) - 1.f) < 1e-4f);
    }
    // Stretch: the tip (length 10) lands on a far target; compress: on a near one.
    aim.stretch = true;
    c.targets.Set(c.aim, { 40.f, 25.f });
    c.Solve();
    CHECK(Dist(gunTip(), { 40.f, 25.f }) < 1e-3f);
    c.targets.Set(c.aim, Sub(gunPos(), { -3.f, 2.f }));   // 3.6 away: no compress yet
    c.Solve();
    CHECK(std::fabs(c.sk.pose.applied[(size_t)c.gun].scaleX - 1.f) < 1e-6f);
    aim.compress = true;
    const Vec2 near = { gunPos().x + 3.f, gunPos().y - 2.f };
    c.targets.Set(c.aim, near);
    c.Solve();
    CHECK(Dist(gunTip(), near) < 1e-3f);
}

// ── Procedural layer ─────────────────────────────────────────────────────────────────────────

TEST(AnimSquashKeepsArea) {
    for (float s : { -0.8f, -0.3f, 0.f, 0.1f, 0.3f, 0.6f, 0.9f, 1.5f }) {
        const Vec2 k = BoneOverrides::Squash(s);
        CHECK(std::fabs(k.x * k.y - 1.f) < 1e-5f);
        CHECK(k.y >= 1.f - BoneOverrides::kMaxSquash - 1e-6f);
    }
    CHECK(std::fabs(BoneOverrides::Squash(0.3f).y - 0.7f) < 1e-6f);

    BoneOverrides o;
    CHECK(o.SetSquash(2, 0.3f));
    CHECK(o.Set(2, 2.f, 0.5f, 10.f));   // replaces, does not add an entry
    CHECK_EQ(o.count, 1);
    for (int i = 0; i < BoneOverrides::MAX; ++i) o.Set(10 + i, 1.f, 1.f);
    CHECK_EQ(o.count, BoneOverrides::MAX);
    CHECK_EQ(o.dropped, 1);
    o.Remove(2);
    CHECK(o.Find(2) == nullptr);
}

TEST(AnimOverridesApplyBeforeIkWithoutAccumulating) {
    Chain c;
    if (!c.data) { CHECK(false); return; }
    BoneOverrides o;
    o.SetSquash(c.root, 0.4f);           // a non-uniform parent under the IK chain
    o.Set(c.gun, 1.f, 1.f, 15.f);        // + rotation
    c.Solve(&o);
    const Affine2 first = c.sk.pose.world[(size_t)c.upper];
    const float   gunRot = c.sk.pose.applied[(size_t)c.gun].rotation;
    CHECK(std::fabs(gunRot - 15.f) < 1e-6f);
    // Root world: area kept (det = sx · sy = 1).
    CHECK(std::fabs(c.sk.pose.world[(size_t)c.root].Determinant() - 1.f) < 1e-5f);
    for (int i = 0; i < 5; ++i) c.Solve(&o);   // same input → same output (local untouched)
    CHECK(c.sk.pose.world[(size_t)c.upper].a == first.a && c.sk.pose.world[(size_t)c.upper].x == first.x);
    CHECK(c.sk.pose.applied[(size_t)c.gun].rotation == gunRot);
    CHECK(c.sk.pose.local[(size_t)c.root].scaleY == 1.f);
    // IK runs after the layer: the arm still reaches through the squashed parent.
    c.targets.Set(c.arm, { 25.f, -25.f });
    c.Solve(&o);
    CHECK(Dist(c.Tip(), { 25.f, -25.f }) < 2e-3f);
}

TEST(AnimSpring) {
    const float k = 300.f;
    // Critically damped: no overshoot, settles.
    SpringFloat s;
    s.value = 1.f;
    float minV = 1.f;
    for (int i = 0; i < 120; ++i) {
        Springs::Step(s, 0.f, k, Springs::DampingForRatio(k, 1.f), 1.f / 60.f);
        minV = std::min(minV, s.value);
    }
    CHECK(minV > -1e-3f);
    CHECK(Springs::AtRest(s, 0.f));
    // Under-damped: overshoots (jiggle), then settles.
    SpringFloat j;
    j.value = 1.f;
    float lo = 1.f;
    for (int i = 0; i < 240; ++i) {
        Springs::Step(j, 0.f, k, Springs::DampingForRatio(k, 0.2f), 1.f / 60.f);
        lo = std::min(lo, j.value);
    }
    CHECK(lo < -0.2f);
    CHECK(std::fabs(j.value) < 0.01f);
    // A hitch (0.5 s in one step) stays finite and bounded.
    SpringFloat h;
    h.velocity = 10.f;
    Springs::Step(h, 0.f, k, Springs::DampingForRatio(k, 0.5f), 0.5f);
    CHECK(std::isfinite(h.value) && std::fabs(h.value) < 2.f);
}

// ── JSON ─────────────────────────────────────────────────────────────────────────────────────

TEST(AnimIkJsonFields) {
    auto r = LoadIkRig(R"({
      "bones": [ { "name": "root" }, { "name": "a", "parent": "root", "length": 10 },
                 { "name": "b", "parent": "a", "x": 10, "length": 10 }, { "name": "t", "parent": "root" } ],
      "ik": [ { "name": "leg", "bones": ["a", "b"], "target": "t", "bendPositive": false, "mix": 0.25,
                "stretch": true, "uniform": true, "maxStretch": 1.5 } ]
    })");
    CHECK(r.errors.empty());
    if (!r.data) return;
    CHECK_EQ(r.data->ik.size(), (size_t)1);
    const IkConstraintData& ik = r.data->ik[0];
    CHECK(ik.name == "leg" && ik.IsTwoBone());
    CHECK_EQ((int)ik.bones[0], r.data->FindBone("a"));
    CHECK_EQ((int)ik.bones[1], r.data->FindBone("b"));
    CHECK_EQ((int)ik.target, r.data->FindBone("t"));
    CHECK(!ik.bendPositive && ik.stretch && ik.uniform && !ik.compress);
    CHECK(ik.mix == 0.25f && ik.maxStretch == 1.5f);
}

TEST(AnimIkJsonValidation) {
    const std::string bones = R"("bones": [ { "name": "root" }, { "name": "a", "parent": "root", "length": 10 },
        { "name": "b", "parent": "a", "x": 10, "length": 10 }, { "name": "c", "parent": "b", "x": 10, "length": 5 },
        { "name": "z", "parent": "root", "x": 3 }, { "name": "n", "parent": "a", "x": 4, "inherit": "noScale", "length": 4 } ])";
    auto load = [&](const std::string& ik) { return LoadIkRig("{" + bones + R"(, "ik": [ )" + ik + " ] }"); };

    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a", "c"] })").errors, "direct child"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a", "nope"] })").errors, "unknown bone"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a", "b", "c"] })").errors, "1 bone"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": [] })").errors, "1 bone"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a", "b"], "target": "c" })").errors, "moved by the constraint"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a", "b"], "target": "a" })").errors, "moved by the constraint"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a"], "target": "ghost" })").errors, "unknown target"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["root", "z"] })").errors, "needs a 'length'"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a"], "maxStretch": -1 })").errors, "maxStretch"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a"], "stretch": 1 })").errors, "true or false"));
    CHECK(HasMessage(load(R"({ "name": "x", "bones": ["a"] }, { "name": "x", "bones": ["b"] })").errors, "duplicate"));
    CHECK(HasMessage(load(R"({ "bones": ["a"] })").errors, "missing 'name'"));
    CHECK(!load(R"({ "name": "x", "bones": ["a", "b"] })").errors.size());

    // Warnings: still loads.
    auto w = load(R"({ "name": "x", "bones": ["a", "b"], "mix": 3, "compress": true },
                     { "name": "y", "bones": ["a", "n"] })");
    CHECK(w.errors.empty() && w.data);
    CHECK(HasMessage(w.warnings, "clamped"));
    CHECK(HasMessage(w.warnings, "one-bone IK only"));
    CHECK(HasMessage(w.warnings, "inherit 'normal'"));
    if (w.data) CHECK(w.data->ik[0].mix == 1.f);
}

// ── Systems and allocation ───────────────────────────────────────────────────────────────────

TEST(AnimIkSystemsNoPerFrameAllocation) {
    const char* json = R"({
      "bones": [ { "name": "root" }, { "name": "upper", "parent": "root", "length": 30, "rotation": -60 },
                 { "name": "lower", "parent": "upper", "x": 30, "length": 28 } ],
      "ik": [ { "name": "arm", "bones": ["upper", "lower"], "stretch": true } ],
      "animations": { "wave": { "duration": 1,
          "bones": { "upper": { "rotate": [ { "time": 0, "value": 0 }, { "time": 1, "value": 90 } ] } } } }
    })";
    auto r = LoadIkRig(json);
    if (!r.data) { CHECK(false); return; }
    Registry reg;
    std::vector<Entity> ents;
    for (int i = 0; i < 20; ++i) {
        Entity e = reg.CreateEntity();
        reg.Emplace<Transform2D>(e).position = { (float)i * 50.f, 0.f };
        Skeletons::Init(reg.Emplace<Skeleton2D>(e), r.data.get());
        Skeletons::Play(reg.Emplace<AnimTracks>(e), 0, AnimPlayMode::Loop);
        reg.Emplace<BoneOverrides>(e);
        reg.Emplace<SkeletonTargets>(e);
        ents.push_back(e);
    }
    SkeletonAnimSystem  anim;
    SkeletonWorldSystem world;
    SpringFloat squash;
    squash.velocity = 4.f;
    int frameNo = 0;
    auto frame = [&](float dt) {
        Springs::Step(squash, 0.f, 200.f, Springs::DampingForRatio(200.f, 0.3f), dt);
        for (auto [e, t, o, tg] : reg.View<Transform2D, BoneOverrides, SkeletonTargets>().each()) {
            o.SetSquash(0, squash.value);
            const Affine2 root = Affine2::FromTRS(t.position, 0.f, { (frameNo & 1) ? -1.f : 1.f, 1.f });
            tg.Set(0, Skeletons::WorldToSkeleton(root, { t.position.x + 20.f, -40.f + (float)(frameNo % 30) }));
        }
        anim.Update(reg, dt);
        world.Update(reg, dt);
        ++frameNo;
    };
    frame(1.f / 60.f);
    const Skeleton2D& sk0 = reg.Get<Skeleton2D>(ents[0]);
    const size_t cap = sk0.pose.local.capacity() + sk0.pose.applied.capacity() + sk0.pose.world.capacity();
    const BoneTransform* applied = sk0.pose.applied.data();
    for (int i = 0; i < 300; ++i) frame(i % 50 == 0 ? 0.5f : 1.f / 60.f);
    const Skeleton2D& sk1 = reg.Get<Skeleton2D>(ents[0]);
    CHECK_EQ(sk1.pose.local.capacity() + sk1.pose.applied.capacity() + sk1.pose.world.capacity(), cap);
    CHECK(sk1.pose.applied.data() == applied);
    // And the systems actually solved: entity 3's tip is on its target (reachable, 20 right).
    const Skeleton2D& sk3 = reg.Get<Skeleton2D>(ents[3]);
    const SkeletonTargets& t3 = reg.Get<SkeletonTargets>(ents[3]);
    CHECK(Dist(sk3.pose.world[2].Apply({ 28.f, 0.f }), t3.entries[0].point) < 2e-3f);
}

TEST(AnimAffineInverse) {
    const Affine2 m = Affine2::FromTRS({ 12.f, -7.f }, 33.f, { -1.5f, 0.4f });
    const Vec2 p = { 3.f, 9.f };
    const Vec2 back = m.Inverse().Apply(m.Apply(p));
    CHECK(Dist(back, p) < 1e-4f);
    const Vec2 s = Skeletons::WorldToSkeleton(m, m.Apply(p));
    CHECK(Dist(s, p) < 1e-4f);
}
