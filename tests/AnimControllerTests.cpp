// Skeletal animation stage 5: the animation controller (transitions, conditions, exit time,
// triggers, any-state priority, interrupt rules), events across state changes, skins (combining,
// hidden entries, skin sets), facing skins, sockets (world transform under mirrored / scaled
// roots, SocketFollow), JSON validation and no per-frame allocation. Headless.
#include "Test.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonLoader.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "anim/SkeletonSystems.hpp"
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <new>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace Zhenzhu;

// ── Allocation counter ───────────────────────────────────────────────────────────────────────
// Global operator new for the whole test binary: counts only while g_CountNews is on (the
// AnimStage5NoPerFrameAllocation measurement), otherwise a plain malloc.
namespace {
std::atomic<bool> g_CountNews{ false };
std::atomic<long> g_News{ 0 };
}
void* operator new(std::size_t n) {
    if (g_CountNews.load(std::memory_order_relaxed)) g_News.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return operator new(n); }
// std::stable_sort allocates with the nothrow form: replaced too, so new and delete always match.
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    if (g_CountNews.load(std::memory_order_relaxed)) g_News.fetch_add(1, std::memory_order_relaxed);
    return std::malloc(n ? n : 1);
}
void* operator new[](std::size_t n, const std::nothrow_t& t) noexcept { return operator new(n, t); }
void operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

SkeletonTexture FakeTexture(const std::string&) {
    SkeletonTexture t;
    t.handle = { 1, 1 };
    t.size   = { 8.f, 8.f };
    return t;
}

SkeletonLoadResult Load(const std::string& text) {
    return LoadSkeletonJsonText(text, "test.rig5", FakeTexture);
}

bool HasError(const SkeletonLoadResult& r, const std::string& needle) {
    for (const auto& e : r.errors)
        if (e.find(needle) != std::string::npos && e.find("test.rig5") != std::string::npos) return true;
    return false;
}

std::string Errors(const SkeletonLoadResult& r) {
    std::string s;
    for (const auto& e : r.errors) s += e + " | ";
    return s;
}

// Region attachments differ by "x" so a test can tell which one a slot resolved to.
const char* kRig = R"({
  "bones": [ { "name": "root" },
             { "name": "arm",  "parent": "root", "x": 10, "rotation": 90, "length": 20 },
             { "name": "hand", "parent": "arm",  "x": 20 } ],
  "slots": [ { "name": "body", "bone": "root", "attachment": "body" },
             { "name": "head", "bone": "root", "attachment": "head" },
             { "name": "eye",  "bone": "root", "attachment": "eye" },
             { "name": "hat",  "bone": "root", "attachment": "hat" } ],
  "facings": [ "side", "front", "back" ],
  "skins": [
    { "name": "default",
      "attachments": { "body": { "body": { "texture": "t", "x": 0 } },
                       "head": { "head": { "texture": "t", "x": 0 } },
                       "eye":  { "eye":  { "texture": "t", "x": 0 } } },
      "facings": { "front": { "head": { "head": { "texture": "t", "x": 1 } } },
                   "back":  { "head": { "head": { "texture": "t", "x": 2 } }, "eye": { "eye": null } } } },
    { "name": "red",  "attachments": { "body": { "body": { "texture": "t", "x": 5 } } } },
    { "name": "hat",  "attachments": { "hat": { "hat": { "texture": "t", "x": 0 } } },
      "facings": { "back": { "hat": { "hat": { "texture": "t", "x": 3 } } } } },
    { "name": "bald", "attachments": { "hat": { "hat": null }, "body": { "body": { "texture": "t", "x": 7 } } } }
  ],
  "skinSets": { "knight": [ "red", "hat" ] },
  "sockets": [ { "name": "grip", "bone": "hand", "x": 4, "y": 1, "rotation": 30 } ],
  "events": { "start": {}, "end": { "int": 2, "float": 0.5, "string": "sfx.land" }, "step": {} },
  "animations": {
    "idle": { "duration": 1,    "events": [ { "time": 0, "name": "start" } ] },
    "walk": { "duration": 0.5,  "events": [ { "time": 0, "name": "step" }, { "time": 0.25, "name": "step" } ] },
    "jump": { "duration": 0.5,  "events": [ { "time": 0, "name": "start" }, { "time": 0.5, "name": "end" } ] },
    "hurt": { "duration": 0.25 }
  },
  "controllers": {
    "main": {
      "params": { "speed": { "type": "float" }, "jump": { "type": "trigger" }, "hurt": { "type": "trigger" },
                  "dead": { "type": "bool" }, "facing": { "type": "int" }, "rush": { "type": "bool" },
                  "scale": { "type": "float", "default": 2 } },
      "start": "idle",
      "facingParam": "facing",
      "states": {
        "idle": { "animation": "idle" },
        "walk": { "animation": "walk", "speedParam": "speed" },
        "jump": { "animation": "jump", "mode": "hold", "interrupt": "never" },
        "hurt": { "animation": "hurt", "mode": "hold", "interrupt": 0.5 },
        "dead": { "animation": "hurt", "mode": "hold", "interrupt": "never" }
      },
      "transitions": [
        { "from": "idle", "to": "walk", "when": [ { "param": "speed", "op": ">",  "value": 0.1 } ] },
        { "from": "walk", "to": "idle", "when": [ { "param": "speed", "op": "<=", "value": 0.1 } ] },
        { "from": "any",  "to": "jump", "when": [ { "param": "jump" } ], "mix": 0.1 },
        { "from": "jump", "to": "idle", "exitTime": 1 },
        { "from": "any",  "to": "hurt", "when": [ { "param": "hurt" } ], "toSelf": true },
        { "from": "hurt", "to": "idle", "exitTime": 1 },
        { "from": "any",  "to": "dead", "when": [ { "param": "dead", "op": "==", "value": true } ], "priority": 10, "force": true },
        { "from": "walk", "to": "jump", "when": [ { "param": "rush" } ], "priority": 5 }
      ]
    }
  }
})";

