# Zhenzhu Engine — Claude Code Context

2D game engine (2D only, forever) + demo game. C++20, namespace `Zhenzhu`, built with **SCons**.
raylib 5.0 · EnTT 3.13 · Box2D 3.2.0 · spdlog 1.13 · nlohmann_json 3.11.3, all vendored in `vendor/`.

**Before implementing anything, read the relevant guide in `docs/`.** This file is the short version:
rules and orientation. It deliberately does not track per-phase file lists — those went stale. For what
is and isn't done, read `docs/handoff/05-current-state.md`.

---

## Where things are

```
engine/    core platform data assets resources async pool ecs physics renderer input
           audio scene ui tilemap utils world anim   ← generic, reusable; no game types in here
game/      config/ (6 JSON files)  assets/  src/{main.cpp, assets/, ai/, dev/, entities/, scenes/}
apps/      uilab/ (UI + touch test app)  animlab/ (animation test app)  labkit/ (their shared harness)
           animproto/ (playable animation test case, engine only)
android/   gradle project      scripts/   android build helpers
docs/      guide/ (how to use) · rules.md (12 rules) · design/ (not built yet) · handoff/ (project state)
```

| Question | File |
|---|---|
| What's done, what's in flight, what's broken | `docs/handoff/05-current-state.md` |
| How do I use subsystem X | `docs/guide/<x>.md` |
| What are the hard rules | `docs/rules.md` |
| API signatures, architecture | `docs/handoff/03-engine-reference.md` |
| How the demo game is built | `docs/handoff/04-game-layer.md` |
| What we might build next, and how | `docs/design/` |
| What's on the list | `docs/handoff/06-backlog.md` |

---

## Build

```bash
scons            # debug (ENGINE_DEBUG, -g)
scons debug=0    # release
./build/MyGame   # run from repo root
```
**Every new `.cpp` must be reachable from `SConstruct`** — sources are globbed per directory, so a
`.cpp` in a *new* directory needs a new `Glob(...)` line. `CMakeLists.txt` exists only so CLion can
index/build; keep its globs in sync when adding a directory. Android: `docs/guide/android.md`.

---

## The rules (full text: `docs/rules.md`)

1. **Load assets by ID, never by path.** `rm->LoadTexture(Assets::TEX_PLAYER)`. IDs live in
   `game/src/assets/AssetIDs.hpp` and `game/config/assets.json`.
2. **No singletons.** `ServiceLocator::Get<T>()`.
3. **Wrap the vendors.** No `nlohmann::json` (use `Serializer` / the DBs), no `spdlog` (use `LOG_*`), no
   raylib calls in game code, no `Vector2`/`Color` in engine headers (use `Vec2`, `Rect`, `Color4`).
4. **Components are pure data.** Logic lives in systems. Tags are empty structs.
5. **No magic numbers.** Values come from `game/config/*.json` via the DBs; literals only as defaults.
6. **EventBus is low-frequency only** (UI, scene changes). Collisions and per-frame work use the polled
   `PhysicsContacts` / `SensorOverlap` components (Box2D) — zero allocation.
7. **No raw `new`/`delete`.** `unique_ptr`, or a pool for anything with churn.
8. **Engine stays generic.** No Player/Enemy/Bullet types in `engine/`. Adding a game feature must not
   require an engine edit — if it does, fix the engine's extension point.
9. **Header-only unless** the file has real implementation, includes raylib, or holds static state.
10. **`Script` is for input and simple flags only.** Timed destruction → `TimerComponent`. Spawning →
    `SpawnQueue`. Real AI → FSM / GOAP / Utility components.
11. **Game events are plain structs in `game/src/`** — `EventBus` is templated, no engine edit needed.
12. **Entity-spawning-entity → `SpawnQueue` + `SpawnSystem`** with an int `typeId` from
    `game/src/assets/SpawnTypes.hpp`. Never a per-use-case intent component. Pools live on the scene;
    the only pool pointer on an entity is its own back-reference for self-cleanup.

---

## Boot order (`Application::Init`)

