# Entity Component System (ECS)

**Rule:** components = pure data, systems = pure logic.

---

## Creating Entities

```cpp
Entity e = m_Registry.CreateEntity();
```

## Attaching Components

```cpp
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Velocity2D.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/components/Tags.hpp"

m_Registry.Emplace<Transform2D>(e, Vec2{100.f, 200.f}, 0.f, Vec2{1.f,1.f});
m_Registry.Emplace<Velocity2D>(e);
m_Registry.Emplace<Health>(e, 100, 100);   // Health{current, max}
m_Registry.Emplace<IsPlayer>(e);           // tag — no data
```

## Querying Components

```cpp
// Iterate all entities with both Transform2D and Velocity2D
for (auto e : m_Registry.View<Transform2D, Velocity2D>()) {
    auto& t = m_Registry.Get<Transform2D>(e);
    auto& v = m_Registry.Get<Velocity2D>(e);
    t.position.x += v.linear.x * dt;
}

if (m_Registry.Has<IsPlayer>(e)) { ... }
m_Registry.Remove<Velocity2D>(e);
m_Registry.Destroy(e);
```

---

## Available Components

| Component | Fields | Notes |
|---|---|---|
| `Transform2D` | `position`, `rotation`, `scale` | World-space position |
| `Velocity2D` | `linear` (Vec2), `angular` (float) | Applied by MovementSystem2D |
| `Health` | `current`, `max`, `onDied` | `onDied` = null → auto-destroy; set → custom cleanup |
| `DealsDamage` | `amount` | Pair with `IsTrigger` + `Contacts`; processed by DamageOnContactSystem |
| `Contacts` | `entities[16]`, `count` | Written by CollisionSystem2D each frame — poll, don't use EventBus |
| `SolidObject` | `layer` (uint32), `mask` (uint32) | Layer-based solid body. Bits: 0x01=world, 0x02=player, 0x04=enemy, 0x08=projectile |
| `Sensor` | `shape`, `size`, `offset`, `hits[32]`, `hitCount` | Proximity sensor; populated by SensorSystem each frame |
| `Target` | `entity`, `position`, `hasTarget`, `radius` | AI targeting — entity or world position |
| `Sprite` | `texture` (`TextureHandle`), `src` (`{0,0,0,0}` = whole texture), `origin`, `rotation`, `scale`, `tint`, `layer` (`int16_t`), `sortOffset`, `flipX/Y`, `visible` | Submitted by RenderSystem2D to a `RenderQueue`; drawn back to front by `layer`, then `y + sortOffset`, then texture, then entity id (see rendering.md, Draw order) |
| `Animator` | `frames`, `fps`, `currentFrame`, `timer` | Driven by AnimationSystem |
| `Collider2D` | `shape` (Box/Circle), `size`, `offset`, `isTrigger`, `debugColor`; Box2D: `isSensor`, `enableSensorEvents`, `layer`, `collidesWith`, `friction`, `restitution`, `density` | **position + offset = centre**; Box spans ± size/2, Circle radius = size.x. `isTrigger` = old systems only, `isSensor` = Box2D. `debugColor` overrides F1 overlay color |
| `RigidBody2D` | `type` (Dynamic/Static/Kinematic), `linearDamping`, `angularDamping`, `mass` (0 = from density), `gravityScale`, `fixedRotation` (true), `bullet` | Box2D body, created lazily by `PhysicsWorld2D`; the body then owns `Transform2D` — move with `Physics::` helpers (physics.md) |
| `PhysicsContacts` | `begin[8]`, `ended[8]`, `touching[8]` + counts | Box2D solid contacts, written by PhysicsStepSystem — poll |
| `SensorOverlap` | `entered[8]`, `exited[8]`, `inside[16]` + counts | Box2D sensor overlaps, written by PhysicsStepSystem — poll |
| `TimeScale` | `scale` | Per-body hit-stop / slow motion (0..1) |
| `AudioSource` | `soundId`, `volume`, `bus`, `playOnSpawn` | |
| `Script` | `update` (lambda) | Input reading, state flags — not timers or spawning |
| `FiniteStateMachine` | `states`, `transitions`, `currentState` | FSM driven by FSMSystem |
| `GOAPAgent` | `goals`, `actions`, `activeGoal`, `activeAction` | GOAP driven by GOAPSystem |
| `UtilityAIAgent` | `actions`, `activeAction`, `hysteresis`, `reselectCooldown` | Scored actions driven by UtilityAISystem |
| `TimerComponent` | `timeLeft`, `onTimeout`, `repeat`, `duration` | One-shot or repeating timer. `onTimeout` fires when `timeLeft ≤ 0`. Removes itself after firing unless `repeat = true`. Use for bullet lifetimes, cooldowns — not Script. |
| `SpawnQueue` | `typeId`, `entries[8]`, `count` | Multi-entry spawn intent. Set `typeId` once at creation. `Push(origin, dir)` N times per frame; `SpawnSystem` dispatches and calls `Clear()`. Max 8 entries. |

