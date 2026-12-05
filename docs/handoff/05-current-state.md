# 05 — Current state

Verified against the working tree on **2026-12-04** (branch `feat/ui-framework`, on top of `09f29ea`).
This is the project's single status file — if another doc disagrees with it, this one is right.
Day-to-day task tracking lives in docket, project **GameEngine** (item `064QXR` for phase 10).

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
| 6 | UI system: canvas/node tree, widgets, layout, theming (rebuilt in 10) | ✅ done |
| 7 | Polish: F1/F2/F3 overlays, F5 hot reload, letterboxing, release stripping, Box2D shape-leak fix | ✅ done |
| 8A | AI: `FSMSystem`, `GOAPSystem`, `UtilityAISystem`, `AIBehaviors`, `DealsDamage`, `Contacts` | ✅ done |
| 8B | `Sensor` + `SolidCollisionSystem` + `WallCollisionSystem`, `WallEntity` | ✅ done |
| 8C | Tilemap: chunks, `DualGridAutotiler`, 5 terrain sheets, `TilemapRenderSystem`, Z-order passes | ✅ done |
| **8D** | **Procedural map generation** | 🔲 **not started** |
| 9 | Android port: `Platform.hpp`, `FileSystem` in the APK, safe area, lifecycle, gradle project | ✅ done, committed in `09f29ea`, launches on a phone |
| **10** | **Touch UI framework: pointers + capture, full-screen UI units, flex + JSON layouts, joystick, radial menu, Java bridge, UI Lab app** | ✅ code done, launches on a phone, **UI Lab device run pending** |

---

## Phase 10 — touch UI framework (branch `feat/ui-framework`)

- `PointerTracker` (finger ids, capture, Android input hook) replaces `VirtualJoystick`.
- UI drawn full screen at native resolution in UI units; anchors + flex layout + JSON layouts
  (`UILayoutLoader`).
- New widgets: `UIJoystick`, `UIRadialMenu`, `UITabs`, `UIToggle`, `UIProgressBar`, `UIBadge`,
  `UIDragDrop`, `UIFloatingText`, `UIPageDots`, `UIRecycleList`; plus `UITween`, `TextureFill`,
  `engine/text/`, `engine/ui/screens/`. All widgets ported to pointer capture.
- Java `ZhenzhuActivity` + `AndroidBridge`: insets, share sheet, Downloads, native text dialog.
- Gradle flavors `game` / `uilab`; UI Lab app lives in `apps/uilab/`.

Guide: [../guide/ui.md](../guide/ui.md).

**`World` (review item A5, 2026-12-05).** `engine/world/World.{hpp,cpp}`: every scene owns a `World`
(registry, pools, systems in phases `Fixed*` / `Frame*`); `GameplayScene` registers its systems by phase
and has no system members. The Box2D world is `World::physics` (physics steps 3–4 done; demo port = step 5). Not yet checked
by running `./build/MyGame` by eye. Guide: [../guide/ecs.md](../guide/ecs.md) § Systems and the World.

---

## Verified

**Linux**
- `scons`, `scons app=uilab` and the CMake targets build with 0 warnings.
- `./build/UILab --selftest`: **27/27** (synthetic multi-touch via `PointerTracker::PushRaw`: slide-off,
  long press, two buttons at once, 5 fingers lifted out of order, joystick + fire, radial menu, scroll vs.
  click).

**Android** (Samsung SM-A175F, Android 16)
- Both APKs build: `android/build/outputs/apk/{game,uilab}/debug/MyGame-<app>-debug.apk`.
- Both apps launch; native 2340×1080 window; camera-cutout inset applied; placeholders bake into
  internal storage.
- The first device run found four bugs, all fixed — see `docs/guide/android.md` items 8–11 (asset
  manager read before `InitWindow`, portrait first surface, raylib write-path prefix, 16 KB page size).

## Still unproven

From the UI Lab run on the phone: real multi-touch, share sheet / Downloads export, and the native text
dialog that replaces the missing soft keyboard. The x86_64 emulator can't run the arm64-only build.

---

## Documentation

| Set | Job |
|---|---|
| `docs/guide/` | how to use the engine as it exists, one file per subsystem |
| `docs/rules.md` | the 12 architectural rules |
| `docs/design/` | designs for things not built: `pathfinding`, `world-simulation`, `performance`, `animation`, `physics-combat` |
| `docs/handoff/` | this pack — orientation, rules + violations, API reference, game layer, state, backlog |

**This file is the single source of project status.** Update it here, not in a second place.

---

## Testing

Two automated tests: `./build/UILab --selftest` (UI, needs a display) and `./build/EngineTests`
(headless, `scons app=tests`; scene manager, collision, resource handles and `World` so far, see `docs/guide/build.md`; ASan
variant via `sanitize=1`). Everything else is "it compiles, then run `./build/MyGame` (or the APK)
and look at it". Budget for manual verification in any plan.