// Transition indices in the file above.
enum { T_IdleWalk, T_WalkIdle, T_AnyJump, T_JumpIdle, T_AnyHurt, T_HurtIdle, T_AnyDead, T_WalkRush };

struct Rig {
    std::unique_ptr<SkeletonData> data;
    const AnimControllerData*     ctrl = nullptr;
    Registry reg;
    Entity   e{};
    AnimControllerSystem controllers;
    SkeletonAnimSystem   anim;
    SkeletonWorldSystem  world;
    int pSpeed = -1, pJump = -1, pHurt = -1, pDead = -1, pFacing = -1, pRush = -1;
    int eStart = -1, eEnd = -1, eStep = -1;

    Rig() {
        auto r = Load(kRig);
        if (!r.errors.empty()) std::cout << "    load errors: " << Errors(r) << "\n";
        data = std::move(r.data);
        if (!data) return;
        ctrl    = &data->controllers[(size_t)data->FindController("main")];
        pSpeed  = ctrl->FindParam("speed");  pJump = ctrl->FindParam("jump");
        pHurt   = ctrl->FindParam("hurt");   pDead = ctrl->FindParam("dead");
        pFacing = ctrl->FindParam("facing"); pRush = ctrl->FindParam("rush");
        eStart  = data->FindEvent("start");  eEnd  = data->FindEvent("end");  eStep = data->FindEvent("step");
        e = reg.CreateEntity();
        reg.Emplace<Transform2D>(e);
        Skeletons::Init(reg.Emplace<Skeleton2D>(e), data.get());
        auto& tracks = reg.Emplace<AnimTracks>(e);
        reg.Emplace<AnimEvents>(e);
        AnimControllers::Init(reg.Emplace<AnimController>(e), ctrl, tracks);
    }
    AnimController& C() { return reg.Get<AnimController>(e); }
    AnimTrack& Track() { return reg.Get<AnimTracks>(e).track[0]; }
    Skeleton2D& Sk() { return reg.Get<Skeleton2D>(e); }
    std::string State() { return C().state >= 0 ? ctrl->states[(size_t)C().state].name : "-"; }
    // One frame in system order; returns how many events of `ev` fired.
    int Frame(float dt, int ev = -1) {
        controllers.Update(reg, dt);
        anim.Update(reg, dt);
        world.Update(reg, dt);
        const AnimEvents& evs = reg.Get<AnimEvents>(e);
        int n = 0;
        for (int i = 0; i < evs.count; ++i) if (ev < 0 || (int)evs.events[i].event == ev) ++n;
        return n;
    }
    // x of the region a slot draws now (attachment identity), -1 if it draws nothing.
    float SlotX(const char* slot) {
        const int a = Skeletons::SlotAttachment(Sk(), data->FindSlot(slot));
        return a < 0 ? -1.f : data->attachments[(size_t)a].x;
    }
};

constexpr float kDt = 0.125f;   // exact in binary: event / exit-time boundaries are exact

} // namespace

// ── Controller ───────────────────────────────────────────────────────────────────────────────

