// Box2D wrapper (physics steps 3–4): PhysicsWorld2D in World, lazy body creation, signals,
// sync, Physics:: helpers, TimeScale, layers, PhysicsContacts / SensorOverlap, queries.
// Headless: Box2D needs no window.
#include "Test.hpp"
#include "world/World.hpp"
#include "physics/Physics.hpp"
#include "ecs/systems/PhysicsStepSystem.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/Interpolation.hpp"
#include "ecs/components/PhysicsBody.hpp"
#include "ecs/components/PhysicsContacts.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/SensorOverlap.hpp"
#include "ecs/components/TimeScale.hpp"
#include "ecs/components/Transform2D.hpp"
#include "data/GameConfigDB.hpp"
#include "game/src/physics/PhysicsConfig.hpp"
#include <cmath>
#include <vector>

using namespace Zhenzhu;

namespace {

constexpr float kStep = 1.f / 60.f;

PhysicsSettings GameLayers() {
    PhysicsSettings s;
    for (auto n : { "world", "player", "enemy", "playerAttack", "enemyAttack", "pickup" })
        s.layers.Add(n);
    s.layers.SetCollides("player",       { "world", "enemy", "enemyAttack", "pickup" });
    s.layers.SetCollides("enemy",        { "world", "player", "enemy", "playerAttack" });
    s.layers.SetCollides("playerAttack", { "world", "enemy" });
    s.layers.SetCollides("enemyAttack",  { "world", "player" });
    return s;
}

void Setup(World& w, const PhysicsSettings& s = {}) {
    w.physics.Init(s);
    w.Add<PhysicsStepSystem>(Phase::FixedPhysics);
}

struct BodySpec {
    Vec2          pos     = {};
    BodyType      type    = BodyType::Dynamic;
    ColliderShape shape   = ColliderShape::Circle;
    Vec2          size    = { 8.f, 8.f };
    const char*   layer   = nullptr;
    bool          sensor  = false;
    bool          bullet  = false;
    float         mass    = 0.f;
};

Entity Spawn(World& w, const BodySpec& b) {
    auto& reg = w.registry;
    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, Transform2D{ b.pos, 0.f, { 1.f, 1.f } });
    Collider2D col;
    col.shape    = b.shape;
    col.size     = b.size;
    col.isSensor = b.sensor;
    if (b.layer) w.physics.Layers().Apply(col, b.layer);
    reg.Emplace<Collider2D>(e, col);
    RigidBody2D rb;
    rb.type   = b.type;
    rb.bullet = b.bullet;
    rb.mass   = b.mass;
    reg.Emplace<RigidBody2D>(e, rb);
    return e;
}

Vec2 Pos(World& w, Entity e) { return w.registry.Get<Transform2D>(e).position; }

} // namespace

TEST(PhysicsWorldLivesInWorldAndIsOptIn) {
    World w;
    CHECK(!w.physics.IsInitialized());
    w.physics.Init();
    CHECK(w.physics.IsInitialized());
    Entity e = Spawn(w, { { 100.f, 0.f } });
    w.FixedUpdate(kStep);                      // no PhysicsStepSystem: nothing happens
    CHECK(!w.registry.Has<PhysicsBody>(e));
    CHECK_EQ(w.physics.BodyCount(), 0);

    w.Add<PhysicsStepSystem>(Phase::FixedPhysics);
    w.FixedUpdate(kStep);                      // lazily created at the start of the step
    CHECK(w.registry.Has<PhysicsBody>(e));
    CHECK(w.registry.Has<Interpolation>(e));
    CHECK_EQ(w.physics.BodyCount(), 1);

    w.Clear();                                 // entity → body gone, then the world
    CHECK(!w.physics.IsInitialized());
}

