// Anim Lab: the app definition, its screens in order and its --selftest script.
// Steps run one per frame (LabScript); screen numbers in go() are 0-based.
#include "AnimLabTests.hpp"
#include "LabScript.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

namespace Zhenzhu {

namespace {
enum { kDown = LabScript::kDown, kMove = LabScript::kMove, kUp = LabScript::kUp };
constexpr float kFxSpacing = 150.f;   // Effects Lab: coin spacing on the stage (EffectsLabTest.cpp kSpacing)
} // namespace

std::vector<std::unique_ptr<LabTest>> MakeAnimLabTests() {
    std::vector<std::unique_ptr<LabTest>> t;
    t.push_back(MakeRigLabTest());
    t.push_back(MakeEffectsLabTest());
    t.push_back(MakeControllerLabTest());
    t.push_back(MakeHorseLabTest());
    t.push_back(MakeMixingLabTest());
    t.push_back(MakeMeshLabTest());
    return t;
}

LabApp MakeAnimLabApp() {
    LabApp app;
    app.title     = "Zhenzhu Anim Lab";
    app.slug      = "animlab";
    app.logcatTag = "ZhenzhuAnimLab";
    app.envPrefix = "ANIMLAB";
    app.makeTests = MakeAnimLabTests;
    app.selfTest  = BuildAnimLabSelfTest;
    return app;
}

void BuildAnimLabSelfTest(LabScript& L) {
    auto wait  = [&L](int frames) { L.Wait(frames); };
    auto at    = [&L](std::function<void()> fn) { L.At(std::move(fn)); };
    auto go    = [&L](int i) { L.Go(i); };
    auto down  = [&L](int id, std::string node, Vec2 off = {}) { L.Down(id, node, off); };
    auto up    = [&L](int id, std::string node, Vec2 off = {}) { L.Up(id, node, off); };
    auto shot  = [&L](std::string file) { L.Shot(file); };      // ANIMLAB_SHOTS=1

    // 1. Rig Lab: skeleton from JSON, deterministic pose, events, step / pause / bones
    go(0);
    at([&L] { L.Expect("skeleton loads from JSON", "skeleton", "6 bones, 6 slots, 1 animations, 1 ik"); });
    at([&L] { L.Expect("hand bone world position at t=0.5 s", "hand @ 0.5 s", "59.9, -139.6"); });
    at([&L] { L.Expect("both figures draw every part", "meshes drawn", "12"); });
    wait(100);   // > one 1.2 s loop at 60 fps, or several frames' worth at any rate
    at([&L] { std::string n = L.StatOf("land events");
                L.ExpectTrue("land event fired", std::atoi(n.c_str()) >= 1, "land events = " + n); });
    at([&L] { L.Expect("land fires exactly once per pass", "land events", L.StatOf("land expected")); });
    shot("rig");
    down(0, "rig_play"); wait(2); up(0, "rig_play"); wait(3);
    at([&L] { L.Expect("Pause stops the animation", "playing", "no"); });
    down(0, "rig_step"); wait(2); up(0, "rig_step"); wait(3);
    at([&L] { L.Expect("Step advances one 1/60 s frame", "last step (s)", "0.0167"); });
    down(0, "rig_bones"); wait(2); up(0, "rig_bones"); wait(3);
    at([&L] { L.Expect("Bones toggles the overlay", "bones overlay", "off"); });
    shot("rig_nobones");
    // Stage 4 (animation still paused): IK target dragged with the pointer, bend flip, stretch,
    // procedural squash. Pointer positions come from the main figure's skeleton space through
    // the view's mapping, so the checks hold at any window size.
    auto rigPoint = [&L](Vec2 skel) {
        Vec2 o{};
        std::sscanf(L.StatOf("figure origin (ui)").c_str(), "%f, %f", &o.x, &o.y);
        const float k = (float)std::atof(L.StatOf("ui per unit").c_str());
        return Vec2{ o.x + skel.x * k, o.y + skel.y * k };
    };
    auto rigDrag = [&, rigPoint](Vec2 from, Vec2 to) {
        at([&L, rigPoint, from] { L.Touch(0, kDown, rigPoint(from)); }); wait(2);
        at([&L, rigPoint, from, to] { L.Touch(0, kMove, rigPoint({ (from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f })); }); wait(2);
        at([&L, rigPoint, to] { L.Touch(0, kMove, rigPoint(to)); }); wait(2);
        at([&L, rigPoint, to] { L.Touch(0, kUp, rigPoint(to)); }); wait(3);
    };
    auto handOnTarget = [&L](const std::string& what) {
        const std::string e = L.StatOf("hand error (units)");
        L.ExpectTrue(what, std::atof(e.c_str()) < 0.5, "hand error " + e + " units, want < 0.5");
    };
    auto elbowBefore = std::make_shared<std::string>();
    const Vec2 kNear = { 30.f, -105.f }, kFar = { 95.f, -105.f };
    at([&L] { L.Expect("IK starts off", "ik", "off"); });
    down(0, "rig_ik"); wait(2); up(0, "rig_ik"); wait(3);
    at([&L] { L.Expect("IK button turns IK on", "ik", "on"); });
    rigDrag({ 0.f, -60.f }, kNear);
    at([&L, kNear] {
        Vec2 t{};
        std::sscanf(L.StatOf("ik target (skeleton)").c_str(), "%f, %f", &t.x, &t.y);
        L.ExpectTrue("dragged target lands under the pointer (skeleton space)",
                   std::fabs(t.x - kNear.x) < 0.5f && std::fabs(t.y - kNear.y) < 0.5f,
                   "target " + L.StatOf("ik target (skeleton)") + ", want 30.0, -105.0");
    });
    at([handOnTarget] { handOnTarget("hand reaches a reachable target"); });
    at([&L] { L.Expect("no stretch while reachable", "arm stretch", "1.000"); });
    at([&L, elbowBefore] { *elbowBefore = L.StatOf("elbow side"); });
    shot("rig_ik");
    down(0, "rig_bend"); wait(2); up(0, "rig_bend"); wait(3);
    at([&L, elbowBefore] {
        const std::string now = L.StatOf("elbow side");
        L.ExpectTrue("Bend flips the elbow to the other side", now != *elbowBefore && now != "straight"
                   && *elbowBefore != "straight", "elbow " + *elbowBefore + " -> " + now);
    });
    at([handOnTarget] { handOnTarget("hand stays on the target after the flip"); });
    shot("rig_ik_bend");
    rigDrag(kNear, kFar);
    at([handOnTarget] { handOnTarget("out-of-reach target is reached with stretch"); });
    at([&L] { const std::string s = L.StatOf("arm stretch");
                L.ExpectTrue("arm stretches to reach it", std::atof(s.c_str()) > 1.05, "arm stretch " + s); });
    shot("rig_ik_stretch");
    down(0, "rig_ik"); wait(2); up(0, "rig_ik"); wait(3);
    at([&L] { L.Expect("IK button turns IK off", "ik", "off"); });
    at([&L] { L.Expect("without IK the arm is not stretched", "arm stretch", "1.000"); });
    down(0, "rig_squash"); wait(2); up(0, "rig_squash"); wait(2);
    at([&L] { const std::string s = L.StatOf("squash");
                L.ExpectTrue("Squash starts a procedural squash", std::atof(s.c_str()) > 0.1, "squash " + s); });
    at([&L] { L.Expect("squash keeps the area (sx * sy = 1)", "squash area", "1.0000"); });
    shot("rig_squash");
    wait(150);
    at([&L] { const std::string s = L.StatOf("squash");
                L.ExpectTrue("squash springs back to rest", std::fabs(std::atof(s.c_str())) < 0.01, "squash " + s); });

    // 2. Effects Lab: tween core + effect components through RenderSystem2D. Effects run on real
    //     frame time, so the waits below are generous (a 0.2 s flash is ~12 frames at 60 fps).
    go(1);
    at([&L] { L.Expect("coin texture loads", "coin texture", "64x64"); });
    at([&L] { L.Expect("every easing hits 0 and 1 exactly", "ease endpoints exact", "17/17"); });
    at([&L] { L.Expect("monotonic easings never go back", "ease monotonic", "12/12"); });
    at([&L] { L.Expect("shake is deterministic per seed and rests at 0", "shake replay",
                       "same, other seed differs, rests at 0"); });
    at([&L] { L.Expect("three coins drawn", "sprites drawn", "3"); });
    down(0, "fx_stage", { -kFxSpacing, 0.f }); wait(1);
    at([&L] { L.Expect("tap flashes the coin", "flashing now", "1"); });
    up(0, "fx_stage", { -kFxSpacing, 0.f }); wait(1);
    at([&L] { L.Expect("the flash is drawn", "flashes drawn", "1"); });
    wait(30);
    at([&L] { L.Expect("the flash ends once", "flashes ended", "1"); });
    at([&L] { L.Expect("...and is removed", "flashing now", "0"); });
    for (float x : { -kFxSpacing, 0.f, kFxSpacing }) {
        down(0, "fx_stage", { x, 0.f }); wait(1); up(0, "fx_stage", { x, 0.f });
    }
    wait(1);
    shot("fx_flash");
    at([&L] { L.Expect("each coin flashes on its own", "coin taps", "4"); });
    wait(30);
    at([&L] { L.Expect("every flash ends exactly once", "flashes ended", "4"); });
    down(0, "fx_stage", { kFxSpacing * 0.5f, 80.f }); wait(1); up(0, "fx_stage", { kFxSpacing * 0.5f, 80.f }); wait(2);
    at([&L] { L.Expect("a tap between coins flashes nothing", "coin taps", "4"); });
    down(0, "fx_fade_out"); wait(1); up(0, "fx_fade_out"); wait(40);
    at([&L] { L.Expect("fade out reaches 0 and stays", "alpha (middle coin)", "0.00"); });
    down(0, "fx_fade_in"); wait(1); up(0, "fx_fade_in"); wait(40);
    at([&L] { L.Expect("fade in returns to 1", "alpha (middle coin)", "1.00"); });
    down(0, "fx_blink"); wait(1); up(0, "fx_blink"); wait(5);
    at([&L] { L.Expect("blink runs", "blinking", "yes"); });
    wait(80);
    at([&L] { L.Expect("blink ends", "blinking", "no"); });
    at([&L] { L.Expect("blink ends visible", "blink ended visible", "yes"); });
    down(0, "fx_pop"); wait(1); up(0, "fx_pop"); wait(3);
    at([&L] { L.Expect("pop runs (render-only transform)", "popping", "yes"); });
    wait(40);
    at([&L] { L.Expect("pop is removed at the end", "popping", "no"); });
    down(0, "fx_shake"); wait(1); up(0, "fx_shake"); wait(3);
    shot("fx_shake");
    at([&L] { L.ExpectTrue("shake adds trauma", std::atof(L.StatOf("shake trauma").c_str()) > 0.f,
                           "trauma " + L.StatOf("shake trauma")); });
    at([&L] { L.Expect("shake bounded by maxOffset", "shake within limit", "yes"); });
    wait(120);
    at([&L] { L.Expect("shake decays to zero", "shake trauma", "0.00"); });
    at([&L] { L.Expect("...and the stage is back at rest", "shake offset", "0.0, 0.0"); });
    shot("fx_rest");


    // 3. Controller & Skins (stage 5): the figure is driven only through controller params.
    //    Real frame time: the waits are generous (walk pass 0.5 s, attack 0.4 s, hurt 0.3 s).
    go(2);
    at([&L] { L.Expect("knight rig loads", "skeleton",
                       "5 bones, 6 slots, 4 animations, 1 controller, 3 facings, 1 socket"); });
    at([&L] { L.Expect("starts in idle", "state", "idle"); });
    at([&L] { L.Expect("sword sits on the grip socket", "sword on grip (units)", "0.000"); });
    down(0, "ctl_walk"); wait(1); up(0, "ctl_walk"); wait(3);
    at([&L] { L.Expect("speed param moves idle -> walk", "state", "walk"); });
    wait(70);
    at([&L] { const int n = std::atoi(L.StatOf("footsteps").c_str());
              L.ExpectTrue("walk fires footstep events", n >= 2, "footsteps = " + std::to_string(n)); });
    at([&L] { L.Expect("sword follows while walking", "sword on grip (units)", "0.000"); });
    shot("ctl_walk");
    down(0, "ctl_walk"); wait(1); up(0, "ctl_walk"); wait(3);
    at([&L] { L.Expect("speed 0 goes back to idle", "state", "idle"); });
    down(0, "ctl_attack"); wait(1); up(0, "ctl_attack"); wait(3);
    at([&L] { L.Expect("attack trigger enters attack", "state", "attack"); });
    at([&L] { L.Expect("the transition's mix time is recorded", "last mix (s)", "0.05"); });
    wait(45);
    at([&L] { L.Expect("hit window opened once", "hit windows opened", "1"); });
    at([&L] { L.Expect("hit window closed once", "hit windows closed", "1"); });
    at([&L] { L.Expect("attack returns to idle at its end (exit time)", "state", "idle"); });
    // interrupt "never": walking pressed mid-swing waits for the swing to end
    down(0, "ctl_attack"); wait(1); up(0, "ctl_attack"); wait(3);
    down(0, "ctl_walk"); wait(1); up(0, "ctl_walk"); wait(3);
    at([&L] { L.Expect("walk does not interrupt an attack", "state", "attack"); });
    wait(45);
    at([&L] { L.Expect("walk starts after the swing", "state", "walk"); });
    at([&L] { L.Expect("attack counted twice", "attacks", "2"); });
    down(0, "ctl_walk"); wait(1); up(0, "ctl_walk"); wait(3);
    // force + priority: hurt cuts an attack
    down(0, "ctl_attack"); wait(1); up(0, "ctl_attack"); wait(3);
    down(0, "ctl_hurt"); wait(1); up(0, "ctl_hurt"); wait(3);
    at([&L] { L.Expect("hurt (force) cuts the attack", "state", "hurt"); });
    at([&L] { L.Expect("...coming from attack", "previous", "attack"); });
    shot("ctl_hurt");
    wait(40);
    at([&L] { L.Expect("hurt returns to idle", "state", "idle"); });
    // facing skins through the controller's facing param
    at([&L] { L.Expect("side head by default", "head draws", "head_side"); });
    down(0, "ctl_facing"); wait(1); up(0, "ctl_facing"); wait(3);
    at([&L] { L.Expect("front facing swaps the head", "head draws", "head_front"); });
    down(0, "ctl_facing"); wait(1); up(0, "ctl_facing"); wait(3);
    at([&L] { L.Expect("back facing shows the hair", "head draws", "head_back"); });
    shot("ctl_back");
    down(0, "ctl_facing"); wait(1); up(0, "ctl_facing"); wait(3);
    at([&L] { L.Expect("left = side head", "head draws", "head_side"); });
    at([&L] { L.Expect("left is mirrored", "mirrored", "yes"); });
    at([&L] { L.Expect("sword flips with the mirror", "sword flipped", "yes"); });
    at([&L] { L.Expect("sword stays on the grip mirrored", "sword on grip (units)", "0.000"); });
    down(0, "ctl_facing"); wait(1); up(0, "ctl_facing"); wait(3);
    at([&L] { L.Expect("back to side, not mirrored", "mirrored", "no"); });
    // outfits: one skin, then a skin set (red + hat)
    at([&L] { L.Expect("plain outfit: blue body", "body draws", "body_blue"); });
    at([&L] { L.Expect("plain outfit: no hat", "hat drawn", "no"); });
    down(0, "ctl_outfit"); wait(1); up(0, "ctl_outfit"); wait(3);
    at([&L] { L.Expect("red skin swaps the body", "body draws", "body_red"); });
    at([&L] { L.Expect("red skin has no hat", "hat drawn", "no"); });
    down(0, "ctl_outfit"); wait(1); up(0, "ctl_outfit"); wait(3);
    at([&L] { L.Expect("knight set keeps the red body", "body draws", "body_red"); });
    at([&L] { L.Expect("knight set adds the hat", "hat drawn", "yes"); });
    shot("ctl_knight");
    down(0, "ctl_outfit"); wait(1); up(0, "ctl_outfit"); wait(3);
    at([&L] { L.Expect("plain again", "body draws", "body_blue"); });
    at([&L] { L.Expect("hat removed", "hat drawn", "no"); });

    // 4. Horse: gaits, a clean jump, and a bad landing (stumble, struggle, fall, down, get up).
    //    Real frame time: jump crouch 0.15 s, ~0.65 s airborne, land 0.4 s, stumble 0.55 s,
    //    struggle 1.3 s, fall 0.7 s, get up 1.2 s; the waits leave margin either side.
    auto press = [&L](const char* node) { L.Down(0, node, {}); L.Wait(1); L.Up(0, node, {}); L.Wait(3); };
    auto endsWith = [&L](const char* what, const char* tail) {
        L.At([&L, what, tail] {
            const std::string t = L.StatOf("last states");
            const std::string want = tail;
            L.ExpectTrue(what, t.size() >= want.size() && t.compare(t.size() - want.size(), want.size(), want) == 0,
                         "last states = " + t);
        });
    };
    go(3);
    at([&L] { L.Expect("horse rig loads", "skeleton", "13 bones, 12 slots, 11 animations, 1 controller"); });
    at([&L] { L.Expect("stands in idle", "state", "idle"); });
    at([&L] { L.Expect("all four hooves on the ground standing", "hooves on ground", "4"); });
    shot("horse_idle");
    press("horse_walk");
    at([&L] { L.Expect("speed 1 -> walk", "state", "walk"); });
    wait(130);
    at([&L] { const int n = std::atoi(L.StatOf("hoofbeats").c_str());
              L.ExpectTrue("about four hoofbeats a cycle", n >= 6, "hoofbeats = " + std::to_string(n)); });
    at([&L] { L.Expect("walk order LH LF RH RF, never broken", "order breaks", "0"); });
    at([&L] { L.Expect("hoofbeat carries its sound", "hoof sound", "sfx.hoof"); });
    at([&L] { const int pct = std::atoi(L.StatOf("walk: frames with 2+ hooves down (%)").c_str());
              L.ExpectTrue("walking, two or more hooves always down", pct >= 95, std::to_string(pct) + " %"); });
    shot("horse_walk");
    press("horse_run");
    at([&L] { L.Expect("speed 2.5 -> run", "state", "run"); });
    wait(80);
    at([&L] { L.Expect("gallop order LH RH LF RF, never broken", "order breaks", "0"); });
    at([&L] { const int pct = std::atoi(L.StatOf("run: frames with all hooves up (%)").c_str());
              L.ExpectTrue("the gallop has a moment of suspension", pct >= 10, std::to_string(pct) + " %"); });
    at([&L] { L.Expect("running covers the gallop's ground", "ground speed (units/s)", "290.9"); });
    shot("horse_run");
    // a clean jump from the gallop
    press("horse_jump");
    at([&L] { L.Expect("jump trigger -> jump (crouch)", "state", "jump"); });
    wait(18);
    at([&L] { L.Expect("the takeoff event launched it", "takeoffs", "1"); });
    shot("horse_jump");
    wait(100);
    endsWith("jump > air > land > back to the gallop", "jump > air > land > run");
    at([&L] { L.Expect("landed once", "landings", "1"); });
    at([&L] { const float h = (float)std::atof(L.StatOf("highest jump (units)").c_str());
              L.ExpectTrue("cleared a real height", h >= 40.f, "highest = " + L.StatOf("highest jump (units)")); });
    press("horse_stop");
    at([&L] { L.Expect("speed 0 -> idle", "state", "idle"); });
    // the bad landing
    press("horse_badjump");
    wait(36);
    at([&L] { L.Expect("airborne after the bad jump", "state", "air"); });
    shot("horse_air");
    wait(55);
    at([&L] { L.Expect("the landing fails: struggling", "state", "struggle"); });
    endsWith("...after a stumble", "air > stumble > struggle");
    shot("horse_struggle");
    wait(125);
    at([&L] { L.Expect("loses it and goes down", "state", "down"); });
    endsWith("stumble > struggle > fall > down", "stumble > struggle > fall > down");
    at([&L] { L.Expect("the fall hits the ground once", "falls", "1"); });
    at([&L] { L.Expect("the ground stops moving", "ground speed (units/s)", "0.0"); });
    shot("horse_down");
    press("horse_jump");
    at([&L] { L.Expect("no jumping while down", "state", "down"); });
    press("horse_getup");
    at([&L] { L.Expect("Get up -> getup", "state", "getup"); });
    wait(30);
    shot("horse_getup");
    wait(55);
    endsWith("gets up and stands", "down > getup > idle");
    at([&L] { const float d = (float)std::atof(L.StatOf("deepest hoof below ground (units)").c_str());
              L.ExpectTrue("no hoof ever sank into the ground", d <= 1.f,
                           "deepest = " + L.StatOf("deepest hoof below ground (units)")); });
    press("horse_bones");
    at([&L] { L.Expect("Bones toggles the overlay", "bones overlay", "on"); });
    shot("horse_bones");

    // 5. Mixing (stage 2): crossfades, an upper-body layer, an additive layer. The left figure is the
    //    reference. A run bends the elbows ~60 degrees more than idle, so a cut always shows.
    auto num = [&L](const char* key) { return (float)std::atof(L.StatOf(key).c_str()); };
    const char* kJump = "largest joint jump at last change (deg)";
    const char* kLegs = "legs vs left figure (units)";
    const char* kArm  = "sword arm vs left figure (units)";
    go(4);
    at([&L] { L.Expect("fighter rig loads", "skeleton", "14 bones, 8 animations, 1 mask, 3 layers"); });
    at([&L] { L.Expect("starts idle", "body state", "idle"); });
    press("mix_run");
    at([&L] { L.Expect("speed param -> run", "body state", "run"); });
    at([&L] { L.Expect("the change is a crossfade", "body mix running", "yes"); });
    at([&L, num, kJump] { L.ExpectTrue("mixing on: no jump into the run", num(kJump) < 20.f, L.StatOf(kJump)); });
    wait(30);
    at([&L] { L.Expect("the crossfade ends", "body mix running", "no"); });
    shot("mix_run");
    press("mix_attack"); wait(4);
    at([&L] { L.Expect("attack runs on its own layer", "action state", "attack"); });
    at([&L] { L.Expect("...while the body keeps running", "body state", "run"); });
    at([&L, num, kArm] { L.ExpectTrue("the sword arm swings", num(kArm) > 5.f, L.StatOf(kArm)); });
    at([&L, kLegs] { L.Expect("the legs are not touched by the attack", kLegs, "0.000"); });
    shot("mix_attack");
    wait(45);
    at([&L] { L.Expect("the action layer goes back to nothing", "action state", "none"); });
    at([&L] { L.Expect("one hit event for one attack", "hit events", "1"); });
    at([&L, kArm] { L.Expect("the arm runs along again", kArm, "0.000"); });
    press("mix_flinch");
    at([&L] { L.Expect("flinch runs on its own layer", "react state", "flinch"); });
    at([&L] { L.Expect("...while the body keeps running", "body state", "run"); });
    at([&L, num, kArm] { L.ExpectTrue("the flinch moves the pose", num(kArm) > 1.f, L.StatOf(kArm)); });
    shot("mix_flinch");
    wait(40);
    at([&L] { L.Expect("the react layer goes back to nothing", "react state", "none"); });
    at([&L, kLegs] { L.Expect("additive leaves no trace (legs)", kLegs, "0.000"); });
    at([&L, kArm] { L.Expect("additive leaves no trace (arm)", kArm, "0.000"); });
    press("mix_idle");
    at([&L] { L.Expect("speed 0 -> idle", "body state", "idle"); });
    at([&L, num, kJump] { L.ExpectTrue("mixing on: no jump out of the run", num(kJump) < 20.f, L.StatOf(kJump)); });
    wait(30);
    press("mix_toggle");
    at([&L] { L.Expect("Mixing switches off", "mixing", "off"); });
    press("mix_run");
    at([&L] { L.Expect("mixing off: no crossfade", "body mix running", "no"); });
    at([&L, num, kJump] { L.ExpectTrue("mixing off: the pose snaps", num(kJump) > 40.f, L.StatOf(kJump)); });
    press("mix_toggle");
    press("mix_walk"); wait(20);
    at([&L] { L.Expect("run -> walk", "body state", "walk"); });
    down(0, "mix_time"); wait(1); L.Move(0, "mix_time", { 60.f, 0.f }); wait(1); up(0, "mix_time", { 60.f, 0.f }); wait(3);
    at([&L, num] { L.ExpectTrue("the slider sets the mix time", num("mix time (s)") > 0.3f, L.StatOf("mix time (s)")); });
    press("mix_bones");
    shot("mix_bones");

    // 6. Meshes (stage 3): rigid parts on the left, the same fighter skinned on the right.
    const char* kFace = "face offset now (units)";
    go(5);
    at([&L] { L.Expect("the soft skins load", "skeleton", "9 meshes, 1 deformable"); });
    at([&L] { L.Expect("one mesh replaces two parts per limb", "parts drawn (left, right)", "13, 9"); });
    wait(110);
    at([&L] { L.Expect("the idle face blinks", "blinked", "yes"); });
    shot("mesh_idle");
    press("mesh_run"); wait(60);
    at([&L] { L.Expect("both run", "body state", "run"); });
    at([&L, num] { L.ExpectTrue("the knee really bends", num("knee bend, most (deg)") > 70.f, L.StatOf("knee bend, most (deg)")); });
    shot("mesh_run");
    press("mesh_wire"); shot("mesh_wire"); press("mesh_wire");
    press("mesh_attack"); wait(6);
    shot("mesh_attack");
    wait(40);
    press("mesh_flinch"); wait(3);
    at([&L, num, kFace] { L.ExpectTrue("the flinch winces (additive deform)", num(kFace) > 1.f, L.StatOf(kFace)); });
    shot("mesh_flinch");
    wait(40);
    at([&L, kFace] { L.Expect("...and leaves no trace", kFace, "0.00"); });
    press("mesh_outfit");
    at([&L] { L.Expect("the red outfit keeps the soft parts", "parts drawn (left, right)", "13, 9"); });
    press("mesh_fall"); wait(70);
    at([&L] { L.Expect("falls", "body state", "down"); });
    at([&L, num, kFace] { L.ExpectTrue("the eye stays shut on the ground", num(kFace) > 1.f, L.StatOf(kFace)); });
    shot("mesh_down");
    press("mesh_fall"); press("mesh_idle"); wait(70);
    at([&L] { L.Expect("gets up", "body state", "idle"); });
    at([&L] { L.Expect("the leg mesh ended on the ankle in every pose", "limb ends off their joints, worst (units)", "0.000"); });
    const char* kExtra = "leg line turns beyond the knee bend, worst (deg)";
    at([&L, num, kExtra] { L.ExpectTrue("the leg bends without spikes or loops", num(kExtra) < 45.f, L.StatOf(kExtra)); });
}

} // namespace Zhenzhu
