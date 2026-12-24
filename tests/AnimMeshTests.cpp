// Skeletal animation stage 3: mesh attachments (loading, binding, skinning) and deform timelines
// (sampling, crossfade, mask, additive). Headless.
#include "Test.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonLoader.hpp"
#include "anim/SkeletonSystems.hpp"
#include "renderer/RenderQueue.hpp"
#include <cmath>
#include <string>
#include <vector>

using namespace Zhenzhu;

namespace {

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
bool Near(Vec2 a, Vec2 b, float eps = 1e-3f) { return Near(a.x, b.x, eps) && Near(a.y, b.y, eps); }

SkeletonTexture FakeTexture(const std::string&) {
    SkeletonTexture t;
    t.handle = { 1, 1 };
    t.size   = { 100.f, 50.f };
    return t;
}

bool Has(const std::vector<std::string>& list, const std::string& needle) {
    for (const auto& e : list) if (e.find(needle) != std::string::npos) return true;
    return false;
}

// A two-bone limb along +x: upper (length 10, at 100, 50) and lower (bent 90° in the setup pose).
// Vertices on the centre line: 0 at the shoulder, 1 at the joint (half / half), 2 at the tip.
const std::string kMeshHead = R"({ "type": "mesh", "texture": "t", "src": [10, 20, 40, 10],
    "vertices": [0, 0, 10, 0, 20, 0], "uvs": [0, 0, 0.5, 1, 1, 0], "triangles": [0, 1, 2])";
const std::string kWeights = R"(, "weights": [[0, 1], [0, 0.5, 1, 0.5], [1, 1]])";
const std::string kStraight = kMeshHead + R"(, "bones": ["upper", { "name": "lower", "x": 10 }])" + kWeights + "}";

std::string File(const std::string& mesh, const std::string& anims = "", const std::string& skins = "") {
    return R"({ "bones": [ { "name": "root" }, { "name": "upper", "parent": "root", "x": 100, "y": 50, "length": 10 },
               { "name": "lower", "parent": "upper", "x": 10, "rotation": 90, "length": 10 } ],
             "slots": [ { "name": "limb", "bone": "upper", "attachment": "limb" } ],
             "masks": { "half": { "bones": [ { "name": "upper", "weight": 0.5 } ] }, "none": { "bones": [ "root" ], "children": false } },
             "skins": [ { "name": "default", "attachments": { "limb": { "limb": )" + mesh + " } } }" + skins + R"( ],
             "animations": { "rest": { "duration": 1 })" + anims + " } }";
}

SkeletonLoadResult Load(const std::string& text) { return LoadSkeletonJsonText(text, "test.mesh", FakeTexture); }

// Offsets on vertex 1 only: 0 → (4, 8) at 1 s; "push" holds (10, 0) on vertex 2 from "first".
const std::string kDeforms = R"(,
    "wave": { "duration": 1, "slots": { "limb": { "deform": { "limb": [ { "time": 0 }, { "time": 1, "offsets": [0, 0, 4, 8] } ] } } } },
    "push": { "duration": 1, "slots": { "limb": { "deform": { "limb": [ { "time": 0, "first": 2, "offsets": [10, 0] } ] } } } },
    "late": { "duration": 1, "slots": { "limb": { "deform": { "limb": [ { "time": 0.5, "offsets": [7, 7] } ] } } } })";

struct Rig {
    std::unique_ptr<SkeletonData> data;
    Skeleton2D sk;
    AnimTracks tr;

    explicit Rig(const std::string& text) {
        auto r = Load(text);
        for (const auto& e : r.errors) std::cout << "    load error: " << e << "\n";
        CHECK(r.data != nullptr);
        data = std::move(r.data);
        Skeletons::Init(sk, data.get());
    }
    void Play(const char* n, float mix = 0.f, int track = 0) {
        Skeletons::PlayMixed(tr, track, n ? data->FindAnimation(n) : -1, AnimPlayMode::Hold, 1.f, mix);
    }
    void Step(float dt) {
        Skeletons::UpdateTracks(*data, sk.pose, tr, dt, nullptr);
        Skeletons::UpdateWorld(*data, sk.pose);
    }
    void SetRotation(const char* bone, float deg) {
        sk.pose.local[(size_t)data->FindBone(bone)].rotation = deg;
        Skeletons::UpdateWorld(*data, sk.pose);
    }
    std::vector<Vec2> Skin(const Affine2& root = {}) const {
        std::vector<Vec2> out(data->meshes[0].vertices.size());
        Skeletons::SkinMesh(data->meshes[0], sk.pose, root, [&](size_t i, Vec2 p) { out[i] = p; });
        return out;
    }
};

} // namespace

