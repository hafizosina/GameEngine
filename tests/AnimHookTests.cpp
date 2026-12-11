// Animation stage 5, game side: skeleton events become gameplay (game/src/animation/AnimHooks.hpp).
// hit → Hitbox window (key float or config default), hit_off → window ends, footstep → sound by
// asset ID, spawn → SpawnQueue at a socket (mirroring respected). Headless, no audio.
#include "Test.hpp"
#include "anim/SkeletonLoader.hpp"
#include "anim/SkeletonSystems.hpp"
#include "animation/AnimHooks.hpp"
#include <cmath>
#include <string>
#include <vector>

using namespace Zhenzhu;

namespace {

SkeletonTexture FakeTex(const std::string&) {
    SkeletonTexture t;
    t.handle = { 1, 1 };
    t.size   = { 8.f, 8.f };
    return t;
}

// Arm along +x from the root; socket "muzzle" at the arm's tip: root + (30, 0).
const char* kHookRig = R"({
  "bones": [ { "name": "root" }, { "name": "arm", "parent": "root", "x": 10, "length": 20 } ],
  "slots": [ { "name": "arm", "bone": "arm", "attachment": "arm" } ],
  "skins": [ { "name": "default", "attachments": { "arm": { "arm": { "texture": "t" } } } } ],
  "sockets": [ { "name": "muzzle", "bone": "arm", "x": 20 } ],
  "events": { "hit": { "float": 0.2 }, "hit_off": {}, "footstep": { "string": "sfx.step" }, "spawn": {} },
  "animations": {
    "attack": { "duration": 1, "events": [
      { "time": 0.1, "name": "footstep" }, { "time": 0.25, "name": "hit" }, { "time": 0.5, "name": "hit_off" },
      { "time": 0.5, "name": "spawn" }, { "time": 0.75, "name": "footstep" } ] }
  }
})";

const char* kPlainRig = R"({
  "bones": [ { "name": "root" } ],
  "events": { "blink": {} },
  "animations": { "idle": { "duration": 1, "events": [ { "time": 0.5, "name": "blink" } ] } }
})";

constexpr float kDt = 0.125f;   // exact in binary

struct HookRig {
    std::unique_ptr<SkeletonData> data;
    Registry reg;
    Entity   e{};
    SkeletonAnimSystem  anim;
    SkeletonWorldSystem world;
    std::vector<std::string> sounds;
    AnimHookSystem hooks{ [this](const char* id) { sounds.emplace_back(id); } };

    HookRig(const char* json, const char* animation, float scaleX = 1.f) {
        auto r = LoadSkeletonJsonText(json, "test.hooks", FakeTex);
        for (const auto& er : r.errors) std::cerr << "    load error: " << er << "\n";
        data = std::move(r.data);
        e = reg.CreateEntity();
        reg.Emplace<AnimHooks>(e);            // replaced below; a failed load fails the CHECKs, not the run
        reg.Emplace<Hitbox>(e);
        reg.Emplace<SpawnQueue>(e);
        if (!data) return;
        auto& t = reg.Emplace<Transform2D>(e);
        t.position = { 100.f, 50.f };
        t.scale    = { scaleX, 1.f };
        Skeletons::Init(reg.Emplace<Skeleton2D>(e), data.get());
        Skeletons::Play(reg.Emplace<AnimTracks>(e), data->FindAnimation(animation), AnimPlayMode::Loop);
        reg.Emplace<AnimEvents>(e);
        reg.Get<SpawnQueue>(e).typeId = 1;
        reg.Get<AnimHooks>(e) = BindAnimHooks(*data, AnimHookConfig{});
    }
    void Frame() { anim.Update(reg, kDt); world.Update(reg, kDt); hooks.Update(reg, kDt); }
    void Frames(int n) { for (int i = 0; i < n; ++i) Frame(); }
    AnimHooks&  H()  { return reg.Get<AnimHooks>(e); }
    Hitbox&     Hb() { return reg.Get<Hitbox>(e); }
    SpawnQueue& Q()  { return reg.Get<SpawnQueue>(e); }
};

bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

} // namespace

TEST(AnimHooksBindByName) {
    HookRig r(kHookRig, "attack");
    CHECK(r.data != nullptr);
    CHECK(r.H().hit >= 0 && r.H().hitOff >= 0 && r.H().footstep >= 0 && r.H().spawn >= 0);
    CHECK(r.H().spawnSocket >= 0);
}

TEST(AnimHooksHitWindowFromEvents) {
    HookRig r(kHookRig, "attack");
    CHECK(!r.Hb().IsActive());
    r.Frames(3);                          // t = 0.375: hit (0.25) fired, hit_off (0.5) not yet
    CHECK_EQ(r.H().hits, 1u);
    CHECK(r.Hb().IsActive());
    CHECK(Near(r.Hb().activeLeft, 0.2f)); // the key's float, not the config default
    r.Frames(2);                          // t = 0.625: hit_off fired
    CHECK_EQ(r.H().hitEnds, 1u);
    CHECK(!r.Hb().IsActive());
}

TEST(AnimHooksFootstepsPlayTheKeysSound) {
    HookRig r(kHookRig, "attack");
    r.Frames(8);                          // one full pass
    CHECK_EQ(r.H().footsteps, 2u);
    CHECK_EQ(r.sounds.size(), (size_t)2);
    CHECK(r.sounds.size() == 2 && r.sounds[0] == "sfx.step" && r.sounds[1] == "sfx.step");
}

TEST(AnimHooksSpawnFromSocket) {
    HookRig r(kHookRig, "attack");
    r.Frames(5);                          // t = 0.625: spawn (0.5) fired — a key fires once time passes it
    CHECK_EQ(r.H().spawns, 1u);
    CHECK_EQ(r.Q().count, 1);
    const auto& s = r.Q().entries[0];
    CHECK(Near(s.origin.x, 130.f) && Near(s.origin.y, 50.f));
    CHECK(Near(s.direction.x, 1.f) && Near(s.direction.y, 0.f));
}

TEST(AnimHooksSpawnMirrored) {
    HookRig r(kHookRig, "attack", -1.f);
    r.Frames(5);
    CHECK_EQ(r.Q().count, 1);
    const auto& s = r.Q().entries[0];
    CHECK(Near(s.origin.x, 70.f) && Near(s.origin.y, 50.f));
    CHECK(Near(s.direction.x, -1.f) && Near(s.direction.y, 0.f));
}

TEST(AnimHooksRigWithoutHookEventsDoesNothing) {
    HookRig r(kPlainRig, "idle");
    CHECK(r.H().hit == -1 && r.H().footstep == -1 && r.H().spawn == -1 && r.H().spawnSocket == -1);
    r.Frames(8);
    CHECK(!r.Hb().IsActive());
    CHECK_EQ(r.Q().count, 0);
    CHECK(r.sounds.empty());
}
