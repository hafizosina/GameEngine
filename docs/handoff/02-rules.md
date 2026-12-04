# 02 — Rules, patterns, and where the code already breaks them

Two rule sets govern this codebase: the coding rules in the root `CLAUDE.md` and the twelve architectural
rules in `docs/rules.md`. They are treated as hard constraints — check every proposed change
against them. The last section of this file lists the places the codebase **currently violates** them, so
you don't cite a rule that the surrounding code visibly ignores, and so the debt is visible.

---

## The coding rules

### 1. No magic strings, no file paths in game code
```cpp
// WRONG
ResourceManager::Load("assets/textures/player/idle.png");
ResourceManager::Load("tex.player.idle");

// RIGHT
ServiceLocator::Get<ResourceManager>()->LoadTexture(Assets::TEX_PLAYER_IDLE);
```
IDs are `constexpr const char*` constants in `game/src/assets/AssetIDs.hpp` (game layer — edit freely).
The string literal appears exactly twice in the project: in that header and in `game/config/assets.json`.

### 2. No singletons — use `ServiceLocator`
```cpp
// WRONG
ResourceManager::GetInstance().Load(...);

// RIGHT
auto* rm = ServiceLocator::Get<ResourceManager>();
```

### 3. No direct vendor calls outside the wrapper layer
| Instead of | Use |
|---|---|
| `nlohmann::json` | `Serializer::LoadFile`, `Serializer::GetFloat/GetInt/GetString`, or a `*DB` |
| `spdlog::info` | `LOG_INFO` / `LOG_WARN` / `LOG_ERROR` / `LOG_DEBUG` (`LOG_DEBUG` is stripped in release) |
| `DrawTexture`, `PlaySound` | `Renderer2D::DrawSprite`, `AudioManager`/`SoundPlayer` |
| `Vector2`, `Color` in engine headers | `Zhenzhu::Vec2`, `Zhenzhu::Rect`, `Zhenzhu::Color4`; convert at the renderer boundary |
| `std::cout`, `printf` | `LOG_INFO` |

### 4. Components are pure data
```cpp
// WRONG — logic in a component
struct Health { int current, max; void TakeDamage(int d) { current -= d; } };

// RIGHT — data only; logic lives in a system
struct Health { int current; int max; std::function<void(entt::entity, Registry&)> onDied; };
```
Small inline helpers that only touch the struct's own fields are tolerated (`SpawnQueue::Push`,
`Contacts::Add`, `Sensor::Contains`) — they are storage manipulation, not game logic. Tag components are
empty structs.

### 5. Data-driven — no magic numbers
Speeds, sizes, health, volumes, spawn intervals, pool sizes, window size: all live in
`game/config/*.json` and are read through the DBs. In-code literals are allowed only as the *fallback*
argument of a `Get*` call:
```cpp
float speed = dm->gameConfig.GetFloat("player.speed", 250.f);
```

### 6. `EventBus` is for low-frequency events only
It stores `std::any` and heap-allocates per publish. Fine for UI clicks, scene changes, achievement
unlocks. **Never** for collisions, per-frame ECS work, or anything in the render loop. High-frequency
signalling is done with polled components instead — `Contacts` (who am I touching this frame) and
`Sensor` (what is in my detection radius), both fixed-size arrays with zero allocation.

### 7. Smart pointers and pools — no raw `new`/`delete`
`unique_ptr` for exclusive ownership (scenes, transitions, UI nodes use `shared_ptr`/`weak_ptr` for the
tree). Anything with churn — bullets, particles — goes through `ObjectPool<T>` / `PoolManager`.

### 8. Strict engine/game separation
`engine/` is generic and reusable; `game/src/` is specific. No game types (Player, Enemy, Bullet) in the
engine. Adding a game feature must not require editing the engine — if it does, that is a design bug to
be fixed in the engine, not worked around. (`AssetIDs.hpp`, `TextureBaker`, `SoundComposer` and
`AIBehaviors.hpp` were all moved into the game layer for exactly this reason.)

### 9. Header-only where possible
Write a `.cpp` only when the file has significant implementation, includes raylib, or manages static
state. Pure data structs, small utilities, templated systems stay `.hpp`.

### 10. Namespace everything, and no exceptions in the game loop
Everything is in `namespace Zhenzhu`. Exceptions are allowed during startup/init only.

---

## The patterns you will keep re-using

### Asset loading
```
Assets::TEX_PLAYER (ID constant)
  → ResourceManager::LoadTexture(id)
      → AssetTracker::Resolve(id)          looks up AssetDB entry
          → real file exists?        → REAL path
          → placeholder file exists? → PLACEHOLDER path
          → neither                  → MISSING (baked at splash)
      → FileSystem::ResolvePath(path)      APK-aware on Android
      → TextureLoader::Load(path)
      → cached in ResourceManager by ID    (second call = no disk read)
```
Placeholders are generated at first launch: `SplashScene` registers `TextureBaker::Bake` and
`SoundComposer::Bake` as baker callbacks and calls `AssetTracker::BakeMissing()`. Status is re-scanned
every startup, so dropping a real file into `game/assets/textures/` auto-promotes it to REAL with no code
change.

### Reading config
```cpp
auto* dm  = ServiceLocator::Get<DataManager>();
float spd = dm->gameConfig.GetFloat("player.speed", 250.f);
int   hp  = dm->gameConfig.GetInt("enemies.slime.health", 30);
bool  dbg = dm->settings.debug.drawCollisions;      // typed struct fields for settings
```
`GameConfigDB` uses dotted paths into `game_config.json`. `SettingsDB`, `ThemeDB` expose typed fields.
**F5 hot-reloads** settings/keybinds/ui_theme/game_config at runtime in debug builds.