TEST(PhysicsDeterministic) {
    auto run = [](std::vector<Vec2>& out) {
        World w;
        Setup(w);
        std::vector<Entity> es;
        for (int i = 0; i < 20; ++i)
            es.push_back(Spawn(w, { { float(i % 5) * 20.f, float(i / 5) * 20.f } }));
        Spawn(w, { { 50.f, 200.f }, BodyType::Static, ColliderShape::Box, { 400.f, 16.f } });
        for (int i = 0; i < 20; ++i)
            Physics::ApplyImpulse(w, es[i], { float((i * 7) % 11) - 5.f, 3.f + float(i % 3) });
        for (int s = 0; s < 240; ++s) w.FixedUpdate(kStep);
        for (auto e : es) out.push_back(Pos(w, e));
    };
    std::vector<Vec2> a, b;
    run(a);
    run(b);
    CHECK_EQ(a.size(), b.size());
    bool same = a.size() == b.size();
    for (std::size_t i = 0; same && i < a.size(); ++i)
        same = a[i].x == b[i].x && a[i].y == b[i].y;
    CHECK(same);
}

TEST(PhysicsNoTunnellingAtAnyFramePacing) {
    const std::vector<std::pair<const char*, std::vector<float>>> pacings = [] {
        std::vector<std::pair<const char*, std::vector<float>>> p;
        for (float hz : { 30.f, 60.f, 144.f }) p.push_back({ "fps", std::vector<float>(int(hz), 1.f / hz) });
        std::vector<float> hitch(60, 1.f / 60.f);
        hitch[3] = 0.1f;                                    // one 100 ms hitch right before impact
        p.push_back({ "hitch", hitch });
        return p;
    }();
    for (bool bulletFlag : { false, true }) {
        for (const auto& [name, frames] : pacings) {
            World w;
            Setup(w);
            constexpr float wallX = 400.f;
            Entity wall = Spawn(w, { { wallX, 0.f }, BodyType::Static, ColliderShape::Box, { 8.f, 200.f } });
            Entity shot = Spawn(w, { { 0.f, 0.f }, BodyType::Dynamic, ColliderShape::Circle, { 3.f, 3.f },
                                     nullptr, false, bulletFlag });
            w.registry.Emplace<PhysicsContacts>(shot);
            Physics::SetVelocity(w, shot, { 3000.f, 0.f });
            bool hit = false;
            float maxX = -1e9f;
            float acc = 0.f;
            for (float dt : frames) {   // like Application::Run: dt ≤ 0.1 s, ≤ 5 steps per frame
                acc += std::min(dt, 0.1f);
                int n = 0;
                while (acc >= kStep && n < 5) {
                    w.FixedUpdate(kStep); acc -= kStep; ++n;
                    hit  = hit || w.registry.Get<PhysicsContacts>(shot).Began(wall);
                    maxX = std::max(maxX, Pos(w, shot).x);
                }
                if (n == 5) acc = 0.f;
            }
            CHECK(hit);
            CHECK(maxX < wallX);                            // never on or past the wall's centre
            if (!hit || maxX >= wallX) std::cout << "    pacing " << name << " bullet=" << bulletFlag << "\n";
        }
    }
}

TEST(PhysicsLayerFilters) {
    World w;
    Setup(w, GameLayers());
    // Attack moves through its own team, but hits the other team.
    Entity player  = Spawn(w, { { 100.f, 0.f },   BodyType::Dynamic, ColliderShape::Circle, { 10.f, 10.f }, "player" });
    Entity pAttack = Spawn(w, { { 0.f, 0.f },     BodyType::Dynamic, ColliderShape::Circle, { 4.f, 4.f }, "playerAttack" });
    Entity enemy   = Spawn(w, { { 100.f, 100.f }, BodyType::Dynamic, ColliderShape::Circle, { 10.f, 10.f }, "enemy" });
    Entity eAttack = Spawn(w, { { 0.f, 100.f },   BodyType::Dynamic, ColliderShape::Circle, { 4.f, 4.f }, "enemyAttack" });
    for (Entity e : { player, pAttack, enemy, eAttack }) w.registry.Emplace<PhysicsContacts>(e);
    Physics::SetVelocity(w, pAttack, { 600.f, 0.f });
    Physics::SetVelocity(w, eAttack, { 600.f, 0.f });

    bool pTouched = false, eTouched = false;
    for (int i = 0; i < 60; ++i) {
        w.FixedUpdate(kStep);
        pTouched = pTouched || w.registry.Get<PhysicsContacts>(pAttack).IsTouching(player)
                            || w.registry.Get<PhysicsContacts>(player).IsTouching(pAttack);
        eTouched = eTouched || w.registry.Get<PhysicsContacts>(eAttack).IsTouching(enemy)
                            || w.registry.Get<PhysicsContacts>(enemy).IsTouching(eAttack);
    }
    CHECK(!pTouched);
    CHECK(!eTouched);
    CHECK(Pos(w, pAttack).x > 300.f);   // went straight through
    CHECK(Pos(w, eAttack).x > 300.f);
    CHECK(std::fabs(Pos(w, player).x - 100.f) < 0.01f);   // not pushed
    CHECK(std::fabs(Pos(w, enemy).x  - 100.f) < 0.01f);

    // Control: a player attack does hit an enemy.
    World w2;
    Setup(w2, GameLayers());
    Entity foe  = Spawn(w2, { { 100.f, 0.f }, BodyType::Dynamic, ColliderShape::Circle, { 10.f, 10.f }, "enemy" });
    Entity shot = Spawn(w2, { { 0.f, 0.f },   BodyType::Dynamic, ColliderShape::Circle, { 4.f, 4.f }, "playerAttack" });
    w2.registry.Emplace<PhysicsContacts>(foe);
    Physics::SetVelocity(w2, shot, { 600.f, 0.f });
    bool hit = false;
    for (int i = 0; i < 60; ++i) { w2.FixedUpdate(kStep); hit = hit || w2.registry.Get<PhysicsContacts>(foe).Began(shot); }
    CHECK(hit);
}

