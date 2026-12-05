#pragma once
#include "scene/Scene.hpp"
#include "ecs/systems/RenderSystem2D.hpp"
#include "entities/PlayerEntity.hpp"
#include "entities/EnemyEntity.hpp"
#include "entities/WallEntity.hpp"
#include "renderer/Camera2D.hpp"
#include "renderer/RenderQueue.hpp"
#include "tilemap/TileMap.hpp"
#include "tilemap/TilemapRenderSystem.hpp"
#include "ui/core/UICanvas.hpp"

namespace Zhenzhu {

class GameplayScene : public Scene {
public:
    void OnEnter() override;
    void OnExit() override;
    void Update(float dt) override;
    void Render() override;
    void RenderUI() override;
    void RenderDebugWorld(Renderer2D& r) override;   // F1: Box2D shapes in the camera
    bool HandleBack() override { return m_Hud.HandleBack(); }      // popups first; else as before

private:
    void BuildHud();
    void SetupTilemap();
    void SpawnWalls();

    // Simulation (registry, pools, systems) lives in m_World (Scene); this is presentation.
    RenderSystem2D                  m_RenderSystem;
    RenderQueue                     m_RenderQueue;   // entity pass, between the tile passes
    Camera2D                        m_Camera;
    TileMap                         m_TileMap;
    TilemapRenderSystem             m_TilemapRenderSystem;
    UICanvas                        m_Hud;   // touch controls (Android)

    entt::entity m_Player    = entt::null;
    entt::entity m_CameraRig = entt::null;   // CameraShake (combat feedback)
};

} // namespace Zhenzhu
