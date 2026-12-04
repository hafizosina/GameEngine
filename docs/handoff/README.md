# Zhenzhu Engine — Handoff Pack

**Snapshot taken:** 2026-09-20 · branch `main` · HEAD `0ee260c` · working tree **dirty** (33 modified, 9 deleted, 10 untracked paths)

This folder is a complete context transfer for a new assistant or collaborator. Each file stands alone;
paste whichever ones the task needs. If you only paste one, paste this file plus `05-current-state.md`.

| File | Read it when you need… |
|---|---|
| [01-orientation.md](01-orientation.md) | What the project is, how to build and run it, repo layout, boot/frame order |
| [02-rules.md](02-rules.md) | The rules all code must follow — **and the places the codebase already breaks them** |
| [03-engine-reference.md](03-engine-reference.md) | Subsystem-by-subsystem API reference with real signatures |
| [04-game-layer.md](04-game-layer.md) | How the demo game is actually built on the engine (entities, scenes, config) |
| [05-current-state.md](05-current-state.md) | Phase status, uncommitted work, Android build reality, documentation drift |
| [06-backlog.md](06-backlog.md) | Open design decisions and planned work, with the reasoning behind each |

---

## Executive summary

**Zhenzhu Engine** is a hand-written 2D game engine in **C++20** (namespace `Zhenzhu`), built with **SCons**,
sitting on raylib 5.0 / EnTT 3.13 / Box2D 2.4.1 / spdlog 1.13 / nlohmann_json 3.11.3. It produces a static
library `libzhenzhu-engine.a` plus a demo game binary `build/MyGame`. It is 2D only — a hard, permanent
product constraint.

The engine is **feature-complete through phase 9**: core/data/assets/resources/async/pool, ECS + physics,
renderer + input, scenes + audio, a full retained-mode UI, debug tooling, three AI paradigms (FSM, GOAP,
Utility), a chunked autotiling tilemap, and an Android port layer. A demo game runs on top of it: a
top-down shooter with a shotgun player, FSM slime enemies, pooled bullets, walls, and a 100×100 autotiled
ground map.

**The two things that matter most right now:**

1. **All of Phase 9 (Android) is written but uncommitted.** 28 modified files and the whole of `android/`,
   `scripts/`, `engine/platform/`, and the touch input layer are untracked. The Linux build is green;
   nothing is in git history.
2. **The APK has never been built.** The prerequisites the docs list as blockers are now *mostly satisfied*
   (NDK installed, gradle wrapper generated, raylib + box2d cross-compiled for arm64-v8a), but
   `scons platform=android` has not been run since, `android/jni/arm64-v8a/` is empty, and the installed
   NDK is **30.0.14904198** while every doc and script still assumes **26.3.x**.

**Documentation:** restructured on 2026-09-20 into four sets — `docs/guide/` (how to use what exists),
`docs/rules.md` (the 12 architectural rules), `docs/design/` (designed but not built), and this pack.
The old `docs/devlog/` phase records were deleted; git history is the development log. `CLAUDE.md` was
rewritten to match reality. **This pack's `05-current-state.md` is the single status file** — if any
other document disagrees with it, it is the one that is wrong.

## The 60-second mental model

```
main.cpp → Application.Init("game") → boots 14 subsystems in a fixed order, registers each in ServiceLocator
         → SceneManager.Switch(SplashScene)
         → Application.Run() → fixed frame order → SceneManager drives the active Scene
                                                   Scene owns a Registry (EnTT) + its systems + its camera

Everything the game needs it gets from ServiceLocator::Get<T>().
Everything the game configures lives in game/config/*.json.
Everything the game loads it loads by ID constant, never by path.
Behaviour comes from which components an entity has; logic lives only in systems.
```