```
Logger → DataManager → Window → AsyncManager → AssetTracker → ResourceManager (+ SkeletonLibrary) → InputManager
→ AudioManager → Renderer2D → UITheme → UISystem → SceneManager → first scene
```
(The Box2D world is per scene: `World::physics`, created by the scene's `physics.Init` in `OnEnter`.)

## Frame order (`Application::Run`)

```
Timer::Tick (dt ≤ 0.1 s) → InputManager::Update → AsyncManager::Flush
→ 0..5 × SceneManager::FixedUpdate(1/60)   simulation → World::FixedUpdate: Interpolation snapshot,
                                           then FixedControl → FixedPhysics → FixedContacts
                                           → FixedGameplay → FixedLate
→ SceneManager::Update(dt)                 per frame → scene code (HUD, camera) + World::Update:
                                           FrameInput → FrameAnimation → FrameCamera → FrameEffects
→ Renderer2D::Begin { SceneManager::Render (lerp by Timer::GetAlpha), overlays } → End → UI pass
```
Read "pressed this frame" input in `Update`, never in `FixedUpdate` (a frame has 0, 1 or 2+ steps).
Systems live in the scene's `World` (`engine/world/`), registered once per phase in `OnEnter` with
`m_World.Add<S>(Phase::…)`; pools are `m_World.pools`. See `docs/guide/ecs.md` § World.
Anything the simulation moves draws interpolated: `Interpolation` component (added to every Box2D
body), `InterpolationSystem`. The demo's fixed pipeline is `AddGameplaySystems`
(`game/src/systems/GameplaySystems.hpp`): FixedControl Awareness → FSM → Control, FixedPhysics
PhysicsStep, FixedContacts Hitbox, FixedGameplay Combat → Timer, FixedLate Projectile.

## Coordinate spaces — the usual source of bugs

```
world  → entity positions; convert with Camera2D::ScreenToWorld / WorldToScreen
game   → fixed 1280×720 virtual resolution; ALL UI layout and hit-testing
screen → real device pixels; what raylib's mouse/touch APIs return

screen = game * Renderer2D::GetScale() + Renderer2D::GetViewportOffset()
                       → Renderer2D::ScreenToGame / GameToScreen do this; don't hand-roll it
```
`UIContext::mouseGame` and `UIContext::touchPoints` are already in game space. Anything handed to raylib
directly (e.g. `BeginScissorMode`) needs screen space.

---

## Patterns

**Asset:** ID → `ResourceManager::Load*` → `AssetTracker::Resolve` (REAL → PLACEHOLDER → MISSING) →
`FileSystem::ResolvePath` → loader → cached by ID. Textures come back as a `TextureHandle`
(index + generation): `Unload`/`UnloadUnused`/`Clear` make old handles stale, and a stale or null
handle draws the magenta fallback, never a reused GPU texture. Missing assets are baked at
`SplashScene` by game-supplied bakers (`game/src/dev/`).

**Config:** `ServiceLocator::Get<DataManager>()->gameConfig.GetFloat("player.speed", 250.f)`.

**Physics:** every moving thing is a Box2D body (`RigidBody2D` + `Collider2D`, layers by name from
`game_config.json`); the body owns the position — move it with `Physics::SetVelocity / DriveVelocity /
ApplyImpulse / Teleport`, never by writing `Transform2D`. Input and AI write `CharacterControl`
(`game/src/movement/`). Guide: `docs/guide/physics.md`.

**Combat / death:** game rules in `game/src/combat/` (`docs/guide/combat.md`): an active `Hitbox`
touching a `Hurtbox` → `HitboxSystem` queues a hit → `CombatSystem` applies damage, knock-back impulse,
i-frames, stun, hit-stop; at `hp <= 0` it calls `Health::onDied` (null = destroy). Pooled entities
release themselves (`ReleaseBullet`).

**Scenes:** `Switch` replaces, `Push` overlays (`OnPause` below), `Pop` resumes; the transition state
machine applies the change at the animation midpoint.

**Async:** read bytes on a worker thread, upload on the main thread via `MainThreadDispatcher`. Never
call raylib GPU or audio functions off the main thread.

---

## Known deviations — don't cite a rule the surrounding code breaks

- raylib types still leak through some engine public headers (`LoadFont`/`LoadSound`/`LoadMusic`
  return raylib types, `Camera2D::GetRaylibCamera()`). Textures are fixed: `LoadTexture` returns a
  `TextureHandle`, `Sprite`/`TerrainInfo`/`TileLayer` hold one; only the renderer layer
  (`Renderer2D`, `ResourceManager::ResolveTexture`) sees `Texture2D`.
- `GameplayScene::Render` calls `BeginMode2D`/`EndMode2D` directly instead of `Renderer2D::BeginCamera`.
- Input action names are magic strings, and `GetAction()` can return `nullptr` unchecked.

Full list with locations: `docs/handoff/02-rules.md` § Known deviations.

---

## Common mistakes

| Mistake | Fix |
|---|---|
| Implementing something that already exists | grep `engine/` first; check `docs/handoff/03-engine-reference.md` |
| Adding a `.cpp` in a new directory | add the `Glob` line to `SConstruct` (and `CMakeLists.txt`) |
| Reading a file with `ifstream` | use `FileSystem::ReadFile` — it must work inside an APK |
| Loading an asset twice by path | load by ID; `ResourceManager` caches |
| GPU/audio call from an async callback | queue it through `MainThreadDispatcher` |
| Writing docs about code that doesn't exist yet | that belongs in `docs/design/`, with a status line |
| An animation screen in the UI Lab (or a UI screen in the Anim Lab) | UI/touch and animation are tested apart: `apps/uilab` vs `apps/animlab`; only `apps/labkit` is shared, `engine/ui` and `engine/anim` never include each other |
