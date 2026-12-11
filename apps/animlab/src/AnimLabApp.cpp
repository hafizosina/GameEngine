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

    // 4. Horse Walk: a quadruped through its controller; four-beat walk, one hoofbeat per touchdown.
    go(3);
    at([&L] { L.Expect("horse rig loads", "skeleton", "13 bones, 12 slots, 2 animations, 1 controller"); });
    at([&L] { L.Expect("stands in idle", "state", "idle"); });
    at([&L] { L.Expect("all four hooves on the ground standing", "hooves on ground", "4"); });
    shot("horse_idle");
    down(0, "horse_walk"); wait(1); up(0, "horse_walk"); wait(3);
    at([&L] { L.Expect("speed moves idle -> walk", "state", "walk"); });
    wait(130);
    at([&L] { const int n = std::atoi(L.StatOf("hoofbeats").c_str());
              L.ExpectTrue("about four hoofbeats a cycle", n >= 6, "hoofbeats = " + std::to_string(n)); });
    at([&L] { L.Expect("lateral sequence LH LF RH RF, never out of order", "order breaks", "0"); });
    at([&L] { L.Expect("hoofbeat carries its sound", "hoof sound", "sfx.hoof"); });
    at([&L] { const int pct = std::atoi(L.StatOf("frames with 2+ hooves down (%)").c_str());
              L.ExpectTrue("two or more hooves always support the body", pct >= 95, std::to_string(pct) + " %"); });
    at([&L] { const float y = (float)std::atof(L.StatOf("lowest hoof (units)").c_str());
              L.ExpectTrue("no hoof sinks into the ground", y <= 2.5f, "lowest = " + L.StatOf("lowest hoof (units)")); });
    shot("horse_walk");
    down(0, "horse_faster"); wait(1); up(0, "horse_faster"); wait(3);
    at([&L] { L.Expect("Faster raises the speed param", "speed", "1.50"); });
    wait(60);
    at([&L] { L.Expect("faster keeps the same order", "order breaks", "0"); });
    down(0, "horse_slower"); wait(1); up(0, "horse_slower"); wait(1);
    down(0, "horse_slower"); wait(1); up(0, "horse_slower"); wait(3);
    at([&L] { L.Expect("Slower lowers it", "speed", "0.50"); });
    down(0, "horse_bones"); wait(1); up(0, "horse_bones"); wait(3);
    at([&L] { L.Expect("Bones toggles the overlay", "bones overlay", "on"); });
    shot("horse_bones");
    down(0, "horse_walk"); wait(1); up(0, "horse_walk"); wait(3);
    at([&L] { L.Expect("stopping returns to idle", "state", "idle"); });
}

} // namespace Zhenzhu
