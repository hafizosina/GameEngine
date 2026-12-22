# Build, Layout & Core Concepts

---

## Building the Project

```bash
# Debug build (ENGINE_DEBUG defined, symbols, no optimisation)
scons

# Release build (optimised, debug overlays stripped)
scons debug=0

# Clean
scons -c
```

The build produces:
- `build/libzhenzhu-engine.a` — engine static library
- `build/<platform>/libbox2d.a` — Box2D v3.2.0, compiled from `vendor/box2d/src/*.c` (C17, always
  `-O2`, even in debug builds)
- `build/MyGame` — the game executable

### Engine tests (headless)

```bash
scons app=uilab              # build/UILab: UI / touch framework lab (apps/uilab)
scons app=animlab            # build/AnimLab: animation framework lab (apps/animlab)
scons app=animproto          # build/AnimProto: playable animation test case (apps/animproto)
                             # both labs also compile the shared harness apps/labkit/src
scons app=tests              # builds build/EngineTests from tests/*.cpp against libzhenzhu-engine.a
./build/EngineTests          # runs every test; never opens a window
./build/EngineTests Scene    # only tests whose name contains "Scene"

scons app=tests sanitize=1   # AddressSanitizer + UBSan build into build/asan/ (own objects + lib)
./build/asan/EngineTests
```

Each test prints a `PASS`/`FAIL` line; the exit code is the number of failed checks. The harness is
`tests/Test.hpp` (no external framework): `TEST(Name) { CHECK(expr); CHECK_EQ(a, b); }`. A new
`tests/*.cpp` is picked up automatically. Only test code that needs no window or GL context (no
texture loads, no drawing). `CMakeLists.txt` has a matching `EngineTests` target.

**Every `.cpp` you create in `game/src/` must be reachable from `SConstruct`.**  
The existing glob already covers all subdirectories one level deep:
```python
game_src = Glob('build/game/src/*.cpp') + Glob('build/game/src/*/*.cpp')
```
New subdirectory? Add a matching `Glob('build/game/src/yourfolder/*.cpp')` line.

---

## Project Layout

```
game/
├── src/
│   ├── main.cpp            ← game entry point (do not restructure)
│   ├── assets/             ← AssetIDs.hpp (game-owned constants)
│   ├── dev/                ← TextureBaker.cpp/.hpp, SoundComposer.cpp/.hpp
│   ├── entities/           ← entity factory headers (PlayerEntity, EnemyEntity, BulletEntity)
│   ├── scenes/             ← one .hpp + .cpp per scene
│   └── ui/                 ← custom UICanvas subclasses (e.g. GameHUD)
├── config/                 ← all tunable data (JSON, no hardcoded values)
│   ├── settings.json
│   ├── assets.json
│   ├── keybinds.json
│   ├── ui_theme.json
│   ├── game_config.json
│   └── scenes.json
└── assets/
    ├── textures/           ← real textures (artist-delivered)
    ├── sounds/             ← real audio files
    ├── fonts/              ← real fonts
    └── placeholder/        ← auto-generated at startup if real file is missing
```

---

## Core Concepts

### Service Locator — accessing engine services

Never use singletons. Every engine service is accessed through `ServiceLocator`:

```cpp
#include "core/ServiceLocator.hpp"

auto* rm     = ServiceLocator::Get<ResourceManager>();
auto* input  = ServiceLocator::Get<InputManager>();
auto* audio  = ServiceLocator::Get<AudioManager>();
auto* sm     = ServiceLocator::Get<SceneManager>();
auto* ui     = ServiceLocator::Get<UISystem>();
auto* data   = ServiceLocator::Get<DataManager>();
```

### No magic strings, no raw paths

```cpp
// WRONG
rm->LoadTexture("assets/textures/player.png");

// CORRECT — always use an AssetID constant
#include "assets/AssetIDs.hpp"
auto tex = rm->LoadTexture(Assets::TEX_PLAYER_IDLE);
```

### Logging

```cpp
#include "utils/Logger.hpp"

LOG_INFO("Scene entered");
LOG_WARN("Asset missing, using placeholder");
LOG_ERROR("Failed to load config");
LOG_DEBUG("dt = " + std::to_string(dt));  // stripped in release builds
```
