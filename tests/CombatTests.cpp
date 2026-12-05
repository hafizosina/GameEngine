// Combat (physics step 6): the engine's HitOnce, and the demo's rules in game/src/combat/ —
// HitboxSystem, CombatSystem, ControlSystem — run headless through the demo's real pipeline
// (AddGameplaySystems) and game_config.json.
#include "Test.hpp"
#include "DemoFixture.hpp"

using namespace Zhenzhu;
using namespace DemoTest;

namespace {

// A slime that only stands there (no AI, no sensing), with lots of health so it never dies.
Entity Dummy(Demo& d, Vec2 pos, float mass = 0.f) {
    Entity s = SpawnSlimeBody(d.w, d.cfg, pos);
    auto& reg = d.w.registry;
    reg.Remove<FiniteStateMachine>(s);
    reg.Remove<Awareness>(s);
    reg.Get<Health>(s) = Health{1000, 1000, {}};
    if (mass > 0.f) reg.Get<RigidBody2D>(s).mass = mass;   // body not built yet: read at creation
    return s;
}

int Hp(Demo& d, Entity e) { return d.w.registry.Get<Health>(e).current; }

} // namespace

TEST(Combat_HitOnce) {
    HitOnce<3> once;
    Entity a = Entity(1), b = Entity(2), c = Entity(3), x = Entity(4);
    CHECK(once.TryAdd(a));
    CHECK(!once.TryAdd(a));          // second time: already hit
    CHECK(once.TryAdd(b));
    CHECK(once.TryAdd(c));
    CHECK(once.Full());
    CHECK(!once.TryAdd(x));          // full: refuses rather than forgetting someone
    CHECK(once.Contains(b));
    CHECK(!once.Contains(x));
    once.Clear();                    // next activation
    CHECK_EQ(once.Count(), 0);
    CHECK(once.TryAdd(a));
}

// Three pellets into one slime: exactly three hits' damage, every pellet used up. A pellet that
// isn't used up and keeps touching the slime still hits it only once (HitOnce).
TEST(Combat_PelletDamagesOncePerPellet) {
    const int dmg = LoadHitParams(GameConfig(), "pellet").damage;
    CHECK(dmg > 0);
    {
        Demo d;
        Entity s = Dummy(d, { 150.f, 0.f });
        for (float y : { -10.f, 0.f, 10.f }) SpawnPellet(d.w, d.cfg, d.pool, { 0.f, y }, { 1.f, 0.f });
        d.Steps(60);
        CHECK_EQ(Hp(d, s), 1000 - 3 * dmg);
        CHECK_EQ(d.pool->ActiveCount(), 0u);
    }
    {
        Demo d;
        Entity s = Dummy(d, { 60.f, 0.f });
        Entity p = SpawnPellet(d.w, d.cfg, d.pool, { 0.f, 0.f }, { 1.f, 0.f })->entity;
        d.w.registry.Remove<Projectile>(p);                 // not used up on contact
        int touchingSteps = 0;
        for (int i = 0; i < 60; ++i) {
            Physics::SetVelocity(d.w, p, { 500.f, 0.f });   // keep pressing into the slime
            d.Steps(1);
            if (d.w.registry.Get<PhysicsContacts>(p).IsTouching(s)) ++touchingSteps;
        }
        CHECK(touchingSteps > 10);
        CHECK_EQ(Hp(d, s), 1000 - dmg);
    }
}

// Same pellet, same knock-back impulse: the heavier slime moves less (Δv = J / m).
TEST(Combat_KnockbackHeavierMovesLess) {
    Demo d;
    Entity light = Dummy(d, { 150.f, 0.f },   0.5f);
    Entity heavy = Dummy(d, { 150.f, 400.f }, 2.0f);
    SpawnPellet(d.w, d.cfg, d.pool, { 0.f, 0.f },   { 1.f, 0.f });
    SpawnPellet(d.w, d.cfg, d.pool, { 0.f, 400.f }, { 1.f, 0.f });
    d.Steps(120);
    const float dl = d.Pos(light).x - 150.f, dh = d.Pos(heavy).x - 150.f;
    CHECK(dh > 1.f);                 // knocked back at all
    CHECK(dl > dh * 3.f);            // 4× lighter: ~4× further (same damping and stun)
    CHECK(std::fabs(d.Pos(light).y) < 1.f);   // along the shot
}

