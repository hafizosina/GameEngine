# 04 — The game layer

Everything under `game/` is the game; the engine knows nothing about players, slimes or bullets. This file
is the worked example of how a game is built on this engine — read it before writing any new gameplay
code, because the patterns here are the intended ones.

The demo is a **top-down arena shooter**: a shotgun-wielding player, slime enemies that wander and chase,
pooled bullets, scattered walls, and a 100×100 autotiled ground map.

---

## Entry point

```cpp
// game/src/main.cpp
int main() {
    Zhenzhu::Application app;
    app.Init("game");                              // boots everything, gameRoot = "game"
    Zhenzhu::ServiceLocator::Get<Zhenzhu::SceneManager>()
        ->Switch(std::make_unique<Zhenzhu::SplashScene>());
    app.Run();
    app.Shutdown();
}
```

## Scene flow

```
SplashScene ──FadeTransition──► MainMenuScene ──► GameplayScene
```

**`SplashScene`** exists to bake placeholder assets. It registers the game's generators and lets the
engine drive them:
```cpp
auto* tracker = ServiceLocator::Get<AssetTracker>();
tracker->RegisterTextureBaker(TextureBaker::Bake);     // game/src/dev/
tracker->RegisterSoundBaker  (SoundComposer::Bake);
tracker->BakeMissing(resetTextureBaker);               // bool member: force re-bake everything
```
The engine owns the *when*; the game owns the *what*. `TextureBaker` also generates the dual-grid
autotile sheets (`BakeAutotileSheet`) using value noise with jagged transition edges.

**`MainMenuScene`** builds a `UICanvas` tree and switches to gameplay inside the exit animation's
completion callback.

---

## ID constants — the game's vocabulary

```cpp
// game/src/assets/AssetIDs.hpp        (16 matching entries in game/config/assets.json)
namespace Zhenzhu::Assets {
    constexpr const char* TEX_UI_BUTTON_NORMAL = "tex.ui.button.normal";
    constexpr const char* TEX_PLAYER           = "tex.player";
    constexpr const char* TEX_ENEMY            = "tex.enemy";
    constexpr const char* TEX_BULLET           = "tex.bullet";
    constexpr const char* TEX_WALL             = "tex.wall";
    constexpr const char* TEX_TILE_DIRT        = "tex.tile.dirt";    // + GRASS SAND WATER STONE
    constexpr const char* SFX_UI_HOVER         = "sfx.ui.hover";
    constexpr const char* TEX_MISSING          = "tex.missing";
    constexpr const char* FONT_MAIN            = "font.main";
}

// game/src/assets/SpawnTypes.hpp
namespace Zhenzhu::SpawnTypes { constexpr int BULLET = 1; }

// game/src/assets/TerrainIDs.hpp
namespace Zhenzhu::Terrains {
    constexpr TerrainType DIRT = 1, GRASS = 2, WATER = 3, SAND = 4, STONE = 5;
}
```

## Config the game actually reads

`game/config/game_config.json` (abridged):
```json
"player":  { "speed": 250, "runSpeed": 450, "accelFactor": 0.04, "decelFactor": 0.09,
             "radius": 24, "mass": 1.0, "linearDamping": 8, "health": 100,
             "shotgun": { "pellets": 3, "spread": 1 } },
"enemies": { "slime": { "walkSpeed": 60, "runSpeed": 200, "health": 30, "detectionRadius": 400,
                        "radius": 20, "mass": 0.8, "linearDamping": 6, "accel": 0, "decel": 0 },
             "boss":  { ... unused ... } },
"bullet":  { "speed": 500, "lifetime": 1.5, "radius": 8, "mass": 0.01 },
"gameplay":{ "maxEnemies": 50, "enemySpawnInterval": 1.0, "enemySpawnRadius": 1000, "bulletPoolSize": 60 },
"combat":  { "pellet":       { "damage": 10, "knockback": 220, "hitStop": 0.04, "stun": 0.25 },
             "slimeContact": { "damage": 10, "knockback": 450, "hitStop": 0.06, "stun": 0.2 },
             "melee":        { "damage": 20, "knockback": 400, "hitStop": 0.08, "stun": 0.35,
                               "reach": 72, "arcDegrees": 120, "activeTime": 0.12, "cooldown": 0.35 },
             "player": { "invulnerability": 0.6 }, "slime": { "invulnerability": 0.0 } },
"physics": { "pixelsPerMetre": 64, "subSteps": 4, "layers": [...], "collides": {...} }
```
`settings.json` currently runs **fullscreen, resizable, vsync, 1280×720 game resolution, 60 FPS**, with
`debug.drawCollisions: false`. `keybinds.json` defines ten actions — `move_up/down/left/right, jump,
attack, interact, pause, debug, run` — each with keyboard + gamepad + touch bindings; the four movement
actions map to `joystick_x/y_positive/negative` so the virtual joystick drives them on Android.