TEST(AnimCtrlLoadsAndStarts) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    CHECK_EQ(r.ctrl->states.size(), (size_t)5);
    CHECK_EQ(r.ctrl->params.size(), (size_t)7);
    CHECK_EQ(r.ctrl->transitions.size(), (size_t)8);
    CHECK_EQ(r.State(), std::string("idle"));
    CHECK_EQ((int)r.Track().animation, r.data->FindAnimation("idle"));
    CHECK_EQ(r.C().changes, 0u);
    CHECK(Near(AnimControllers::Get(r.C(), r.ctrl->FindParam("scale")), 2.f));   // default
    // walk's candidates: dead (priority 10), rush (5), then any-state jump / hurt before walk→idle.
    const size_t walk = (size_t)r.ctrl->FindState("walk");
    std::vector<int> order;
    for (uint16_t i = r.ctrl->candidateStart[walk]; i < r.ctrl->candidateStart[walk + 1]; ++i)
        order.push_back(r.ctrl->candidates[i]);
    CHECK((order == std::vector<int>{ T_AnyDead, T_WalkRush, T_AnyJump, T_AnyHurt, T_WalkIdle }));
}

TEST(AnimCtrlConditionsAndSpeedParam) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("idle"));
    AnimControllers::SetFloat(r.C(), r.pSpeed, 0.1f);   // not > 0.1
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("idle"));
    AnimControllers::SetFloat(r.C(), r.pSpeed, 1.5f);
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("walk"));
    CHECK(r.C().changed);
    CHECK_EQ((int)r.C().lastTransition, (int)T_IdleWalk);
    CHECK(Near(r.Track().speed, 1.5f));                   // speed × speedParam
    CHECK(Near(r.Track().time, kDt * 1.5f));
    r.Frame(kDt);
    CHECK(!r.C().changed);
    AnimControllers::SetFloat(r.C(), r.pSpeed, 0.f);
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("idle"));
    CHECK_EQ((int)r.C().previous, r.ctrl->FindState("walk"));
    CHECK_EQ(r.C().changes, 2u);
    // Out-of-range parameter indices are ignored.
    AnimControllers::SetFloat(r.C(), 99, 1.f);
    AnimControllers::SetFloat(r.C(), -1, 1.f);
    CHECK(Near(AnimControllers::Get(r.C(), 99), 0.f));
}

TEST(AnimCtrlExitTimeAndTriggerConsumedOnce) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    AnimControllers::SetTrigger(r.C(), r.pJump);
    int ends = 0, starts = r.Frame(kDt, r.eStart);   // idle → jump, jump's time-0 "start"
    CHECK_EQ(r.State(), std::string("jump"));
    CHECK_EQ(starts, 1);
    CHECK(Near(AnimControllers::Get(r.C(), r.pJump), 0.f));   // consumed
    CHECK(Near(r.C().pendingMix, 0.1f));                      // stage 2 hook recorded
    for (int i = 0; i < 3; ++i) ends += r.Frame(kDt, r.eEnd);  // t = 0.25, 0.375, 0.5 (end fires)
    CHECK_EQ(ends, 1);
    CHECK(r.Track().finished);
    CHECK_EQ(r.State(), std::string("jump"));                  // exit time is seen next frame
    ends += r.Frame(kDt, r.eEnd);
    CHECK_EQ(r.State(), std::string("idle"));
    CHECK_EQ((int)r.C().lastTransition, (int)T_JumpIdle);
    for (int i = 0; i < 10; ++i) ends += r.Frame(kDt, r.eEnd);
    CHECK_EQ(ends, 1);
    CHECK_EQ(r.State(), std::string("idle"));                  // the trigger did not fire twice
    CHECK_EQ(r.C().changes, 2u);
}

TEST(AnimCtrlInterruptRules) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    AnimControllers::SetTrigger(r.C(), r.pJump);
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("jump"));
    // "never": a hurt trigger (any-state, no exit time, not force) waits; it stays set.
    AnimControllers::SetTrigger(r.C(), r.pHurt);
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("jump"));
    CHECK(Near(AnimControllers::Get(r.C(), r.pHurt), 1.f));
    // force: dead cuts through "never".
    AnimControllers::SetBool(r.C(), r.pDead, true);
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("dead"));
    // dead stays true but an any-state transition does not re-enter the state it is in.
    const uint32_t changes = r.C().changes;
    for (int i = 0; i < 5; ++i) r.Frame(kDt);
    CHECK_EQ(r.C().changes, changes);
    CHECK_EQ(r.State(), std::string("dead"));

    // AfterTime 0.5 (hurt, 0.25 s): hurt → hurt (toSelf) is blocked before half way, allowed after.
    Rig h;
    if (!h.data) { CHECK(false); return; }
    AnimControllers::SetTrigger(h.C(), h.pHurt);
    h.Frame(0.0625f);                                     // enter hurt, t = 0.0625 (0.25 normalised)
    CHECK_EQ(h.State(), std::string("hurt"));
    AnimControllers::SetTrigger(h.C(), h.pHurt);
    h.Frame(0.0625f);                                     // 0.25 < 0.5: not interruptible → t = 0.125
    CHECK_EQ(h.C().changes, 1u);
    CHECK(Near(h.Track().time, 0.125f));
    h.Frame(0.0625f);                                     // 0.5 ≥ 0.5: re-enters hurt (toSelf)
    CHECK_EQ(h.C().changes, 2u);
    CHECK_EQ(h.State(), std::string("hurt"));
    CHECK(Near(h.Track().time, 0.0625f));
}

