# 03 — Engine reference

Signatures below are copied from the current headers, not from memory. Anything marked *(raylib type)* is
a leak of a vendor type into the engine API — see `02-rules.md` § Known deviations.

---

## core/

### `Application`
```cpp
void Init(const std::string& gameRoot = "");   // "game" in this project
void Run();
void Shutdown();
static void Quit();
```
Owns every subsystem by value (`Window m_Window; DataManager m_Data; ...`), boots them in the fixed order,
registers each into `ServiceLocator`, and runs the frame loop. Also owns the debug overlay toggles
(`m_ShowColliders/m_ShowAssets/m_ShowProfiler/m_ShowBones`), the `FrameProfiler`, the F1–F5 hotkeys, the Android
3-finger overlay cycle, the Android focus-change pause/resume, and the back-button intercept.

### `ServiceLocator` — the only global
```cpp
template<typename T> static void Register(T* service);
template<typename T> static T*   Get();        // logs LOG_ERROR and returns nullptr if missing
static void Clear();
```
Backed by `unordered_map<type_index, void*>`. `Get<T>()` returning `nullptr` is the standard failure mode
when something is used before its boot step.

### `Window`
```cpp
struct SafeArea { int top, bottom, left, right; };   // Android notch / nav-bar insets, pixels

void     Create(const EngineConfig& config);
void     Close();
bool     ShouldClose() const;
void     SetTitle(const std::string&);
void     SetFullscreen(bool);
void     SetOrientation(bool landscape);
SafeArea GetSafeArea() const;
int      GetWidth() const;  int GetHeight() const;  bool IsFullscreen() const;
```

### `Timer`
```cpp
void  Tick();                 // once per frame
float GetDeltaTime() const;
float GetFixedStep() const;   // 1/60 s
float GetElapsed() const;
int   GetFPS() const;
bool  ShouldFixedUpdate();    // call in a while-loop; drains an accumulator
```

### `EngineConfig`
Plain struct filled from `SettingsDB`: `windowWidth/Height, title, targetFPS, fullscreen, resizable,
vsync, masterVolume, sfxVolume, musicVolume`.

---

## platform/ — the Android abstraction

```cpp
struct Platform {                     // compile-time, no runtime branch
    static constexpr PlatformID Current;    // PlatformID::Linux | ::Android
    static constexpr bool IsAndroid, IsDesktop;
};

class FileSystem {
    static std::string ResolvePath(const std::string& relativePath);  // read path (APK or disk)
    static std::string WritablePath(const std::string& relativePath); // always writable
    static bool        Exists(const std::string& relativePath);
    static std::string ReadFile(const std::string& relativePath);     // whole file as a string
};
```

How it behaves per platform:

| Call | Linux | Android |
|---|---|---|
| `ReadFile` | `std::ifstream` | raylib `LoadFileData` (reads out of the APK) |
| `Exists` | `std::filesystem::exists` | probes the APK via `LoadFileData`, then falls back to `WritablePath` |
| `ResolvePath` | game root + path | APK path if found there, else `WritablePath` — so baked placeholders resolve to internal storage |
| `WritablePath` | same as `ResolvePath` | `GetApplicationDirectory()`-based internal storage |

`Serializer::LoadFile` goes through `FileSystem::ReadFile`, so **all six config JSONs load unchanged from
inside an APK**. `AssetTracker::Resolve` goes through `ResolvePath`, and `BakeMissing` writes through
`WritablePath`.

---

## data/ — config

`DataManager` owns six DBs as public members and is the only thing that parses JSON:

```cpp
SettingsDB settings;  KeybindDB keybinds;  ThemeDB theme;
GameConfigDB gameConfig;  AssetDB assets;  SceneDB scenes;

void Init(const std::string& gameRoot = "");   // loads <root>/config/*.json
void Reload(const std::string& filePath);      // F5 hot reload; matches by filename substring
```
A missing or empty file is a `LOG_WARN` and the DB keeps its defaults — the game still boots.

| DB | File | Access style |
|---|---|---|
| `SettingsDB` | `settings.json` | typed structs: `settings.display.width`, `settings.debug.drawCollisions` |
| `KeybindDB` | `keybinds.json` | `KeyBinding { action, keyboard, gamepad, touch }` list → consumed by `InputManager::Init` |
| `ThemeDB` | `ui_theme.json` | colors / fonts / sizes → `UITheme` |
| `GameConfigDB` | `game_config.json` | dotted paths: `GetFloat("player.speed", 250.f)`, `GetInt(...)` |
| `AssetDB` | `assets.json` | `AssetEntry` records, paths made relative to the game root |
| `SceneDB` | `scenes.json` | scene registry |

---

## assets/ + resources/ — the asset pipeline