---

## Entity factories (`game/src/entities/*.hpp`, header-only)

Plain `inline` functions, not a class hierarchy, each in two halves:
- `Spawn*Body(World&, const GameConfigDB&, …)` — the **simulated** part: Box2D body, collision layer,
  movement intent, AI, combat components. No textures, no input, so `tests/DemoFixture.hpp` builds the
  same entities headless.
- `Create*(World&, ResourceManager*, …)` — calls the above with the live config and adds the sprite
  (and, for the player, input).

Game-specific components are declared in the game (factory headers, `game/src/combat/`,
`game/src/movement/`, `game/src/ai/`) — never in `engine/`. Layer names are resolved once at spawn
through `world.physics.Layers()`, so the physics world is initialised before anything spawns.

### Player — dynamic body, input → intent, melee, shotgun
```cpp
struct PlayerController { float speed, runSpeed, accelFactor, decelFactor; };
struct AimPosition      { Vec2 world; };   // scene writes it each frame, script reads it

Entity SpawnPlayerBody(World& world, const GameConfigDB& cfg, Vec2 pos);
//   Transform2D, PlayerController, CharacterControl, IsPlayer, Health (onDied resets it — demo stub),
//   Hurtbox (combat.player), melee Hitbox (combat.melee, targets "enemy") + MeleeArc,
//   Collider2D circle r 24 on "player", RigidBody2D dynamic / fixed rotation / mass / linearDamping
Entity CreatePlayer(World& world, ResourceManager* rm);   // + AimPosition, SpawnQueue, Sprite, Script
```
The script only writes intent — `ControlSystem` moves the body:
```cpp
float currentSpeed = input->GetAction("run")->IsDown() ? pc.runSpeed : pc.speed;
ctrl.desiredDir = moveDir.Normalize();
ctrl.maxSpeed   = currentSpeed;
ctrl.accel      = currentSpeed * pc.accelFactor;   // the pre-Box2D lerp feel, per second
ctrl.decel      = currentSpeed * pc.decelFactor;
if (input->GetAction("attack")->IsPressed()) StartSwing(hitbox, meleeArc, aimDir);   // J / pad X
```
And firing — **the canonical `SpawnQueue` usage**: push N entries with an angular spread, and let
`SpawnSystem` do the spawning:
```cpp
if (input->Pointers().FreePressed() || input->GetAction("jump")->IsPressed()) {
    for (int i = 0; i < pellets; ++i) {
        float angle = (pellets > 1) ? -spread*0.5f + spread * (i / float(pellets-1)) : 0.f;
        Vec2  sd    = Math2D::Rotate(dir, angle);
        q.Push(trans.position + sd * 36.f, sd);          // muzzle offset 36 px
    }
}
```

### Slime — FSM AI over a physics query
```cpp
struct EnemyAI { float walkSpeed, runSpeed; };

Awareness& aware = reg.Emplace<Awareness>(e);     // game/src/ai/Awareness.hpp
aware.radius = detectionRange;
aware.filter = layers.Only({"player"});           // AwarenessSystem: OverlapCircle each fixed step

fsm.AddState({0, "Wander", nullptr, [](entt::registry& r, Entity self, float dt) {
    AIBehaviors::Wander(r, self, dt, r.get<EnemyAI>(self).walkSpeed);
}, nullptr});
fsm.AddState({1, "Chase", nullptr, [](entt::registry& r, Entity self, float dt) {
    AIBehaviors::SeekFirst<IsPlayer>(r, self, dt, r.get<EnemyAI>(self).runSpeed, 5.f);
}, nullptr});
fsm.AddTransition({0, 1, [](auto& r, Entity self, float dt){ return  AIBehaviors::TagSeen<IsPlayer>(r, self, dt); }});
fsm.AddTransition({1, 0, [](auto& r, Entity self, float dt){ return !AIBehaviors::TagSeen<IsPlayer>(r, self, dt); }});
```
Steering leaves (`SeekFirst<Tag>`, `Wander`, `TagSeen<Tag>`) write `CharacterControl` and read
`Awareness`. The old separation steering is gone: slimes are dynamic circles on layer `enemy`, and Box2D
keeps them apart and out of walls. Each slime also has a `Hurtbox` and an always-on contact `Hitbox`
against the player (`combat.slimeContact`). **AI logic belongs in a leaf function, never in a component.**