TEST(AnimCtrlAnyStatePriority) {
    // Equal priority: the any-state jump beats walk's own walk → idle (earlier in the file).
    Rig r;
    if (!r.data) { CHECK(false); return; }
    AnimControllers::SetFloat(r.C(), r.pSpeed, 1.f);
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("walk"));
    AnimControllers::SetFloat(r.C(), r.pSpeed, 0.f);
    AnimControllers::SetTrigger(r.C(), r.pJump);
    r.Frame(kDt);
    CHECK_EQ(r.State(), std::string("jump"));
    CHECK_EQ((int)r.C().lastTransition, (int)T_AnyJump);

    // Higher priority wins over any-state: rush (own, 5) beats jump (any, 0).
    Rig p;
    if (!p.data) { CHECK(false); return; }
    AnimControllers::SetFloat(p.C(), p.pSpeed, 1.f);
    p.Frame(kDt);
    AnimControllers::SetBool(p.C(), p.pRush, true);
    AnimControllers::SetTrigger(p.C(), p.pJump);
    p.Frame(kDt);
    CHECK_EQ((int)p.C().lastTransition, (int)T_WalkRush);
    CHECK(Near(AnimControllers::Get(p.C(), p.pJump), 1.f));   // not tested by rush: not consumed
    // And priority 10 (dead) beats both.
    Rig q;
    if (!q.data) { CHECK(false); return; }
    AnimControllers::SetFloat(q.C(), q.pSpeed, 1.f);
    q.Frame(kDt);
    AnimControllers::SetBool(q.C(), q.pRush, true);
    AnimControllers::SetBool(q.C(), q.pDead, true);
    q.Frame(kDt);
    CHECK_EQ(q.State(), std::string("dead"));
}

TEST(AnimCtrlEventsOnceAcrossStateChanges) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    AnimControllers::SetFloat(r.C(), r.pSpeed, 1.f);
    int steps = r.Frame(kDt, r.eStep);   // idle → walk: [0, .125) step@0
    steps += r.Frame(kDt, r.eStep);      // [.125, .25)
    steps += r.Frame(kDt, r.eStep);      // [.25, .375) step@.25
    CHECK_EQ(steps, 2);
    AnimControllers::SetFloat(r.C(), r.pSpeed, 0.f);
    steps += r.Frame(kDt, r.eStep);      // → idle: walk's remaining keys never fire
    CHECK_EQ(r.State(), std::string("idle"));
    CHECK_EQ(steps, 2);
    // Back to walk with a hitch: one long frame from time 0 fires each key of the pass once.
    AnimControllers::SetFloat(r.C(), r.pSpeed, 1.f);
    steps += r.Frame(0.4f, r.eStep);     // [0, .4): step@0, step@.25
    CHECK_EQ(steps, 4);
    // A frame that both switches state and wraps: idle's start fires exactly once.
    AnimControllers::SetFloat(r.C(), r.pSpeed, 0.f);
    CHECK_EQ(r.Frame(2.5f, r.eStart), 3);   // idle (1 s loop) from 0 over 2.5 s: passes start at 0, 1, 2
    // Payload comes from the declaration (int 2, float 0.5, string) — checked on jump's "end".
    AnimControllers::SetTrigger(r.C(), r.pJump);
    r.Frame(kDt);
    for (int i = 0; i < 3; ++i) {
        r.Frame(kDt);
        const AnimEvents& ev = r.reg.Get<AnimEvents>(r.e);
        for (int k = 0; k < ev.count; ++k)
            if ((int)ev.events[k].event == r.eEnd) {
                CHECK_EQ(ev.events[k].intValue, 2);
                CHECK(Near(ev.events[k].floatValue, 0.5f));
                CHECK_EQ(std::string(ev.events[k].stringValue), std::string("sfx.land"));
            }
    }
}

// ── Skins and facing ─────────────────────────────────────────────────────────────────────────