```cpp
enum class AssetType   { TEXTURE, FONT, SOUND, MUSIC, DATA };
enum class AssetStatus { REAL, PLACEHOLDER, MISSING };
struct AssetEntry { std::string id, realPath, placeholderPath; AssetType type; AssetStatus status; };

class AssetTracker {
    using BakerFn = std::function<bool(const std::string& assetId, const std::string& outputPath)>;
    void Init(AssetDB*);
    void RescanStatus();
    std::string Resolve(const std::string& id);
    AssetStatus GetStatus(const std::string& id);
    std::vector<AssetEntry> GetAllPlaceholders() const;
    std::vector<AssetEntry> GetAllMissing() const;
    void RegisterTextureBaker(BakerFn);     // game supplies the generator
    void RegisterSoundBaker(BakerFn);
    void BakeMissing(bool forceAll = false);
    void Report() const;                    // status table to the log
};

// resources/Handle.hpp: generic {index, generation}; index 0 = null. Tag makes kinds distinct.
template<typename Tag> struct Handle { uint32_t index = 0, generation = 0; bool IsValid() const; /* ==, != */ };
using TextureHandle = Handle<TextureTag>;

// resources/ResourceSlots.hpp: generational slot store (vector + free list), no GPU code.
template<typename T, typename Tag = T> class ResourceSlots {
    Handle<Tag> Add(T);
    const T* Resolve(Handle<Tag>) const;           // nullptr if null or stale
    bool Remove(Handle<Tag>, T* out = nullptr);    // bumps the generation: old handles go stale
    bool Replace(Handle<Tag>, T, T* old = nullptr); // hot reload in place, handle stays valid
    void ForEach(fn);  void Clear(onRemove);  size_t AliveCount() const;  size_t SlotCount() const;
};

struct TextureInfo { int width, height; bool fallback; };

class ResourceManager {
    void Init(AssetTracker*, AsyncManager*);
    TextureHandle LoadTexture(const std::string& id);   // cached by ID: same ID → same handle
    TextureHandle FallbackTexture() const;              // permanent handle, magenta checker
    bool          IsAlive(TextureHandle) const;         // false for null / stale
    TextureInfo   GetTextureInfo(TextureHandle);        // fallback's size if stale / null
    Texture2D     ResolveTexture(TextureHandle);        // renderer layer only; stale → fallback, logged once
    bool          ReloadTexture(const std::string& id); // same slot: existing handles stay valid
    size_t        TextureSlotCount() const;
    Font      LoadFont(const std::string& id);
    Sound     LoadSound(const std::string& id);
    Music     LoadMusic(const std::string& id);
    Json      LoadData(const std::string& id);
    void LoadTextureAsync(const std::string& id, std::function<void(TextureHandle)> onDone);
    void Unload(const std::string& id);                 // textures: every copy of the handle goes stale
    void UnloadUnused(const std::unordered_set<std::string>& activeIds);
    void Clear();
    void GetCacheStats() const;
};
```
One cache per type, keyed by ID. Loading the same ID ten times reads disk once. There are currently
**16 asset entries** in `game/config/assets.json`.

---

## async/ + pool/

```cpp
class AsyncManager {
    void Init(); void Shutdown();
    void Flush();                                   // main thread: run completed callbacks
    template<typename T> AsyncHandle<T> Submit(std::function<std::any()> payload,
                                               JobPriority = JobPriority::NORMAL);
    template<typename T> void SubmitWithCallback(std::function<std::any()>, JobPriority,
                                                 std::function<void(T)> onDone);
    MainThreadDispatcher& GetDispatcher();
};
```
`ThreadPool` runs jobs; results are marshalled back through `MainThreadDispatcher::Queue` and delivered
during `Flush()`. **GPU and audio calls only on the main thread.**

```cpp
class PoolManager {
    template<typename T> void Register(const std::string& name, std::size_t preWarmCount = 0);
    template<typename T> ObjectPool<T>* Get(const std::string& name);
    void Clear();
};
```
`ObjectPool<T>` has `Acquire()` / `Release(T*)` / `PreWarm(n)`. Pools are owned by the scene's `World`
(`m_World.pools`), never by a component — components hold a raw `ObjectPool<T>*` plus the object pointer (see `PooledBullet` in
`04-game-layer.md`).

---

## ecs/

```cpp
class Registry {                    // thin EnTT wrapper
    Entity CreateEntity();  void Destroy(Entity);  bool IsValid(Entity) const;  void Clear();
    template<typename T, typename... A> decltype(auto) Emplace(Entity, A&&...);
    template<typename T> void Remove(Entity);
    template<typename T> T& Get(Entity);
    template<typename T> bool Has(Entity) const;
    template<typename... T> auto View();
    entt::registry& Raw();           // escape hatch; systems take entt::registry& in callbacks
};
```
`Entity` is `entt::entity`. Systems and callbacks mix `Registry&` and `entt::registry&` — component
callbacks (`Script::update`, `FSMAction`, `TimerComponent::onTimeout`) take the raw `entt::registry&`,
while systems take `Registry&`.

### Components (`engine/ecs/components/`)

