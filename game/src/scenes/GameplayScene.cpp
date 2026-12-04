#include "scenes/GameplayScene.hpp"
#include "entities/BulletEntity.hpp"
#include "assets/SpawnTypes.hpp"
#include "core/ServiceLocator.hpp"
#include "core/Timer.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/DebugDraw2D.hpp"
#include "resources/ResourceManager.hpp"
#include "input/InputManager.hpp"
#include "data/DataManager.hpp"
#include "utils/Logger.hpp"
#include "utils/Math2D.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/systems/TimerSystem.hpp"
#include "tilemap/DualGridAutotiler.hpp"
#include "assets/AssetIDs.hpp"
#include "assets/TerrainIDs.hpp"
#include "platform/Platform.hpp"
#include "ui/UISystem.hpp"
#include "ui/widgets/UIJoystick.hpp"
#include <random>
#include <cmath>
#include <vector>

namespace Zhenzhu {

void GameplayScene::OnEnter()
{
    LOG_INFO("Entering GameplayScene");
    auto* rm = ServiceLocator::Get<ResourceManager>();
    auto* dm = ServiceLocator::Get<DataManager>();

    m_MaxEnemies = dm->gameConfig.GetInt("gameplay.maxEnemies", 50);
    m_EnemySpawnInterval = dm->gameConfig.GetFloat("gameplay.enemySpawnInterval", 1.f);
    int poolSize = dm->gameConfig.GetInt("gameplay.bulletPoolSize", 30);

    m_Player = CreatePlayer(m_Registry, rm);

    m_PoolManager.Register<Bullet>("bullets", poolSize);
    m_SpawnSystem.Register(SpawnTypes::BULLET,
        [this, rm](Registry& reg, entt::entity, Vec2 origin, Vec2 direction) {
            CreateBullet(reg, rm, m_PoolManager, origin, direction);
        });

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
    std::vector<entt::entity> toDestroy;
    for (auto e : m_Registry.View<IsBullet>()) toDestroy.push_back(e);
    for (auto e : toDestroy) if (m_Registry.IsValid(e)) m_Registry.Destroy(e);
    m_PoolManager.Clear();
    m_Hud.RemoveAllChildren();
}

void GameplayScene::FixedUpdate(float step)
{
    // Simulation, at a fixed rate. Everything that moves things, hurts things or counts game time.
    m_Interpolation.Snapshot(m_Registry);   // first: positions before this step, for rendering

    m_EnemySpawnTimer += step;
    if (m_EnemySpawnTimer > m_EnemySpawnInterval && (int)m_Registry.View<EnemyAI>().size() < m_MaxEnemies) {
        SpawnEnemy();
        m_EnemySpawnTimer = 0.f;
    }

    m_TimerSystem.Update(m_Registry, step);  // bullet lifetimes, cooldowns
    m_SensorSystem.Update(m_Registry);       // sensor hits first
    m_FSMSystem.Update(m_Registry, step);    // AI reads sensors, decides velocity
    m_MovementSystem.Update(m_Registry, step);
    m_SolidCollision.Update(m_Registry);
    m_CollisionSystem.Update(m_Registry);
    m_DamageSystem.Update(m_Registry);
}

void GameplayScene::Update(float dt)
{
    // Per frame, after the fixed steps: input, camera, spawn requests.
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
        float alpha    = ServiceLocator::Get<Timer>()->GetAlpha();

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

    // Input is read per frame: "pressed this frame" would be missed or doubled in a fixed step.
    m_ScriptSystem.Update(m_Registry, dt);  // player input → velocity, SpawnQueue
    m_SpawnSystem.Update(m_Registry);       // dispatches spawn requests (bullets)
}

void GameplayScene::Render()
{
    auto* renderer = ServiceLocator::Get<Renderer2D>();
    int gameW = renderer->GetGameWidth();
    int gameH = renderer->GetGameHeight();

    // World draw order: tile layers zOrder 0-49 → entity queue (Sprite::layer, then y) → tile
    // layers zOrder 50-99. Sprites outside the camera's world rect are culled at submit.
    m_RenderQueue.Begin(m_Camera.GetWorldRect(gameW, gameH));
    m_RenderSystem.Submit(m_Registry, m_RenderQueue, ServiceLocator::Get<Timer>()->GetAlpha());

    BeginMode2D(m_Camera.GetRaylibCamera());
    // Background layers (zOrder 0-49) — below entities
    m_TilemapRenderSystem.RenderLayers(m_TileMap, m_Camera, *renderer, gameW, gameH, 0, 49);

    m_RenderQueue.Flush(*renderer);
#ifdef ENGINE_DEBUG
    auto* dm = ServiceLocator::Get<DataManager>();
    if (dm->settings.debug.drawCollisions) DebugDraw2D::DrawColliders(*renderer, m_Registry);
#endif

    // Overhead layers (zOrder 50-99) — above entities
    m_TilemapRenderSystem.RenderLayers(m_TileMap, m_Camera, *renderer, gameW, gameH, 50, 99);
    EndMode2D();

    // HUD — screen space, drawn after EndMode2D
    int hp = m_Registry.IsValid(m_Player) ? m_Registry.Get<Health>(m_Player).current : 0;
    renderer->DrawTextSimple("HEALTH: " + std::to_string(hp), {20.f, 20.f}, 20, {255, 255, 255, 255});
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

void GameplayScene::SpawnEnemy()
{
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_real_distribution<float> angleDist(0, 2.0f * PI);

    float angle = angleDist(gen);
    // Spawn at distance from world center (0,0)
    Vec2 spawnPos = {std::cos(angle) * 1000, std::sin(angle) * 1000};

    auto* rm = ServiceLocator::Get<ResourceManager>();
    CreateEnemy(m_Registry, rm, spawnPos);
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
