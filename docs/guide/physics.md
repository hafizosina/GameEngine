# Physics (Box2D v3), Solid Collision & Sensors

Two collision paths exist side by side until the demo is ported (physics step 5,
`docs/design/physics-combat.md`):

- **Box2D** (`engine/physics/`) — for every new body: real collision response, continuous collision
  (no tunnelling), impulses, sensors, ray / shape queries, layers from JSON. Entities with a
  `RigidBody2D` use it.
- **The old custom systems** (`SolidCollisionSystem`, `CollisionSystem2D`, `SensorSystem`) — what the
  demo's player, slimes, pellets and walls still use. Documented at the end; they go away in step 5.

An entity is on one path or the other: never give a `RigidBody2D` entity a `SolidObject`, `IsTrigger`
or `Sensor`. `MovementSystem2D` skips body entities, so `Velocity2D` on them does nothing.

You never include a Box2D header. Units are always **pixels, degrees, px/s**; the wrapper converts to
metres (`pixelsPerMetre`, default 64 = one tile per metre).

---

## Box2D

### Turning it on in a scene

The physics world is `m_World.physics` (one per scene). It does nothing until the scene creates it and
registers the step system — `World` never steps physics on its own:

```cpp
#include "ecs/systems/PhysicsStepSystem.hpp"
#include "physics/PhysicsConfig.hpp"        // game/src: game_config.json "physics" → PhysicsSettings

void MyScene::OnEnter() {
    m_World.physics.Init(LoadPhysicsSettings(dm->gameConfig));
    m_World.Add<MyControlSystem>  (Phase::FixedControl);   // sets velocities
    m_World.Add<PhysicsStepSystem>(Phase::FixedPhysics);   // step, then body → Transform2D
    m_World.Add<MyHitSystem>      (Phase::FixedContacts);  // reads PhysicsContacts / SensorOverlap
}
void MyScene::OnExit() { m_World.Clear(); }   // entities (and bodies), pools, then the Box2D world
```

`PhysicsStepSystem`, per fixed step: clear this step's event lists → create pending bodies → apply
`TimeScale` → `b2World_Step` → restore `TimeScale` → read contact / sensor events → write
`Transform2D` from every moving body. `Interpolation` is snapshotted before the step (World does it)
and added to every body entity, so bodies render smoothly at any refresh rate.

Config (`game/config/game_config.json`), read once in `OnEnter` (an F5 reload applies on scene
re-entry):

```json
"physics": {
    "pixelsPerMetre": 64.0, "subSteps": 4, "gravityX": 0.0, "gravityY": 0.0,
    "layers": ["world", "player", "enemy", "playerAttack", "enemyAttack", "pickup"],
    "collides": {
        "player":       ["world", "enemy", "enemyAttack", "pickup"],
        "enemy":        ["world", "player", "enemy", "playerAttack"],
        "playerAttack": ["world", "enemy"],
        "enemyAttack":  ["world", "player"]
    }
}
```

### Creating a body

A body needs `Transform2D` + `RigidBody2D`, and a `Collider2D` for its shape. Add them in any order:
the body is created at the start of the next fixed step, or immediately the first time a `Physics::`
helper touches the entity.

```cpp
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/Collider2D.hpp"
#include "physics/Physics.hpp"

Entity e = reg.CreateEntity();
reg.Emplace<Transform2D>(e, Transform2D{ spawnPos });

Collider2D col;
col.shape = ColliderShape::Circle;
col.size  = { 12.f, 12.f };                           // circle: size.x = radius (px)
m_World.physics.Layers().Apply(col, "player");        // layer bit + collidesWith mask
reg.Emplace<Collider2D>(e, col);

RigidBody2D rb;                                       // Dynamic, fixedRotation by default
rb.linearDamping = 8.f;                               // top-down "floor friction"
reg.Emplace<RigidBody2D>(e, rb);

Physics::SetVelocity(m_World, e, { 200.f, 0.f });     // works the same frame (creates the body)
```

| `RigidBody2D` | Default | |
|---|---|---|
| `type` | `Dynamic` | `Static` (walls), `Kinematic` (moved only by its velocity), `Dynamic` |
| `linearDamping`, `angularDamping` | 0 | velocity lost per second |
| `mass` | 0 | kg; 0 = `density × area` (64×64 px at density 1 = 1 kg) |
| `gravityScale` | 1 | |
| `fixedRotation` | true | characters don't spin; rotation isn't synced back to `Transform2D` |
| `bullet` | false | continuous collision against *dynamic* bodies too (against static it always is) |