| Component | Fields |
|---|---|
| `Transform2D` | `position`, `rotation`, `scale` |
| `Health` | `current`, `max`, `std::function<void(entt::entity, Registry&)> onDied` |
| `Sprite` | `TextureHandle texture`, `src` (`{0,0,0,0}` = whole texture), `origin`, `rotation`, `scale`, `tint`, `flipX/Y`, `visible` |
| `Animator` | frames, currentFrame, frameTimer, fps |
| `Collider2D` | `ColliderShape shape {Box,Circle}`, `size` (Box: w/h, Circle: `size.x` = radius), `offset`, `debugColor`, `isSensor`, `enableSensorEvents`, `layer`, `collidesWith`, `friction`, `restitution`, `density` |
| `SpawnQueue` | `typeId`, `Entry{origin,direction} entries[8]`, `count`, `Push/Clear` |
| `TimerComponent` | `timeLeft`, `onTimeout(registry, entity)`, `repeat`, `duration` |
| `Script` | `std::function<void(entt::registry&, Entity, float dt)> update` |
| `FiniteStateMachine` | `states`, `transitions`, `current`, `previous`, `AddState/AddTransition/FindState` |
| `GOAPAgent` | goals, action pool, active plan (greedy single-action planner) |
| `UtilityAIAgent` | scored actions, hysteresis threshold, reselect cooldown |
| `RigidBody2D` | `BodyType type {Dynamic,Static,Kinematic}`, `linearDamping`, `angularDamping`, `mass` (0 = from density), `gravityScale`, `fixedRotation` (true), `bullet` — authored Box2D body |
| `PhysicsBody` | `uint64_t id` (packed b2BodyId), `syncedPos/Rot`, `warned` — engine-written only |
| `PhysicsContacts` | `begin[8]`, `ended[8]` (per step), `touching[8]` (kept), counts, `IsTouching/Began` — Box2D solid contacts |
| `SensorOverlap` | `entered[8]`, `exited[8]` (per step), `inside[16]` (kept), counts, `IsInside` — Box2D sensor overlaps |
| `TimeScale` | `scale` (0..1; velocity scaled around each step, momentum kept), engine scratch |
| `HitFlash` (`Effects.hpp`) | `colour` (a = peak mix), `duration` (fade s), `hold` (full-strength s), `elapsed` — sprite mixed towards the colour (silhouette pass) |
| `Blink` | `period`, `remaining`, `hiddenAlpha`, `elapsed` — alpha toggle, ends visible |
| `AlphaFade` | `Tween alpha`, `keepAtEnd` — alpha from a tween (not `Fade`: raylib's `Fade()` clashes) |
| `TweenTransform` | `Tween tween`, `offsetFrom/To`, `scaleFrom/To`, `rotationFrom/To`, `keepAtEnd` — render-only |
| `CameraShake` | `trauma`, `decay`/s, `maxOffset`, `frequency`, `seed`, `time`, `offset` (out) — trauma² × value noise |
| `AudioSource` | sound ref, volume, autoPlay |
| `Tags` | `IsPlayer IsEnemy IsWall IsDead IsGrounded IsStatic IsBullet IsParticle` |

FSM detail:
```cpp
using StateID      = int;  constexpr StateID FSM_NULL_STATE = -1;
using FSMAction    = std::function<void(entt::registry&, Entity, float dt)>;
using FSMCondition = std::function<bool(entt::registry&, Entity, float dt)>;
struct FSMState      { StateID id; std::string name; FSMAction onEnter, onUpdate, onExit; };
struct FSMTransition { StateID from /*FSM_NULL_STATE = any*/, to; FSMCondition condition; };
```
`FSMSystem` auto-enters `states[0]` when `current == FSM_NULL_STATE`, evaluates transitions, then runs
`onExit`/`onEnter`/`onUpdate` as appropriate.

### Systems (`engine/ecs/systems/`)

| System | Signature | What it does |
|---|---|---|
| `ScriptSystem` | `Update(Registry&, float)` | calls every `Script::update` |
| `TimerSystem` | `Update(Registry&, float)` | counts down `TimerComponent`, fires `onTimeout`, repeats if asked |
| `SpawnSystem` | `Register(int typeId, Handler)` + `Update(Registry&)` | drains each `SpawnQueue` into the handler registered for its `typeId`, then `Clear()`s it. `using Handler = std::function<void(Registry&, entt::entity, Vec2 origin, Vec2 dir)>` |
| `FSMSystem` | `Update(Registry&, float)` | drives `FiniteStateMachine` |
| `GOAPSystem` | `Update(Registry&, float)` | picks the highest-priority satisfiable goal, then the cheapest valid action |
| `UtilityAISystem` | `Update(Registry&, float)` | scores all actions, switches only past the hysteresis threshold / cooldown |
| `PhysicsStepSystem` | `Update(World&, float)` | `world.physics.Step(step)` + `SyncTransforms()`; register in `FixedPhysics` to opt in |
| `HealthSystem` | `Update(Registry&)` | legacy hp<=0 cleanup path |
| `AnimationSystem` | `Update(Registry&, float)` | advances `Animator` frames |
| `RenderSystem2D` | `Submit(Registry&, RenderQueue&, float alpha = 1)` | submits visible `Transform2D + Sprite` (interpolated by alpha) to a `RenderQueue`; sort key `Sprite::layer`, `y + Sprite::sortOffset`, texture, entity id. Applies the entity's effects (`Effects::Resolve` → `RenderFx`: flash, alpha, offset, scale, rotation) to the draw only |
| `EffectsSystem` | `Update(Registry&, float)` | `Phase::FrameEffects`, real frame dt: advances `HitFlash`/`Blink`/`AlphaFade`/`TweenTransform`/`CameraShake`, removes finished ones. Helpers in `namespace Effects`: `Flash`, `BlinkFor`, `FadeAlphaTo`, `Pop`, `Shake(reg[, e], trauma)`, `ShakeOffset`, `Clear`, `Resolve`; pure `Advance`/`Done` per component |

There is no `AISystem` — it was deleted when FSM/GOAP/Utility landed. Removed with the Box2D port
(physics step 5, 2026-12-05): `SolidCollisionSystem`, `CollisionSystem2D`, `SensorSystem`,
`WallCollisionSystem`, `MovementSystem2D`, `SolidObject`, `Contacts`, `Sensor`, `Velocity2D`,
`IsTrigger` / `Collider2D::isTrigger`; with combat (step 6): `DamageOnContactSystem`, `DealsDamage`
(the demo's `game/src/combat/CombatSystem` replaces them). `InterpolationSystem::Snapshot` no longer
adds `Interpolation` by itself — `PhysicsWorld2D` adds it to every body it creates.

---

## world/ — registry, pools and the phased system schedule

```cpp
enum class Phase : uint8_t {
    FixedControl, FixedPhysics, FixedContacts, FixedGameplay, FixedLate,   // World::FixedUpdate
    FrameInput, FrameAnimation, FrameCamera, FrameEffects,                 // World::Update
    Count };
const char* PhaseName(Phase);                       // "Fixed/Control", … (profiler rows)

class World {
    Registry       registry;
    PoolManager    pools;
    PhysicsWorld2D physics{registry};   // Init by the scene; stepped only by PhysicsStepSystem
    template<typename S, typename... A> S& Add(Phase, A&&... ctorArgs);   // runs after the phase's others
    template<typename S> S* Find();                 // first S in phase order, or nullptr
    std::size_t SystemCount(Phase) const;
    void  FixedUpdate(float step);  // InterpolationSystem::Snapshot, then Fixed* phases in order
    void  Update(float dt);         // Frame* phases in order (never a fixed phase)
    float Alpha() const;            // Timer::GetAlpha(); 1 without a Timer service
    void  Clear();                  // systems, then registry (bodies), then pools, then physics.Shutdown()
    void  SetProfiler(FrameProfiler*);   // set by SceneManager in debug builds
};
```
Systems are stored per phase as `unique_ptr<SystemBase>` (one virtual `Run(World&, float)`).
`SystemHolder<S>::Run` calls whichever of `Update(World&, float)`, `Update(Registry&, float)`,
`Update(Registry&)` `S` has (`if constexpr (requires …)`; anything else is a `static_assert`), so engine
systems need no base class. Debug builds add one F3 profiler row per non-empty phase (`Fixed/Physics`, …),
nested inside the existing `Fixed` / `Scene` rows. Design: `docs/design/world.md`.

---

## physics/ — Box2D v3 wrapper (the demo runs on it; physics steps 1–6 done)

No Box2D type in any header: ids are packed integers, `box2d.h` is included only in
`engine/physics/PhysicsWorld2D.cpp`. Units outside: px, degrees, px/s; metres inside
(`pixelsPerMetre`, default 64).

```cpp
struct PhysicsSettings { Vec2 gravity{0,0}; int subSteps = 4; float pixelsPerMetre = 64; CollisionLayers layers; };
struct CollisionFilter { uint32_t category = ~0u, mask = ~0u; bool includeSensors = true; Entity ignore = NullEntity; };
struct PhysicsHit { bool hit; Entity entity; Vec2 point, normal; float fraction; };   // RayHit, ShapeHit

class PhysicsWorld2D {                       // World::physics, constructed with the registry
    void Init(const PhysicsSettings& = {});  // (re)create world, connect registry signals
    void Shutdown();  bool IsInitialized() const;
    void Step(float step);                   // clear per-step lists, create pending bodies, TimeScale,
                                             // b2World_Step, contact + sensor events → components
    void SyncTransforms();                   // body → Transform2D (non-static; rotation unless fixed)
    bool EnsureBody(Entity);                 // create now if RigidBody2D + Transform2D and none yet
    RayHit   RayCast(Vec2 from, Vec2 to, const CollisionFilter& = {}) const;            // closest
    ShapeHit CircleCast(Vec2 from, Vec2 to, float r, const CollisionFilter& = {}) const;
    int OverlapCircle(Vec2 c, float r, const CollisionFilter&, Entity* out, int cap) const;
    int OverlapBox(Rect box, float angleDeg, const CollisionFilter&, Entity* out, int cap) const;
    void SetVelocity/ApplyImpulse/Teleport/SetEnabled(Entity, …);  Vec2 GetVelocity(Entity) const; float GetMass(Entity) const;
    void DebugDraw(Renderer2D&) const;       // b2World_Draw → Renderer2D lines/circles, world space
    int BodyCount() const;  const CollisionLayers& Layers() const;  float PixelsPerMetre() const;
};
namespace Physics { SetVelocity, GetVelocity, ApplyImpulse, Teleport, SetEnabled, IsEnabled, GetMass }
                                             // (World& | PhysicsWorld2D&, Entity, …) — physics/Physics.hpp
void Physics::DriveVelocity(World&, Entity, Vec2 v, float step);   // SetVelocity with the body's
                                             // linearDamping undone ((1 + h·d)^subSteps): for controllers
template<int N = 16> struct HitOnce {        // physics/HitOnce.hpp — "already hit" set, no allocation
    bool TryAdd(Entity);                     // true the first time since Clear; false if hit or full
    bool Contains(Entity) const;  void Clear();  int Count() const;  bool Full() const; };
class CollisionLayers { int Add(name); void SetCollides(name, names); uint32_t Bit(name), Mask(name);
                        CollisionFilter Filter(name), Only({names}); void Apply(Collider2D&, name); };
```

- **Body lifetime:** created lazily at the start of `Step` (or by `EnsureBody` / any helper) for
  `RigidBody2D + Transform2D` (+ `Collider2D` → one box / circle shape) without `PhysicsBody`; also adds
  `Interpolation`. Lazy creation makes component order irrelevant and keeps body creation out of
  spawn code. Signals: `on_destroy<PhysicsBody>` → `b2DestroyBody`; `on_destroy/on_update<RigidBody2D>`,
  `on_construct/on_update/on_destroy<Collider2D>` → remove `PhysicsBody` (rebuilt next step). Entity
  destroy → all of them. `Shutdown` disconnects, clears `PhysicsBody` storage, destroys the world.
- Shape and body user data hold the entity; contacts / queries map back through it.
- Contact events enabled on every solid shape; sensor events need `enableSensorEvents` on both sides.
  End events for destroyed shapes are skipped; dead entities are pruned from `touching` / `inside`.
- `TimeScale` (scale < 1): velocity × scale before the step, ÷ scale after (scale 0: saved velocity
  restored).
- Debug builds: one `LOG_WARN` per body whose `Transform2D` changed outside the sync.
- Layers come from `game_config.json` `"physics"` via `game/src/physics/PhysicsConfig.hpp`
  (`LoadPhysicsSettings(GameConfigDB&)`; `GameConfigDB` gained `GetStringList` / `ChildKeys`).
- Every demo entity is a body (player, slimes, pellets, walls); `GameplayScene` registers the fixed
  pipeline through `AddGameplaySystems` (`docs/handoff/04-game-layer.md`). F1 draws Box2D shapes
  through `Scene::RenderDebugWorld` (GameplayScene: inside its camera).
- Tests: `tests/PhysicsTests.cpp` (wrapper), `tests/DemoTests.cpp` and `tests/CombatTests.cpp` (the
  demo's pipeline, headless, via `tests/DemoFixture.hpp`). Guides: `docs/guide/physics.md`,
  `docs/guide/combat.md`.

---

## renderer/

```cpp
class Renderer2D {
    void Init(int gameW = 1280, int gameH = 720);
    void Shutdown();
    void Begin();   // draw into an internal RenderTexture at game resolution
    void End();     // composite it centred on the real screen, letterboxed with black bars
    void BeginCamera(const ::Camera2D& cam);   void EndCamera();
    void SetClearColor(Color4);

    Vec2  GetViewportOffset() const;   // letterbox offset in screen pixels
    float GetScale() const;            // screen pixels per game pixel
    int   GetGameWidth() const;  int GetGameHeight() const;

    void SetTextureSource(ResourceManager*);   // Application wires it; handle draws resolve through it
    Vec2 GetTextureSize(TextureHandle);
    // TextureHandle overloads (what systems, UI and game code use), resolved at draw time:
    // DrawSprite, DrawTexture, DrawNineSlice, DrawTextureRegion, DrawTextureTiled, DrawSpriteEx.
    // Texture2D versions below stay for the renderer layer (render targets, the handle overloads).
    void DrawSprite(Texture2D, Vec2 pos, Color4 tint = {255,255,255,255});
    void DrawTexture(Texture2D, Rect dest, Color4 tint = ...);
    void DrawTextureNPatch(Texture2D, NPatchInfo, Rect dest, Vec2 origin = {}, float rot = 0, Color4 = ...);
    void DrawSpriteEx(Texture2D, Rect src, Vec2 pos, Vec2 origin, float rotation, float scale, Color4 = ...);
    // Hit flash: the same quad as a silhouette (rgb = colour, a = texel.a × colour.a); built-in
    // shader loaded on first use (GL 3.3 / GLES 2), one extra draw call. SpriteDraw::flash uses it.
    void DrawSpriteSilhouette(TextureHandle, Rect src, Vec2 pos, Vec2 origin, float rot, float scale, Color4);
    void DrawText(Font, const std::string&, Vec2 pos, float size, float spacing, Color4);
    void DrawTextSimple(const std::string&, Vec2 pos, int size, Color4);
    void DrawRect(Rect, Color4);          void DrawRectLines(Rect, float thick, Color4);
    void DrawCircle(Vec2, float r, Color4); void DrawCircleLines(Vec2, float r, float thick, Color4);
    void DrawLine(Vec2 a, Vec2 b, float thick, Color4);
};
```

### Coordinate spaces — read this before touching input or UI
There are three, and mixing them is the single most common source of bugs here (most of phase 9E was
fixing exactly this):

```
world space   entity positions, camera target. Converted by Camera2D::ScreenToWorld / WorldToScreen.
game space    fixed 1280×720 virtual resolution. All UI layout, widget hit-tests and HUD live here.
screen space  real window/device pixels. What raylib's mouse and touch APIs report.

screen = game * Renderer2D::GetScale() + Renderer2D::GetViewportOffset()
game   = (screen - offset) / scale
```
`UIContext` pre-converts input for widgets: `mouseGame` and `touchPoints` are already in **game space**.
`BeginScissorMode` and anything else talking to raylib directly needs **screen space**.

### `Camera2D`
```cpp
void Init(Vec2 target, Vec2 offset, float zoom = 1.f);
void Follow(Vec2 worldPos, float lerpSpeed, float dt);
void SetShakeOffset(Vec2);  Vec2 GetShakeOffset() const;   // render offset (CameraShake), target untouched
void SetZoom/SetRotation/SetOffset/SetTarget;     float GetZoom() const; Vec2 GetTarget() const;
Vec2 ScreenToWorld(Vec2) const;  Vec2 WorldToScreen(Vec2) const;
const ::Camera2D& GetRaylibCamera() const;        // (raylib type)
```

### `DebugDraw2D` (compiled out in release)
`DrawGrid`, `DrawRect`, `DrawCircle`, `DrawLine`, `DrawFPS`, `DrawColliders(Renderer2D&, Registry&)`,
plus the asset-status and frame-profile overlays (the profile also prints `Renderer2D::Stats()`: sprites
drawn / culled this frame).

### `RenderQueue` (`renderer/RenderQueue.hpp`)
```cpp
void Begin(Rect view);   void Begin();          // clear (keeps capacity); with a view, cull at submit
bool SubmitSprite(const SpriteDraw&, int16_t layer, float sortY, uint32_t tiebreak);  // false = culled
void Sort();             void Flush(Renderer2D&);   // sort + draw back to front, add to Stats(), clear
static bool SpriteVisible(const SpriteDraw&, const Rect& view);   // bounding circle vs rect
```
Sort key `DrawSortKey::Make(layer, sortY, textureId, tiebreak, index)`: layer → y → texture → tiebreak →
sub → submission index (total, NaN-safe). Commands are `{DrawKind, DrawPayload}`: `Sprite`, `Mesh`
(`TileChunk` is a reserved slot). Replaced the unused `SpriteBatch` / `RenderLayer`.

```cpp
bool SubmitMesh(TextureHandle, const MeshVertex*, uint32_t vcount, const uint16_t* idx, uint32_t icount,
                Color4 tint, int16_t layer, float sortY, uint32_t tiebreak, uint32_t sub);
```
`BeginMesh(vcount)` / `EndMesh(...)` do the same without the copy: the caller fills the arena (skinned meshes).
Copies vertices (`MeshVertex {pos, uv}`, uv in texture pixels) and indices into a per-queue arena (cleared
per pass, never shrunk); culled by vertex bounds. Key `DrawSortKey::MakeGrouped`: texture slot =
`kGroupSlot` (after sprites at equal y), `sub` orders a group's parts — a skeleton never splits. Drawn by
`Renderer2D::DrawTexturedMesh(tex, verts, n, indices, m, tint)` (rlgl `RL_TRIANGLES`, each triangle
emitted front-facing so mirrored parts survive back-face culling). `Stats()` has `meshesDrawn/Culled`.

`Camera2D::GetWorldRect(gameW, gameH)` — visible world rect (bounding box if rotated); used by the queue
and `TilemapRenderSystem`.

---

## tween/ — easing, Tween, noise (shared by UI and gameplay)

Guide: `docs/guide/effects.md`. Headless, no allocation.

| File | What |
|---|---|
| `Easing.hpp/.cpp` | `enum class Ease` (17: Linear, In/Out/InOut Quad·Cubic·Sine, In/OutExpo, In/Out/InOutBack, OutElastic, OutBounce), `ApplyEase(e, t)` (exact 0 / 1 at the ends, t clamped), `EaseIsMonotonic`, `EaseName`, `EaseFromName` |
| `Tween.hpp` | `struct Tween {from, to, duration, elapsed, delay, ease, TweenMode mode {Once, Loop, PingPong}, done}`; `Tweens::Make`, `Advance(t, dt)` (true once when a Once tween ends; loops wrap; any dt safe), `Fraction`, `Progress`, `Sample`, `Restart` |
| `Noise.hpp` | `Noise::Hash(seed, i)`, `Noise::Value1D(seed, x)` — deterministic smooth noise in −1..1 |

`UITweener` (ui/animation) runs every UI tween on a `Tween`; the UI's easing is this one.

---

## anim/ — skeletal animation (stage 1 rigid parts + stage 2 mixing + stage 4 IK / procedural layer + stage 5 controller, skins, sockets)

Guide: `docs/guide/animation.md`. No raylib below the render system; skeleton math is headless.

| File | What |
|---|---|
| `SkeletonData.hpp` | immutable shared data: `BoneData` (parent-first, `BoneTransform` setup, `BoneInherit`), `SlotData`, `AttachmentData` (a region: bone-space corners + pixel UVs precomputed; or `mesh` = index into `meshes`), stage 3: `MeshData` (vertices, UVs, triangles, bones with bind matrices, weights), `DeformSpan`, `DeformTimeline`, `SkinData` (per-slot name→attachment), `EventData`, `AnimationData` (bone rotate/translate/scale/shear, slot attachment/colour, draw order, event keys; seconds), `IkConstraintData` (1- or 2-bone, target bone, mix, bendPositive, stretch / compress / uniform / maxStretch; `ik` in application order); stage 5: `facings`, `skinSets`, `SocketData` (`sockets`), `controllers`, skin facing entries; `FindSkin/FindSkinSet/FindFacing/FindSocket/FindController/FindEvent`; stage 2: `BoneMaskData` (`masks`, `FindMask`) |
| `AnimCurve.hpp` | linear / stepped / normalised cubic bezier; `AnimCurves::Apply` |
| `Affine2.hpp` | 2×3 matrix: `Apply`, `ApplyVector`, `*`, `Inverse`, `FromTRS` |
| `SkeletonLoader.hpp/.cpp` | our JSON → `SkeletonData` + validation (`errors` fatal, `warnings`); texture resolver callback |
| `SkeletonLibrary.hpp/.cpp` | ServiceLocator service: `Get(assetId)` via `ResourceManager::LoadData` + `LoadTexture`, cached (failures too) |
| `Skeleton2D.hpp` | components `Skeleton2D` (data*, `SkeletonPose` sized once), `AnimTracks` (track[4]: weight, mask, additive, crossfade), `AnimEvents` (fixed 16), `BoneOverrides` (fixed 8: bone → scaleX / scaleY ×, rotation +; `SetSquash(bone, s)`, `Squash(s)` = {1/(1-s), 1-s}), `SkeletonTargets` (fixed 4: constraint → skeleton-space point, mix, bend); stage 5: `Skeleton2D::skins[4]` / `facing`, `AnimController` (params, `mixing`, `Layer(i)` → state, previous, changed, pendingMix), `SocketFollow` (target, socket, rotationOffset, followRotation, flipSprite) |
| `Skeleton.hpp/.cpp` | `Skeletons::Init/Play/SetToSetupPose/ApplyAnimation/AdvanceTrack/BoneWorld/LocalMatrix/ApplyOverrides/UpdateWorld(data, pose, overrides*, targets*)`; stage 5: `SetSkins/SetSkin/SetSkinSet/SetFacing/RebuildAttachments/SlotAttachment`, `SocketWorld(sk, socket, root)` → `SocketPose {matrix, position, rotation, scale, mirrored, valid}`, `DecomposeSocket` |
| `SkeletonIK.cpp` | `Skeletons::ApplyIk` — one-bone aim, two-bone (law of cosines; bisection if the first bone's own scale is non-uniform), stretch, mix; solved in the first bone's parent space so mirrored / non-uniform parents are exact |
| `Spring.hpp` | `SpringFloat` + `Springs::Step(s, target, stiffness, damping, dt)` (sub-stepped), `DampingForRatio`, `AtRest` |
| `AnimMix.cpp` | stage 2: `Skeletons::PlayMixed(tracks, track, anim, mode, speed, mix, startTime)`, `Stop(tracks, track, mix)`, `UpdateTracks(data, pose, tracks, dt, events)`: crossfade, interruption snapshot, masks, additive |
| `AnimControllerData.hpp` | stage 5 data: `AnimParamData` (float / int / bool / trigger, ≤ 16), `AnimCondition`, `AnimStateData` (animation, speed, speedParam, mode, `AnimInterrupt` always / never / afterTime), `AnimTransitionData` (from / any, to, conditions, exitTime, mix, priority, force, toSelf, triggerMask), `AnimLayerData` (states, transitions, mask, weight, additive), `AnimControllerData` (layer 0 + `layers`, `LayerCount/Layer/FindLayer/FindParam/FindState`, facingParam) |
| `AnimController.hpp/.cpp` | `AnimControllers::Init/SetFloat/SetInt/SetBool/SetTrigger/ResetTrigger/Get/NormalizedTime/EnterState/Update` (≤ 1 transition per layer and frame, no allocation) |
| `SkeletonSystems.hpp` | `AnimControllerSystem`, `SkeletonAnimSystem`, `SkeletonWorldSystem` (Phase::FrameAnimation, in that order; the world system reads `BoneOverrides` / `SkeletonTargets` if present), `SocketFollowSystem` (after the world system) |
| `SkeletonRenderSystem.hpp` | `SkeletonRenderSystem::Submit(reg, queue, alpha)`; `Skeletons::RootMatrix/SubmitSkeleton/BoneWorldPosition/WorldToSkeleton` |
| `SkeletonDebugDraw.hpp` | bone overlay (F4, Rig Lab) |

World matrices are in skeleton space; the entity `Transform2D` (interpolated) is applied at submit, so
`scale.x = -1` mirrors. Inherit-mode math follows the established 2D runtimes. Events: `[prev, cur)` per
update, pass end inclusive, wraps handled (≤ 8 whole passes fired per update).
Frame order: sample (`pose.local`) → procedural layer → world pass → IK (each constraint recomputes
the bones from its first bone on) → render. The world pass writes `pose.applied` and never `pose.local`,
so it is idempotent.

---

## input/

```cpp
class InputManager {
    void Init(const KeybindDB*);      // builds named actions from keybinds.json
    void Update();                    // polls keyboard/gamepad/touch, updates joystick + tap zones
    void RenderOverlays(Renderer2D&); // draws the virtual joystick (Android)
    const InputAction* GetAction(const std::string& name) const;   // nullptr if unknown
    const Mouse& GetMouse() const;  const Gamepad& GetGamepad() const;
    const VirtualJoystick& GetJoystick() const;
};

struct InputAction {
    std::string name;  KeyboardKey key;  GamepadBind gamepad;  TouchBind touch;
    bool IsDown() const;      // keyboard OR gamepad OR touch
    bool IsPressed() const;   // just-pressed on any source
};

struct TouchBind {
    enum class Type { None, JoystickXPos, JoystickXNeg, JoystickYPos, JoystickYNeg, TapZone };
    Type type; Rect tapZone; float threshold = 0.3f; bool active, wasActive;
};

class VirtualJoystick {         // floating, left half of the screen only
    float outerRadius = 80.f, innerRadius = 30.f, deadzone = 0.15f;   // game pixels
    void Update();  void Render(Renderer2D&);
    Vec2 GetAxis() const;  bool IsActive() const;
};
```
`Keyboard`, `Mouse`, `Gamepad`, `Touch` are stateless static wrappers over raylib. A keybind entry looks
like `{"action":"move_up","keyboard":"W","gamepad":"LEFT_STICK_UP","touch":"joystick_y_negative"}`; the
three strings are parsed by `ParseKeyboardKey` / `ParseGamepadBind` / `ParseTouchBind`.

---

## audio/

```cpp
class AudioManager {
    void Init(const SettingsDB*);  void Shutdown();  void Update();   // Update() drives MusicPlayer
    void  SetBusVolume(const std::string& bus, float);   float GetBusVolume(const std::string&) const;
    void  MuteBus(const std::string&);  void UnmuteBus(const std::string&);
    void PlaySound(Sound&, const std::string& bus = "sfx");        // (raylib Sound)
    void StopSound(Sound&);
    void PlayMusic(Music&, bool loop = true, const std::string& bus = "music");
    void StopMusic();  void PauseMusic();  void ResumeMusic();  bool IsMusicPlaying() const;
};
```
`SoundById.hpp`: `bool PlaySoundById(assetId, bus = "sfx")` — loads through `ResourceManager` (cached) and
plays on the bus; false if the services or the asset are missing (used by the animation footstep hook).
Buses: `master`, `sfx`, `music`; effective volume = bus × master. `MusicPlayer` additionally supports
`CrossfadeTo(id, duration)`.

---

## scene/

```cpp
class Scene {
    virtual void OnEnter() = 0;   virtual void OnExit() = 0;
    virtual void OnPause() {}     virtual void OnResume() {}
    virtual void FixedUpdate(float step) { m_World.FixedUpdate(step); }
    virtual void Update(float dt)        { m_World.Update(dt); }   // overriders call m_World.Update
    virtual void Render() = 0;    virtual void RenderUI() {}
    virtual bool HandleBack() { return false; }        // Android back button
    virtual Registry* GetRegistry() { return &m_World.registry; }   // used by debug overlays
    World& GetWorld();
protected:
    World     m_World;
    Registry& m_Registry = m_World.registry;           // shorthand
};

class SceneManager {
    void Init(); void Shutdown(); void FixedUpdate(float step); void Update(float dt); void Render();
    void SetProfiler(FrameProfiler*);   // debug: handed to the top scene's World each update
    void Switch(std::unique_ptr<Scene>, std::unique_ptr<SceneTransition> = nullptr);
    void Push  (std::unique_ptr<Scene>, std::unique_ptr<SceneTransition> = nullptr);
    void Pop   (std::unique_ptr<SceneTransition> = nullptr);
    Scene* Top() const;  bool Empty() const;  std::size_t Size() const;
    void PauseTop();  void ResumeTop();  bool HandleBack();
};
```
Internally a stack plus a `PendingOp {None, Switch, Push, Pop}` state machine: the transition plays, the
pending op is applied at the midpoint, then the transition plays in. Transitions available:
`FadeTransition`, `SlideTransition`, `ZoomTransition`.

---

## ui/

Retained-mode tree, all in **game space**.

```
UISystem        engine service: owns UITheme, builds a UIContext each frame
  └ UICanvas    root node, full screen minus Window safe-area insets, triggers the layout pass
      └ UINode  shared_ptr children / weak_ptr parent; AddChild, RemoveChild, RemoveSelf,
                TraverseDFS/BFS/PostOrder, FindByName; virtual Layout/Update/Render
```
```cpp
struct UIContext {
    Renderer2D* renderer;  InputManager* input;  ResourceManager* resources;
    AudioManager* audio;   const UITheme* theme;
    Vec2              mouseGame;     // single mouse, game space
    std::vector<Vec2> touchPoints;   // every finger, game space
};
UIContext UISystem::MakeContext(Renderer2D*, InputManager*) const;
```
Widgets: `UIPanel` (container, flex, bg color/texture), `UILabel`, `UIButton`, `UIImage`, `UISlider`,
`UITextInput`, `UIScrollView`. A widget references assets by **ID string** (`textureNormal`,
`soundHover`, …) and resolves them through `ctx.resources` — widgets never see a path.
Layout: `LayoutEngine::Solve(node, parentRect)` with a 9-point `Anchor` + margins, and
`FlexLayout` (Row/Col, justify, align, gap). Styling: `UITheme` from `ThemeDB`, per-widget overrides via
`UIStyleSheet`. Animation: `ctx.Tween(node, &value, to, seconds)` → `UITweenRef`
(`.Ease(e).Delay(s).From(v).Then(fn)`), owned by the canvas's `UITweener`; easing and the tween value
type are the shared `engine/tween/` core.

Android multi-touch rules baked into the widgets: a button click is an **active→inactive transition**
over `touchPoints`; the slider tracks the first finger that started on it; `UITextInput` focuses on a
touch-count transition; `UIScrollView` converts its scissor rect to screen space.

---

## tilemap/

```cpp
using TileID = uint16_t;        // 0 = empty, else a frame index in a 4×4 autotile sheet
using TerrainType = uint8_t;    // 0 = void, 1+ = registered terrain
struct TerrainInfo { bool passable; int priority; TextureHandle tileset; int tilesetCols = 4; };  // null tileset = not drawn
using TerrainRegistry = std::unordered_map<TerrainType, TerrainInfo>;

constexpr int CHUNK_SIZE = 32;
struct DataChunk   { TerrainType terrain[32][32]; bool dirty; };   // authoring data
struct VisualChunk { TileID tiles[32][32];        bool dirty; };   // baked autotile output

struct TileLayer {
    std::string name;  int zOrder;  bool walkable;  bool autotiled;
    std::map<ivec2, DataChunk> dataChunks;
    std::unordered_map<TerrainType, std::map<ivec2, VisualChunk>> terrainVisuals;  // autotiled layers
    TextureHandle tileset;  int tilesetCols = 4;
    std::map<ivec2, VisualChunk> visualChunks;                                     // plain layers
};
// free functions: GetTerrain/SetTerrain/GetTile/SetTile(layer, x, y[, value])

struct TileMap {
    std::vector<TileLayer> layers;  int tileSize = 32;  TerrainRegistry terrainRegistry;
    Vec2  TileToWorld(int, int) const;   ivec2 WorldToTile(Vec2) const;
    bool  IsWalkable(int, int) const;    std::vector<ivec2> GetWalkableNeighbors(int, int) const;
};

DualGridAutotiler::Bake(layer, registry, Rect area);   // priority-based, 16-variant corner bitmask
TilemapRenderSystem::RenderLayers(map, camera, renderer, gameW, gameH, zMin, zMax);  // frustum culled
```
**Dual-grid autotiling:** the visual grid is offset half a tile from the data grid, so each visual tile
looks at its four surrounding data cells and picks one of 16 variants (bits: TL=1, TR=2, BL=4, BR=8) from
a 4×4, 128×128 sheet. Higher-`priority` terrain renders over lower. Sheets are baked procedurally by the
game's `TextureBaker::BakeAutotileSheet` (value noise + jagged edges) into `game/assets/placeholder/`.

**Z-order convention:** `0–49` ground · `50` ECS entities · `51–99` overhead (roofs, canopies) ·
`100+` UI. `GameplayScene` implements this as two fixed passes around the entity render.

---

## utils/

| Thing | API |
|---|---|
| `Logger` | `Init/Shutdown/Info/Warn/Error/Debug` + `LOG_INFO/WARN/ERROR/DEBUG` macros; `LOG_DEBUG` compiles to nothing without `ENGINE_DEBUG` |
| `EventBus` | `Publish<T>(T)`, `Subscribe<T>(fn)` — `std::any` based, low frequency only |
| `Events.hpp` | `CollisionEvent{a,b,point,normal}`, `EntityDiedEvent{entity}`, `HealthChangedEvent{entity,current,max}` |
| `Math2D` | `Vec2` (+ - * / += Length Normalize Dot), `Rect`, `Color4`; `Lerp LerpV Clamp Distance Random RandomInt DegreesToRad RadToDegrees PointInRect Rotate` |
| `Serializer` | `LoadFile` (via `FileSystem::ReadFile`), `SaveFile`, `GetString/GetInt/GetFloat/GetBool` with dotted keys and defaults; `using Json = nlohmann::json` |
| `UUID` | `UUID::Generate()` → string |
| `FrameProfiler` | `Begin(name)/End(name)/Reset()/Samples()`; a no-op shell in release |