TEST(AnimSkinCombine) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    Skeleton2D& sk = r.Sk();
    CHECK(Near(r.SlotX("body"), 0.f));
    CHECK(Near(r.SlotX("hat"), -1.f));     // only the hat skin has it
    const int red = r.data->FindSkin("red"), hat = r.data->FindSkin("hat"), bald = r.data->FindSkin("bald");
    const int both[] = { red, hat };
    Skeletons::SetSkins(sk, both, 2);
    CHECK(Near(r.SlotX("body"), 5.f));
    CHECK(Near(r.SlotX("hat"), 0.f));
    CHECK(Near(r.SlotX("head"), 0.f));     // from the default skin
    // Later skin wins; null hides even what an earlier skin gave.
    const int three[] = { red, hat, bald };
    Skeletons::SetSkins(sk, three, 3);
    CHECK(Near(r.SlotX("body"), 7.f));
    CHECK(Near(r.SlotX("hat"), -1.f));
    const int swapped[] = { bald, red, hat };
    Skeletons::SetSkins(sk, swapped, 3);
    CHECK(Near(r.SlotX("body"), 5.f));
    CHECK(Near(r.SlotX("hat"), 0.f));
    // Skin sets; invalid / default indices are skipped; kMaxSkins caps it.
    Skeletons::SetSkinSet(sk, r.data->FindSkinSet("knight"));
    CHECK_EQ((int)sk.skinCount, 2);
    CHECK(Near(r.SlotX("body"), 5.f) && Near(r.SlotX("hat"), 0.f));
    const int junk[] = { 0, -3, 99, hat, hat, hat, hat, hat };
    Skeletons::SetSkins(sk, junk, 8);
    CHECK_EQ((int)sk.skinCount, Skeleton2D::kMaxSkins);
    Skeletons::SetSkin(sk, 0);
    CHECK_EQ((int)sk.skinCount, 0);
    CHECK(Near(r.SlotX("body"), 0.f) && Near(r.SlotX("hat"), -1.f));
    // An attachment timeline key that hides the slot still wins over the table (name -1).
    sk.pose.slots[(size_t)r.data->FindSlot("body")].attachment = -1;
    CHECK(Near(r.SlotX("body"), -1.f));
}

TEST(AnimFacingSkins) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    Skeleton2D& sk = r.Sk();
    Skeletons::SetSkin(sk, r.data->FindSkin("hat"));
    CHECK(Near(r.SlotX("head"), 0.f) && Near(r.SlotX("eye"), 0.f) && Near(r.SlotX("hat"), 0.f));
    // Driven by the controller's facing param (front = 1, back = 2).
    AnimControllers::SetInt(r.C(), r.pFacing, r.data->FindFacing("front"));
    r.Frame(kDt);
    CHECK_EQ((int)sk.facing, 1);
    CHECK(Near(r.SlotX("head"), 1.f));
    CHECK(Near(r.SlotX("eye"), 0.f));
    CHECK(Near(r.SlotX("hat"), 0.f));     // no front variant: the neutral one
    AnimControllers::SetInt(r.C(), r.pFacing, r.data->FindFacing("back"));
    r.Frame(kDt);
    CHECK(Near(r.SlotX("head"), 2.f));
    CHECK(Near(r.SlotX("eye"), -1.f));    // the back view hides the eye
    CHECK(Near(r.SlotX("hat"), 3.f));     // the hat layer's back variant
    AnimControllers::SetInt(r.C(), r.pFacing, 7);   // clamped to the last facing
    r.Frame(kDt);
    CHECK_EQ((int)sk.facing, 2);
    AnimControllers::SetInt(r.C(), r.pFacing, 0);
    r.Frame(kDt);
    CHECK(Near(r.SlotX("head"), 0.f) && Near(r.SlotX("eye"), 0.f) && Near(r.SlotX("hat"), 0.f));
    // Rendering uses the table: the back view draws one part fewer (no eye).
    RenderQueue q;
    q.Begin();
    const Affine2 root = Affine2::FromTRS({ 0.f, 0.f }, 0.f, { 1.f, 1.f });
    CHECK_EQ(Skeletons::SubmitSkeleton(sk, root, q, 0.f, 1u), 4);
    Skeletons::SetFacing(sk, 2);
    q.Begin();
    CHECK_EQ(Skeletons::SubmitSkeleton(sk, root, q, 0.f, 1u), 3);
}

// ── Sockets ──────────────────────────────────────────────────────────────────────────────────

