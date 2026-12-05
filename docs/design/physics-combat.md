# Design — Physics (Box2D v3) and action combat

> **Status: steps 1–6 done** (2026-12-05) — fixed timestep, Box2D v3.2.0 vendored, wrapper
> (`engine/physics/`, `PhysicsStepSystem`, layers from `game_config.json`, F1 debug draw), polled
> `PhysicsContacts` / `SensorOverlap` and queries, headless tests in `tests/PhysicsTests.cpp`; the demo
> ported (step 5) and combat (step 6: `HitOnce` in the engine, rules in `game/src/combat/`, tests in
> `tests/DemoTests.cpp` / `tests/CombatTests.cpp`). Usage: `docs/guide/physics.md`,
> `docs/guide/combat.md`. Not done from this plan: tilemap bodies (§5 — the demo's tilemap has no
> solid layer), animation hooks for hitboxes (§6, animation stage 5). Deviations in steps 5–6: pellets
> are **solid** `bullet` bodies, not sensors (Box2D v3.2 never sweeps sensor shapes); the hurtbox is the
> body's own shape (one shape per body for now); `HitboxSystem` reads contacts as well as sensor
> overlaps; slime sensing is an overlap query (`Awareness`), not a sensor; wall segments are one box
> per straight run; `DamageOnContactSystem` / `DealsDamage` were deleted rather than ported. Earlier deviations from the sketch
> below: bodies are created lazily at the start of the step (not in `on_construct`), so component order
> doesn't matter; the contact component is `PhysicsContacts` (old `Contacts` removed in step 5);
> `PhysicsBody` holds only the id (interpolation uses the existing `Interpolation` component). Plan
> written 2026-12-04. Replaces review item A1 ("decide Box2D") with
> the decision: **keep Box2D, upgrade to v3.2.0, top-down action combat**. Tracked in docket
> (project GameEngine, item "Physics + combat (Box2D v3)").

Goal: one physics world per scene that moves every body, resolves every collision and drives combat —
fast projectiles that never tunnel, weighted knock-back, hitboxes timed by animation, area attacks,
line of sight. Engine rules still hold: Box2D is wrapped (no `b2*` in game code), contacts are polled
components (never the EventBus), components are pure data, the engine stays generic (teams, layers,
numbers come from game JSON).

---

## Decisions

