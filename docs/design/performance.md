# Design — Performance work not yet done

> **Status: none of this is implemented.** Design notes extracted from the removed
> `docs/Note.md` and `docs/devlog/phase8b-tilemap.md`, plus a decision taken in conversation.

---

## 1. Spatial hash broadphase

> **Obsolete for collision (2026-12-05):** `CollisionSystem2D` and `SensorSystem` were deleted with the
> Box2D port; Box2D's dynamic-tree broadphase does this job. Kept for non-physics proximity queries.

`CollisionSystem2D` and `SensorSystem` both did O(n²) pair tests. With 50 enemies, 60 pooled bullets and
50 wall tiles that is already thousands of tests per frame, and the target is colony-sim scale.

Per frame:
1. cell size = 2 × the largest collider radius
2. for every entity with a `Collider2D`, compute `{ floor(x / cell), floor(y / cell) }`
3. insert into `std::unordered_map<CellKey, SmallVec<Entity>>` — **rebuilt every frame**, never updated
   incrementally, so there are no stale entries
4. test each entity only against its own cell and the 8 neighbours

Large open worlds with hundreds of enemies drop from thousands of pair tests to tens.

## 2. Cache-friendly entity ordering

EnTT sparse sets do not guarantee that component storage matches iteration order, so random access to
`Transform2D` during pair tests is cache-unfriendly at scale. Before the collision inner loop, sort
entities by grid cell index so entities in the same cell sit adjacent in memory. EnTT's `sort()` rewrites
the sparse-set order for that component: a one-off per-frame cost that pays for itself above roughly 200
entities.

## 3. System auto-update — tuple + fold expression

**Problem:** `GameplayScene::Update()` hand-lists its systems, so adding one means editing the header
*and* the update body.

**Rejected:** a `SystemScheduler` that registers lambdas in `OnEnter()` — that just moves the list.

**Chosen:**
```cpp
// Scene header — the one place systems are declared, in update order
using SystemList = std::tuple<TimerSystem, ScriptSystem, SpawnSystem, SensorSystem, FSMSystem,
                              MovementSystem2D, SolidCollisionSystem, CollisionSystem2D,
                              DamageOnContactSystem>;
SystemList m_Systems;

// Scene body — no system names appear
std::apply([&](auto&... sys) { (UpdateSystem(sys, m_Registry, dt), ...); }, m_Systems);

template<typename S> void UpdateSystem(S& sys, Registry& reg, float dt) {
    if constexpr (requires { sys.Update(reg, dt); }) sys.Update(reg, dt);
    else                                             sys.Update(reg);
}
```
No existing system class changes — `if constexpr (requires ...)` absorbs the mixed
`Update(reg, dt)` / `Update(reg)` signatures. `SpawnSystem::Register(...)` calls stay in `OnEnter()`;
that is game wiring, not schedulable boilerplate.

## 4. Tilemap GPU path

`VisualChunk` already carries a `dirty` flag and the R16 index-texture stub for this. One draw call per
chunk: upload `tiles[32][32]` as an R16F texture, bind the tileset atlas, draw a chunk quad, and do the
atlas lookup in the fragment shader.

```glsl
// tilemap.frag — sketch
uniform sampler2D u_indexTex;     // 32×32 R16F — TileIDs from VisualChunk
uniform sampler2D u_tilesetTex;   // atlas
uniform vec2      u_tilesetSize;  // (cols, rows)

void main() {
    vec2  tileIdx2 = floor(v_texCoord * vec2(CHUNK_SIZE));
    float tileID   = texture(u_indexTex, (tileIdx2 + 0.5) / CHUNK_SIZE).r;
    if (tileID < 1.0) discard;
    vec2  within   = fract(v_texCoord * vec2(CHUNK_SIZE));
    float id1      = tileID - 1.0;
    vec2  cell     = vec2(mod(id1, u_tilesetSize.x), floor(id1 / u_tilesetSize.x));
    fragColor      = texture(u_tilesetTex, (cell + within) / u_tilesetSize);
}
```
Not needed until map size or terrain count makes the current per-tile CPU draw loop the bottleneck.

## 5. Tiled import

The internal format was kept Tiled-compatible on purpose — layer names match, TileIDs are 1-based, draw
order is preserved. A `.tmx`/JSON loader maps straight onto the runtime structures:
```
TiledImporter::Load("map.tmx") → TileMap
    layers   → one TileLayer each
    tilesets → TerrainRegistry entries
    tile GIDs→ SetTerrain() / SetTile() calls
```