// ── Binding and skinning ─────────────────────────────────────────────────────────────────────

TEST(AnimMesh_ExplicitBindIsStraight) {
    Rig r(File(kStraight));
    r.SetRotation("lower", 0.f);                   // the pose the picture was drawn in
    auto v = r.Skin();
    CHECK(Near(v[0], { 100.f, 50.f }) && Near(v[1], { 110.f, 50.f }) && Near(v[2], { 120.f, 50.f }));
    r.SetRotation("lower", 90.f);                  // the setup pose bends it: the tip hangs down
    v = r.Skin();
    CHECK(Near(v[1], { 110.f, 50.f }));            // the joint itself does not move
    CHECK(Near(v[2], { 110.f, 60.f }));
}

TEST(AnimMesh_NamedBonesBindInTheSetupPose) {
    // Bones by name only: the picture is the setup pose, so in it nothing moves.
    Rig r(File(kMeshHead + R"(, "bones": ["upper", "lower"])" + kWeights + "}"));
    auto v = r.Skin();
    CHECK(Near(v[0], { 100.f, 50.f }) && Near(v[1], { 110.f, 50.f }) && Near(v[2], { 120.f, 50.f }));
    r.SetRotation("lower", 180.f);                 // +90 from the setup: the tip swings to straight down
    CHECK(Near(r.Skin()[2], { 110.f, 60.f }));
}

TEST(AnimMesh_RigidWithoutBonesEqualsTheBone) {
    Rig r(File(kMeshHead + "}"));
    r.SetRotation("upper", 90.f);
    const auto v = r.Skin();
    CHECK(Near(v[0], { 100.f, 50.f }) && Near(v[2], { 100.f, 70.f }));
}

TEST(AnimMesh_BlendAndStretch) {
    Rig r(File(kStraight));
    r.SetRotation("lower", 0.f);
    r.sk.pose.local[2].x = 14.f;                   // the joint pulled 4 further out
    r.sk.pose.local[2].scaleX = 2.f;               // and the lower bone twice as long
    Skeletons::UpdateWorld(*r.data, r.sk.pose);
    const auto v = r.Skin();
    CHECK(Near(v[1], { 112.f, 50.f }));            // half of the 4
    CHECK(Near(v[2], { 134.f, 50.f }));            // 100 + 14 + 10 · 2
}

TEST(AnimMesh_RootAndSubmit) {
    Rig r(File(kStraight));
    const Affine2 mirrored = Affine2::FromTRS({ 5.f, 7.f }, 0.f, { -2.f, 2.f });
    CHECK(Near(r.Skin(mirrored)[0], { 5.f - 200.f, 7.f + 100.f }));

    RenderQueue q;
    q.Begin();
    CHECK_EQ(Skeletons::SubmitSkeleton(r.sk, mirrored, q, 0.f, 1), 1);
    CHECK_EQ(q.MeshVertices().size(), (size_t)3);
    CHECK_EQ(q.MeshIndices().size(), (size_t)3);
    const auto v = r.Skin(mirrored);
    for (size_t i = 0; i < 3; ++i) CHECK(Near(q.MeshVertices()[i].pos, v[i]));
    CHECK(Near(q.MeshVertices()[1].uv, { 30.f, 30.f }));   // u, v 0.5, 1 inside src [10, 20, 40, 10]

    q.Begin({ 0.f, 0.f, 50.f, 50.f });                     // off screen: culled, the arena is given back
    CHECK_EQ(Skeletons::SubmitSkeleton(r.sk, mirrored, q, 0.f, 1), 0);
    CHECK_EQ(q.CulledCount(), 1);
    CHECK_EQ(q.MeshVertices().size(), (size_t)0);
}