## Tag Components (no data)

```cpp
IsPlayer, IsEnemy, IsWall, IsDead, IsGrounded, IsTrigger, IsStatic, IsBullet, IsParticle
```

Attach `IsTrigger` to any entity that should have overlaps tracked in `Contacts`.

---

## Script Component

Use `Script` for **input reading and simple state flags** only.

```cpp
// Good use: reading input, setting velocity, pushing to SpawnQueue
m_Registry.Emplace<Script>(player, Script{
    [](entt::registry& raw, Entity self, float dt) {
        auto& vel = raw.get<Velocity2D>(self);
        // ... read InputManager, set vel.linear ...
    }
});
```

**Timed destruction — use `TimerComponent`, not Script:**

```cpp
reg.Emplace<TimerComponent>(entity, TimerComponent{
    .timeLeft  = 3.f,
    .onTimeout = [](entt::registry& r, entt::entity e) {
        if (r.valid(e)) r.destroy(e);
    }
});
```

---

## Factories — preferred spawning pattern

Put spawning code in `game/src/entities/YourEntity.hpp` (header-only):

```cpp
#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/components/Tags.hpp"
#include "resources/ResourceManager.hpp"
#include "assets/AssetIDs.hpp"

namespace Zhenzhu {

inline Entity CreateCoin(Registry& reg, ResourceManager& rm, Vec2 pos) {
    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, pos, 0.f, Vec2{1.f, 1.f});
    reg.Emplace<Sprite>(e, rm.LoadTexture(Assets::TEX_COIN));
    reg.Emplace<IsTrigger>(e);
    return e;
}

} // namespace Zhenzhu
```

---

## SpawnQueue + SpawnSystem — entity-spawning-entity

Use this pattern any time one entity needs to create another at runtime (bullets, births, item
drops, etc.). Never write spawn-specific components (`ShootIntent`, `BirthIntent`, etc.).

**How it works:**
1. Give the spawner entity a `SpawnQueue` with `typeId` set once at creation.
2. Call `Push(origin, dir)` from Script each frame you want a spawn.
3. `SpawnSystem::Update` dispatches registered handlers and calls `Clear()`.
4. Register handlers in `OnEnter` — lambdas capture scene-owned state (pools, rm).

```cpp
// game/src/assets/SpawnTypes.hpp — integer constants only
namespace Zhenzhu::SpawnTypes {
    constexpr int BULLET = 1;
    // ANIMAL_BIRTH = 2, ITEM_DROP = 3, ...
}
```

```cpp
// OnEnter — register pool + handler once
m_World.pools.Register<Bullet>("bullets", poolSize);
m_World.Add<SpawnSystem>(Phase::FrameInput).Register(SpawnTypes::BULLET,
    [this, rm](Registry& reg, entt::entity /*spawner*/, Vec2 origin, Vec2 dir) {
        CreateBullet(reg, rm, m_World.pools, origin, dir);
    });
```

```cpp
// Entity creation — set typeId once
SpawnQueue& sq = reg.Emplace<SpawnQueue>(player);
sq.typeId = SpawnTypes::BULLET;

// Script — Push() N times for multi-shot (shotgun example)
auto& q = r.get<SpawnQueue>(self);
for (int i = 0; i < pellets; ++i) {
    float angle = -spread * 0.5f + spread * (i / float(pellets - 1));
    q.Push(origin, Math2D::Rotate(dir, angle));
}
// SpawnSystem processes all entries this frame, then calls Clear() automatically
```

**Pool ownership:** Pools live in the scene's World as `m_World.pools`. Handler lambdas
capture `this`. Components never hold pool references — only `PooledBullet` on the spawned
entity holds a back-reference for self-contained cleanup:

