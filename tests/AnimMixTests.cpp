// Skeletal animation stage 2: crossfades, interrupted mixes, bone masks, additive tracks and
// controller layers. Headless.
#include "Test.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonLoader.hpp"
#include "anim/SkeletonSystems.hpp"
#include <cmath>
#include <string>
#include <vector>

using namespace Zhenzhu;

namespace {

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

SkeletonTexture FakeTexture(const std::string&) {
    SkeletonTexture t;
    t.handle = { 1, 1 };
    t.size   = { 8.f, 8.f };
    return t;
}

SkeletonLoadResult Load(const std::string& text) {
    return LoadSkeletonJsonText(text, "test.mix", FakeTexture);
}

bool Has(const std::vector<std::string>& list, const std::string& needle) {
    for (const auto& e : list) if (e.find(needle) != std::string::npos) return true;
    return false;
}

// root → torso (setup rotation 10) → arm; root → leg. The poses are held so values are exact.
const std::string kSkeleton = R"(
  "bones": [ { "name": "root" }, { "name": "torso", "parent": "root", "rotation": 10 },
             { "name": "arm", "parent": "torso", "x": 5 }, { "name": "leg", "parent": "root", "x": 2 } ],
  "slots": [ { "name": "body", "bone": "torso", "attachment": "a", "color": "#ffffff" } ],
  "skins": [ { "name": "default", "attachments": { "body": { "a": { "texture": "t" }, "b": { "texture": "t" } } } } ],
  "events": { "a": {}, "b": {} },
  "masks": { "upper": { "bones": [ "torso" ] },
             "half":  { "bones": [ { "name": "torso", "weight": 0.5 } ], "children": false } },
  "animations": {
    "a": { "duration": 1, "bones": { "arm":  { "rotate": [ { "time": 0, "value": 40 } ] },
                                     "leg":  { "translate": [ { "time": 0, "x": 8, "y": 4 } ],
                                               "scale": [ { "time": 0, "x": 2, "y": 1 } ] } },
           "slots": { "body": { "color": [ { "time": 0, "color": "#000000" } ] } },
           "events": [ { "time": 0.25, "name": "a" }, { "time": 0.75, "name": "a" } ] },
    "b": { "duration": 1, "bones": { "arm": { "rotate": [ { "time": 0, "value": 80 } ] } },
           "slots": { "body": { "attachment": [ { "time": 0, "name": "b" } ] } },
           "events": [ { "time": 0.25, "name": "b" }, { "time": 0.75, "name": "b" } ] },
    "neg": { "duration": 1, "bones": { "arm": { "rotate": [ { "time": 0, "value": -170 }, { "time": 1, "value": -150 } ] } } },
    "pos": { "duration": 1, "bones": { "arm": { "rotate": [ { "time": 0, "value": 0 }, { "time": 1, "value": 100 } ] } } },
    "spin": { "duration": 0.5, "bones": { "arm": { "rotate": [ { "time": 0, "value": 0 }, { "time": 0.5, "value": 360 } ] } } },
    "walk": { "duration": 1, "bones": { "leg": { "rotate": [ { "time": 0, "value": -30 }, { "time": 0.5, "value": 30 }, { "time": 1, "value": -30 } ] },
                                        "torso": { "rotate": [ { "time": 0, "value": 0 }, { "time": 0.5, "value": 6 }, { "time": 1, "value": 0 } ] },
                                        "arm": { "rotate": [ { "time": 0, "value": 20 }, { "time": 0.5, "value": -20 }, { "time": 1, "value": 20 } ] } } },
    "run": { "duration": 0.5, "bones": { "leg": { "rotate": [ { "time": 0, "value": -60 }, { "time": 0.25, "value": 60 }, { "time": 0.5, "value": -60 } ] } } },
    "swing": { "duration": 0.5, "bones": { "arm": { "rotate": [ { "time": 0, "value": -90 }, { "time": 0.5, "value": 90 } ] },
                                           "leg": { "rotate": [ { "time": 0, "value": 77 } ] } },
               "events": [ { "time": 0.25, "name": "b" } ] },
    "flinch": { "duration": 0.5, "bones": { "torso": { "rotate": [ { "time": 0, "value": -20 } ], "scale": [ { "time": 0, "x": 1.5, "y": 0.5 } ] } },
                "slots": { "body": { "color": [ { "time": 0, "color": "#ff0000" } ] } } }
  })";

