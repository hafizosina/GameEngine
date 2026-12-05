# Physics (Box2D v3)

Every collision in the engine goes through Box2D (`engine/physics/`): real collision response,
continuous collision (no tunnelling), impulses, sensors, ray / shape queries, layers from JSON. The
demo's player, slimes, pellets and walls are all bodies (physics step 5, 2026-12-05); the old custom
systems (`SolidCollisionSystem`, `CollisionSystem2D`, `SensorSystem`, `WallCollisionSystem`,
`SolidObject`, `Contacts`, `Sensor`, `Velocity2D` / `MovementSystem2D`) are gone. Combat rules built on
top of this live in the game: [combat.md](combat.md).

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
| `isSensor` | false | overlap events only, no response |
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

**Controllers that set the velocity every step** use `Physics::DriveVelocity(world, e, v, step)`:
it sets the velocity so the body moves at `v` at the end of the step despite its `linearDamping`
(Box2D damps per sub-step: `v /= 1 + h·damping`). A plain `SetVelocity` on a damped body settles well
below `v`. Damping then only acts on what the controller doesn't set — knock-back while it's suspended.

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
camera). `settings.json` `debug.drawCollisions` draws the `Collider2D` outlines and the Box2D shapes.

### How the demo uses it

`GameplayScene::OnEnter` inits the world from `game_config.json` first (factories resolve layer names
through it), then `AddGameplaySystems` (`game/src/systems/GameplaySystems.hpp`) registers the fixed
pipeline — the same one the headless tests run (`tests/DemoFixture.hpp`):

| Phase | System | Does |
|---|---|---|
| FrameInput | `ScriptSystem`, `SpawnSystem` | player input → `CharacterControl`, melee swing, pellet spawn requests |
| FixedControl | `EnemySpawnerSystem` (scene), `AwarenessSystem`, `FSMSystem`, `ControlSystem` | spawn waves; AI sensing = `OverlapCircle` for the player layer; AI → `CharacterControl`; `CharacterControl` → `Physics::DriveVelocity` (skipped while `Stunned` / frozen) |
| FixedPhysics | `PhysicsStepSystem` | Box2D step, contact / sensor events, body → `Transform2D` |
| FixedContacts | `HitboxSystem` | active hitboxes × `PhysicsContacts` / `SensorOverlap` / melee query → hits |
| FixedGameplay | `CombatSystem`, `TimerSystem` | damage, knock-back, i-frames, stun, hit-stop, deaths; pellet lifetimes |
| FixedLate | `ProjectileSystem` | pellets with a contact this step go back to their pool |

| Entity | Body | Layer | Notes |
|---|---|---|---|
| Player (`SpawnPlayerBody`) | dynamic circle r 24, fixed rotation, mass 1, damping 8 | `player` | `CharacterControl` (speed / runSpeed, accel = speed × 0.04, decel = speed × 0.09 per second — the pre-Box2D feel), `Hurtbox`, melee `Hitbox` + `MeleeArc` |
| Slime (`SpawnSlimeBody`) | dynamic circle r 20, mass 0.8, damping 6 | `enemy` | FSM writes `CharacterControl`; `Awareness` (radius `detectionRadius`) instead of the old `Sensor`; no separation steering — Box2D keeps slimes apart; contact `Hitbox` |
| Pellet (`SpawnPellet`) | dynamic **solid** `bullet` circle r 8, mass 0.01 | `playerAttack` | `PhysicsContacts`, `Projectile` (used up on first contact), `TimerComponent` lifetime, `Hitbox`. Solid, not a sensor: Box2D v3.2 sweeps solid shapes against everything but never sweeps a sensor shape, so a sensor pellet could skip thin walls |
| Wall segment (`CreateWallSegment`) | one static box per straight run of 64 px tiles (no seams) + one sprite entity per tile | `world` | |

All numbers come from `game_config.json` (`player.*`, `enemies.slime.*`, `bullet.*`, `combat.*`).
The tilemap builds no bodies: the demo's only layer (`ground`, water included) is `walkable`, and
nothing blocked on it before the port either. Solid tile layers → static bodies per chunk with merged
rectangles is still design (`docs/design/physics-combat.md` §5).

Entity factories are split: `Spawn*Body(World&, const GameConfigDB&, …)` builds the simulated part
(no textures, no input — tests call it), `Create*` adds the sprite / script.

### Not done yet

- Tilemap bodies (solid tile layers → static boxes per chunk, greedy-merged).
- No joints, chain shapes, compound colliders (one shape per body, so a hurtbox is the body's own
  shape) or character mover yet.
