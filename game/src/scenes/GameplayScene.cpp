#include "scenes/GameplayScene.hpp"
#include "entities/BulletEntity.hpp"
#include "assets/SpawnTypes.hpp"
#include "core/ServiceLocator.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/DebugDraw2D.hpp"
#include "resources/ResourceManager.hpp"
#include "input/InputManager.hpp"
#include "data/DataManager.hpp"
#include "utils/Logger.hpp"
#include "utils/Math2D.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/systems/CollisionSystem2D.hpp"
#include "ecs/systems/DamageOnContactSystem.hpp"
#include "ecs/systems/FSMSystem.hpp"
#include "ecs/systems/InterpolationSystem.hpp"
#include "ecs/systems/MovementSystem2D.hpp"
#include "ecs/systems/PhysicsStepSystem.hpp"
#include "ecs/systems/ScriptSystem.hpp"
#include "ecs/systems/SensorSystem.hpp"
#include "ecs/systems/SolidCollisionSystem.hpp"
#include "ecs/systems/SpawnSystem.hpp"
#include "ecs/systems/TimerSystem.hpp"
#include "systems/EnemySpawnerSystem.hpp"
#include "physics/PhysicsConfig.hpp"
#include "tilemap/DualGridAutotiler.hpp"
#include "assets/AssetIDs.hpp"
#include "assets/TerrainIDs.hpp"
#include "platform/Platform.hpp"
#include "ui/UISystem.hpp"
#include "ui/widgets/UIJoystick.hpp"
#include <random>
#include <cmath>