TEST(PhysicsContactsBeginTouchingEnded) {
    World w;
    Setup(w);
    Entity wall = Spawn(w, { { 100.f, 0.f }, BodyType::Static, ColliderShape::Box, { 16.f, 100.f } });
    Entity ball = Spawn(w, { { 0.f, 0.f } });
    w.registry.Emplace<PhysicsContacts>(ball);
    w.registry.Emplace<PhysicsContacts>(wall);
    Physics::SetVelocity(w, ball, { 300.f, 0.f });
    int begins = 0, ends = 0;
    for (int i = 0; i < 40; ++i) {
        w.FixedUpdate(kStep);
        begins += w.registry.Get<PhysicsContacts>(ball).beginCount;
        Physics::SetVelocity(w, ball, { 300.f, 0.f });          // keep pushing into the wall
    }
    CHECK_EQ(begins, 1);
    CHECK(w.registry.Get<PhysicsContacts>(ball).IsTouching(wall));
    CHECK(w.registry.Get<PhysicsContacts>(wall).IsTouching(ball));   // static side gets it too
    for (int i = 0; i < 30; ++i) {
        Physics::SetVelocity(w, ball, { -300.f, 0.f });
        w.FixedUpdate(kStep);
        ends += w.registry.Get<PhysicsContacts>(ball).endedCount;
    }
    CHECK_EQ(ends, 1);
    CHECK_EQ((int)w.registry.Get<PhysicsContacts>(ball).touchingCount, 0);

    // A destroyed partner is pruned from touching[].
    Physics::Teleport(w, ball, { 88.f - 8.f, 0.f });
    for (int i = 0; i < 5; ++i) { Physics::SetVelocity(w, ball, { 300.f, 0.f }); w.FixedUpdate(kStep); }
    CHECK(w.registry.Get<PhysicsContacts>(wall).IsTouching(ball));
    w.registry.Destroy(ball);
    w.FixedUpdate(kStep);
    CHECK_EQ((int)w.registry.Get<PhysicsContacts>(wall).touchingCount, 0);
}