### Pellet — pooling, a fast body, a hitbox
```cpp
class Bullet : public Poolable { public: entt::entity entity = entt::null; ... };
struct PooledBullet { ObjectPool<Bullet>* pool; Bullet* object; };   // self-contained cleanup
void ReleaseBullet(entt::registry& r, entt::entity e);              // pool->Release + destroy

Bullet* SpawnPellet(World&, const GameConfigDB&, ObjectPool<Bullet>*, Vec2 pos, Vec2 dir);
//   solid dynamic `bullet` circle on "playerAttack" (CCD vs walls and slimes), PhysicsContacts,
//   Hitbox (combat.pellet, knockDir = dir), Projectile{&ReleaseBullet}, TimerComponent{lifetime, &ReleaseBullet}
Bullet* CreateBullet(World&, ResourceManager*, Vec2 pos, Vec2 dir);   // + Sprite
```
Two independent paths end a pellet — the lifetime timer and `ProjectileSystem` (first contact) — and both
funnel through `ReleaseBullet`. The pool lives on the **scene's World** (`m_World.pools`), never on a
component.

### Wall
`CreateWallSegment(world, rm, firstTileCentre, count, vertical)`: **one** static box body on layer
`world` for the whole straight run (no seams), plus one sprite entity per 64 px tile.
`SpawnWallBody(world, centre, size)` is the body alone.

### Combat
`game/src/combat/` — `Hurtbox`, `Hitbox`, `MeleeArc`, `HitboxSystem`, `CombatSystem`: see
`docs/guide/combat.md`.

---

## `GameplayScene` — how a scene is assembled

Members (header): presentation only — `RenderSystem2D`, `RenderQueue`, `Camera2D`, `TileMap` +
`TilemapRenderSystem`, the HUD canvas and the player entity. The simulation (registry, bullet pool,
systems) is `Scene::m_World`; `m_Registry` is a reference to `m_World.registry`.

### `OnEnter`
```cpp
m_World.physics.Init(LoadPhysicsSettings(dm->gameConfig));   // first: factories resolve layers
m_World.pools.Register<Bullet>("bullets", poolSize);
m_Player = CreatePlayer(m_World, rm);

m_World.Add<ScriptSystem>(Phase::FrameInput);                 // input → CharacterControl, swing, SpawnQueue
m_World.Add<SpawnSystem> (Phase::FrameInput).Register(SpawnTypes::BULLET,
    [this, rm](Registry&, entt::entity, Vec2 origin, Vec2 dir) {
        CreateBullet(m_World, rm, origin, dir);               // captures the scene for its World
    });
m_World.Add<EnemySpawnerSystem>(Phase::FixedControl, rm, spawnInterval, maxEnemies, spawnRadius);
AddGameplaySystems(m_World);   // game/src/systems/GameplaySystems.hpp:
//   FixedControl  AwarenessSystem → FSMSystem → ControlSystem
//   FixedPhysics  PhysicsStepSystem
//   FixedContacts HitboxSystem
//   FixedGameplay CombatSystem → TimerSystem
//   FixedLate     ProjectileSystem
SetupTilemap();
SpawnWalls();
m_Camera.Init(playerPos, {gameW*0.5f, gameH*0.5f}, 1.f);
```
`OnExit` calls `m_World.Clear()` (systems → entities → pools) and empties the HUD.