TEST(AnimSocketWorldMirroredScaled) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    const int grip = r.data->FindSocket("grip");
    CHECK_EQ(grip, 0);
    // Skeleton space: arm at (10, 0) rotated 90 (X axis (0, 1), Y axis (-1, 0)); hand at
    // arm(20, 0) = (10, 20); grip (4, 1) in hand = (10 - 1, 20 + 4) = (9, 24), X axis at 120°.
    const Affine2 id = Affine2::FromTRS({ 0.f, 0.f }, 0.f, { 1.f, 1.f });
    const Skeletons::SocketPose s0 = Skeletons::SocketWorld(r.Sk(), grip, id);
    CHECK(s0.valid);
    CHECK(Near(s0.position.x, 9.f) && Near(s0.position.y, 24.f));
    CHECK(Near(s0.rotation, 120.f));
    CHECK(!s0.mirrored);
    // Root mirrored and scaled (-2, 1) at (100, 50): x' = 100 - 2x, y' = 50 + y.
    // X axis (cos 120, sin 120) → (1, 0.866): rotation atan2(0.866, 1), |X| = sqrt(1.75),
    // det = -2 → scale.y = -2 / |X|.
    auto& t = r.reg.Get<Transform2D>(r.e);
    t.position = { 100.f, 50.f };
    t.scale    = { -2.f, 1.f };
    const Skeletons::SocketPose s = Skeletons::SocketWorld(r.reg, r.e, grip);
    CHECK(s.valid && s.mirrored);
    CHECK(Near(s.position.x, 82.f) && Near(s.position.y, 74.f));
    const float sx = std::sqrt(1.75f);
    CHECK(Near(s.rotation, std::atan2(0.8660254f, 1.f) * 57.2957795f));
    CHECK(Near(s.scale.x, sx) && Near(s.scale.y, -2.f / sx));
    // Matrix agrees with root ∘ bone ∘ socket applied to a point.
    const Vec2 p = s.matrix.Apply({ 1.f, 0.f });
    CHECK(Near(p.x, 82.f + 1.f) && Near(p.y, 74.f + 0.8660254f));
    // Rotated root (90°) and a non-uniform parent bone scale: arm scaleY 3 (across the arm) leaves
    // the hand on the arm's X axis but triples the grip's y offset (1).
    t.position = { 0.f, 0.f };
    t.scale    = { 1.f, 1.f };
    t.rotation = 90.f;
    BoneOverrides o;
    o.Set(r.data->FindBone("arm"), 1.f, 3.f);
    Skeletons::UpdateWorld(*r.data, r.Sk().pose, &o);
    const Skeletons::SocketPose s2 = Skeletons::SocketWorld(r.reg, r.e, grip);
    // skeleton space: (10 - 3·1, 20 + 4) = (7, 24); root rotated 90: (x, y) → (-y, x) = (-24, 7).
    CHECK(Near(s2.position.x, -24.f) && Near(s2.position.y, 7.f));
    // Invalid socket: not valid, position = root origin.
    CHECK(!Skeletons::SocketWorld(r.Sk(), 5, id).valid);
    CHECK(!Skeletons::SocketWorld(r.reg, Entity{ entt::null }, 0).valid);
}

TEST(AnimSocketFollow) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    auto& t = r.reg.Get<Transform2D>(r.e);
    t.position = { 100.f, 50.f };
    t.scale    = { -2.f, 1.f };
    r.reg.Emplace<Interpolation>(r.e).prevPos = { 90.f, 50.f };
    Entity f = r.reg.CreateEntity();
    r.reg.Emplace<Transform2D>(f);
    r.reg.Emplace<Interpolation>(f);
    r.reg.Emplace<Sprite>(f);
    auto& sf = r.reg.Emplace<SocketFollow>(f);
    sf.target = r.e;
    sf.socket = (int16_t)r.data->FindSocket("grip");
    sf.rotationOffset = 10.f;
    SocketFollowSystem follow;
    r.Frame(kDt);
    follow.Update(r.reg, kDt);
    const Transform2D& ft = r.reg.Get<Transform2D>(f);
    CHECK(Near(ft.position.x, 82.f) && Near(ft.position.y, 74.f));
    CHECK(Near(ft.rotation, std::atan2(0.8660254f, 1.f) * 57.2957795f + 10.f));
    CHECK(r.reg.Get<Sprite>(f).flipY);
    // Previous position = the socket under the target's previous root (90, 50): 10 units left.
    const Interpolation& fi = r.reg.Get<Interpolation>(f);
    CHECK(Near(fi.prevPos.x, 72.f) && Near(fi.prevPos.y, 74.f));
    CHECK(Near(fi.prevRotation, ft.rotation));
    // Facing right again: no flip. A destroyed target leaves the follower where it was.
    t.scale = { 1.f, 1.f };
    follow.Update(r.reg, kDt);
    CHECK(!r.reg.Get<Sprite>(f).flipY);
    const Vec2 before = ft.position;
    r.reg.Raw().destroy(r.e);
    follow.Update(r.reg, kDt);
    CHECK(Near(ft.position.x, before.x) && Near(ft.position.y, before.y));
}