namespace Zhenzhu {

void GameplayScene::OnEnter()
{
    LOG_INFO("Entering GameplayScene");
    auto* rm = ServiceLocator::Get<ResourceManager>();
    auto* dm = ServiceLocator::Get<DataManager>();

    int   maxEnemies    = dm->gameConfig.GetInt  ("gameplay.maxEnemies",         50);
    float spawnInterval = dm->gameConfig.GetFloat("gameplay.enemySpawnInterval", 1.f);
    float spawnRadius   = dm->gameConfig.GetFloat("gameplay.enemySpawnRadius",   1000.f);
    int   poolSize      = dm->gameConfig.GetInt  ("gameplay.bulletPoolSize",     30);

    m_Player = CreatePlayer(m_Registry, rm);

    m_World.pools.Register<Bullet>("bullets", poolSize);

    // Systems, by phase; within a phase they run in the order added. World::FixedUpdate snapshots
    // Interpolation before the fixed phases (Scene's default FixedUpdate).
    // Per frame: input is read once per frame ("pressed this frame" would be missed or doubled in
    // a fixed step). Update() runs the HUD and camera first, then these.
    m_World.Add<ScriptSystem>(Phase::FrameInput);           // player input → velocity, SpawnQueue
    m_World.Add<SpawnSystem> (Phase::FrameInput).Register(   // dispatches spawn requests (bullets)
        SpawnTypes::BULLET,
        [this, rm](Registry& reg, entt::entity, Vec2 origin, Vec2 direction) {
            CreateBullet(reg, rm, m_World.pools, origin, direction);
        });
    // Fixed step: simulation.
    m_World.Add<EnemySpawnerSystem>(Phase::FixedControl, rm, spawnInterval, maxEnemies, spawnRadius);
    m_World.Add<SensorSystem>         (Phase::FixedControl);    // sensor hits first
    m_World.Add<FSMSystem>            (Phase::FixedControl);    // AI reads sensors, decides velocity
    m_World.Add<MovementSystem2D>     (Phase::FixedPhysics);
    m_World.Add<SolidCollisionSystem> (Phase::FixedPhysics);
    // Box2D world: ready, but no demo entity has a RigidBody2D yet (physics step 5 ports them),
    // so the custom collision systems above still do all the work.
    m_World.physics.Init(LoadPhysicsSettings(dm->gameConfig));
    m_World.Add<PhysicsStepSystem>    (Phase::FixedPhysics);
    m_World.Add<CollisionSystem2D>    (Phase::FixedContacts);   // Contacts for triggers
    m_World.Add<DamageOnContactSystem>(Phase::FixedGameplay);
    m_World.Add<TimerSystem>          (Phase::FixedGameplay);   // bullet lifetimes, cooldowns

    SetupTilemap();
    SpawnWalls();

    auto* renderer = ServiceLocator::Get<Renderer2D>();
    float hw = renderer->GetGameWidth() * 0.5f;
    float hh = renderer->GetGameHeight() * 0.5f;
    auto& pTrans = m_Registry.Get<Transform2D>(m_Player);
    m_Camera.Init(pTrans.position, {hw, hh}, 1.f);

    BuildHud();
}

void GameplayScene::BuildHud()
{
    // Floating move stick over the left half of the screen. It publishes the "move" virtual
    // axis, which the move_* actions read through their "joystick_*" touch bindings.
    // Desktop has a keyboard, so the HUD is only shown on touch devices.
    auto* stick = m_Hud.Add<UIJoystick>();
    stick->name = "move_stick";
    stick->SetAnchors({0.f, 0.f}, {0.5f, 1.f}, {0.f, 0.f});
    stick->idlePosition = {0.3f, 0.7f};
    m_Hud.visible = Platform::IsAndroid;
}

void GameplayScene::OnExit()
{
    LOG_INFO("Exiting GameplayScene");
    // Systems (the spawn handler captures `this`), then every entity (pooled bullets included),
    // then the pools: nothing is left pointing into a destroyed pool.
    m_World.Clear();
    m_Player = entt::null;
    m_Hud.RemoveAllChildren();
}

void GameplayScene::Update(float dt)
{
    // Per frame, after the fixed steps: HUD, camera, then the World's frame phases (input, spawns).
    // HUD first: the joystick writes the move axis the player script reads below, and captures its
    // finger so gameplay ignores it.
    if (m_Hud.visible) {
        auto ctx = ServiceLocator::Get<UISystem>()->MakeContext(
            ServiceLocator::Get<Renderer2D>(), ServiceLocator::Get<InputManager>());
        m_Hud.Update(ctx, dt);
    }

    if (m_Registry.IsValid(m_Player)) {
        auto* renderer = ServiceLocator::Get<Renderer2D>();
        auto* input    = ServiceLocator::Get<InputManager>();
        float alpha    = m_World.Alpha();

        // Follow where the player is drawn (interpolated), or the camera judders against it.
        m_Camera.Follow(InterpolationSystem::Position(m_Registry, m_Player, alpha), 6.f, dt);

        // Aim follows the mouse, or on touch the newest finger the HUD didn't capture (never the
        // joystick finger). No free pointer: keep the last aim.
        // Camera works in game space (the letterboxed render target), not device pixels.
        Vec2 aimScreen;
        if (input->Pointers().FreeAimScreenPos(aimScreen))
            m_Registry.Get<AimPosition>(m_Player).world =
                m_Camera.ScreenToWorld(renderer->ScreenToGame(aimScreen));
    }
    m_Camera.Update(dt);

    m_World.Update(dt);   // FrameInput: ScriptSystem, SpawnSystem
}

void GameplayScene::Render()
{
    auto* renderer = ServiceLocator::Get<Renderer2D>();
    int gameW = renderer->GetGameWidth();
    int gameH = renderer->GetGameHeight();

    // World draw order: tile layers zOrder 0-49 → entity queue (Sprite::layer, then y) → tile
    // layers zOrder 50-99. Sprites outside the camera's world rect are culled at submit.
    m_RenderQueue.Begin(m_Camera.GetWorldRect(gameW, gameH));
    m_RenderSystem.Submit(m_Registry, m_RenderQueue, m_World.Alpha());

    BeginMode2D(m_Camera.GetRaylibCamera());
    // Background layers (zOrder 0-49) — below entities
    m_TilemapRenderSystem.RenderLayers(m_TileMap, m_Camera, *renderer, gameW, gameH, 0, 49);

    m_RenderQueue.Flush(*renderer);
#ifdef ENGINE_DEBUG
    auto* dm = ServiceLocator::Get<DataManager>();
    if (dm->settings.debug.drawCollisions) {
        DebugDraw2D::DrawColliders(*renderer, m_Registry);
        DebugDraw2D::DrawPhysics(*renderer, m_World.physics);
    }
#endif

    // Overhead layers (zOrder 50-99) — above entities
    m_TilemapRenderSystem.RenderLayers(m_TileMap, m_Camera, *renderer, gameW, gameH, 50, 99);
    EndMode2D();

    // HUD — screen space, drawn after EndMode2D
    int hp = m_Registry.IsValid(m_Player) ? m_Registry.Get<Health>(m_Player).current : 0;
    renderer->DrawTextSimple("HEALTH: " + std::to_string(hp), {20.f, 20.f}, 20, {255, 255, 255, 255});
}

void GameplayScene::RenderDebugWorld(Renderer2D& r)
{
    r.BeginCamera(m_Camera.GetRaylibCamera());
    DebugDraw2D::DrawPhysics(r, m_World.physics);
    r.EndCamera();
}

void GameplayScene::SpawnWalls()
{
    auto* rm = ServiceLocator::Get<ResourceManager>();

    // Fixed seed → same layout every run (change seed for a new map)
    std::mt19937 gen(1337);
    // Expand ranges to fit the 100x100 grid (roughly -1600 to 1600)
    std::uniform_real_distribution<float> xDist(-1400.f, 1400.f);
    std::uniform_real_distribution<float> yDist(-1400.f, 1400.f);
    std::uniform_int_distribution<int> lenDist(1, 4);
    std::uniform_int_distribution<int> dirDist(0, 1);  // 0=horizontal, 1=vertical

    const Vec2 center = {0.f, 0.f};
    const float clearRadius = 200.f;  // keep area around player spawn free

    int placed = 0;
    int attempts = 0;

    while (placed < 50 && attempts < 500) {
        ++attempts;
        Vec2 pos = {xDist(gen), yDist(gen)};

        // Snap to 32-pixel grid for clean alignment with tiles
        pos.x = std::floor(pos.x / 32.f) * 32.f + 16.f;
        pos.y = std::floor(pos.y / 32.f) * 32.f + 16.f;

        if (Math2D::Distance(pos, center) < clearRadius) continue;

        int len = lenDist(gen);
        int dir = dirDist(gen);

        if (dir == 0)
            CreateWallRow(m_Registry, rm, {pos.x - (len - 1) * 16.f, pos.y}, len);
        else
            CreateWallColumn(m_Registry, rm, {pos.x, pos.y - (len - 1) * 16.f}, len);

        placed += len;
    }

    LOG_INFO("Spawned " + std::to_string(placed) + " wall tiles");
}

void GameplayScene::SetupTilemap()
{
    auto* rm = ServiceLocator::Get<ResourceManager>();
    m_TileMap.tileSize = 32;

    // Register terrain types
    TerrainInfo dirtInfo;
    dirtInfo.passable = true;
    dirtInfo.priority = 0;
    dirtInfo.tileset = rm->LoadTexture(Assets::TEX_TILE_DIRT);
    m_TileMap.terrainRegistry[Terrains::DIRT] = dirtInfo;

    TerrainInfo grassInfo;
    grassInfo.passable = true;
    grassInfo.priority = 1;
    grassInfo.tileset = rm->LoadTexture(Assets::TEX_TILE_GRASS);
    m_TileMap.terrainRegistry[Terrains::GRASS] = grassInfo;

    TerrainInfo waterInfo;
    waterInfo.passable = false;
    waterInfo.priority = 2;
    waterInfo.tileset = rm->LoadTexture(Assets::TEX_TILE_WATER);
    m_TileMap.terrainRegistry[Terrains::WATER] = waterInfo;

    // Ground layer — autotiled, zOrder 0 (renders below entities)
    m_TileMap.layers.emplace_back();
    TileLayer& ground = m_TileMap.layers.back();
    ground.name = "ground";
    ground.zOrder = 0;
    ground.walkable = true;
    ground.autotiled = true;

    // Fill a 100x100 area with Dirt (from -50 to 50)
    for (int y = -50; y < 50; ++y)
        for (int x = -50; x < 50; ++x) SetTerrain(ground, x, y, Terrains::DIRT);

    // Paint Grass regions
    for (int y = -20; y < 20; ++y)
        for (int x = -20; x < 20; ++x) SetTerrain(ground, x, y, Terrains::GRASS);

    // Paint some Water ponds
    for (int y = 5; y < 15; ++y)
        for (int x = 10; x < 20; ++x) SetTerrain(ground, x, y, Terrains::WATER);

    for (int y = -15; y < -5; ++y)
        for (int x = -25; x < -15; ++x) SetTerrain(ground, x, y, Terrains::WATER);

    // Bake the full area
    DualGridAutotiler::Bake(ground, m_TileMap.terrainRegistry, {-50, -50, 100, 100});

    LOG_INFO("Tilemap ground layer baked (100x100)");
}

void GameplayScene::RenderUI()
{
    if (!m_Hud.visible) return;
    auto ctx = ServiceLocator::Get<UISystem>()->MakeContext(
        ServiceLocator::Get<Renderer2D>(), ServiceLocator::Get<InputManager>());
    m_Hud.Render(ctx);
}

}  // namespace Zhenzhu
