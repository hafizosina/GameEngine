# 01 — Orientation

## What this is

A personal, from-scratch **2D game engine** plus a demo game that exercises it.

| | |
|---|---|
| Language | C++20 |
| Namespace | `Zhenzhu` (asset IDs in `Zhenzhu::Assets`, spawn ids in `Zhenzhu::SpawnTypes`, terrain ids in `Zhenzhu::Terrains`) |
| Build system | **SCons** (`SConstruct`) — not CMake, despite older docs saying so |
| Outputs | `libzhenzhu-engine.a` (Linux) and `build/MyGame`; on Android a single `libgame.so` |
| Platforms | Linux (working), Android arm64-v8a (code complete, APK not yet produced) |
| Hard constraint | **2D only, forever.** No 3D code is ever to be written. |

### Vendored dependencies (`vendor/`, all in-tree)

| Library | Version | Role | Wrapped by |
|---|---|---|---|
| raylib | 5.0 | window, GPU draw, input, audio, Android backend | `Renderer2D`, `Window`, `InputManager`, `AudioManager` |
| EnTT | 3.13.0 | ECS storage | `Registry` |
| Box2D | 3.2.0 | rigid-body physics; compiled from source by SCons (C17, `-O2`) | nothing yet — the 2.4 wrapper was deleted; new wrapper planned in `docs/design/physics-combat.md` |
| spdlog | 1.13.0 | logging backend | `LOG_*` macros |
| nlohmann_json | 3.11.3 | JSON | `Serializer`, the `*DB` classes |

Game code is expected to talk to the wrappers, never the libraries. (Where that has slipped, see
`02-rules.md` § Known deviations.)

---

## Building and running

### Linux

```bash
scons debug=1        # default; defines ENGINE_DEBUG, adds -g
scons debug=0        # release; -O2 -DNDEBUG, strips debug overlays and LOG_DEBUG
./build/MyGame       # run from the repo root — the game root "game" is resolved relative to cwd
```

Compiler flags are `-std=c++20 -Wall -Wextra -Wpedantic`. Objects go to `build/` via `VariantDir`, so
`engine/foo/Bar.cpp` compiles as `build/engine/foo/Bar.cpp`.

### Android (arm64-v8a)

```bash
export ANDROID_NDK_HOME=~/Android/Sdk/ndk/30.0.14904198

bash scripts/build-deps-android.sh     # one-time: cross-compiles raylib            [ALREADY DONE]
scons platform=android debug=0         # → android/jni/arm64-v8a/libgame.so        [NOT YET RUN]
cd android && ./gradlew assembleDebug  # → APK                                     [NOT YET RUN]

bash scripts/build-android.sh debug    # all of the above + optional `adb install`
```

The Android branch of `SConstruct` replaces `CC`/`CXX`/`AR` with the NDK LLVM toolchain
(`aarch64-linux-android26-clang++`), defines `PLATFORM_ANDROID`, adds `-fPIC`, and links
`raylib box2d log android EGL GLESv2 OpenSLES` (raylib from `vendor/raylib/android/arm64-v8a/`, box2d
compiled from source into `build/android/`). It
compiles **engine + game together into one shared object** — no static library step, unlike the Linux
branch. See `05-current-state.md` for exactly what is and is not done here.

### The one build rule you must not forget

**Every new `.cpp` must be reachable from `SConstruct`.** Sources are globbed per directory:

```python
engine_src = (Glob('build/engine/core/*.cpp') + Glob('build/engine/platform/*.cpp') + ... )
```

A `.cpp` added to an existing listed directory is picked up automatically. A `.cpp` in a **new** directory
needs a new `Glob(...)` line or it silently never compiles and you get link errors. Header-only files need
nothing — and the project prefers header-only: write a `.cpp` only for significant implementation, for
raylib inclusion, or for static state.

---

## Repository layout