// I-frames: the rule (hits queued straight on the Hurtbox) and the demo (a slime pressing on the
// player: hurt once, nothing for `invulnerability` s, then hurt again).
TEST(Combat_IFramesBlockThenAllow) {
    const float iframes = LoadHurtbox(GameConfig(), "player").invulnerability;
    CHECK(iframes > 0.2f);
    {
        Demo d;
        Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
        const int hp0 = Hp(d, p);
        Hit hit;
        hit.params.damage = 5;
        auto hitAt = [&](float t) {
            d.w.registry.Get<Hurtbox>(p).Push(hit);
            d.Steps(1);
            (void)t;
        };
        hitAt(0.f);
        CHECK_EQ(Hp(d, p), hp0 - 5);
        d.Steps(int(iframes * 0.5f * 60.f));
        hitAt(iframes * 0.5f);                                   // inside the window: blocked
        CHECK_EQ(Hp(d, p), hp0 - 5);
        d.Steps(int(iframes * 0.5f * 60.f) + 2);
        hitAt(iframes + 0.05f);                                  // after it: lands
        CHECK_EQ(Hp(d, p), hp0 - 10);
    }
    {
        Demo d;
        Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
        Entity s = SpawnSlimeBody(d.w, d.cfg, { 43.f, 0.f });      // touching (24 + 20 px radii)
        d.w.registry.Get<Health>(p) = Health{1000, 1000, {}};
        std::vector<int> hurtSteps;
        int last = 1000;
        for (int i = 0; i < 150; ++i) {
            d.Steps(1);
            if (Hp(d, p) < last) { hurtSteps.push_back(i); last = Hp(d, p); }
        }
        CHECK(hurtSteps.size() >= 2u);
        if (hurtSteps.size() >= 2u) {
            const int gap = hurtSteps[1] - hurtSteps[0];
            CHECK(gap >= int(iframes * 60.f) - 1);               // blocked for the whole window
            CHECK(gap <= int(iframes * 60.f) + 60);              // and hurt again soon after
        }
        CHECK(hurtSteps.size() >= 1u && hurtSteps[0] <= 3);     // the first touch hurts at once
        CHECK(d.w.registry.IsValid(s));
    }
}

// Stun suspends CharacterControl (the body coasts and damps), then control comes back.
TEST(Combat_StunSuspendsControlThenRestores) {
    Demo d;
    Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
    auto& reg = d.w.registry;
    const float speed = d.cfg.GetFloat("player.speed", 0.f);
    reg.Get<CharacterControl>(p).desiredDir = { 1.f, 0.f };
    d.Steps(120);
    CHECK(std::fabs(Physics::GetVelocity(d.w, p).x - speed) < speed * 0.02f);

    Hit hit;
    hit.params.stun = 0.4f;                     // no damage, no knock-back: just the stun
    reg.Get<Hurtbox>(p).Push(hit);
    d.Steps(1);
    CHECK(reg.Has<Stunned>(p));
    d.Steps(12);                                // 0.2 s with control off: damping slows it
    CHECK(reg.Has<Stunned>(p));
    CHECK(Physics::GetVelocity(d.w, p).x < speed * 0.5f);
    d.Steps(18);                                // stun over
    CHECK(!reg.Has<Stunned>(p));
    d.Steps(60);                                // control steers it back up to speed
    CHECK(Physics::GetVelocity(d.w, p).x > speed * 0.95f);
}