std::string File(const std::string& more = "") { return "{" + kSkeleton + more + "}"; }

struct Rig {
    std::unique_ptr<SkeletonData> data;
    Skeleton2D sk;
    AnimTracks tr;
    AnimEvents ev;

    explicit Rig(const std::string& more = "") {
        auto r = Load(File(more));
        for (const auto& e : r.errors) std::cout << "    load error: " << e << "\n";
        CHECK(r.data != nullptr);
        data = std::move(r.data);
        Skeletons::Init(sk, data.get());
    }
    int  A(const char* n) const { return data->FindAnimation(n); }
    void Mix(const char* n, float mix, int track = 0) {
        Skeletons::PlayMixed(tr, track, n ? A(n) : -1, AnimPlayMode::Loop, 1.f, mix);
    }
    int  Step(float dt) { ev.Clear(); Skeletons::UpdateTracks(*data, sk.pose, tr, dt, &ev); return ev.count; }
    const BoneTransform& B(const char* n) const { return sk.pose.local[(size_t)data->FindBone(n)]; }
    int  Count(const char* n) const {
        int c = 0;
        for (int i = 0; i < ev.count; ++i) c += (int)ev.events[i].event == data->FindEvent(n);
        return c;
    }
};

bool SamePose(const SkeletonPose& a, const SkeletonPose& b) {   // bit for bit
    for (size_t i = 0; i < a.local.size(); ++i) {
        const BoneTransform &x = a.local[i], &y = b.local[i];
        if (x.x != y.x || x.y != y.y || x.rotation != y.rotation || x.scaleX != y.scaleX ||
            x.scaleY != y.scaleY || x.shearX != y.shearX || x.shearY != y.shearY) return false;
    }
    for (size_t i = 0; i < a.slots.size(); ++i)
        if (a.slots[i].attachment != b.slots[i].attachment || a.slots[i].color.r != b.slots[i].color.r) return false;
    return a.drawOrder == b.drawOrder;
}

} // namespace

// ── Crossfade ────────────────────────────────────────────────────────────────────────────────

TEST(AnimMix_PlainTrackIsExactlyTheSample) {
    Rig r, want;
    r.Mix("walk", 0.f);
    float t = 0.f;
    for (int i = 0; i < 50; ++i) {
        r.Step(0.037f);
        t = r.tr.track[0].time;
        Skeletons::SetToSetupPose(*want.data, want.sk.pose);
        Skeletons::ApplyAnimation(*want.data, want.data->animations[(size_t)want.A("walk")], t, want.sk.pose);
        CHECK(SamePose(r.sk.pose, want.sk.pose));
    }
}

TEST(AnimMix_CrossfadeValues) {
    Rig r;
    r.Mix("a", 0.f);
    r.Step(0.f);
    CHECK(Near(r.B("arm").rotation, 40.f));
    r.Mix("b", 1.f);
    r.Step(0.f);                                  // 0 %: still a
    CHECK(Near(r.B("arm").rotation, 40.f));
    CHECK(Near(r.B("leg").x, 10.f));
    CHECK_EQ((int)r.sk.pose.slots[0].attachment, r.data->FindAttachmentName("b"));   // switches at once
    r.Step(0.25f);                                // smoothstep(0.25) = 0.15625
    CHECK(Near(r.B("arm").rotation, 40.f + 40.f * 0.15625f));
    r.Step(0.25f);                                // 50 %
    CHECK(Near(r.B("arm").rotation, 60.f));
    CHECK(Near(r.B("leg").x, 6.f));               // b doesn't key the leg: halfway to setup (2)
    CHECK(Near(r.B("leg").scaleX, 1.5f));
    CHECK(std::abs((int)r.sk.pose.slots[0].color.r - 128) <= 1);
    r.Step(0.5f);                                 // done
    CHECK(!r.tr.track[0].IsMixing());
    CHECK(Near(r.B("arm").rotation, 80.f));
    CHECK(Near(r.B("leg").x, 2.f));
    CHECK_EQ((int)r.sk.pose.slots[0].color.r, 255);
}