| `Collider2D` (Box2D fields) | Default | |
|---|---|---|
| `isSensor` | false | overlap events only, no response. `isTrigger` is the OLD systems' flag — Box2D ignores it |
| `enableSensorEvents` | true | sensors can see this shape (both sides need it) |
| `layer`, `collidesWith` | 1, all | category / mask bits; set with `Layers().Apply(col, "name")` |
| `friction`, `restitution`, `density` | 0, 0, 1 | |

**The body owns the position.** After every step `Transform2D` is overwritten from the body; writing
it yourself does nothing (debug builds log a warning once per body). Move bodies only with:

```cpp
Physics::SetVelocity (world, e, v);          // px/s
Vec2 v = Physics::GetVelocity(world, e);
Physics::ApplyImpulse(world, e, j);          // kg·px/s at the centre: Δv = j / mass → knock-back
Physics::Teleport    (world, e, pos);        // jump: no sweep, no contacts on the way, velocity
                                             // kept, no interpolation streak
Physics::SetEnabled  (world, e, false);      // out of the simulation (no collisions, no moving)
float m = Physics::GetMass(world, e);
```

All take `World&` or `PhysicsWorld2D&`. Entities without a `RigidBody2D` are ignored.

**Changing a body after creation:** `reg.Raw().replace<RigidBody2D>(e, rb)` / `patch` (or replacing,
removing or adding a `Collider2D`) rebuilds the body at the next step — velocity is lost. Writing a
field through `Get<>()` has no effect on the body.

