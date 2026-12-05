# 06 — Backlog, open decisions, and the reasoning behind them

Ordered by how much each one constrains future code. Several of these are *decided but not implemented* —
the design work already happened, so don't re-litigate it, just build it.

---

## 1. Run the Android APK on a device  — *build done, launch unproven*

The APK now builds end to end (`scons platform=android` → `./gradlew assembleDebug`) and its contents are
verified: both `.so` files under `lib/arm64-v8a/`, assets under `assets/game/{assets,config}/`. What has
never happened is a launch.

```bash
adb install -r android/build/outputs/apk/debug/MyGame-debug.apk
adb logcat -c && adb logcat | grep -iE 'zhenzhu|raylib|AndroidRuntime|DEBUG'
```
Needs a physical arm64 phone — the AVD on this machine is x86_64. Adding x86_64 as a second ABI (a
second `scons platform=android abi=x86_64` output plus `abiFilters`) would make the emulator usable and
is probably worth it for iteration speed.

First launch is the first execution of: placeholder baking into internal storage, JSON loading out of the
APK, the virtual joystick, safe-area insets, letterboxing at a real aspect ratio, and the focus-change
lifecycle. Expect bugs in that list.

Known missing: no soft keyboard for `UITextInput` (raylib 5.0 has no `ShowSoftKeyboard()`).

---

## 2. Phase 8D — procedural map generation  — *the only unfinished 8-series item*

Current world generation is nested `for` loops painting a Grass square and two Water ponds, plus 50 walls
from a fixed seed (`SpawnWalls`, seed 1337). The tilemap layer beneath it is already chunked, autotiled
and z-ordered, so a generator only has to produce `SetTerrain(layer, x, y, terrain)` calls and then call
`DualGridAutotiler::Bake(layer, registry, area)` over the affected rect.

Design constraints inherited from the existing code:
- generation must be **seeded and reproducible** (the demo already relies on a fixed seed for walls)
- terrain priority drives blending, so a generator picks *terrain types*, never tile IDs
- `TileMap::IsWalkable` already reads passability from `TerrainRegistry`, so pathfinding and collision
  inherit the generated world for free — no extra wiring
- chunk-local generation is the natural unit (`CHUNK_SIZE = 32`), which is also what a future
  streaming/chunk-load system would want

---

## 3. A\* pathfinding  — *interface already stubbed*

`TileMap::GetWalkableNeighbors(x, y)` was written specifically as the graph interface for this and
returns the 4-connected walkable neighbours. What does not exist: the planner, a path component, and an
agent-follow system.

Sketch consistent with the rest of the engine:
```
engine/ecs/components/PathRequest.hpp   { ivec2 goal; bool pending; }
engine/ecs/components/PathResult.hpp    { std::vector<ivec2> waypoints; int index; }
engine/ecs/systems/PathfindingSystem.hpp  consumes PathRequest → fills PathResult (budgeted per frame)
game/src/ai/AIBehaviors.hpp               FollowPath(...) leaf, used by an FSM state
```
`docs/design/pathfinding.md` carries the full design, including the later hierarchical/LOD scheme
(tile → city → world graphs) intended for large worlds with many agents. Do the flat A\* first.

---

## 4. System auto-update — tuple + fold expression  — *decided, not implemented*

**Problem:** `GameplayScene::Update()` hand-lists nine systems, and every new system means editing both
the header (member) and `Update()` (call). The owner wants adding a system to be a one-line change.

**Rejected:** a `SystemScheduler` that registers lambdas in `OnEnter()` — it just moves the list.

**Agreed approach:** declare the systems once, in update order, as a tuple type alias; drive them with a
fold expression.
```cpp
// GameplayScene.hpp — the single place systems are listed
using SystemList = std::tuple<TimerSystem, ScriptSystem, SpawnSystem, SensorSystem, FSMSystem,
                              MovementSystem2D, SolidCollisionSystem, CollisionSystem2D,
                              DamageOnContactSystem>;
SystemList m_Systems;

// GameplayScene.cpp — no system names appear here
std::apply([&](auto&... sys) { (UpdateSystem(sys, m_Registry, dt), ...); }, m_Systems);

template<typename S> void UpdateSystem(S& sys, Registry& reg, float dt) {
    if constexpr (requires { sys.Update(reg, dt); }) sys.Update(reg, dt);
    else                                             sys.Update(reg);
}
```
No existing system class changes — the `if constexpr (requires ...)` handles the mixed
`Update(reg, dt)` / `Update(reg)` signatures. **Caveat:** `SpawnSystem::Register(...)` calls must stay in
`OnEnter()`; that is game wiring, not schedulable boilerplate.