```
CLAUDE.md                  ← assistant context (phase table is STALE — see 05-current-state.md)
SConstruct                 ← build config: flags, platform branch, source globs
engine/                    ← engine library; treated as read-only while writing game features
  core/        Application, Window, Timer, ServiceLocator, EngineConfig
  platform/    Platform.hpp (compile-time flags), FileSystem.{hpp,cpp} (APK-aware IO)
  data/        DataManager + SettingsDB KeybindDB ThemeDB GameConfigDB AssetDB SceneDB
  assets/      AssetTracker, AssetEntry  (REAL / PLACEHOLDER / MISSING resolution)
  resources/   ResourceManager + Texture/Font/Sound/Music/Data loaders
  async/       AsyncManager, ThreadPool, MainThreadDispatcher, AsyncHandle, AsyncJob
  pool/        ObjectPool<T>, PoolManager, Poolable
  ecs/         Registry (EnTT wrapper), Entity, components/ (19), systems/ (16)
  renderer/    Renderer2D, Camera2D, RenderQueue, DebugDraw2D
  input/       InputManager, Keyboard, Mouse, Gamepad, Touch, VirtualJoystick, InputAction
  audio/       AudioManager, SoundPlayer, MusicPlayer, AudioBus
  scene/       Scene, SceneManager, transitions/{Fade,Slide,Zoom}
  ui/          UISystem, UIContext, core/{UICanvas,UINode}, layout/, style/, animation/, widgets/ (7)
  tilemap/     TileTypes, TileChunk, TileLayer, TileMap, DualGridAutotiler, TilemapRenderSystem
  utils/       Logger, EventBus, Events, Math2D, UUID, Serializer, FrameProfiler
game/                      ← everything game-specific; free to edit
  config/      settings.json keybinds.json ui_theme.json game_config.json assets.json scenes.json
  assets/      textures/ sounds/ fonts/ placeholder/(generated on first run)
  src/
    main.cpp
    assets/    AssetIDs.hpp, SpawnTypes.hpp, TerrainIDs.hpp
    ai/        AIBehaviors.hpp          ← leaf actions/conditions for FSM, GOAP, Utility AI
    dev/       TextureBaker, SoundComposer   ← placeholder generators (game-owned by design)
    entities/  PlayerEntity, EnemyEntity, BulletEntity, WallEntity  (header-only factories)
    scenes/    SplashScene, MainMenuScene, GameplayScene
android/       AndroidManifest.xml, build.gradle, settings.gradle, gradle wrapper, jni/arm64-v8a/
scripts/       build-android.sh, build-deps-android.sh
docs/          README.md (index), rules.md (12 rules), guide/ (16 how-to guides),
               design/ (not-yet-built designs), handoff/ (this pack)
vendor/        raylib entt box2d spdlog nlohmann_json
```

---

## Boot order — `Application::Init(gameRoot)`

Fixed, and order-sensitive: each step depends on data the previous one loaded. Every subsystem is
registered into `ServiceLocator` as it comes up.

```
 1 Logger::Init()
 2 DataManager::Init()        reads all six JSON files first, so everything below can be data-driven
 3 Window::Create()           size/title/fullscreen/vsync/targetFPS from SettingsDB
 4 AsyncManager::Init()       worker threads start
 5 AssetTracker::Init()       scans disk, assigns REAL / PLACEHOLDER / MISSING per asset
 6 ResourceManager::Init()    needs AssetTracker + AsyncManager
 7 InputManager::Init()       reads KeybindDB → builds named InputActions
 8 AudioManager::Init()       reads SettingsDB volumes → bus volumes
 9 Renderer2D::Init()         creates the game-resolution RenderTexture (default 1280×720)
10 UITheme::Init()            from ThemeDB
11 UISystem::Init()
12 PhysicsWorld2D::Init()     gravity from GameConfigDB
13 SceneManager::Init()       reads SceneDB
14 SceneManager::Switch(SplashScene)   ← done in main.cpp, not inside Init
```

## Frame order — `Application::Run()`

```
Timer::Tick()
InputManager::Update()              keyboard + gamepad + touch + virtual joystick
AsyncManager::Flush()               run completed async callbacks on the main thread
while (Timer::ShouldFixedUpdate())  PhysicsWorld2D::Step(fixedStep)     // 1/60 s accumulator
SceneManager::Update(dt)            → Scene::Update(dt) → UI + ECS systems
Renderer2D::Begin()                 begin drawing into the game-resolution RenderTexture
    SceneManager::Render()          → tilemap (z 0–49) → entities → tilemap (z 50–99) → HUD/UI
    InputManager::RenderOverlays()  virtual joystick on Android
Renderer2D::End()                   composite the RenderTexture centred on screen with black bars
```

Debug hotkeys (debug builds only): **F1** collider overlay · **F2** asset status overlay ·
**F3** frame profiler · **F5** hot-reload config JSON. On Android a **3-finger tap** cycles the overlays.

---

## How the pieces talk

```
ServiceLocator          the only global. Register<T>(ptr) at boot, Get<T>() anywhere.
                        No singletons, no globals, no static instances in subsystems.

DataManager             owns six typed DBs. Nothing else parses JSON.
                        settings · keybinds · theme · gameConfig · assets · scenes

AssetTracker            the only thing that knows file paths.
                        ResourceManager asks it to resolve an ID → a path.

ServiceLocator::Get<ResourceManager>()->LoadTexture(Assets::TEX_PLAYER)
                        the one legal way for game code to obtain a texture.

EventBus                low-frequency only (UI clicks, scene changes, state changes).
                        High-frequency signalling uses polled components (PhysicsContacts, SensorOverlap).

Scene                   owns its Registry, its systems, its camera, its pools.
                        SceneManager owns a stack of Scenes and the transition state machine.
```
