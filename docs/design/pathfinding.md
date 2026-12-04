# Design — Pathfinding

> **Status: not implemented.** This is a design note, not a description of existing code.
> Extracted from the old `docs/devlog/phase8-plan.md` (phases 8D/8E), which has been removed.

The tilemap already exposes the graph interface this design needs:

```cpp
bool  TileMap::IsWalkable(int tileX, int tileY) const;
std::vector<ivec2> TileMap::GetWalkableNeighbors(int tileX, int tileY) const;   // 4-connected
Vec2  TileMap::TileToWorld(int, int) const;
ivec2 TileMap::WorldToTile(Vec2) const;
```
Nothing else in the engine needs to change to start.

---

## Stage 1 — tile A\* with per-agent movement costs

The agent, not the tile, decides what is passable and how expensive it is. A tile carries a base move
cost; the agent multiplies it.

```cpp
// engine/ecs/components/PathfindingAgent.hpp
struct PathfindingAgent {
    float waterMult     = 999.f;   // 1.0 = normal, 2.0 = half speed, 999 = impassable
    float deepWaterMult = 999.f;
    float mudMult       = 2.0f;
    float roadMult      = 0.6f;
    float forestMult    = 1.5f;
    float hazardMult    = 1.5f;    // crossable but penalised

    bool canOpenDoors        = false;
    bool canBreakWalls       = false;   // needs hasDestructionWeapon too
    bool hasDestructionWeapon= false;
    bool isFlying            = false;   // ignores terrain cost; only solid ceilings block

    float GetMult(uint16_t tileFlags) const;
    bool  CanPass(uint16_t tileFlags) const;
};
```
The same component expresses very different units:

| Unit | Settings |
|---|---|
| Boat | `waterMult 0.8`, `deepWaterMult 1.0`, `mudMult 999` (cannot leave water) |
| Horse | `mudMult 3.0`, `roadMult 0.4` |
| Soldier with key | `canOpenDoors = true` → door tiles become passable |
| Siege unit | `canBreakWalls + hasDestructionWeapon` → wall cost 5.0, slow but possible |
| Bird | `isFlying = true` |

### Path result — fixed array, no per-path allocation
```cpp
// engine/ecs/components/Path.hpp
struct Path {
    static constexpr int MAX_WAYPOINTS = 256;   // ~128 tiles of straight travel after smoothing
    Vec2 waypoints[MAX_WAYPOINTS];
    int  count = 0, current = 0;
    bool complete = false, failed = false, pending = false;
};
```

### The system — queued and frame-budgeted
```cpp
// engine/ecs/systems/PathfindingSystem.hpp
struct PathRequest { entt::entity entity; Vec2 goal; int navLevel = 0; };

class PathfindingSystem {
public:
    int  maxPathsPerFrame = 20;
    void RequestPath(entt::entity, Vec2 goal, int navLevel = 0);
    void Update(Registry&, float dt);
private:
    std::deque<PathRequest> m_Queue;
    bool AStar(Vec2 start, Vec2 goal, const PathfindingAgent&, const TileMap&, Path& out);
    void Smooth(Path&, const TileMap&);     // funnel / string-pulling
};
```
**The budget is the point.** If 200 units re-path on the same frame, a cap of 20 drains the queue over
10 frames while units keep following their previous path. Never run A\* synchronously per entity per
frame.

New files: `engine/pathfinding/AStar.hpp`, `engine/ecs/components/{PathfindingAgent,Path}.hpp`,
`engine/ecs/systems/PathfindingSystem.hpp`.

**Done when:** a land unit routes around water; a boat routes through it; a soldier without a key cannot
cross a door tile and with one can; 200 simultaneous requests leave frame time flat.

---

## Stage 2 — hierarchical (LOD) pathfinding

Only worth building if the world grows past a single loaded area. Three resolutions:

```
World map  → NavGraph, nodes = cities / road junctions
City map   → NavGraph, nodes = district gates, landmarks
Detail map → tile-grid A* within loaded chunks
```
Village A → City B → Blacksmith resolves as: world A\* gives `[VillageA_Exit → RoadNode_3 →
CityB_Gate]`; on arrival, city A\* gives `[CityB_Gate → MarketDistrict → Blacksmith_Block]`; on arrival,
tile A\* gives the final steps. Expensive tile-level search stays local.

```cpp
// engine/pathfinding/NavGraph.hpp
struct NavNode { int id; Vec2 worldPos; std::string label; };
struct NavEdge { int from, to; float baseCost; uint16_t requiredFlags; };  // e.g. hasShip for sea routes
struct NavGraph { std::vector<NavNode> nodes; std::vector<NavEdge> edges; int navLevel; };

struct HierarchicalPath {
    std::vector<int> worldRoute; int worldIdx = 0;
    std::vector<int> cityRoute;  int cityIdx  = 0;
    Path detailPath;
    int  currentLevel = 2;      // 2 = world, 1 = city, 0 = detail
    bool complete = false;
};
```

---

## Stage 3 — view modes (pairs with stage 2)

| Mode | Camera | Renders | Pathfinding level |
|---|---|---|---|
| `Player` | tight follow | tile chunks + entities + HUD | detail (tile A\*) |
| `City` | city overview | city NavGraph, buildings, districts | city NavGraph |
| `World` | world map | world NavGraph, cities, territories, roads | world NavGraph |

```cpp
// engine/scene/ViewMode.hpp
enum class ViewMode { Player, City, World };

class ViewModeController {
public:
    void SetMode(ViewMode, float transitionSec = 0.5f);
    ViewMode GetMode() const;
    void Update(Camera2D&, float dt);        // animates the zoom transition
private:
    float m_PlayerZoom = 1.0f, m_CityZoom = 0.15f, m_WorldZoom = 0.02f;   // from game_config.json
};
```
`SceneManager` is untouched — a view mode only changes which render layers draw and which nav level
agents use. Switching is bound to `view_player` / `view_city` / `view_world` actions in `keybinds.json`.