TEST(AnimMix_InterruptedMixDoesNotJump) {
    // Changes of mind at awkward moments: no frame may move the arm further than a mix can.
    Rig r;
    r.Mix("a", 0.f);
    r.Step(0.f);
    const char* order[] = { "b", "neg", "a", "pos", "b", nullptr, "a" };
    float last = r.B("arm").rotation;
    for (const char* next : order) {
        r.Mix(next, 0.4f);
        for (int i = 0; i < 9; ++i) {             // 0.15 s of a 0.4 s mix
            r.Step(1.f / 60.f);
            const float now = r.B("arm").rotation;
            // At most 180° over 0.4 s, 1.5 × at smoothstep's steepest, plus the clip's own motion.
            CHECK(std::fabs(std::remainder(now - last, 360.f)) < 14.f);
            last = now;
        }
    }
    // The first frame after an interruption is the pose that was shown, to within one frame's mix.
    r.Mix("neg", 0.4f);
    r.Step(0.f);
    CHECK(Near(std::remainder(r.B("arm").rotation - last, 360.f), 0.f));
}

TEST(AnimMix_ChangedTwiceBeforeDrawn) {
    Rig r;
    r.Mix("a", 0.f);
    r.Step(0.f);
    r.Mix("neg", 1.f);
    r.Mix("b", 1.f);                              // same frame: still fades from a
    r.Step(0.5f);
    CHECK(Near(r.B("arm").rotation, 60.f));
}

TEST(AnimMix_RotationKeepsItsSide) {
    // pos runs 0 → 100, neg sits near -170: the short way flips from one side to the other as the
    // poses move. The direction picked at the start must hold.
    Rig r;
    r.Mix("pos", 0.f);
    r.Step(0.f);
    r.Mix("neg", 1.f);
    r.Step(0.001f);
    float last = r.B("arm").rotation;
    for (int i = 0; i < 58; ++i) {
        r.Step(1.f / 60.f);
        const float now = r.B("arm").rotation;
        CHECK(std::fabs(now - last) < 10.f);
        last = now;
    }
    // A full spin that wraps in the middle of the mix.
    Rig s;
    s.Mix("spin", 0.f);
    s.Step(0.4f);
    s.Mix("a", 0.5f);
    s.Step(0.001f);
    last = s.B("arm").rotation;
    for (int i = 0; i < 28; ++i) {
        s.Step(1.f / 60.f);
        const float d = std::remainder(s.B("arm").rotation - last, 360.f);
        CHECK(std::fabs(d) < 30.f);
        last = s.B("arm").rotation;
    }
}

TEST(AnimMix_EventsOnceAndOnlyIncoming) {
    Rig r;
    r.Mix("a", 0.f);
    int a = 0, b = 0;
    auto run = [&](float dt) { r.Step(dt); a += r.Count("a"); b += r.Count("b"); };
    run(0.5f);
    CHECK_EQ(a, 1);
    r.Mix("b", 0.6f);
    for (int i = 0; i < 5; ++i) run(0.1f);        // a passes 0.75 while fading out: silent
    CHECK_EQ(a, 1);
    CHECK_EQ(b, 1);
    r.Mix("a", 0.6f);                             // interrupts
    for (int i = 0; i < 9; ++i) run(0.1f);
    CHECK_EQ(a, 3);
    CHECK_EQ(b, 1);
    r.Mix("b", 0.2f);
    run(3.f);                                     // long frame: three whole passes
    CHECK_EQ(b, 7);
    CHECK_EQ((int)r.ev.events[0].track, 0);
}