TEST(AnimMesh_WeightsAreRescaledWithAWarning) {
    auto r = Load(File(kMeshHead + R"(, "bones": ["upper", { "name": "lower", "x": 10 }], "weights": [[0, 2], [0, 1, 1, 3], [1, 1]] })"));
    CHECK(r.data != nullptr && Has(r.warnings, "did not add up to 1"));
    if (!r.data) return;
    const MeshData& m = r.data->meshes[0];
    CHECK(Near(m.influences[0].weight, 1.f) && Near(m.influences[1].weight, 0.25f) && Near(m.influences[2].weight, 0.75f));
}

TEST(AnimMesh_Rejects) {
    auto bad = [](const std::string& mesh, const char* message) {
        auto r = Load(File(mesh));
        CHECK(r.data == nullptr);
        if (!Has(r.errors, message)) std::cout << "    wanted '" << message << "', got '" << (r.errors.empty() ? "" : r.errors[0]) << "'\n";
        CHECK(Has(r.errors, message));
    };
    const std::string T = R"({ "type": "mesh", "texture": "t", )";
    bad(T + R"("uvs": [0,0], "triangles": [0,1,2] })", "missing 'vertices'");
    bad(T + R"("vertices": [0,0,1,0,1], "uvs": [0,0,1,0,1], "triangles": [0,1,2] })", "x, y pairs");
    bad(T + R"("vertices": [0,0,1,0,1,1], "uvs": [0,0,1,0], "triangles": [0,1,2] })", "one u, v pair per vertex");
    bad(T + R"("vertices": [0,0,1,0,1,1], "uvs": [0,0,1,0,1,1], "triangles": [0,1] })", "index triples");
    bad(T + R"("vertices": [0,0,1,0,1,1], "uvs": [0,0,1,0,1,1], "triangles": [0,1,3] })", "is not a vertex");
    bad(T + R"("vertices": [0,0,1,0,1,"x"], "uvs": [0,0,1,0,1,1], "triangles": [0,1,2] })", "numbers only");
    bad(kMeshHead + kWeights + "}", "'weights' without 'bones'");
    bad(kMeshHead + R"(, "bones": ["upper", "tail"])" + kWeights + "}", "unknown bone");
    bad(kMeshHead + R"(, "bones": ["upper", "upper"])" + kWeights + "}", "listed twice");
    bad(kMeshHead + R"(, "bones": ["upper"])" + kWeights + "}", "is not in 'bones'");
    bad(kMeshHead + R"(, "bones": ["upper"], "weights": [[0, 1]] })", "per vertex");
    bad(kMeshHead + R"(, "bones": ["upper"], "weights": [[0, 1], [0, -1], [0, 1]] })", "negative weight");
    bad(kMeshHead + R"(, "bones": ["upper"], "weights": [[0, 1], [0, 0], [0, 1]] })", "add up to nothing");
    bad(kMeshHead + R"(, "bones": ["upper"], "weights": [[0, 1], [0,1,0,1,0,1,0,1,0,1], [0, 1]] })", "bone, weight pairs");
    bad(R"({ "type": "mesh" })", "missing 'texture'");
}

// ── Deform timelines ─────────────────────────────────────────────────────────────────────────

TEST(AnimMesh_DeformSamplesAndTurnsWithTheBone) {
    Rig r(File(kStraight, kDeforms));
    CHECK_EQ(r.sk.pose.deform.size(), (size_t)3);
    r.Play("wave");
    r.Step(0.5f);
    CHECK(Near(r.sk.pose.deform[0], { 0.f, 0.f }) && Near(r.sk.pose.deform[1], { 2.f, 4.f }));
    r.Step(0.6f);                                  // held past the last key
    CHECK(Near(r.sk.pose.deform[1], { 4.f, 8.f }));
    r.Play("push");
    r.Step(0.f);
    CHECK(Near(r.sk.pose.deform[1], { 0.f, 0.f }) && Near(r.sk.pose.deform[2], { 10.f, 0.f }));
    CHECK(Near(r.Skin()[2], { 110.f, 70.f }));     // +10 along the picture = down along the bent bone
    r.Play("late");
    r.Step(0.25f);
    CHECK(Near(r.sk.pose.deform[0], { 0.f, 0.f }));   // before its first key: at rest
}