---

## 5. Spatial hash broadphase + cache-friendly iteration  — *designed in `docs/design/performance.md`*

> **Obsolete for collision (2026-12-05):** both systems were deleted in the Box2D port; Box2D has its
> own broadphase. The section is kept for non-physics proximity work.

`CollisionSystem2D` and `SensorSystem` were O(n²) pair tests. With `maxEnemies = 50`, 60 pooled bullets and
50 wall tiles that is already thousands of tests per frame, and the demo is meant to scale up.

Plan:
1. cell size = 2 × max collider radius
2. each frame, rebuild `unordered_map<CellKey, SmallVec<Entity>>` keyed by `{floor(x/cell), floor(y/cell)}`
   (rebuilt, never incrementally updated — no stale entries)
3. test each entity only against its own cell and the 8 neighbours
4. optionally sort entities by cell index before the inner loop; EnTT's sparse sets don't guarantee
   memory order, and sorting pays off above roughly 200 entities

---

## 6. Tile promotion — the tilemap/ECS hybrid  — *designed, not implemented*

99% of tiles should stay pure data (zero ECS overhead). A tile that needs AI, health or triggers gets
**promoted** to an entity:
- `PromoteTile(tileX, tileY, layerIdx)` creates an entity at `TileMap::TileToWorld(x, y)` and attaches
  `TileRef{ tileX, tileY, layerIdx }`
- the tilemap cell is *not* cleared — the renderer keeps drawing it unless the game clears it
- on death, `Health::onDied` calls `SetTerrain(x, y, 0)` (or swaps in a rubble terrain) and destroys the
  entity
- queries: `registry.view<TileRef>()` for all promoted tiles; a scene-side
  `unordered_map<pair<int,int>, entt::entity>` for spatial lookup

This is the intended route to destructible terrain and interactive props, and to the "colony sim"
direction sketched in `docs/design/world-simulation.md`.

---

## 7. Engine/game boundary cleanups  — *small, each independently shippable*

| Task | Effort | Why |
|---|---|---|
| Make `engine/utils/Events.hpp` extensible so game event types don't require an engine edit | S | last violation of "never edit the engine to build a game"; rule 11 of `docs/rules.md` says game events need no engine edit |
| Delete dead stubs `engine/ecs/systems/PhysicsSystem2D.hpp` and `engine/physics/Collider2D.hpp` | XS | they shadow the real files; including the wrong one silently gives you an empty class |
| Add a game-layer `Actions::*` ID header + null-safe `GetAction` | S | `GetAction("move_up")->IsDown()` is a magic string *and* an unchecked null deref |
| Replace `BeginMode2D`/`EndMode2D`/`PI`/`MOUSE_BUTTON_LEFT` in game code with engine equivalents | S | `Renderer2D::BeginCamera/EndCamera` already exist |
| Add an asset-ID overload for sound playback, or fix the docs | S | `SoundPlayer::Play(Assets::SFX_JUMP)` is documented but does not exist |
| ~~Refresh `CLAUDE.md`~~ — done 2026-09-20: rewritten, phase lists replaced by a pointer to this pack | — | — |

---

## 8. Tilemap GPU path and Tiled import  — *deliberately deferred*

`VisualChunk` already carries a `dirty` flag and an R16 index-texture stub for a future shader-based
renderer that would upload a chunk as an index texture and do the tileset lookup on the GPU. The internal
tile format was kept Tiled-compatible on purpose, so a `.tmx` importer can be written later without
changing the runtime structures. Neither is needed until map sizes or terrain counts grow.

---

## 9. Gameplay stubs worth replacing when the demo becomes a game

- player death currently resets HP to 100 in `Health::onDied` — should be a scene transition
- the HUD is one `DrawTextSimple` call in `GameplayScene::Render`, not a `UICanvas`
- there is no pause scene wired to the `pause` action, despite `Push`/`Pop` and `HandleBack` supporting it
- `boss` values exist in `game_config.json` with no boss entity
- `SpawnTypes` has exactly one member (`BULLET`)