### Fixed step and frame — the order is load-bearing
`FixedUpdate` is `Scene`'s default: `World::FixedUpdate` = Interpolation snapshot, then the fixed phases
above. `Update` runs the HUD (the joystick writes the move axis), camera follow of the **interpolated**
player, aim (pointer screen → game → world), then `m_World.Update(dt)` (FrameInput: Script, then Spawn;
FrameEffects: EffectsSystem), then `m_Camera.SetShakeOffset` from the camera rig's `CameraShake`.

### `Render` — the Z-order sandwich
```cpp
m_RenderQueue.Begin(m_Camera.GetWorldRect(gameW, gameH));                // cull rect
m_RenderSystem.Submit(m_Registry, m_RenderQueue, m_World.Alpha());        // interpolated sprites
BeginMode2D(m_Camera.GetRaylibCamera());                                  // ← should be renderer->BeginCamera
    m_TilemapRenderSystem.RenderLayers(m_TileMap, m_Camera, *renderer, gameW, gameH,  0, 49);
    m_RenderQueue.Flush(*renderer);                                       // layer → y → texture → id
#ifdef ENGINE_DEBUG
    if (dm->settings.debug.drawCollisions) { DebugDraw2D::DrawColliders(*renderer, m_Registry);
                                             DebugDraw2D::DrawPhysics(*renderer, m_World.physics); }
#endif
    m_TilemapRenderSystem.RenderLayers(m_TileMap, m_Camera, *renderer, gameW, gameH, 50, 99);
EndMode2D();
renderer->DrawTextSimple("HEALTH: " + std::to_string(hp), {20,20}, 20, {255,255,255,255});   // HUD
```

### World generation (placeholder-quality, deliberately)
`SetupTilemap()` registers three terrains (Dirt priority 0 passable, Grass 1 passable, Water 2 **not**
passable), creates one autotiled ground layer at `zOrder 0`, fills −50..50 with Dirt, paints a Grass
square and two Water ponds with nested loops, then bakes:
```cpp
DualGridAutotiler::Bake(ground, m_TileMap.terrainRegistry, {-50, -50, 100, 100});
```
The ground layer is `walkable`, so water doesn't block and the tilemap builds no physics bodies.
`SpawnWalls()` places 50 wall tiles (as straight segments, one static body each) from a **fixed seed (1337)**, snapped to the 32 px grid, keeping a
200 px clear radius around the player spawn. `EnemySpawnerSystem` (`game/src/systems/`) spawns on a circle of radius
`gameplay.enemySpawnRadius` (1000) around the origin. This is all the "world generation" that exists — replacing it is Phase 8D.

---

## Adding things — the checklists

**A new asset**
1. add an entry to `game/config/assets.json` (`id`, `type`, `real`, `placeholder`, paths relative to `game/`)
2. add the constant to `game/src/assets/AssetIDs.hpp`
3. optionally teach `TextureBaker`/`SoundComposer` how to generate its placeholder
4. use it: `rm->LoadTexture(Assets::YOUR_ID)`
5. drop the real file in `game/assets/...` when it exists — status auto-promotes to REAL

**A new spawn type** (no engine change needed)
1. add a constant to `SpawnTypes.hpp`
2. `m_World.Find<SpawnSystem>()->Register(SpawnTypes::X, handler)` in `OnEnter` (or chain it on the `Add`)
3. give the spawning entity a `SpawnQueue` with `typeId = SpawnTypes::X`
4. push entries from its `Script` (or any system)

**A new component** → `engine/ecs/components/Foo.hpp` if it is generic, or inline in the game factory
header if it is game-specific. Pure data.

**A new system** → `engine/ecs/systems/FooSystem.hpp` if generic, else under `game/src/`; one
`Update(World&, float)` (or `Update(Registry&, float)`), no member data beyond config refs and scratch
buffers; register it with `m_World.Add<FooSystem>(Phase::…)` (or in `AddGameplaySystems` if the headless
tests should run it too).

**A new attack** → `docs/guide/combat.md`, "Adding an attack".

**A new scene** → entry in `scenes.json`, `game/src/scenes/YourScene.{hpp,cpp}` deriving from `Scene`,
add the `.cpp` to `SConstruct`'s game glob if it lands in a new directory, switch to it with
`SceneManager::Switch(std::make_unique<YourScene>(), std::make_unique<FadeTransition>())`.