// ── Validation ───────────────────────────────────────────────────────────────────────────────

namespace {
// kRig with one substring replaced (the replaced text must exist).
std::string Mutate(const std::string& from, const std::string& to) {
    std::string s = kRig;
    const size_t at = s.find(from);
    if (at == std::string::npos) return "{}";
    return s.replace(at, from.size(), to);
}
}

TEST(AnimStage5ValidationErrors) {
    CHECK(Load(kRig).errors.empty());
    struct Case { const char* from; const char* to; const char* error; };
    const Case cases[] = {
        { "\"start\": \"idle\"", "\"start\": \"nap\"", "unknown start state 'nap'" },
        { "{ \"from\": \"idle\", \"to\": \"walk\"", "{ \"from\": \"idel\", \"to\": \"walk\"", "unknown state 'idel' in 'from'" },
        { "{ \"from\": \"jump\", \"to\": \"idle\"", "{ \"from\": \"jump\", \"to\": \"sleep\"", "unknown state 'sleep' in 'to'" },
        { "\"walk\": { \"animation\": \"walk\"", "\"walk\": { \"animation\": \"run\"", "unknown animation 'run'" },
        { "{ \"param\": \"speed\", \"op\": \">\"", "{ \"param\": \"sped\", \"op\": \">\"", "unknown param 'sped'" },
        { "\"speedParam\": \"speed\"", "\"speedParam\": \"spd\"", "unknown param 'spd'" },
        { "\"speedParam\": \"speed\"", "\"speedParam\": \"dead\"", "wrong type (bool)" },
        { "\"facingParam\": \"facing\"", "\"facingParam\": \"speed\"", "wrong type (float)" },
        { "{ \"param\": \"jump\" }", "{ \"param\": \"jump\", \"op\": \">\", \"value\": 0 }", "takes no 'op'" },
        { "\"op\": \"==\", \"value\": true", "\"op\": \">\", \"value\": true", "compares with \"==\" or \"!=\" only" },
        { "\"op\": \">\",  \"value\": 0.1", "\"op\": \"~\",  \"value\": 0.1", "needs 'op'" },
        { "\"op\": \">\",  \"value\": 0.1", "\"op\": \">\"", "needs a number 'value'" },
        { "\"mode\": \"hold\", \"interrupt\": \"never\" },\n        \"hurt\"", "\"mode\": \"pingpong\" },\n        \"hurt\"", "unknown mode 'pingpong'" },
        { "\"interrupt\": 0.5", "\"interrupt\": \"sometimes\"", "'interrupt' must be" },
        { "\"type\": \"float\", \"default\": 2", "\"type\": \"vector\"", "unknown type 'vector'" },
        { "\"knight\": [ \"red\", \"hat\" ]", "\"knight\": [ \"red\", \"cape\" ]", "unknown skin \"cape\"" },
        { "\"bone\": \"hand\", \"x\": 4", "\"bone\": \"wrist\", \"x\": 4", "socket 'grip': unknown bone 'wrist'" },
        { "\"facings\": { \"back\": { \"hat\"", "\"facings\": { \"up\": { \"hat\"", "unknown facing 'up'" },
        { "\"eye\": { \"eye\": null }", "\"iris\": { \"eye\": null }", "unknown slot 'iris'" },
        { "\"facings\": [ \"side\", \"front\", \"back\" ]", "\"facings\": [ \"side\", \"side\" ]", "facing 'side': duplicate name" },
    };
    for (const Case& c : cases) {
        const std::string text = Mutate(c.from, c.to);
        auto r = Load(text);
        const bool ok = !r.data && HasError(r, c.error);
        if (!ok) std::cout << "    case '" << c.error << "': " << (text == "{}" ? "pattern not found" : Errors(r)) << "\n";
        CHECK(ok);
    }
    // Too many params.
    std::string many = "{ \"bones\": [ { \"name\": \"root\" } ], \"animations\": { \"a\": {} }, "
                       "\"controllers\": { \"c\": { \"start\": \"s\", \"states\": { \"s\": { \"animation\": \"a\" } }, \"params\": {";
    for (int i = 0; i < 17; ++i) many += std::string(i ? "," : "") + "\"p" + std::to_string(i) + "\": {}";
    many += "} } } }";
    auto r = Load(many);
    CHECK(!r.data && HasError(r, "17 params, at most 16"));
    // Missing start; no states.
    auto r2 = Load(R"({ "bones": [ { "name": "root" } ], "animations": { "a": {} },
                        "controllers": { "c": { "states": { "s": { "animation": "a" } } } } })");
    CHECK(!r2.data && HasError(r2, "missing 'start' state"));
    auto r3 = Load(R"({ "bones": [ { "name": "root" } ], "controllers": { "c": { "start": "s" } } })");
    CHECK(!r3.data && HasError(r3, "no 'states'"));
}