TEST(AnimMesh_NoDeformCostsNothing) {
    Rig r(File(kStraight));
    CHECK_EQ(r.sk.pose.deform.size(), (size_t)0);
    CHECK_EQ(r.data->meshes[0].deformStart, -1);
}

TEST(AnimMesh_DeformMixes) {
    Rig r(File(kStraight, kDeforms));
    r.Play("push");
    r.Step(0.f);
    r.Play("rest", 1.f);
    r.Step(0.5f);                                  // halfway to nothing
    CHECK(Near(r.sk.pose.deform[2], { 5.f, 0.f }));
    r.Play("push", 1.f);                           // interrupted: goes on from what was shown
    r.Step(0.f);
    CHECK(Near(r.sk.pose.deform[2], { 5.f, 0.f }));
    r.Step(1.f);
    CHECK(Near(r.sk.pose.deform[2], { 10.f, 0.f }));

    AnimTrack& up = r.tr.track[1];                 // additive on top, through a half mask
    up.additive = true;
    up.mask     = (int16_t)r.data->FindMask("half");
    r.Play("push", 0.f, 1);
    r.Step(0.f);
    CHECK(Near(r.sk.pose.deform[2], { 15.f, 0.f }));
    up.mask = (int16_t)r.data->FindMask("none");   // a mask without the slot's bone: untouched
    r.Step(0.f);
    CHECK(Near(r.sk.pose.deform[2], { 10.f, 0.f }));
    up.additive = false;
    up.mask     = -1;
    up.weight   = 0.5f;
    r.Play("rest", 0.f, 1);                        // replaces with what is below: no change
    r.Step(0.f);
    CHECK(Near(r.sk.pose.deform[2], { 10.f, 0.f }));
}

TEST(AnimMesh_DeformAcrossSkins) {
    const std::string region = R"({ "texture": "t" })";
    auto skin = [](const std::string& a) { return R"(, { "name": "other", "attachments": { "limb": { "limb": )" + a + " } } }"; };
    Rig r(File(kStraight, kDeforms, skin(kStraight)));       // same shape, other picture: shared span
    CHECK_EQ(r.data->deforms.size(), (size_t)1);
    CHECK_EQ(r.data->meshes[0].deformStart, r.data->meshes[1].deformStart);

    CHECK(Load(File(kStraight, kDeforms, skin(region))).data != nullptr);   // a region just stays rigid

    const std::string four = R"({ "type": "mesh", "texture": "t", "vertices": [0,0,1,0,1,1,0,1], "uvs": [0,0,1,0,1,1,0,1], "triangles": [0,1,2] })";
    CHECK(Has(Load(File(kStraight, kDeforms, skin(four))).errors, "differ in vertex count"));
    CHECK(Has(Load(File(region, kDeforms)).errors, "is not a mesh of this slot"));
    const std::string over = R"(, "x": { "slots": { "limb": { "deform": { "limb": [ { "time": 0, "first": 2, "offsets": [1,1,1,1] } ] } } } })";
    CHECK(Has(Load(File(kStraight, over)).errors, "stay inside the mesh"));
}

// ── Memory ───────────────────────────────────────────────────────────────────────────────────

TEST(AnimMesh_ArenaDoesNotGrowAfterWarmUp) {
    Rig r(File(kStraight, kDeforms));
    RenderQueue q;
    r.Play("wave");
    size_t cap = 0;
    for (int i = 0; i < 100; ++i) {
        r.Step(0.01f);
        q.Begin();
        for (uint32_t k = 0; k < 20; ++k) Skeletons::SubmitSkeleton(r.sk, {}, q, 0.f, k);
        if (i == 0) cap = q.ArenaVertexCapacity();
        CHECK_EQ(q.ArenaVertexCapacity(), cap);
    }
}
