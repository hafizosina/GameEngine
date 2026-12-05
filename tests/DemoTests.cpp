// The demo game's simulation, headless: GameplayScene's World (physics + AddGameplaySystems) with
// the real entity factories (Spawn*Body: no sprites, no input) and the real game_config.json.
#include "Test.hpp"
#include "DemoFixture.hpp"

using namespace Zhenzhu;
using namespace DemoTest;

// Player pushing into a wall at runSpeed is stopped by it — at 60 fps and through a 0.1 s hitch
// (5 fixed steps in one frame, like Application::Run).
TEST(Demo_PlayerStoppedByWallAtRunSpeedWithHitch) {
    Demo d;
    const float wallX = 300.f;
    SpawnWallBody(d.w, { wallX, 0.f }, { kWallTile, kWallTile * 4 });
    Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
    const float run    = d.cfg.GetFloat("player.runSpeed", 0.f);
    const float radius = d.cfg.GetFloat("player.radius", 0.f);
    CHECK(run > 0.f && radius > 0.f);

    auto& ctrl = d.w.registry.Get<CharacterControl>(p);
    ctrl.desiredDir = { 1.f, 0.f };
    ctrl.maxSpeed   = run;
    ctrl.accel      = 0.f;   // straight to runSpeed

    std::vector<float> frames(90, 1.f / 60.f);
    frames[10] = 0.1f;          // hitch on the way in
    frames[25] = 0.1f;          // and while pressing against the wall
    float maxX = -1e9f;
    d.RunFrames(frames, [&] { maxX = std::max(maxX, d.Pos(p).x); });

    const float face = wallX - kWallTile * 0.5f;
    CHECK(maxX <= face - radius + 1.f);                   // never into the wall
    CHECK(d.Pos(p).x > face - radius - 2.f);              // and actually reached it
    CHECK(std::fabs(d.Pos(p).y) < 0.5f);
}

// The player walks at its configured speeds with linearDamping on (DriveVelocity undoes it).
TEST(Demo_PlayerReachesConfiguredSpeed) {
    Demo d;
    Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
    CHECK(d.cfg.GetFloat("player.linearDamping", 0.f) > 0.f);
    d.w.registry.Get<CharacterControl>(p).desiredDir = { 0.f, 1.f };
    d.Steps(120);
    const float speed = d.cfg.GetFloat("player.speed", 0.f);
    CHECK(std::fabs(Physics::GetVelocity(d.w, p).y - speed) < speed * 0.02f);
    // Let go: decelerates to (almost) a stop.
    d.w.registry.Get<CharacterControl>(p).desiredDir = {};
    d.Steps(120);
    CHECK(Physics::GetVelocity(d.w, p).Length() < 1.f);
}

// A slime sees the player through AwarenessSystem (physics query) and chases it; out of range it
// wanders.
TEST(Demo_SlimeSensesAndChasesPlayer) {
    Demo d;
    const float range = d.cfg.GetFloat("enemies.slime.detectionRadius", 0.f);
    Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
    Entity s = SpawnSlimeBody(d.w, d.cfg, { range * 0.5f, 0.f });
    Entity far = SpawnSlimeBody(d.w, d.cfg, { 0.f, range * 3.f });
    d.Steps(10);
    CHECK(d.w.registry.Get<Awareness>(s).Sees(p));
    CHECK(!d.w.registry.Get<Awareness>(far).Sees(p));
    CHECK_EQ(d.w.registry.Get<FiniteStateMachine>(s).current, 1);     // Chase
    CHECK_EQ(d.w.registry.Get<FiniteStateMachine>(far).current, 0);   // Wander
    CHECK(Physics::GetVelocity(d.w, s).x < 0.f);                        // towards the player
}

// Pellets: used up on the first wall contact; never through it.
TEST(Demo_PelletStopsAtWallAndIsReleased) {
    Demo d;
    SpawnWallBody(d.w, { 200.f, 0.f }, { kWallTile, kWallTile });
    Bullet* b = SpawnPellet(d.w, d.cfg, d.pool, { 0.f, 0.f }, { 1.f, 0.f });
    Entity e = b->entity;
    float maxX = -1e9f;
    for (int i = 0; i < 60 && d.w.registry.IsValid(e); ++i) {
        d.Steps(1);
        if (d.w.registry.IsValid(e)) maxX = std::max(maxX, d.Pos(e).x);
    }
    CHECK(!d.w.registry.IsValid(e));
    CHECK(maxX < 200.f - kWallTile * 0.5f);
    CHECK_EQ(d.pool->ActiveCount(), 0u);
    CHECK_EQ(d.w.physics.BodyCount(), 1);   // only the wall is left
}

// Pellets expire after their lifetime when they hit nothing.
TEST(Demo_PelletLifetime) {
    Demo d;
    Bullet* b = SpawnPellet(d.w, d.cfg, d.pool, { 0.f, 0.f }, { 1.f, 0.f });
    Entity e = b->entity;
    const float life = d.cfg.GetFloat("bullet.lifetime", 0.f);
    d.Steps(int(life * 60.f) - 2);
    CHECK(d.w.registry.IsValid(e));
    d.Steps(4);
    CHECK(!d.w.registry.IsValid(e));
    CHECK_EQ(d.pool->ActiveCount(), 0u);
}