### Events (low frequency only)
```cpp
EventBus::Publish(HealthChangedEvent{ entity, 80 });
EventBus::Subscribe<HealthChangedEvent>([](const HealthChangedEvent& e) { /* update HUD */ });
```

### Async loading
```
ResourceManager::LoadTextureAsync(id, onDone)
  → AsyncManager::Submit(job)        returns immediately
      → worker thread reads bytes from disk
      → MainThreadDispatcher::Queue(cb)
          → AsyncManager::Flush() on the main thread uploads to the GPU
              → onDone(texture)
```
**Never call raylib GPU or audio functions from a worker thread.** Read bytes off-thread, upload on the
main thread.

### Spawning entities from entities — `SpawnQueue` + `SpawnSystem`
The single generalised mechanism (it replaced a per-use-case `ShootIntent`). See `04-game-layer.md` for
the worked shotgun example and `06-backlog.md` for why it is shaped this way.

### Death — `Health::onDied`
`DamageOnContactSystem` applies `DealsDamage` to `Health` through `Contacts`. When `current <= 0` it
copies the `onDied` callback (safe even if the entity is destroyed inside the call) and invokes it; a
null `onDied` means "just destroy me". Pooled entities release themselves back to their pool inside
`onDied`. There is deliberately no `DestroyOnDeath` tag.

### Scenes
`Switch` replaces the top scene, `Push` overlays (the one below gets `OnPause`), `Pop` resumes it. Always
animate out first, and perform the switch inside the exit animation's completion callback —
`SceneManager` does this for you via its transition state machine.

---

## Known deviations — the codebase vs. the rules

These are real, verified in the current tree. They are not "someone was sloppy once"; several are load-
bearing. Fix them deliberately or not at all, but know they are there.

| # | Deviation | Where | Why it matters |
|---|---|---|---|
| 1 | **raylib types in engine public headers.** `ResourceManager::LoadTexture` returns raylib `Texture2D`; `LoadFont/LoadSound/LoadMusic` likewise. `Sprite` stores a `Texture2D`; `TerrainInfo` stores one; `Camera2D` exposes `GetRaylibCamera()`; `Renderer2D` takes `Texture2D`, `Font`, `NPatchInfo`. | `engine/resources/`, `engine/ecs/components/Sprite.hpp`, `engine/tilemap/TileTypes.hpp`, `engine/renderer/` | Rule 3 says the wrapper must not leak vendor types. This one is pervasive enough that undoing it means introducing an engine-side handle type (`TextureHandle`) and touching every widget, component and system that draws. Treat it as the engine's de-facto boundary: raylib types are the *currency of the renderer layer*, and everything above the renderer is expected to pass them through opaquely. |
| 2 | **raylib called directly from game code.** `GameplayScene::Render()` calls `BeginMode2D(m_Camera.GetRaylibCamera())` / `EndMode2D()` and uses raylib's `PI`; `PlayerEntity`'s script reads `MOUSE_BUTTON_LEFT`. | `game/src/scenes/GameplayScene.cpp`, `game/src/entities/PlayerEntity.hpp` | `Renderer2D` has `BeginCamera(const ::Camera2D&)` / `EndCamera()` which the scene should use instead; the mouse button enum wants an engine-side alias. Small, safe cleanups. |
| 3 | **`SoundPlayer::Play` takes a raylib `Sound&`, not an asset ID.** `CLAUDE.md`'s example `SoundPlayer::Play(Assets::SFX_JUMP)` does not exist. Real usage is `audio->PlaySound(rm->LoadSound(Assets::SFX_UI_HOVER))`. | `engine/audio/SoundPlayer.hpp` | Documented API ≠ real API. Either add the ID overload to `AudioManager` or fix the doc. |
| 4 | **Input action names are magic strings.** `input->GetAction("move_up")->IsDown()` — there is no `ActionIDs.hpp` equivalent to `AssetIDs.hpp`, and `GetAction` returns a raw `const InputAction*` that game code dereferences without a null check. | `game/src/entities/PlayerEntity.hpp` | A missing/renamed keybind is a silent null dereference at runtime. Adding a game-layer `Actions::MOVE_UP` header plus a null-safe accessor is ~20 minutes and removes a whole class of crash. |
| 5 | **`engine/utils/Events.hpp` still forces an engine edit to add a game event type.** | `engine/utils/Events.hpp` | Directly contradicts rule 8, and is called out in rule 11 of `docs/rules.md`. The other three offenders named in that note have already been moved to the game layer; this is the last one. |
| 6 | **Dead stub headers.** `engine/ecs/systems/PhysicsSystem2D.hpp` (6 lines, body is `// Stub`) shadows the real `engine/physics/PhysicsSystem2D.hpp`; `engine/physics/Collider2D.hpp` (6 lines) shadows the real component `engine/ecs/components/Collider2D.hpp`. | as listed | Include the wrong one and you get a silently empty class. Delete both. |
| 7 | **Box2D is largely bypassed.** `PhysicsWorld2D` / `PhysicsSystem2D` exist and are stepped in the main loop, but the demo game's entities resolve movement through `SolidCollisionSystem` (penetration push-out) and `CollisionSystem2D` (polled `Contacts`) instead. | `engine/physics/` vs `engine/ecs/systems/` | Not a bug — a deliberate choice for lightweight top-down movement. But the Box2D path is effectively untested by the demo, so don't assume it works. |