// ── Layers of tracks ─────────────────────────────────────────────────────────────────────────

TEST(AnimMix_MaskLeavesOtherBonesAlone) {
    Rig plain, both;
    plain.Mix("walk", 0.f);
    both.Mix("walk", 0.f);
    both.tr.track[1].mask = (int16_t)both.data->FindMask("upper");
    CHECK(both.tr.track[1].mask >= 0);
    both.Mix("swing", 0.1f, 1);
    bool armDiffers = false;
    for (int i = 0; i < 40; ++i) {
        plain.Step(1.f / 60.f);
        both.Step(1.f / 60.f);
        CHECK(plain.B("leg").rotation == both.B("leg").rotation);       // swing keys it, the mask blocks it
        CHECK(plain.B("root").rotation == both.B("root").rotation);
        CHECK(Near(plain.B("torso").rotation, both.B("torso").rotation)); // not keyed: walk shows through
        armDiffers = armDiffers || std::fabs(plain.B("arm").rotation - both.B("arm").rotation) > 20.f;
    }
    CHECK(armDiffers);
    CHECK(both.data->masks[(size_t)both.data->FindMask("upper")].weights[2] == 1.f);   // child of torso
    // Faded out, the pose is the plain walk again.
    Skeletons::Stop(both.tr, 1, 0.1f);
    for (int i = 0; i < 10; ++i) { plain.Step(1.f / 60.f); both.Step(1.f / 60.f); }
    CHECK(SamePose(plain.sk.pose, both.sk.pose));
}

TEST(AnimMix_AdditiveTrack) {
    Rig r;
    r.Mix("b", 0.f);
    r.tr.track[2].additive = true;
    r.Mix("flinch", 0.f, 2);
    r.Step(0.f);
    CHECK(Near(r.B("torso").rotation, 10.f - 20.f));
    CHECK(Near(r.B("torso").scaleX, 1.5f));
    CHECK(Near(r.B("arm").rotation, 80.f));                             // untouched
    CHECK_EQ((int)r.sk.pose.slots[0].color.g, 0);                       // white × red
    CHECK_EQ((int)r.sk.pose.slots[0].color.r, 255);
    CHECK_EQ((int)r.sk.pose.slots[0].attachment, r.data->FindAttachmentName("b"));   // kept
    r.tr.track[2].weight = 0.5f;
    r.Step(0.f);
    CHECK(Near(r.B("torso").rotation, 0.f));
    CHECK(Near(r.B("torso").scaleX, 1.25f));
    CHECK(Near(r.B("torso").scaleY, 0.75f));
    r.tr.track[2].mask = (int16_t)r.data->FindMask("half");             // × 0.5 again
    r.Step(0.f);
    CHECK(Near(r.B("torso").rotation, 5.f));
    Rig plain;
    plain.Mix("b", 0.f);
    plain.Step(0.f);
    r.tr.track[2].weight = 0.f;
    r.Step(0.f);
    CHECK(SamePose(plain.sk.pose, r.sk.pose));
}

TEST(AnimMix_BuffersAreSizedOnce) {
    Rig r;
    std::vector<const void*> before, after;
    auto grab = [&r](std::vector<const void*>& v) {
        AnimMixBuffers& m = r.sk.pose.mix;
        v = { m.to.bones.data(), m.from.bones.data(), r.sk.pose.local.data() };
        for (int i = 0; i < kMaxAnimTracks; ++i) {
            v.push_back(m.shown[i].bones.data());
            v.push_back(m.snapshot[i].drawOrder.data());
            v.push_back(m.mixTurn[i].data());
        }
    };
    grab(before);
    for (int i = 0; i < 200; ++i) {
        if (i % 7 == 0)  r.Mix(i % 2 ? "a" : "walk", 0.2f);
        if (i % 11 == 0) r.Mix(i % 3 ? "swing" : nullptr, 0.1f, 1);
        r.Step(1.f / 60.f);
    }
    grab(after);
    CHECK(before == after);
}