| Decision | Choice | Why |
|---|---|---|
| Physics engine | **Box2D, kept** | Combat needs CCD, impulses, sensors, queries, filtering |
| Version | **v3.2.0** (2026-10-19, MIT), replacing the vendored 2.4.1 | Nothing uses the 2.4 wrapper yet, so switching is cheapest now. v3: faster with many bodies, better continuous collision, **continuous sensor events** (v3.2: fast shapes are swept against sensors, so a fast blade or arrow can't skip a hurtbox), C API with value ids |
| View | **Top-down**, zero gravity | Matches the demo. Side-view later = a kinematic player mover on the same world |
| Character movement | **Dynamic bodies**, fixed rotation, velocity set by control | Snappy movement and physically correct pushes / knock-back. v3's character mover (`b2World_CastMover`) is still experimental; revisit for side-view |
| Who owns position | **Physics, for any entity with a body** | `Transform2D` is written from the body after each step; moving a body = velocity, impulse, or an explicit `Teleport` |
| Collision code | **Box2D only.** Remove `SolidCollisionSystem`, `CollisionSystem2D`, `SensorSystem`, `WallCollisionSystem` once the demo is ported | One world can't disagree with itself (B4 was two worlds disagreeing) |
| Build | Compile Box2D's C sources **in SCons** for Linux and Android | No prebuilt `.a` per platform, no `build-deps-android.sh` step for Box2D |

---

## 1. Fixed timestep (needed first, independent of Box2D)

```
Application::Run, every frame
  Timer::Tick                      dt clamped to 0.1 s (done with B1)
  Input, Async flush
  while accumulator >= step:       step = 1/60 s, at most 5 per frame (done with B1)
      SceneManager::FixedUpdate(step)  → top scene's FixedUpdate
  SceneManager::Update(dt)         camera, animation, UI, anything visual
  Render(alpha)                    alpha = accumulator / step, for interpolation
```
- `Scene` gets `virtual void FixedUpdate(float step) {}`; `SceneManager` forwards it to the top scene
  only (paused scenes below don't simulate), and never during a transition's switch point.
- `Timer` exposes `GetAlpha()`. Physics entities keep their previous and current body position; the
  render path draws `lerp(prev, curr, alpha)`, so 60 Hz physics looks smooth at 120 Hz and never
  stutters at 50 Hz.
- Gameplay split in GameplayScene: **fixed** = AI decisions that set velocity, control, physics step,
  contacts, combat, damage, spawns. **Variable** = camera, animation, HUD, effects.

## 2. Vendoring Box2D v3.2.0

- Replace `vendor/box2d` with the v3.2.0 release (`include/box2d/*.h`, `src/*.c`). Keep `LICENSE`.
- SCons: a `box2d` static library from `vendor/box2d/src/*.c`, C17, `-O2` even in debug builds (the
  solver is slow unoptimised), no AVX2 (SSE2 on x86-64, NEON on arm64 — runs on every machine).
  Same in `CMakeLists.txt`. Drop Box2D from `scripts/build-deps-android.sh` and the prebuilt Android
  lib path.
- Delete the 2.4 wrapper (`engine/physics/*`) and the dead stubs `engine/ecs/systems/PhysicsSystem2D.hpp`
  and `engine/physics/Collider2D.hpp` (known deviations #6 and #7 in `docs/handoff/02-rules.md` go away; #7 is also wrong today: nothing steps `PhysicsWorld2D`).

## 3. The wrapper — `engine/physics/`

The physics world lives in the scene's **`World`** (review A5, done first): `World` owns the registry,
the `PhysicsWorld2D`, pools and a phased system schedule (fixed: control → physics → contacts →
combat; variable: animation → camera → effects). Scenes own a `World` instead of being one.

Units: Box2D works in metres; the engine works in pixels. `PhysicsWorld2D::PixelsPerMetre = 64`
(one tile = one metre), converted only inside the wrapper.

```cpp
class PhysicsWorld2D {                      // one per scene, owned by the scene
public:
    void Init(const PhysicsSettings&);      // gravity (0 for top-down), sub-steps, from game_config.json
    void Step(float step);
    void Shutdown();

    // Queries — fixed-capacity results, no allocation
    RayHit  RayCast(Vec2 from, Vec2 to, CollisionFilter) const;
    int     OverlapCircle(Vec2 c, float r, CollisionFilter, Entity* out, int cap) const;
    int     OverlapBox(Rect r, float angle, CollisionFilter, Entity* out, int cap) const;
    ShapeHit CircleCast(Vec2 from, Vec2 to, float r, CollisionFilter) const;  // sweeps, dashes

    void DebugDraw(Renderer2D&) const;      // F1 overlay via b2World_Draw callbacks
};
```

**Components (pure data):**
```cpp
struct RigidBody2D {            // what the body should be (authored)
    BodyType type = Dynamic;    // Static / Kinematic / Dynamic
    float linearDamping = 0.f, mass = 0.f /*0 = from density*/;
    bool  fixedRotation = true, bullet = false;   // bullet = continuous vs dynamic bodies too
};
struct Collider2D { … existing shape / size / offset … ;   // + :
    bool isSensor = false;  uint16_t layer = 0;  uint16_t collidesWith = 0xFFFF;
    float friction = 0.f, restitution = 0.f, density = 1.f; };
struct PhysicsBody {            // runtime, written by the engine only
    uint64_t id = 0;            // opaque b2BodyId, packed
    Vec2 prevPos, currPos;      // for render interpolation
};
```
- **Lifetime via EnTT signals**, not a per-frame scan: `on_construct<RigidBody2D>` creates the body
  (and shapes from `Collider2D` / `CompoundCollider`), `on_destroy` destroys it. Pooled entities that
  are released and re-acquired get a fresh body automatically.
- Each shape stores the entity in its user data, so contacts and queries map back to entities.
- `PhysicsSyncSystem` (fixed, after `Step`): body → `Transform2D`, `prevPos/currPos`.
- Helpers for game code: `Physics::SetVelocity(e, v)`, `ApplyImpulse(e, j)`, `Teleport(e, pos)`,
  `SetEnabled(e, bool)`. Nothing in the game includes a Box2D header.

**Collision layers from data**, so the engine stays generic:
```json
"physics": {
  "pixelsPerMetre": 64, "subSteps": 4,
  "layers": ["world", "player", "enemy", "playerAttack", "enemyAttack", "pickup"],
  "collides": {
    "player":       ["world", "enemy", "enemyAttack", "pickup"],
    "enemy":        ["world", "player", "enemy", "playerAttack"],
    "playerAttack": ["world", "enemy"],
    "enemyAttack":  ["world", "player"]
  }
}
```
Names → bits at load; entities refer to layers by name in their spawn code, resolved once.

## 4. Contacts and sensors — polled, zero allocation

After each `Step`, `PhysicsContactSystem` reads Box2D v3's event arrays (`b2World_GetContactEvents`,
`b2World_GetSensorEvents`) and writes fixed-size buffers on the entities — the same pattern as today's
`Contacts`, so `DamageOnContactSystem` keeps working:
```cpp
struct Contacts      { Entity begin[8]; uint8_t beginCount; Entity touching[8]; uint8_t touchingCount; };
struct SensorOverlap { Entity entered[8]; uint8_t enteredCount; Entity inside[16]; uint8_t insideCount; };
```
Buffers are cleared at the start of each fixed step. The `EventBus` publish in the old
`PhysicsSystem2D.cpp` goes away (rule 6).

## 5. Tilemap and walls

- Solid tiles → one **static body per chunk**; runs of solid tiles merged into rectangles (greedy
  meshing) or outline **chain shapes**, so characters don't catch on tile seams and a 64×64 chunk is a
  handful of shapes, not 4096.
- Rebuilt per chunk when a tile changes (destructible terrain in `world-simulation.md` later).
- `WallEntity` becomes a static body; `SolidObject` tag removed.

## 6. Combat — engine mechanisms, game rules

Revised 2026-12-04 (architecture direction note): combat *rules* are game code (rule 8 — the engine
stays generic). The engine only provides mechanisms; the rules live in `game/src/combat/`.

**Engine (`engine/physics/`, generic):**

| Mechanism | What it gives |
|---|---|
| Sensor events → `SensorOverlap` | entered / inside lists per sensor, continuous for fast shapes (v3.2) |
| Queries | `RayCast`, `OverlapCircle`, `OverlapBox`, `CircleCast` with fixed-capacity results |
| `Physics::ApplyImpulse / SetVelocity / Teleport / SetEnabled` | the only way game code moves a body |
| Per-body time scale | `TimeScale { float scale; }` read by the control + physics sync step; hit-stop = set 0 for N ms |
| `HitOnce` helper | fixed-capacity "already hit" set, cleared on demand — reusable for any one-hit-per-activation rule |

**Game (`game/src/combat/`, rules and numbers from `game_config.json`):**

| Component / system | What it does |
|---|---|
| `Hurtbox` | sensor shape(s) on a body; team via collision layer |
| `Hitbox` | attacker's sensor: damage, knock-back, hit-stop; **active window**; uses `HitOnce` |
| `HitboxSystem` (fixed) | `SensorOverlap.entered` ∩ active hitbox → `Hit` record on the target (fixed buffer) |
| `CombatSystem` (fixed) | applies `Hit`: damage via `Health`, **knock-back impulse** (`dir × force`, mass does the rest), **i-frames**, **stun**, hit-stop via `TimeScale`, `hurt` trigger to animation |
| `Projectile` | `bullet` body or sensor, layer = team attack, lifetime via `TimerComponent` |
| Melee arc / dash / line of sight | built from the engine queries |

**Animation hook** (animation design, stage 5): frame events `hitbox_on:slash` / `hitbox_off:slash`
toggle the hitbox; with skeletal rigs the hitbox **follows a bone** (sword tip), updated each fixed
step from the bone's world transform.

**Character control** (top-down, game code in `game/src/combat/` or `game/src/movement/`): `CharacterControl { desiredDir, maxSpeed, accel, decel }` →
`ControlSystem` steers velocity toward `desiredDir × maxSpeed` with accel / decel (config values);
skipped while `Stunned`. Player input and AI both just write `desiredDir`.

## 7. Port the demo

| Entity | Becomes |
|---|---|
| Player | dynamic, circle, layer `player`, `CharacterControl`, `Hurtbox` |
| Slime enemy | dynamic, circle, layer `enemy`, AI writes `desiredDir`, contact damage → `Hitbox` always on |
| Shotgun pellet | dynamic `bullet`, sensor, layer `playerAttack`, `Hitbox`, lifetime timer |
| Wall | static box, layer `world` |
| Tilemap | static chain / box shapes per chunk |

Then delete `SolidCollisionSystem`, `CollisionSystem2D`, `SensorSystem`, `WallCollisionSystem`,
`SolidObject`, and `MovementSystem2D` for physics entities (kept only for body-less visuals).

## 8. Tests — headless, no window

Physics is pure logic, so a `build/EngineTests` binary (new SCons target) runs without a GPU:
- Fixed step: 1000 frames of random `dt` → same number of steps as `sum(dt)/step` (±1).
- **No tunnelling**: pellet at 3000 px/s against an 8 px wall, at 30 / 60 / 144 fps and with a 0.1 s
  hitch → always stopped or hit.
- Filters: player attack never touches player; enemy attack never touches enemy.
- Sensor events: enter once, `inside` while overlapping, cleared on exit.
- Knock-back: same impulse moves a 1× body twice as far as a 2× mass body (±5 %).
- Hitbox hits each target once per activation; i-frames block a second hit.
- Pool churn: 10 000 spawn / release cycles → body count back to baseline.
These also cover review item "Headless tests" for the systems that remain.

---

## Order and size

| Step | Size | Done when |
|---|---|---|
| 1 Fixed timestep + `Scene::FixedUpdate` + interpolation | ½ day | demo runs its sim at 60 Hz, smooth at any refresh rate |
| 2 Vendor Box2D v3.2.0, SCons / CMake / Android build, delete 2.4 wrapper + stubs | 1 day | Linux + both APKs build with v3 |
| 3 Wrapper: world per scene, components, lifetime signals, sync, layers from JSON, debug draw | 1½ days | F1 shows Box2D shapes |
| 4 Contacts / sensor events → polled components; queries | 1 day | headless tests for events and filters pass |
| 5 Port the demo (player, slime, pellets, walls, tilemap); delete the custom collision systems | 1 day | demo plays as before, no tunnelling |
| 6 Combat: engine mechanisms (time scale, hit-once, queries) + game rules in `game/src/combat/` (hitbox / hurtbox, knock-back, i-frames, stun, hit-stop, control) | 1½–2 days | shotgun knocks slimes back by mass; slimes knock the player back |
| 7 Docs: CLAUDE.md boot / frame order, `guide/physics.md`, `03-engine-reference.md`, deviations | ¼ day | docs match the code |
| 8 EngineTests target with the tests above (built alongside 3–6) | — | all pass in CI-style run |

≈ 7–8 days. Steps 1–2 can start now; 6 connects to animation stage 5 (events, bone hitboxes).

## Risks

- **v3 is a C API with value ids**: a stale id after destroy must be checked (`b2Body_IsValid`) —
  wrapped once in the helpers, never in game code.
- **Position authority**: code that writes `Transform2D` on a physics entity gets overwritten next
  step. Debug builds log a warning when a body's `Transform2D` changed outside `PhysicsSyncSystem`.
- **Character mover** is experimental in v3.2; this plan doesn't depend on it.
- Sub-step count and damping values change the feel; they live in `game_config.json` and are
  hot-reloadable (F5) so they can be tuned while playing.
