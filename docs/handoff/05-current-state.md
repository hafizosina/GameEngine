# 05 — Current state

Everything here was verified against the working tree on **2026-09-20** (branch `main`, HEAD `0ee260c`).
This is the project's single status file — if another doc disagrees with it, this one is right.

---

## Phase status

| Phase | Focus | Status |
|---|---|---|
| 0 | Foundation, SCons, `Application` lifecycle, `Logger`, `ServiceLocator` | ✅ done |
| 1 | Data/config layer: `DataManager` + 6 DBs, `Serializer`, `EventBus`, `Math2D`, `UUID` | ✅ done |
| 2 | Asset pipeline: `AssetTracker`, `ResourceManager`, loaders, `AsyncManager` | ✅ done |
| 3 | `Renderer2D`, `Camera2D`, `InputManager`, `DebugDraw2D` | ✅ done |
| 4 | ECS (`Registry`, components, systems), Box2D physics, `ObjectPool` | ✅ done |
| 5 | `SceneManager`, transitions, `AudioManager` | ✅ done |
| 6 | UI system: canvas/node tree, 7 widgets, layout, theming, animation | ✅ done |
| 7 | Polish: F1/F2/F3 overlays, F5 hot reload, letterboxing, release stripping, Box2D shape-leak fix | ✅ done |
| 8A | AI: `FSMSystem`, `GOAPSystem`, `UtilityAISystem`, `AIBehaviors`, `DealsDamage`, `Contacts` | ✅ done |
| 8B | `Sensor` + `SolidCollisionSystem` + `WallCollisionSystem`, `WallEntity` | ✅ done |
| 8C | Tilemap: chunks, `DualGridAutotiler`, 5 terrain sheets, `TilemapRenderSystem`, Z-order passes | ✅ done |
| **8D** | **Procedural map generation** | 🔲 **not started** |
| 9A | `Platform.hpp`, `FileSystem`, `Window::SafeArea` / `SetOrientation` | ✅ code done |
| 9B | `Touch.hpp`, `VirtualJoystick`, `TouchBind` on `InputAction`, touch keybinds | ✅ code done |
| 9C | `SConstruct` android branch, `android/` gradle project, build scripts | ✅ code done |
| 9D | Asset pipeline inside the APK (`ReadFile` via `LoadFileData`, writes to internal storage) | ✅ code done |
| 9E | Letterbox scaling, safe area, multi-touch through every widget | ✅ code done |
| 9F | Lifecycle: focus pause/resume, back button, `SetExitKey(KEY_NULL)` | ✅ code done |

"code done" means it compiles and runs on Linux and the logic is written; **none of phase 9 has been
executed on a device**, because the APK has never been produced.

---

## Git state — phase 9 and the docs rework are entirely uncommitted

Nothing of phase 9 exists in git history. As of this snapshot:

- **33 modified files** (+664/−718) — the phase-9 engine work, plus `CMakeLists.txt` and the rewritten
  `CLAUDE.md` / `README.md`
- **9 deletions staged** (−3,854 lines) — the old `docs/devlog/` and `docs/Note.md`
- **1 rename staged** — `docs/GameEngineRules.md` → `docs/rules.md`
- **untracked:** `android/`, `scripts/`, `engine/platform/`, `engine/input/Touch.hpp`,
  `engine/input/VirtualJoystick.{hpp,cpp}`, `docs/README.md`, `docs/design/`, `docs/guide/android.md`,
  `docs/handoff/`

The phase-9 engine changes span: `SConstruct`, `.gitignore`, `AssetTracker.cpp`, `Application.{hpp,cpp}`,
`Window.{hpp,cpp}`, `KeybindDB.hpp`, `InputAction.hpp`, `InputManager.{hpp,cpp}`, `Renderer2D.{hpp,cpp}`,
`Scene.hpp`, `SceneManager.{hpp,cpp}`, `UIContext.hpp`, `UISystem.cpp`, `UICanvas.cpp`,
`UIButton.{hpp,cpp}`, `UIScrollView.cpp`, `UISlider.cpp`, `UITextInput.{hpp,cpp}`, `Serializer.hpp`,
`keybinds.json`.

Last successful Linux build artifacts (`build/MyGame`, `build/libzhenzhu-engine.a`) are dated
**2026-05-16**, as are the cross-compiled Android vendor libs — active work stopped around mid-May and
resumed 2026-09-20 with a docs/tooling pass only. No engine logic changed in that session.

**Recommended first action: commit.** Four sub-phases of engine work plus the entire docs restructure
currently live only in the working tree.

---

## Android build — what is actually done