// ── Controller layers ────────────────────────────────────────────────────────────────────────

namespace {

const char* kController = R"(, "controllers": { "hero": {
  "params": { "speed": { "type": "float" }, "attack": { "type": "trigger" }, "hurt": { "type": "trigger" } },
  "defaultMix": 0.2, "start": "idle",
  "states": { "idle": { "animation": "b" }, "walk": { "animation": "walk" }, "run": { "animation": "run" },
              "lunge": { "animation": "a", "mode": "hold" } },
  "transitions": [
    { "from": "idle", "to": "walk", "when": [ { "param": "speed", "op": ">", "value": 0.1 } ] },
    { "from": "walk", "to": "run",  "when": [ { "param": "speed", "op": ">", "value": 1.5 } ], "sync": true, "mix": 0.1 },
    { "from": "walk", "to": "idle", "when": [ { "param": "speed", "op": "<=", "value": 0.1 } ], "mix": 0 },
    { "from": "idle", "to": "lunge", "when": [ { "param": "attack" } ] } ],
  "layers": [
    { "name": "action", "mask": "upper", "start": "none",
      "states": { "none": {}, "swing": { "animation": "swing", "mode": "hold", "interrupt": "never" } },
      "transitions": [ { "from": "none", "to": "swing", "when": [ { "param": "attack" } ], "mix": 0.05 },
                       { "from": "swing", "to": "none", "exitTime": 1, "mix": 0.1 } ] },
    { "name": "react", "additive": true, "weight": 0.5, "start": "none",
      "states": { "none": {}, "flinch": { "animation": "flinch", "mode": "hold" } },
      "transitions": [ { "from": "any", "to": "flinch", "when": [ { "param": "hurt" } ], "toSelf": true },
                       { "from": "flinch", "to": "none", "exitTime": 1 } ] } ] } })";

struct Hero : Rig {
    const AnimControllerData* data2;
    AnimController c;
    Hero() : Rig(kController), data2(&data->controllers[0]) { AnimControllers::Init(c, data2, tr); }
    void Frame(float dt) {
        for (int i = 0; i < AnimController::kMaxLayers; ++i) c.Layer(i).changed = false;
        AnimControllers::Update(c, tr, sk);
        Step(dt);
    }
    std::string State(int layer) { return data2->Layer(layer).states[(size_t)c.Layer(layer).state].name; }
    void Set(const char* p, float v) { AnimControllers::SetFloat(c, data2->FindParam(p), v); }
};

} // namespace

TEST(AnimLayers_LoadAndStart) {
    Hero h;
    CHECK_EQ(h.data2->LayerCount(), 3);
    CHECK_EQ(h.data2->FindLayer("react"), 2);
    CHECK_EQ(h.data2->FindLayer("nope"), -1);
    CHECK(Near(h.data2->transitions[0].mix, 0.2f));      // defaultMix
    CHECK(Near(h.data2->transitions[2].mix, 0.f));       // explicit cut
    CHECK(Near(h.data2->Layer(2).transitions[0].mix, 0.2f));   // the controller's default
    CHECK(h.tr.track[2].additive);
    CHECK(Near(h.tr.track[2].weight, 0.5f));
    CHECK_EQ(h.State(1), std::string("none"));
    CHECK(!h.tr.track[0].IsMixing());                    // no fade into the start state
}

