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

`game/config/game_config.json`:
```json
"player":  { "speed": 250, "runSpeed": 450, "health": 100, "damage": 30,
             "shotgun": { "pellets": 3, "spread": 1 } },
"enemies": { "slime": { "walkSpeed": 60, "runSpeed": 200, "health": 30,
                        "damage": 10, "detectionRadius": 400 },
             "boss":  { "speed": 120, "health": 500, "damage": 40, "detectionRadius": 350 } },
"bullet":  { "speed": 500, "lifetime": 1.5, "damage": 10 },
"world":   { "gravity": 980, "tileSize": 32, "cameraLerpSpeed": 5 },
"gameplay":{ "maxEnemies": 50, "enemySpawnInterval": 1.0, "bulletPoolSize": 60 }
```
`settings.json` currently runs **fullscreen, resizable, vsync, 1280×720 game resolution, 60 FPS**, with
`debug.drawCollisions: false`. `keybinds.json` defines ten actions — `move_up/down/left/right, jump,
attack, interact, pause, debug, run` — each with keyboard + gamepad + touch bindings; the four movement
actions map to `joystick_x/y_positive/negative` so the virtual joystick drives them on Android.

---

## Entity factories (`game/src/entities/*.hpp`, header-only)

These are plain `inline` functions, not a class hierarchy: `CreateX(Registry&, ResourceManager*, ...)`
emplaces components and returns the entity. Game-specific components are declared **inline in the factory
header** — they never go into `engine/`.

### Player — input, aim, shotgun
```cpp
struct PlayerController { float speed, runSpeed; };
struct AimPosition      { Vec2 world; };   // scene writes it each frame, script reads it

Entity CreatePlayer(Registry& reg, ResourceManager* rm) {
    // ... values from GameConfigDB ...
    reg.Emplace<Transform2D>(e, Vec2{0,0});
    reg.Emplace<Velocity2D>(e);
    reg.Emplace<PlayerController>(e, PlayerController{speed, runSpeed});
    reg.Emplace<IsPlayer>(e);  reg.Emplace<IsTrigger>(e);
    reg.Emplace<DealsDamage>(e, DealsDamage{damage});
    reg.Emplace<AimPosition>(e);
    reg.Emplace<SpawnQueue>(e).typeId = SpawnTypes::BULLET;
    Health& hp = reg.Emplace<Health>(e, Health{health, health, {}});
    hp.onDied = [health](entt::entity ent, Registry& r) {
        LOG_INFO("Player died! Game over.");
        r.Get<Health>(ent).current = health;      // demo stub — replace with a scene transition
    };
    reg.Emplace<Sprite>(e, rm->LoadTexture(Assets::TEX_PLAYER)).origin = {32,32};
    reg.Emplace<Collider2D>(e, Collider2D{ .shape = ColliderShape::Circle, .size = {24,24} });
    reg.Emplace<SolidObject>(e);
    reg.Emplace<Script>(e, Script{[](entt::registry& r, Entity self, float dt) { /* below */ }});
}
```
The script does two things. Movement — read named actions, build a direction, lerp velocity toward it
(different acceleration factors for moving vs. stopping):
```cpp
if (input->GetAction("move_up")->IsDown()) moveDir.y -= 1.f;    // ... down/left/right
float currentSpeed = input->GetAction("run")->IsDown() ? ctrl.runSpeed : ctrl.speed;
Vec2  targetVel = moveDir.Normalize() * currentSpeed;
float factor    = (moveDir.Length() > 0) ? currentSpeed * 0.04f : currentSpeed * 0.09f;
vel.linear = Math2D::LerpV(vel.linear, targetVel, factor * dt);
```
And firing — **the canonical `SpawnQueue` usage**: push N entries with an angular spread, and let
`SpawnSystem` do the spawning next tick:
```cpp
if (input->GetMouse().IsButtonPressed(MOUSE_BUTTON_LEFT) || input->GetAction("jump")->IsPressed()) {
    int   pellets = dm2->gameConfig.GetInt  ("player.shotgun.pellets", 5);
    float spread  = dm2->gameConfig.GetFloat("player.shotgun.spread",  0.3f);
    Vec2  dir     = (aim.world - trans.position).Normalize();
    auto& q       = r.get<SpawnQueue>(self);
    for (int i = 0; i < pellets; ++i) {
        float angle = (pellets > 1) ? -spread*0.5f + spread * (i / float(pellets-1)) : 0.f;
        Vec2  sd    = Math2D::Rotate(dir, angle);
        q.Push(trans.position + sd * 36.f, sd);          // muzzle offset 36 px
    }
}
```

