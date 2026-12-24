# 05 — Current state

Verified against the working tree on **2026-12-23** (branch `feat/anim-stage3`, from `feat/anim-stage2`; neither is merged).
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
| 8A | AI: `FSMSystem`, `GOAPSystem`, `UtilityAISystem`, `AIBehaviors` (`DealsDamage`, `Contacts` since replaced) | ✅ done |
| 8B | `Sensor` + `SolidCollisionSystem` + `WallCollisionSystem`, `WallEntity` — superseded by Box2D (physics step 5) | ✅ done, removed |
| 8C | Tilemap: chunks, `DualGridAutotiler`, 5 terrain sheets, `TilemapRenderSystem`, Z-order passes | ✅ done |
| **8D** | **Procedural map generation** | 🔲 **not started** |
| 9 | Android port: `Platform.hpp`, `FileSystem` in the APK, safe area, lifecycle, gradle project | ✅ done, committed in `09f29ea`, launches on a phone |
| **10** | **Touch UI framework: pointers + capture, full-screen UI units, flex + JSON layouts, joystick, radial menu, Java bridge, UI Lab app** | ✅ code done, launches on a phone, UI Lab rated on the phone (2026-12-14); share / Downloads and text dialog unconfirmed |

---

## Phase 10 — touch UI framework (branch `feat/ui-framework`)

- `PointerTracker` (finger ids, capture, Android input hook) replaces `VirtualJoystick`.
- UI drawn full screen at native resolution in UI units; anchors + flex layout + JSON layouts
  (`UILayoutLoader`).
- New widgets: `UIJoystick`, `UIRadialMenu`, `UITabs`, `UIToggle`, `UIProgressBar`, `UIBadge`,
  `UIDragDrop`, `UIFloatingText`, `UIPageDots`, `UIRecycleList`; plus `UITween`, `TextureFill`,
  `engine/text/`, `engine/ui/screens/`. All widgets ported to pointer capture.
- Java `ZhenzhuActivity` + `AndroidBridge`: insets, share sheet, Downloads, native text dialog.
- Gradle flavors `game` / `uilab` / `animlab` / `animproto`. Test apps: UI Lab `apps/uilab/` (UI + touch only),
  Anim Lab `apps/animlab/` (animation only, split out 2026-12-11), shared harness `apps/labkit/`.

Guide: [../guide/ui.md](../guide/ui.md).

**`World` (review item A5, 2026-12-05).** `engine/world/World.{hpp,cpp}`: every scene owns a `World`
(registry, pools, systems in phases `Fixed*` / `Frame*`); `GameplayScene` registers its systems by phase
and has no system members. The Box2D world is `World::physics`. Not yet checked
by running `./build/MyGame` by eye.

**Animation (`docs/design/animation.md`): stages 1 to 5 and 6a done; test app Anim Lab (`apps/animlab`), playable test case Anim Proto (`apps/animproto`).** Skeleton core + Rig Lab (stage 1),
IK constraints and the procedural stretch / squash layer (stage 4), shared tween core in `engine/tween/`
and effect components (`HitFlash`, `Blink`, `AlphaFade`, `TweenTransform`, `CameraShake`) with the
Effects Lab screen (stage 6a, [../guide/effects.md](../guide/effects.md)). Stage 5
(merged 2026-12-22): controller state machine, skins / skin sets / facings, sockets +
`SocketFollow`, game hooks `game/src/animation/AnimHooks.hpp` (hit window, footstep sound, spawn from a
socket; `AddAnimationSystems`, not wired into `GameplayScene`: the demo has no skeletal character).
Anim Lab screens 3 Controller & Skins and 4 Horse (walk, gallop, jump, bad landing → stumble, struggle, fall, get up); all lab textures redrawn as flat vector art by
`apps/art/make_lab_art.py`. Stage 2 (2026-12-22, branch `feat/anim-stage2`): crossfades that can be interrupted, 4 tracks, bone
masks, additive tracks, controller layers; Anim Lab screen 5 Mixing; new `rig.fighter`; Anim Proto.
Stage 3 (2026-12-23, branch `feat/anim-stage3`): mesh attachments (CPU skinning, up to 4 bones per vertex), deform
timelines, mesh overlay; the fighter's `soft` skins; Anim Lab screen 6 Meshes, a Soft switch in Anim Proto. Left: 6b sprite
clips, 7 authoring, the importer. Animation is verified on the desktop only, by decision: it runs the same code on
Android; skinning time on a phone is unmeasured. Renderer fix: a textured mesh followed by a sprite with the same texture
drew the sprite white (rlgl batch left in TRIANGLES) — `DrawTexturedMesh` now leaves it in QUADS.