The blockers listed in the old phase-9 devlog (since deleted) and in the older memory notes were **out of date**;
most were cleared on 2026-05-16. Verified state now:

| Prerequisite | State | Evidence |
|---|---|---|
| Android NDK installed | ✅ but **version 30.0.14904198** | `~/Android/Sdk/ndk/30.0.14904198` |
| `android/local.properties` | ✅ created | `sdk.dir=/home/zhenzhu/Android/Sdk`, `ndk.dir=.../ndk/30.0.14904198` |
| Gradle wrapper | ✅ `gradlew`, `gradlew.bat`, `gradle-wrapper.jar` present | `distributionUrl=...gradle-8.4-bin.zip` |
| raylib cross-compiled | ✅ 12.7 MB | `vendor/raylib/android/arm64-v8a/libraylib.a` |
| box2d cross-compiled | ✅ 2.3 MB | `vendor/box2d/android/arm64-v8a/libbox2d.a` |
| `libgame.so` built | ❌ | `android/jni/arm64-v8a/` contains only `.gitkeep` |
| APK assembled | ❌ | no `.apk` anywhere under `android/build/` |
| Run on a device | ❌ | never |

### What it took to get there (2026-09-20)
Four fixes, all now in the tree — see `docs/guide/android.md` for the detail:
1. `SConstruct` auto-detects the NDK and errors clearly if the toolchain is missing (the original failure
   was just an unset `ANDROID_NDK_HOME` falling back to `/opt/android-ndk`).
2. `FMT_CONSTEVAL=` on the Android branch — NDK 30's clang 21 rejects spdlog 1.13's bundled-fmt
   `consteval` format-string checking.
3. `-u ANativeActivity_onCreate` — the entry point lives in `libraylib.a`'s glue member and was never
   pulled in; the app would have built fine and died at launch.
4. Gradle: wrapper retargeted to the locally cached **8.14**, `compileSdk`/`targetSdk` **36** (the only
   platform installed) with `android.suppressUnsupportedCompileSdk=36` for AGP 8.2.2, invalid
   `res/mipmap-*/PLACEHOLDER` files removed, and a `stageGameAssets` copy task so the APK mirrors the
   desktop path layout.

### Still unproven
Everything after "the APK exists". First launch, touch input, safe-area insets, letterboxing on a real
screen, and runtime placeholder baking into internal storage have never executed. Testing needs a
physical phone, or a second ABI for the x86_64 emulator.

### Known Android functional gap
`UITextInput` cannot raise the soft keyboard — raylib 5.0 exposes no `ShowSoftKeyboard()`. Text input on
device is effectively unusable until that is worked around (a JNI call through the NativeActivity, or a
custom on-screen keyboard widget).

---

## Documentation — restructured 2026-09-20

The docs used to contradict each other (a stale phase table in `CLAUDE.md`, a phase checklist ticking a
pause menu that was never written, three overlapping tilemap documents). They were reorganised into four
sets with one job each:

| Set | Job |
|---|---|
| `docs/guide/` | how to use the engine as it exists — 16 files, one per subsystem (`android.md` is new) |
| `docs/rules.md` | the 12 architectural rules (was `docs/GameEngineRules.md`) |
| `docs/design/` | designs for things not built: `pathfinding`, `world-simulation`, `performance` |
| `docs/handoff/` | this pack — orientation, rules + violations, API reference, game layer, state, backlog |

`docs/devlog/` was deleted entirely (9 files, ~4,800 lines): the phase records were either superseded by
the guides, duplicated by other files, or falsely ticked. Git history is the development log. Anything
forward-looking in them was extracted into `docs/design/` first. `CLAUDE.md` was rewritten from 603 lines
of stale per-phase file lists down to rules, orientation and pointers.

**This file is now the single source of project status.** Update it here, not in a second place.

---

## What builds, right now

- `scons debug=1` on Linux: **green** as of the last SCons build on 2026-05-16 (`-Wall -Wextra -Wpedantic`).
- CLion / CMake build: **green, verified 2026-09-20.** It was broken until then — `CMakeLists.txt` never
  got `engine/platform/*.cpp`, so `FileSystem.cpp` was never compiled and the link failed on
  `FileSystem::Exists` / `ResolvePath` / `ReadFile` / `VirtualJoystick`. Fixed by adding that glob plus
  `CONFIGURE_DEPENDS` to both globs. Remember: **`SConstruct` is the real build**, CMake is for the IDE
  only — keep the two in sync when adding a directory.
- `scons platform=android`: **never run since the NDK was installed.** Unknown.
- There are no automated tests in this project — verification is "it compiles, then run `./build/MyGame`
  and look at it". Budget for manual verification in any plan.