// Hit-stop freezes target and attacker in place for hitStop s, then the target moves off with the
// knock-back it got (momentum kept through the freeze).
TEST(Combat_HitStopFreezesThenResumesWithMomentum) {
    Demo d;
    auto& reg = d.w.registry;
    Entity s = Dummy(d, { 0.f, 0.f }, 1.f);
    Entity attacker = Dummy(d, { 0.f, 300.f });
    Physics::SetVelocity(d.w, attacker, { 0.f, 0.f });
    Hit hit;
    hit.attacker         = attacker;
    hit.dir              = { 1.f, 0.f };
    hit.params.knockback = 200.f;                // 1 kg: 200 px/s
    hit.params.hitStop   = 0.1f;                 // 6 steps
    hit.params.stun      = 1.f;
    reg.Get<Hurtbox>(s).Push(hit);
    d.Steps(1);                                  // applied after this step's physics
    CHECK(reg.Has<HitStop>(s));
    CHECK(reg.Has<HitStop>(attacker));
    const Vec2 p0 = d.Pos(s);
    d.Steps(5);
    CHECK(std::fabs(d.Pos(s).x - p0.x) < 1e-3f);                         // frozen
    CHECK(std::fabs(Physics::GetVelocity(d.w, s).x - 200.f) < 1.f);       // momentum kept
    d.Steps(1);
    CHECK(!reg.Has<HitStop>(s));
    CHECK(!reg.Has<TimeScale>(s));
    CHECK(!reg.Has<TimeScale>(attacker));
    d.Steps(6);
    CHECK(d.Pos(s).x - p0.x > 10.f);             // moving off with the knock-back
}

// Melee: a swing hits what is in its arc once per swing, not what is behind; cooldown gates swings.
TEST(Combat_MeleeArcHitsInFrontOncePerSwing) {
    Demo d;
    auto& reg = d.w.registry;
    Entity p      = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
    Entity front  = Dummy(d, { 60.f, 0.f }, 50.f);     // heavy: barely moves, stays in reach
    Entity behind = Dummy(d, { -60.f, 0.f });
    const int dmg = LoadHitParams(d.cfg, "melee").damage;
    const auto& arc = reg.Get<MeleeArc>(p);
    d.Steps(1);

    CHECK(StartSwing(reg.Get<Hitbox>(p), reg.Get<MeleeArc>(p), { 1.f, 0.f }));
    CHECK(!StartSwing(reg.Get<Hitbox>(p), reg.Get<MeleeArc>(p), { 1.f, 0.f }));   // cooldown
    d.Steps(int(arc.activeTime * 60.f) + 4);
    CHECK_EQ(Hp(d, front), 1000 - dmg);                // once, though in reach every active step
    CHECK_EQ(Hp(d, behind), 1000);
    CHECK(!reg.Get<Hitbox>(p).IsActive());

    d.Steps(int(arc.cooldown * 60.f) + 1);
    CHECK(StartSwing(reg.Get<Hitbox>(p), reg.Get<MeleeArc>(p), { 1.f, 0.f }));
    d.Steps(int(arc.activeTime * 60.f) + 4);
    CHECK_EQ(Hp(d, front), 1000 - 2 * dmg);            // a new swing hits again
}

// Death: a slime whose health runs out is destroyed (no onDied), its body with it.
TEST(Combat_SlimeDiesFromPellets) {
    Demo d;
    Entity s = SpawnSlimeBody(d.w, d.cfg, { 150.f, 0.f });
    d.w.registry.Remove<FiniteStateMachine>(s);
    const int hp = Hp(d, s), dmg = LoadHitParams(d.cfg, "pellet").damage;
    const int needed = (hp + dmg - 1) / dmg;
    for (int i = 0; i < needed; ++i)
        SpawnPellet(d.w, d.cfg, d.pool, { 0.f, float(i - needed / 2) * 6.f }, { 1.f, 0.f });
    d.Steps(100);   // past the pellets' lifetime: any miss is gone too
    CHECK(!d.w.registry.IsValid(s));
    CHECK_EQ(d.w.physics.BodyCount(), 0);
}