**Physics + combat (Box2D v3, `docs/design/physics-combat.md`, 2026-12-05): steps 1–6 done.**
- Step 5, demo port: player, slimes, pellets (solid `bullet` bodies) and wall segments are Box2D bodies;
  input / AI write `CharacterControl`, `ControlSystem` drives the velocity (`Physics::DriveVelocity`);
  slime sensing = `Awareness` (overlap query). Deleted: `SolidCollisionSystem`, `CollisionSystem2D`,
  `SensorSystem`, `WallCollisionSystem`, `MovementSystem2D`, `SolidObject`, `Contacts`, `Sensor`,
  `Velocity2D`, `IsTrigger`. The tilemap builds no bodies (its only layer is walkable).
- Step 6, combat: engine `HitOnce`; game `game/src/combat/` — `Hurtbox`, `Hitbox`, `MeleeArc`,
  `HitboxSystem`, `CombatSystem` (damage, knock-back by mass, i-frames, stun, hit-stop via `TimeScale`),
  values in `game_config.json` `"combat"`. Shotgun pellets knock slimes back; slimes hurt the player on
  contact (0.6 s i-frames); `attack` (J / pad X) swings a melee arc. `DamageOnContactSystem` /
  `DealsDamage` deleted.
- Tests: `tests/DemoTests.cpp`, `tests/CombatTests.cpp` (headless, real config). Guides:
  [../guide/physics.md](../guide/physics.md), [../guide/combat.md](../guide/combat.md).
- **Not checked by eye yet** (`./build/MyGame` / the APK not run): the feel of knock-back, hit-stop and
  the numbers in `"combat"` need a play session. No `attack` touch binding on Android yet.
- Hit feedback (2026-12-11 merge): `CombatFeedback` flashes every hit target, blinks the player through
  its i-frames and shakes the camera (`game_config.json` `"feedback"`; [../guide/combat.md](../guide/combat.md#feedback)).
- Left: tilemap bodies for solid tile layers (design §5), a skeletal character in the demo (the
  animation hooks exist, stage 5), enemy projectiles, death effects / hit sparks / damage numbers. Guide: [../guide/ecs.md](../guide/ecs.md) § Systems and the World.

---

## Verified

**Linux**
- `scons`, `scons app=uilab`, `scons app=animlab`, `scons app=tests` and the CMake targets build with
  0 warnings (2026-12-11).
- `./build/AnimLab --selftest`: **148/148** (2026-12-23) (Rig Lab: pose, events, IK drag, bend,
  stretch, squash; Effects Lab: easing, flash, fade, blink, pop, shake; Controller & Skins: states,
  hooks, facings, mirror, skins, socket; Horse: gait order, support, suspension, jump, bad landing, get up, hooves never below ground; Mixing; Meshes).
- `./build/AnimProto --selftest`: **27/27** (2026-12-23): walk, run, attack while running, hits, fall, get up, crowd of 30.
- `./build/EngineTests`: **155/155**, also with `sanitize=1` (2026-12-23) (controller, hooks, lab rigs load).
- `./build/UILab --selftest`: **88/88** (2026-12-23; was 27/27 at phase 10) (synthetic multi-touch via `PointerTracker::PushRaw`: slide-off,
  long press, two buttons at once, 5 fingers lifted out of order, joystick + fire, radial menu, scroll vs.
  click).

**Android** (Samsung SM-A175F, Android 16)
- Both APKs build: `android/build/outputs/apk/{game,uilab}/debug/MyGame-<app>-debug.apk`.
- Both apps launch; native 2340×1080 window; camera-cutout inset applied; placeholders bake into
  internal storage.
- The first device run found four bugs, all fixed — see `docs/guide/android.md` items 8–11 (asset
  manager read before `InitWindow`, portrait first surface, raylib write-path prefix, 16 KB page size).

## Still unproven

On the phone: share sheet / Downloads export, and the native text dialog that replaces the missing soft
keyboard. (Multi-touch was confirmed by the UI Lab run on 2026-12-14: all 16 screens rated Works.) The x86_64 emulator can't run the arm64-only build.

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

Four automated tests: `./build/UILab --selftest` (UI + touch, needs a display), `./build/AnimLab
--selftest` (animation, needs a display), `./build/AnimProto --selftest` (playable, needs a display) and `./build/EngineTests`
(headless, `scons app=tests`; scene manager, resource handles, `World`, Box2D wrapper, the demo's
simulation, combat and animation — 155 tests, see `docs/guide/build.md`; ASan
variant via `sanitize=1`). Everything else is "it compiles, then run `./build/MyGame` (or the APK)
and look at it". Budget for manual verification in any plan.