// ── Allocation ───────────────────────────────────────────────────────────────────────────────

TEST(AnimStage5NoPerFrameAllocation) {
    Rig r;
    if (!r.data) { CHECK(false); return; }
    // 10 more controlled instances with a follower each.
    std::vector<Entity> ents{ r.e };
    for (int i = 0; i < 10; ++i) {
        Entity e = r.reg.CreateEntity();
        r.reg.Emplace<Transform2D>(e).position = { (float)i * 20.f, 0.f };
        r.reg.Emplace<Interpolation>(e);
        Skeletons::Init(r.reg.Emplace<Skeleton2D>(e), r.data.get());
        auto& tracks = r.reg.Emplace<AnimTracks>(e);
        r.reg.Emplace<AnimEvents>(e);
        AnimControllers::Init(r.reg.Emplace<AnimController>(e), r.ctrl, tracks);
        Entity f = r.reg.CreateEntity();
        r.reg.Emplace<Transform2D>(f);
        r.reg.Emplace<Interpolation>(f);
        r.reg.Emplace<Sprite>(f);
        auto& sf = r.reg.Emplace<SocketFollow>(f);
        sf.target = e;
        sf.socket = 0;
        ents.push_back(e);
    }
    SocketFollowSystem   follow;
    SkeletonRenderSystem render;
    RenderQueue          q;
    const int knight = r.data->FindSkinSet("knight");
    const int setCount = (int)r.data->skinSets.size();
    auto frame = [&](int i) {
        for (Entity e : ents) {
            auto& c = r.reg.Get<AnimController>(e);
            AnimControllers::SetFloat(c, r.pSpeed, (i / 7) % 2 ? 1.f : 0.f);
            if (i % 11 == 0) AnimControllers::SetTrigger(c, r.pJump);
            if (i % 17 == 0) AnimControllers::SetTrigger(c, r.pHurt);
            AnimControllers::SetInt(c, r.pFacing, (i / 5) % 3);
            if (i % 13 == 0) Skeletons::SetSkinSet(r.reg.Get<Skeleton2D>(e), (i / 13) % 2 ? knight : -1);
        }
        r.Frame(i % 40 == 0 ? 0.6f : 1.f / 60.f);
        follow.Update(r.reg, 1.f / 60.f);
        q.Begin(Rect{ -1000.f, -1000.f, 3000.f, 3000.f });
        render.Submit(r.reg, q, 0.5f);
        q.Sort();
    };
    for (int i = 0; i < 60; ++i) frame(i);   // warm-up: queue and arena reach their size
    CHECK(setCount == 1);
    g_News = 0;
    g_CountNews = true;
    for (int i = 60; i < 360; ++i) frame(i);
    g_CountNews = false;
    CHECK_EQ(g_News.load(), 0L);
    CHECK(r.reg.Get<AnimController>(r.e).changes > 10u);   // it really switched states
}

// ── The Anim Lab's rigs load cleanly (run from the repo root) ─────────────────────────────────

namespace {
std::string ReadText(const char* path) {
    std::ifstream f(path);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
} // namespace

TEST(AnimLabRigsLoad) {
    for (const char* path : { "apps/animlab/config/rig/stickman.json", "apps/animlab/config/rig/knight.json",
                              "apps/animlab/config/rig/horse.json", "apps/animlab/config/rig/fighter.json",
                              "apps/animproto/config/rig/fighter.json" }) {
        const std::string text = ReadText(path);
        CHECK(!text.empty());
        auto r = LoadSkeletonJsonText(text, path, FakeTexture);
        if (!r.errors.empty()) std::cerr << "    " << path << ": " << Errors(r) << "\n";
        CHECK(r.errors.empty());
        CHECK(r.data != nullptr);
    }
    auto r = LoadSkeletonJsonText(ReadText("apps/animlab/config/rig/knight.json"), "rig.knight", FakeTexture);
    if (!r.data) return;
    const SkeletonData& d = *r.data;
    CHECK_EQ(d.controllers.size(), (size_t)1);
    CHECK_EQ(d.facings.size(), (size_t)3);
    CHECK(d.FindSocket("grip") >= 0 && d.FindSkinSet("knight") >= 0);
    CHECK(d.FindEvent("hit") >= 0 && d.FindEvent("hit_off") >= 0 && d.FindEvent("footstep") >= 0);
}