TEST(AnimLayers_AttackWhileWalking) {
    Hero h;
    h.Set("speed", 1.f);
    h.Frame(0.1f);
    CHECK_EQ(h.State(0), std::string("walk"));
    CHECK(h.tr.track[0].IsMixing());                     // the transition crossfades
    AnimControllers::SetTrigger(h.c, h.data2->FindParam("attack"));
    h.Frame(0.1f);
    CHECK_EQ(h.State(0), std::string("walk"));           // legs keep walking
    CHECK_EQ(h.State(1), std::string("swing"));
    CHECK(h.c.upper[0].changed);
    CHECK(!h.c.changed);
    CHECK(AnimControllers::Get(h.c, h.data2->FindParam("attack")) == 0.f);   // consumed
    int hits = h.Count("b"), track = -1;
    for (int i = 0; i < 6; ++i) {
        h.Frame(0.1f);
        for (int k = 0; k < h.ev.count; ++k)
            if ((int)h.ev.events[k].event == h.data->FindEvent("b")) { ++hits; track = h.ev.events[k].track; }
    }
    CHECK_EQ(hits, 1);
    CHECK_EQ(track, 1);
    CHECK_EQ(h.State(1), std::string("none"));           // back off after one pass
    CHECK_EQ(h.State(0), std::string("walk"));
}

TEST(AnimLayers_OneTriggerMovesTwoLayers) {
    Hero h;
    AnimControllers::SetTrigger(h.c, h.data2->FindParam("attack"));
    h.Frame(0.01f);
    CHECK_EQ(h.State(0), std::string("lunge"));
    CHECK_EQ(h.State(1), std::string("swing"));
}

TEST(AnimLayers_SyncKeepsThePhase) {
    Hero h;
    h.Set("speed", 1.f);
    h.Frame(0.f);
    h.Frame(0.75f);                                      // walk (1 s) at 0.75
    h.Set("speed", 2.f);
    h.Frame(0.f);
    CHECK_EQ(h.State(0), std::string("run"));
    CHECK(Near(h.tr.track[0].time, 0.375f));             // run (0.5 s) at the same 75 %
}

TEST(AnimLayers_MixingSwitchCuts) {
    Hero h;
    h.c.mixing = false;
    h.Set("speed", 1.f);
    h.Frame(0.1f);
    CHECK_EQ(h.State(0), std::string("walk"));
    CHECK(!h.tr.track[0].IsMixing());
}

TEST(AnimLayers_LoaderErrors) {
    auto errors = [](const std::string& more) { return Load(File(more)).errors; };
    const std::string base = R"("start": "s", "states": { "s": { "animation": "a" } })";
    auto layer = [&base](const std::string& l) {
        return ", \"controllers\": { \"c\": { " + base + ", \"layers\": [ " + l + " ] } }";
    };
    const std::string none = R"("start": "n", "states": { "n": {} })";
    CHECK(errors(layer("{ \"name\": \"x\", " + none + " }")).empty());
    CHECK(Has(errors(layer("{ " + none + " }")), "missing 'name'"));
    CHECK(Has(errors(layer("{ \"name\": \"x\", \"mask\": \"zz\", " + none + " }")), "unknown mask 'zz'"));
    CHECK(Has(errors(layer("{ \"name\": \"x\", \"start\": \"n\", \"states\": { \"n\": { \"animation\": \"zz\" } } }")), "unknown animation 'zz'"));
    const std::string x = "{ \"name\": \"x\", " + none + " }";
    CHECK(Has(errors(layer(x + "," + x)), "duplicate name"));
    CHECK(Has(errors(layer(x + "," + x + "," + x + "," + x)), "at most 3"));
    CHECK(Has(errors(", \"controllers\": { \"c\": { \"defaultMix\": -1, " + base + " } }"), "'defaultMix'"));
    CHECK(Has(errors(", \"controllers\": { \"c\": { " + none + " } }"), "unknown animation"));   // base needs one
    std::string bad = File();
    bad.replace(bad.find("[ \"torso\" ]"), 11, "[ \"nose\" ]");
    CHECK(Has(Load(bad).errors, "unknown bone 'nose'"));
}