### Enemy — FSM AI over a sensor
```cpp
struct EnemyAI { float walkSpeed, runSpeed; };

Sensor& sensor = reg.Emplace<Sensor>(e);
sensor.shape = ColliderShape::Circle;  sensor.size = {detectionRange, detectionRange};

auto& fsm = reg.Emplace<FiniteStateMachine>(e);
fsm.AddState({0, "Wander", nullptr, [](entt::registry& r, Entity self, float dt) {
    AIBehaviors::Wander(r, self, dt, r.get<EnemyAI>(self).walkSpeed);
    AIBehaviors::Separate<IsEnemy, IsWall>(r, self, 50.f);
}, nullptr});
fsm.AddState({1, "Chase", nullptr, [](entt::registry& r, Entity self, float dt) {
    AIBehaviors::SeekFirst<IsPlayer>(r, self, dt, r.get<EnemyAI>(self).runSpeed, 5.f);
    AIBehaviors::Separate<IsEnemy, IsWall>(r, self, 50.f);
}, nullptr});
fsm.AddTransition({0, 1, [](auto& r, Entity self, float dt){ return  AIBehaviors::TagInSensor<IsPlayer>(r, self, dt); }});
fsm.AddTransition({1, 0, [](auto& r, Entity self, float dt){ return !AIBehaviors::TagInSensor<IsPlayer>(r, self, dt); }});
```
The sensor sees every `SolidObject` in range; the AI filters by tag. `game/src/ai/AIBehaviors.hpp`
provides the leaves — `SeekFirst<Tag>`, `Wander`, `Separate<TagA, TagB>`, `TagInSensor<Tag>`,
`FindInSensor<Tag>`, `WithinTargetRange` — and the same leaves are reusable by `GOAPSystem` and
`UtilityAISystem`. **AI logic belongs in a leaf function, never in a component.**

### Bullet — pooling done right
```cpp
class Bullet : public Poolable { public: entt::entity entity = entt::null; ... };
struct PooledBullet { ObjectPool<Bullet>* pool; Bullet* object; };   // self-contained cleanup

Bullet* obj = pm.Get<Bullet>("bullets")->Acquire();
obj->entity = reg.CreateEntity();
reg.Emplace<PooledBullet>(obj->entity, PooledBullet{pool, obj});

auto cleanup = [](entt::registry& r, entt::entity e) {
    if (!r.valid(e)) return;                       // double-fire guard
    auto& pb = r.get<PooledBullet>(e);
    pb.pool->Release(pb.object);
    r.destroy(e);
};
reg.Emplace<TimerComponent>(obj->entity, TimerComponent{ .timeLeft = lifetime, .onTimeout = cleanup });
Health& hp = reg.Emplace<Health>(obj->entity, Health{1, 1, {}});
hp.onDied  = [cleanup](entt::entity e, Registry& r) { cleanup(r.Raw(), e); };
```
Two independent paths end a bullet — the lifetime timer and taking damage — and both funnel through one
`cleanup` lambda that releases to the pool and destroys the entity. The pool lives on the **scene's
World** (`m_World.pools`), never on a component.

### Wall
`CreateWall` (64×64 box collider, `SolidObject`, `IsWall`) plus `CreateWallRow` / `CreateWallColumn`
helpers that lay out `count` tiles 64 px apart.