TEST(PhysicsSensorEnterInsideExit) {
    for (BodyType sensorType : { BodyType::Static, BodyType::Kinematic }) {
        World w;
        Setup(w);
        Entity zone = Spawn(w, { { 200.f, 0.f }, sensorType, ColliderShape::Box, { 64.f, 64.f }, nullptr, true });
        w.registry.Emplace<SensorOverlap>(zone);
        Entity mover = Spawn(w, { { 0.f, 0.f } });
        Physics::SetVelocity(w, mover, { 240.f, 0.f });   // 4 px per step: crosses the zone in ~20 steps
        int entered = 0, exited = 0, insideSteps = 0, mismatched = 0;
        for (int i = 0; i < 120; ++i) {
            w.FixedUpdate(kStep);
            const auto& s = w.registry.Get<SensorOverlap>(zone);
            entered += s.enteredCount;
            exited  += s.exitedCount;
            if (s.IsInside(mover)) ++insideSteps;
            // Overlap by geometry: |dx| < 32 + 8, judged one step behind (events are end-of-step).
            float dx = std::fabs(Pos(w, mover).x - 200.f);
            bool geomInside = dx < 40.f - 4.5f, geomOutside = dx > 40.f + 4.5f;
            if ((geomInside && !s.IsInside(mover)) || (geomOutside && s.IsInside(mover))) ++mismatched;
        }
        CHECK_EQ(entered, 1);
        CHECK_EQ(exited, 1);
        CHECK(insideSteps >= 15 && insideSteps <= 25);
        CHECK_EQ(mismatched, 0);
        CHECK(Pos(w, mover).x > 400.f);   // a sensor never blocks
    }
}

TEST(PhysicsImpulseVsMass) {
    World w;
    Setup(w);
    Entity light = Spawn(w, { { 0.f, 0.f },   BodyType::Dynamic, ColliderShape::Circle, { 8.f, 8.f }, nullptr, false, false, 1.f });
    Entity heavy = Spawn(w, { { 0.f, 200.f }, BodyType::Dynamic, ColliderShape::Circle, { 8.f, 8.f }, nullptr, false, false, 2.f });
    CHECK(std::fabs(Physics::GetMass(w, light) - 1.f) < 1e-4f);
    CHECK(std::fabs(Physics::GetMass(w, heavy) - 2.f) < 1e-4f);
    Physics::ApplyImpulse(w, light, { 300.f, 0.f });
    Physics::ApplyImpulse(w, heavy, { 300.f, 0.f });
    CHECK(std::fabs(Physics::GetVelocity(w, light).x - 300.f) < 0.5f);   // Δv = J / m, in px/s
    for (int i = 0; i < 30; ++i) w.FixedUpdate(kStep);
    float ratio = Pos(w, light).x / Pos(w, heavy).x;
    CHECK(ratio > 1.9f && ratio < 2.1f);
}

TEST(PhysicsRayCastHitsNearest) {
    World w;
    Setup(w, GameLayers());
    Entity near = Spawn(w, { { 100.f, 0.f }, BodyType::Static, ColliderShape::Box, { 10.f, 40.f }, "world" });
    Entity mid  = Spawn(w, { { 200.f, 0.f }, BodyType::Static, ColliderShape::Box, { 10.f, 40.f }, "enemy" });
    Spawn(w, { { 300.f, 0.f }, BodyType::Static, ColliderShape::Box, { 10.f, 40.f }, "world" });
    w.FixedUpdate(kStep);

    RayHit h = w.physics.RayCast({ 0.f, 0.f }, { 400.f, 0.f });
    CHECK(h.hit);
    CHECK(h.entity == near);
    CHECK(std::fabs(h.point.x - 95.f) < 0.1f);
    CHECK(std::fabs(h.normal.x + 1.f) < 1e-3f);
    CHECK(std::fabs(h.fraction - 95.f / 400.f) < 1e-3f);

    CollisionFilter skipNear;
    skipNear.ignore = near;
    CHECK(w.physics.RayCast({ 0.f, 0.f }, { 400.f, 0.f }, skipNear).entity == mid);
    CHECK(w.physics.RayCast({ 0.f, 0.f }, { 400.f, 0.f }, w.physics.Layers().Only({ "enemy" })).entity == mid);
    CHECK(!w.physics.RayCast({ 0.f, 50.f }, { 400.f, 50.f }).hit);   // misses everything

    ShapeHit c = w.physics.CircleCast({ 0.f, 30.f }, { 400.f, 30.f }, 12.f);   // ray would miss (y 30 > 20)
    CHECK(c.hit);
    CHECK(c.entity == near);
}

