# Design — `World`: registry, physics, pools and a phased schedule

> **Status: implemented** (2026-12-05) — `engine/world/World.{hpp,cpp}`, `Scene::m_World`,
> `GameplayScene` registers its systems by phase. Usage: `docs/guide/ecs.md` § World. Written
> 2026-12-04 for review item A5 (docket `QC7TXP`); the Box2D world (physics step 3) is now
> `World::physics` (2026-12-05). Deviations from the sketch below: the enemy spawn timer became a game
> system (`game/src/systems/EnemySpawnerSystem.hpp`, first in `FixedControl`); the profiler is handed
> down by `SceneManager::SetProfiler`, rows only for non-empty phases.

## Problem

`GameplayScene` is turning into a god object: it owns the registry (inherited), ten system members,
a pool manager, the camera, the tilemap and the HUD, and calls every system by hand in two hand-written
lists (`FixedUpdate`, `Update`). The physics plan adds a Box2D world, contact buffers and interpolation;
the animation plan adds pose pools. Each new scene would copy all of it, and the ordering rules live
only in comments.

## Shape

```cpp
// engine/world/World.hpp
enum class Phase : uint8_t {
    // fixed step, in this order
    FixedControl,    // intent → velocity (player control, AI steering)
    FixedPhysics,    // movement / physics step   (PhysicsWorld2D::Step once it exists)
    FixedContacts,   // read PhysicsContacts / SensorOverlap
    FixedGameplay,   // combat, damage, timers, spawn waves
    FixedLate,       // cleanup, despawn
    // once per frame, in this order
    FrameInput,      // read "pressed this frame", scripts, spawn requests
    FrameAnimation,  // animation players, skeleton poses
    FrameCamera,     // camera follow (interpolated)
    FrameEffects,    // particles, tweens, screen shake
    Count
};

class World {
public:
    Registry       registry;
    PoolManager    pools;
    // PhysicsWorld2D physics;   ← added by physics step 3

    // Add a system to a phase; it runs after the ones already in that phase. Returns the system so
    // the scene can wire it (e.g. SpawnSystem::Register). One line per system, in OnEnter.
    template<typename S, typename... Args>
    S& Add(Phase phase, Args&&... args);

    template<typename S> S* Find();            // first system of type S, or nullptr

    void FixedUpdate(float step);   // Interpolation snapshot, then Fixed* phases in order
    void Update(float dt);          // Frame* phases in order
    float Alpha() const;            // Timer::GetAlpha(), for rendering

    void Clear();                   // registry + pools + systems (scene exit)
};
```

- **Systems stay as they are.** An adapter calls whichever signature the system has:
  `Update(World&, float)`, `Update(Registry&, float)` or `Update(Registry&)` (`if constexpr (requires
  …)`), so no existing system class changes.
- Storage: `std::vector<std::unique_ptr<SystemBase>>` per phase, where `SystemBase` has one virtual
  `Run(World&, float)`. Ten virtual calls per frame are nothing; runtime registration keeps it to one
  line per system (the "one place" goal of the earlier tuple idea) and allows per-scene phases.
- `InterpolationSystem::Snapshot` is built in: always the first thing in `FixedUpdate`.
- Debug: F3 profiler gets one row per phase (`Fixed/Control`, …), not per system.

## Scenes

```cpp
class Scene {
protected:
    World     m_World;
    Registry& m_Registry = m_World.registry;   // existing scene code keeps compiling
public:
    virtual void FixedUpdate(float step) { m_World.FixedUpdate(step); }
    virtual void Update(float dt)        { m_World.Update(dt); }       // scenes that override call it
    Registry* GetRegistry()              { return &m_World.registry; }
};
```

`GameplayScene` after the change (as sketched; the collision systems below were replaced by Box2D in
physics step 5 — the current list is `AddGameplaySystems`, `docs/handoff/04-game-layer.md`):

```cpp
void GameplayScene::OnEnter() {
    m_World.Add<ScriptSystem>         (Phase::FrameInput);
    m_World.Add<SpawnSystem>          (Phase::FrameInput).Register(SpawnTypes::BULLET, …);
    m_World.Add<SensorSystem>         (Phase::FixedControl);
    m_World.Add<FSMSystem>            (Phase::FixedControl);
    m_World.Add<MovementSystem2D>     (Phase::FixedPhysics);
    m_World.Add<SolidCollisionSystem> (Phase::FixedPhysics);
    m_World.Add<CollisionSystem2D>    (Phase::FixedContacts);
    m_World.Add<DamageOnContactSystem>(Phase::FixedGameplay);
    m_World.Add<TimerSystem>          (Phase::FixedGameplay);
    …
}
```
Scene-specific per-frame code (HUD, camera follow, aim, enemy spawn timer) stays in the scene's
`Update` / `FixedUpdate` overrides around the `m_World` calls, or becomes small game systems.

## Not in scope

- Multithreaded systems, dependency graphs, automatic ordering. Phases + insertion order are enough
  for this engine's size.
- Moving camera / tilemap / HUD into `World`. They are scene presentation, not simulation.

## Done when

- `GameplayScene.hpp` has no system members; `OnEnter` registers them in phases.
- Splash, menu, UI Lab scenes unchanged in behaviour (they use the defaults).
- EngineTests: phase order (a recording system in each phase), `Find<T>`, `Clear`, fixed/frame
  separation (fixed phases never run from `Update`).
- Docs: `guide/ecs.md` (systems section), `guide/scenes.md`, CLAUDE.md "Frame order".