**Lifetime:** destroying the entity, or removing `RigidBody2D` / `Collider2D`, destroys the body
(EnTT signals on the World's registry). Pooled entities are destroyed on release, so they never leak
bodies; re-acquiring builds a fresh one. `World::Clear` and a second `PhysicsWorld2D::Init` drop
every body.

### Layers

Names are game data; the engine only maps them to bits (`CollisionLayers`: up to 32, the first gets
bit 0 = `Collider2D`'s default layer, so list the static world first). A pair collides only if **each
side accepts the other** (`a.layer & b.collidesWith` and `b.layer & a.collidesWith`). A layer with no
`collides` entry accepts everything; the other side can still refuse it.

```cpp
const auto& layers = m_World.physics.Layers();
layers.Apply(col, "playerAttack");                   // at spawn, once
uint32_t bit  = layers.Bit("enemy");
CollisionFilter asPlayer = layers.Filter("player");  // query that behaves like a player shape
CollisionFilter enemies  = layers.Only({ "enemy" }); // query that accepts only enemies
```

Resolve names at spawn, not per frame (lookups are a short linear scan). Unknown names log a warning
and give bit 0 (collides with nothing).

### Contacts — `PhysicsContacts`

Add `PhysicsContacts` to a body entity that wants to know what it bumps into (solid shapes):

```cpp
reg.Emplace<PhysicsContacts>(pellet);

// a system in Phase::FixedContacts (runs after PhysicsStepSystem)
for (auto [e, c] : reg.View<PhysicsContacts>().each())
    for (int i = 0; i < c.beginCount; ++i) OnHit(e, c.begin[i]);
```

`begin[8]` / `ended[8]`: started / stopped touching during the last step (cleared at the start of each
step). `touching[8]`: everything touching now. Overflow is dropped. Polled, zero allocation, no
EventBus. Each side that has the component gets the event (static walls included).

### Sensors — `SensorOverlap`

A sensor is a body whose `Collider2D::isSensor = true` (a `Static` / `Kinematic` zone, or a sensor
shape on a moving pellet). Add `SensorOverlap` to it:

```cpp
col.isSensor = true;
reg.Emplace<SensorOverlap>(zone);

const auto& s = reg.Get<SensorOverlap>(zone);
for (int i = 0; i < s.enteredCount; ++i) { /* s.entered[i] came in this step — exactly once */ }
for (int i = 0; i < s.exitedCount;  ++i) { /* s.exited[i] left this step — exactly once */ }
if (s.IsInside(player)) { /* overlapping now */ }
```

`entered[8]`, `exited[8]` per step, `inside[16]` kept. Sensors don't see other sensors; visitors need
`enableSensorEvents` (default on) and must pass the layer filter both ways. A destroyed entity is
dropped from `inside` / `touching` at the next step without an exit entry.

### Hit-stop — `TimeScale`

```cpp
reg.Emplace<TimeScale>(enemy).scale = 0.f;   // frozen in place; momentum kept
reg.Remove<TimeScale>(enemy);                // resumes with its old velocity
```

Around each step the body's velocity is multiplied by `scale` (clamped 0..1) and divided back
afterwards, so `scale = 0.5` moves at half speed and `GetVelocity` always returns the unscaled value.

### Queries

Fixed-capacity results, no allocation. Pixels / degrees.

```cpp
RayHit   h = physics.RayCast(from, to, filter);              // closest: hit, entity, point, normal, fraction
ShapeHit s = physics.CircleCast(from, to, radius, filter);   // swept circle: dashes, thick shots

Entity found[32];
int n = physics.OverlapCircle(centre, radius, filter, found, 32);        // each entity once
n     = physics.OverlapBox({ x, y, w, h }, angleDeg, filter, found, 32); // rotated about its centre
```

`CollisionFilter { category, mask, includeSensors = true, ignore = NullEntity }`: `ignore` skips the
caster, `includeSensors = false` for line of sight. Default = everything.

### Debug draw (F1)

F1 (Android: three-finger tap) draws every Box2D shape in world space through `b2World_Draw`, via
`Scene::RenderDebugWorld` — `GameplayScene` wraps it in its camera. Sensors use Box2D's sensor colour,
disabled bodies grey. `DebugDraw2D::DrawPhysics(renderer, physics)` draws it anywhere (inside your
camera). `settings.json` `debug.drawCollisions` draws the old colliders and the Box2D shapes.

### Not done yet

- **Step 5 — port the demo.** `GameplayScene` already inits the world and runs `PhysicsStepSystem`,
  but no demo entity has a `RigidBody2D`. Player, slimes, pellets, walls and tilemap chunks become
  bodies; `SolidCollisionSystem`, `CollisionSystem2D`, `SensorSystem`, `WallCollisionSystem`,
  `SolidObject`, `Contacts` and `Sensor` go away (`DamageOnContactSystem` then reads
  `PhysicsContacts`).
- **Step 6 — combat.** Hitboxes / hurtboxes, `HitOnce`, knock-back, i-frames, stun, control: game
  rules in `game/src/combat/` on top of the mechanisms above.
- No joints, chain shapes, compound colliders or character mover yet.

---

## Old path — kept until physics step 5

### Trigger contacts — `Contacts` (CollisionSystem2D)

```cpp
for (auto [e, contacts] : m_Registry.View<IsTrigger, Contacts>().each()) {
    for (int i = 0; i < contacts.count; ++i) {
        entt::entity other = contacts.entities[i];
        // handle overlap
    }
}
```

`Contacts::MAX` is 16 — raise it in `Contacts.hpp` if a zone can touch more simultaneously.
`Collider2D::isTrigger` marks the trigger for this path.

### SolidObject — layer-based collision (no Box2D)

Use `SolidObject` + `Collider2D` for entities that block movement without Box2D.

```cpp
#include "ecs/components/SolidObject.hpp"
#include "ecs/components/Collider2D.hpp"

// Player (layer=Player, collides with World+Enemy)
m_Registry.Emplace<SolidObject>(player, SolidObject{ .layer=0x02, .mask=0x01|0x04 });
m_Registry.Emplace<Collider2D>(player, ColliderShape::Circle, Vec2{24.f, 24.f});
m_Registry.Emplace<Velocity2D>(player);   // Velocity2D = "dynamic" entity

// Wall (layer=World, static — no Velocity2D)
m_Registry.Emplace<SolidObject>(wall, SolidObject{ .layer=0x01, .mask=0x00 });
m_Registry.Emplace<Collider2D>(wall, ColliderShape::Box, Vec2{64.f, 64.f});
```

| Bit | Meaning |
|---|---|
| `0x01` | World / terrain |
| `0x02` | Player |
| `0x04` | Enemy |
| `0x08` | Projectile |

`SolidCollisionSystem` runs **after** `MovementSystem2D`. Dynamic entities are pushed out of
static ones; two dynamic entities split the overlap.

### Sensor — proximity detection for AI

```cpp
#include "ecs/components/Sensor.hpp"
#include "ecs/systems/SensorSystem.hpp"

// Give an enemy a 400 px detection radius
Sensor sensor;
sensor.shape = ColliderShape::Circle;
sensor.size  = { 400.f, 400.f };
m_Registry.Emplace<Sensor>(enemy, sensor);

// SensorSystem (Phase::FixedControl) fills hits; read them:
const auto& s = m_Registry.Get<Sensor>(enemy);
for (int i = 0; i < s.hitCount; ++i) {
    if (m_Registry.Has<IsPlayer>(s.hits[i])) { /* player in range */ }
}
```

Or use `AIBehaviors` helpers — see [ai.md](ai.md):

```cpp
// FSM transition: Wander → Chase when player enters sensor
fsm.AddTransition({ WANDER, CHASE,
    AIBehaviors::TagInSensor<IsPlayer>
});

// Chase onUpdate: find and seek the sensed player
[](entt::registry& r, Entity e, float dt) {
    AIBehaviors::FindInSensor<IsPlayer>(r, e);
    AIBehaviors::SeekTarget(r, e, dt, runSpeed);
}
```
