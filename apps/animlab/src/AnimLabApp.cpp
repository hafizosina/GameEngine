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

}

} // namespace Zhenzhu