TEST(PhysicsOverlapCircleAndBox) {
    World w;
    Setup(w);
    std::vector<Entity> grid;
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 10; ++x)
            grid.push_back(Spawn(w, { { x * 40.f, y * 40.f }, BodyType::Static, ColliderShape::Circle, { 4.f, 4.f } }));
    w.FixedUpdate(kStep);

    const Vec2 c = { 180.f, 180.f };
    const float r = 75.f;
    Entity out[64];
    int n = w.physics.OverlapCircle(c, r, {}, out, 64);
    int expected = 0, found = 0;
    for (Entity e : grid) {
        float d = Math2D::Distance(Pos(w, e), c);
        bool inside = d < r + 4.f;
        if (inside) ++expected;
        bool listed = false;
        for (int i = 0; i < n; ++i) listed = listed || out[i] == e;
        if (listed == inside) ++found;
    }
    CHECK_EQ(n, expected);
    CHECK_EQ(found, (int)grid.size());   // every body classified correctly
    CHECK_EQ(w.physics.OverlapCircle(c, r, {}, out, 3), 3);   // capacity respected

    // Box: covers the 3×2 bodies at x 40..120, y 40..80 (circle radius 4 → edges inside).
    n = w.physics.OverlapBox({ 30.f, 30.f, 100.f, 60.f }, 0.f, {}, out, 64);
    CHECK_EQ(n, 6);
    // Rotated 90° about its centre (80, 60): now 60 wide × 100 tall → x 50..110, y 10..110, so
    // only the column x = 80, rows y = 40 and 80.
    n = w.physics.OverlapBox({ 30.f, 30.f, 100.f, 60.f }, 90.f, {}, out, 64);
    CHECK_EQ(n, 2);
    for (int i = 0; i < n; ++i) CHECK(Pos(w, out[i]).x == 80.f);
}

TEST(PhysicsCreateDestroyChurnNoLeak) {
    World w;
    Setup(w);
    Spawn(w, { { 0.f, 0.f }, BodyType::Static, ColliderShape::Box, { 100.f, 10.f } });
    w.FixedUpdate(kStep);
    const int baseline = w.physics.BodyCount();
    CHECK_EQ(baseline, 1);
    for (int i = 0; i < 10000; ++i) {
        Entity e = Spawn(w, { { float(i % 50), 50.f } });
        switch (i % 4) {
            case 0: Physics::SetVelocity(w, e, { 10.f, 0.f }); w.registry.Destroy(e); break;  // body now
            case 1: w.FixedUpdate(kStep); w.registry.Destroy(e); break;                       // lazy body
            case 2: Physics::SetVelocity(w, e, { 10.f, 0.f });                                 // pooled:
                    w.registry.Remove<RigidBody2D>(e);                                         // strip
                    w.registry.Remove<Collider2D>(e);
                    w.registry.Destroy(e); break;
            case 3: w.registry.Destroy(e); break;                                              // never built
        }
    }
    w.FixedUpdate(kStep);
    CHECK_EQ(w.physics.BodyCount(), baseline);
    CHECK_EQ((int)w.registry.Raw().view<PhysicsBody>().size(), baseline);

    // Replacing an authored component rebuilds the body (one body, not two).
    Entity e = Spawn(w, { { 0.f, 100.f } });
    w.FixedUpdate(kStep);
    RigidBody2D rb = w.registry.Get<RigidBody2D>(e);
    rb.linearDamping = 2.f;
    w.registry.Raw().replace<RigidBody2D>(e, rb);
    CHECK(!w.registry.Has<PhysicsBody>(e));
    w.FixedUpdate(kStep);
    CHECK(w.registry.Has<PhysicsBody>(e));
    CHECK_EQ(w.physics.BodyCount(), baseline + 1);

    // Re-Init and Clear take every body with them.
    w.physics.Init();
    CHECK_EQ(w.physics.BodyCount(), 0);
    CHECK(!w.registry.Has<PhysicsBody>(e));
    w.FixedUpdate(kStep);
    CHECK_EQ(w.physics.BodyCount(), baseline + 1);   // rebuilt lazily
}