---

## `GameplayScene` — how a scene is assembled

Members (header): presentation only — `RenderSystem2D`, `RenderQueue`, `Camera2D`, `TileMap` +
`TilemapRenderSystem`, the HUD canvas and the player entity. The simulation (registry, bullet pool,
systems) is `Scene::m_World`; `m_Registry` is a reference to `m_World.registry`.

### `OnEnter`
```cpp
m_Player = CreatePlayer(m_Registry, rm);
m_World.pools.Register<Bullet>("bullets", poolSize);

m_World.Add<ScriptSystem>(Phase::FrameInput);                 // player input → velocity, SpawnQueue
m_World.Add<SpawnSystem> (Phase::FrameInput).Register(SpawnTypes::BULLET,
    [this, rm](Registry& reg, entt::entity, Vec2 origin, Vec2 dir) {
        CreateBullet(reg, rm, m_World.pools, origin, dir);    // captures the scene for its pool
    });
m_World.Add<EnemySpawnerSystem>(Phase::FixedControl, rm, spawnInterval, maxEnemies, spawnRadius);
m_World.Add<SensorSystem>         (Phase::FixedControl);     // fill Sensor::hits BEFORE the AI reads them
m_World.Add<FSMSystem>            (Phase::FixedControl);     // AI decides velocity
m_World.Add<MovementSystem2D>     (Phase::FixedPhysics);     // integrate
m_World.Add<SolidCollisionSystem> (Phase::FixedPhysics);     // push out of overlaps
m_World.Add<CollisionSystem2D>    (Phase::FixedContacts);    // fill Contacts
m_World.Add<DamageOnContactSystem>(Phase::FixedGameplay);    // apply damage / run onDied
m_World.Add<TimerSystem>          (Phase::FixedGameplay);    // bullet lifetimes
SetupTilemap();
SpawnWalls();
m_Camera.Init(playerPos, {gameW*0.5f, gameH*0.5f}, 1.f);
```
`OnExit` calls `m_World.Clear()` (systems → entities → pools) and empties the HUD.

### Fixed step and frame — the order is load-bearing
`FixedUpdate` is `Scene`'s default: `World::FixedUpdate` = Interpolation snapshot, then the fixed phases
above. `Update` runs the HUD (the joystick writes the move axis), camera follow of the **interpolated**
player, aim (pointer screen → game → world), `m_Camera.Update`, then `m_World.Update(dt)` (FrameInput:
Script, then Spawn).

### `Render` — the Z-order sandwich
```cpp
m_RenderQueue.Begin(m_Camera.GetWorldRect(gameW, gameH));                // cull rect
m_RenderSystem.Submit(m_Registry, m_RenderQueue, m_World.Alpha());        // interpolated sprites
BeginMode2D(m_Camera.GetRaylibCamera());                                  // ← should be renderer->BeginCamera
    m_TilemapRenderSystem.RenderLayers(m_TileMap, m_Camera, *renderer, gameW, gameH,  0, 49);
    m_RenderQueue.Flush(*renderer);                                       // layer → y → texture → id
#ifdef ENGINE_DEBUG
    if (dm->settings.debug.drawCollisions) DebugDraw2D::DrawColliders(*renderer, m_Registry);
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
`SpawnWalls()` places 50 wall tiles from a **fixed seed (1337)**, snapped to the 32 px grid, keeping a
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

**A new system** → `engine/ecs/systems/FooSystem.hpp`, one `Update(Registry&, float dt)`, no member data
beyond config refs; add the member to the scene and a call in `Update()` at the right point in the order.

**A new scene** → entry in `scenes.json`, `game/src/scenes/YourScene.{hpp,cpp}` deriving from `Scene`,
add the `.cpp` to `SConstruct`'s game glob if it lands in a new directory, switch to it with
`SceneManager::Switch(std::make_unique<YourScene>(), std::make_unique<FadeTransition>())`.
