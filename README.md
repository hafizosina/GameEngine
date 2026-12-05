# Zhenzhu Engine

A 2D game engine written from scratch in C++20, built on raylib 5.0.

**Build**: SCons · **Namespace**: `Zhenzhu` · **Platforms**: Linux, Android (arm64-v8a)

> **Status** — engine complete through phase 9. Phases 0–7 (foundation → polish), 8A–8C (AI, sensors
> and collision, tilemap) and 9A–9F (Android port) are implemented. The Android code has never been run
> on a device, and procedural map generation (8D) is not started.
> Full detail: [docs/handoff/05-current-state.md](docs/handoff/05-current-state.md).

---

## Quick start

```bash
./setup_vendor.sh      # fetch and build the vendored libraries

scons                  # debug build  (symbols + ENGINE_DEBUG overlays)
scons debug=0          # release build (optimised, dev tooling stripped)

./build/MyGame         # run from the repo root — the game root is resolved relative to cwd
```

Android: see [docs/guide/android.md](docs/guide/android.md).
CLion: open the folder; `CMakeLists.txt` exists so the IDE can index, build and run, but `SConstruct` is
the real build system and the only one that targets Android. Set the run configuration's working
directory to the repo root.

---

## Documentation

Start at **[docs/README.md](docs/README.md)** — it explains the four documentation sets:

| Set | Use it for |
|---|---|
| [docs/guide/](docs/guide/) | how to do things with the engine — one file per subsystem |
| [docs/rules.md](docs/rules.md) | the 12 architectural rules all code must follow |
| [docs/design/](docs/design/) | designs for features that do not exist yet |
| [docs/handoff/](docs/handoff/) | project context transfer: architecture, current state, backlog |

---

## What the engine provides

| Subsystem | What it provides |
|---|---|
| **Core** | Application lifecycle, fixed boot order, ServiceLocator, timer with fixed-step accumulator |
| **Data** | Six JSON-backed config DBs; no hardcoded values in code; F5 hot reload |
| **Assets** | Load by ID, never by path; REAL / PLACEHOLDER / MISSING resolution; game-supplied placeholder bakers |
| **Resources** | Caching loaders for texture, font, sound, music, data + async loading off the main thread |
| **ECS** | EnTT-backed registry — 19 components, 15 systems, pure-data components |
| **Renderer 2D** | Fixed-resolution letterboxed rendering, sprite batch, camera follow + shake |
| **Tilemap** | Sparse 32×32 chunks, dual-grid autotiling, per-terrain priority, Z-ordered layers, walkability |
| **AI** | FSM · GOAP · Utility AI, all sharing one library of leaf behaviours |
| **Physics** | Box2D v3 wrapper: one world per scene, layers from JSON, CCD, polled contacts / sensor overlaps, queries, per-body time scale |
| **Combat** | Demo rules on top: hitboxes / hurtboxes, knock-back by mass, i-frames, stun, hit-stop, melee arc |
| **Spawning** | Generic `SpawnQueue` + `SpawnSystem` — new spawn types need no engine change |
| **Pooling** | Scene-owned `PoolManager`, self-contained cleanup pattern |
| **Input** | Named actions bound to keyboard, gamepad and touch simultaneously; virtual joystick on Android |
| **Audio** | Sound and streaming music over named volume buses |
| **Scenes** | Stack-based manager with Push/Pop/Switch and Fade / Slide / Zoom transitions |
| **UI** | Retained widget tree, flex + anchor layout, theming, tweening, multi-touch aware |
| **Platform** | Compile-time platform flags and APK-aware file access |
| **Debug** | F1 colliders · F2 asset status · F3 profiler · F5 config reload (debug builds only) |

## Vendor libraries

| Library | Version | Purpose |
|---|---|---|
| [raylib](https://www.raylib.com) | 5.0 | window, rendering, input, audio, Android backend |
| [EnTT](https://github.com/skypjack/entt) | 3.13.0 | entity component system |
| [Box2D](https://box2d.org) | 3.2.0 | 2D physics (compiled from source by SCons) |
| [spdlog](https://github.com/gabime/spdlog) | 1.13.0 | logging |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.11.3 | JSON parsing |

Game code never calls these directly — everything goes through the engine wrapper layer.

## Layout

```
engine/     engine library — read-only while writing game features
game/
  src/      game code: scenes, entities, AI behaviours, asset IDs, dev bakers
  config/   all tunable data as JSON
  assets/   textures, sounds, fonts, generated placeholders
android/    gradle project + manifest for the APK
scripts/    android build helpers
docs/       guide/ · rules.md · design/ · handoff/
vendor/     third-party libraries
```