TEST(PhysicsTeleportMovesWithoutVelocity) {
    World w;
    Setup(w);
    Entity wall = Spawn(w, { { 100.f, 0.f }, BodyType::Static, ColliderShape::Box, { 16.f, 100.f } });
    Entity e = Spawn(w, { { 0.f, 0.f } });
    w.registry.Emplace<PhysicsContacts>(e);
    w.FixedUpdate(kStep);
    Physics::Teleport(w, e, { 300.f, 0.f });    // across the wall: no sweep, no contact
    CHECK(Pos(w, e).x == 300.f);
    CHECK(w.registry.Get<Interpolation>(e).prevPos.x == 300.f);   // no render streak
    w.FixedUpdate(kStep);
    CHECK(std::fabs(Pos(w, e).x - 300.f) < 1e-3f);
    Vec2 v = Physics::GetVelocity(w, e);
    CHECK(v.x == 0.f && v.y == 0.f);
    CHECK(!w.registry.Get<PhysicsContacts>(e).IsTouching(wall));

    // A moving body keeps its velocity through a teleport.
    Physics::SetVelocity(w, e, { 60.f, 0.f });
    Physics::Teleport(w, e, { 500.f, 0.f });
    w.FixedUpdate(kStep);
    CHECK(std::fabs(Pos(w, e).x - 501.f) < 0.01f);
}

TEST(PhysicsTimeScaleHitStop) {
    World w;
    Setup(w);
    Entity a = Spawn(w, { { 0.f, 0.f } });
    Entity b = Spawn(w, { { 0.f, 100.f } });
    Physics::SetVelocity(w, a, { 120.f, 0.f });
    Physics::SetVelocity(w, b, { 120.f, 0.f });
    auto& ts = w.registry.Emplace<TimeScale>(b);
    ts.scale = 0.f;
    for (int i = 0; i < 30; ++i) w.FixedUpdate(kStep);
    CHECK(std::fabs(Pos(w, a).x - 60.f) < 0.01f);
    CHECK(std::fabs(Pos(w, b).x) < 1e-4f);                       // frozen
    CHECK(std::fabs(Physics::GetVelocity(w, b).x - 120.f) < 1e-3f);   // momentum kept
    w.registry.Get<TimeScale>(b).scale = 0.5f;
    for (int i = 0; i < 30; ++i) w.FixedUpdate(kStep);
    CHECK(std::fabs(Pos(w, b).x - 30.f) < 0.01f);                // half speed
    w.registry.Remove<TimeScale>(b);
    for (int i = 0; i < 30; ++i) w.FixedUpdate(kStep);
    CHECK(std::fabs(Pos(w, b).x - 90.f) < 0.01f);
}

TEST(PhysicsSyncAndDisable) {
    World w;
    Setup(w, [] { PhysicsSettings s; s.gravity = { 0.f, 640.f }; return s; }());   // 10 m/s²
    Entity e = Spawn(w, { { 0.f, 0.f } });
    Entity off = Spawn(w, { { 100.f, 0.f } });
    Physics::SetEnabled(w, off, false);
    CHECK(!Physics::IsEnabled(w, off));
    for (int i = 0; i < 60; ++i) w.FixedUpdate(kStep);
    CHECK(Pos(w, e).y > 300.f && Pos(w, e).y < 340.f);        // ½ g t² ≈ 320 px
    CHECK(Pos(w, off).y == 0.f);
    // Interpolation: prevPos is the position before the last step.
    CHECK(w.registry.Get<Interpolation>(e).prevPos.y < Pos(w, e).y);
}

TEST(PhysicsLayersFromConfig) {
    GameConfigDB cfg;
    cfg.Init(Json::parse(R"({
        "physics": {
            "pixelsPerMetre": 32.0, "subSteps": 8,
            "layers": ["world", "player", "enemy", "playerAttack"],
            "collides": { "player": ["world", "enemy"], "playerAttack": ["world", "enemy"] }
        }
    })"));
    PhysicsSettings s = LoadPhysicsSettings(cfg);
    CHECK_EQ(s.pixelsPerMetre, 32.f);
    CHECK_EQ(s.subSteps, 8);
    CHECK_EQ(s.layers.Count(), 4);
    CHECK_EQ(s.layers.Bit("world"), 1u);
    CHECK_EQ(s.layers.Bit("playerAttack"), 8u);
    CHECK_EQ(s.layers.Mask("player"), 1u | 4u);
    CHECK_EQ(s.layers.Mask("enemy"), CollisionLayers::kAll);   // no rule: accepts everything
    CHECK_EQ(s.layers.Bit("nope"), 0u);
}