```cpp
struct PooledBullet {
    ObjectPool<Bullet>* pool;
    Bullet*             object;
};

auto cleanup = [](entt::registry& r, entt::entity e) {
    if (!r.valid(e)) return;      // double-fire guard
    auto& pb = r.get<PooledBullet>(e);
    pb.pool->Release(pb.object);
    r.destroy(e);
};
```

**Adding a new spawn type:** Add a constant to `SpawnTypes.hpp`, register a handler in
`OnEnter`, give the entity a `SpawnQueue` with matching `typeId`. Zero engine changes.

---

## Systems and the `World`

A scene's simulation lives in its `World` (`engine/world/World.hpp`, member `m_World` of `Scene`):
the `registry` (`m_Registry` is a reference to it), the object `pools`, and the systems, grouped into
**phases**. Register each system once in `OnEnter`; the scene's `FixedUpdate` / `Update` run them.

| Phase | Runs from | Put here |
|---|---|---|
| `FixedControl` | `World::FixedUpdate` (fixed step) | intent → velocity: sensors, AI, spawn waves |
| `FixedPhysics` | | movement, solid push-out, `PhysicsStepSystem` (Box2D step + sync) |
| `FixedContacts` | | `CollisionSystem2D` → `Contacts`; readers of `PhysicsContacts` / `SensorOverlap` |
| `FixedGameplay` | | damage, timers, combat |
| `FixedLate` | | cleanup, despawn |
| `FrameInput` | `World::Update` (once per frame) | scripts reading "pressed this frame", `SpawnSystem` |
| `FrameAnimation` | | animation players |
| `FrameCamera` | | camera follow (interpolated) |
| `FrameEffects` | | particles, tweens, shake |

`World::FixedUpdate` always runs `InterpolationSystem::Snapshot` first, then the fixed phases in
order; `World::Update` runs only the frame phases. Inside a phase, systems run in the order added.

```cpp
#include "ecs/systems/ScriptSystem.hpp"   // … one include per system

void MyScene::OnEnter() {
    m_World.pools.Register<Bullet>("bullets", poolSize);

    m_World.Add<ScriptSystem>(Phase::FrameInput);
    m_World.Add<SpawnSystem> (Phase::FrameInput).Register(SpawnTypes::BULLET, /* handler */);
    m_World.Add<SensorSystem>         (Phase::FixedControl);
    m_World.Add<FSMSystem>            (Phase::FixedControl);   // FSM or GOAP or UtilityAI
    m_World.Add<MovementSystem2D>     (Phase::FixedPhysics);
    m_World.Add<SolidCollisionSystem> (Phase::FixedPhysics);   // or WallCollisionSystem<IsWall>
    m_World.Add<CollisionSystem2D>    (Phase::FixedContacts);
    m_World.Add<DamageOnContactSystem>(Phase::FixedGameplay);
    m_World.Add<TimerSystem>          (Phase::FixedGameplay);
}

void MyScene::OnExit() { m_World.Clear(); }   // systems, then entities, then pools
```

- `Add<S>(phase, ctorArgs...)` returns the system, for wiring (`SpawnSystem::Register`).
  `Find<S>()` returns the first `S` (phase order) or `nullptr`.
- **Any class with an `Update` works**, no base class: the adapter calls `Update(World&, float)`,
  `Update(Registry&, float)` or `Update(Registry&)`, whichever exists. Take `World&` when the system
  needs the pools or the physics world (`world.physics`) — see `game/src/systems/EnemySpawnerSystem.hpp`.
- The scene's defaults call `m_World.FixedUpdate(step)` / `m_World.Update(dt)`. A scene that
  overrides `Update` (for HUD, camera, aim) calls `m_World.Update(dt)` itself.
- Debug builds: the F3 profiler shows one row per non-empty phase (`Fixed/Physics`, `Frame/Input`, …).
- Presentation is **not** in the World: render systems, `RenderQueue`, camera, tilemap and HUD stay on
  the scene.

```cpp
// In Render(): submit, then flush inside BeginMode2D / EndMode2D (between the tile passes):
m_RenderQueue.Begin(m_Camera.GetWorldRect(gameW, gameH));       // culling rect
m_RenderSys.Submit(m_Registry, m_RenderQueue, m_World.Alpha());
m_RenderQueue.Flush(*renderer);                                  // sorted: layer, y, texture, id
```
