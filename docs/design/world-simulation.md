# Design — Hybrid tilemap/ECS world simulation

> **Status: not implemented.** Design notes extracted from the removed `docs/Note.md` and
> `docs/devlog/phase8-plan.md`. The direction is a colony-sim style world where terrain is
> diggable, buildable and destructible.

## The core idea — promotion

99% of tiles stay pure data in the chunk grid: one `TerrainType` byte, O(1) lookup, zero ECS overhead.
A tile becomes an entity only when it needs something an entity has — health, a work order, AI, a
trigger.

```
Dense grid        stores TerrainType only → rendering + pathfinding read it directly
Promotion         a tile that is damaged / assigned a job / made interactive becomes an entity
Demotion          once it is static again, the entity is destroyed and its state baked back into the grid
```

**Promote:**
- game code calls a helper, e.g. `PromoteTile(tileX, tileY, layerIdx)`
- it creates an entity positioned at `TileMap::TileToWorld(tileX, tileY)`
- it attaches `TileRef { tileX, tileY, layerIdx }` so the entity knows which cell it represents
- the grid cell is **not** cleared — the renderer keeps drawing it unless the game clears it

**Demote / destroy:**
- `Health::onDied` calls `SetTerrain(x, y, 0)` to erase the cell, or swaps in a rubble terrain
- then destroys the entity normally

**Query:**
- all promoted tiles: `registry.view<TileRef>()`
- by coordinate: a scene-side `std::unordered_map<std::pair<int,int>, entt::entity>` keyed by tile coord

## Terrain prototypes

Each `TerrainType` (Log Wall, Stone Floor, …) is represented once as a **prototype entity** holding the
static data for that kind of tile — `MaxHealth`, `Beauty`, tileset, work cost. A promoted tile copies or
references its prototype instead of duplicating the numbers per cell.

This keeps three layers distinct:
| Layer | Holds | Cost |
|---|---|---|
| Grid cell | `TerrainType` id | 1 byte per tile |
| Prototype entity | static per-type stats | one entity per terrain type |
| Promoted entity | per-cell dynamic state (`Health`, `WorkJob`, …) | only while it matters |

## Why this shape

The alternative — an entity per tile — dies at colony scale: a 100×100 map is 10,000 entities before
anything interesting happens, and every system pays for them. The alternative in the other direction —
everything in the grid — means terrain cannot have behaviour. Promotion keeps the common case free and
the rare case fully capable.

## Prerequisites already in place

- chunked storage with per-chunk dirty flags (`DataChunk` / `VisualChunk`)
- `DualGridAutotiler::Bake(layer, registry, area)` can re-bake just the affected rect after an edit
- `TileMap::IsWalkable` reads passability from the terrain registry, so destroyed or built terrain
  changes pathfinding for free
- `Health::onDied` already supports arbitrary cleanup callbacks

## Open questions

- where `PromoteTile` lives: engine (generic, needs a `TileRef` component in `engine/ecs/components/`) or
  game (keeps the engine ignorant of the pattern). Engine is probably right — `TileRef` is pure data.
- whether demotion is automatic (a system watching for "no dynamic components left") or explicit
- how work orders (dig, build) are queued and assigned — that is a job-system design, not written yet
