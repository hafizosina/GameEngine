#pragma once
#include "world/World.hpp"

namespace Zhenzhu {

class Scene {
public:
    virtual ~Scene() = default;

    virtual void OnEnter()        = 0;
    virtual void OnExit()         = 0;
    virtual void OnPause()        {}
    virtual void OnResume()       {}
    // Simulation at a fixed rate: called 0, 1 or more times per frame with the same `step`
    // (Timer::GetFixedStep), before Update. Put movement, collision, AI, damage and game timers
    // here. Read per-frame input ("pressed this frame") in Update, not here: a frame can have zero
    // or two fixed steps. Default: the World's fixed phases (Interpolation snapshot first).
    virtual void FixedUpdate(float step) { m_World.FixedUpdate(step); }
    // Once per frame, variable dt, after the fixed steps: input, camera, animation, UI, effects.
    // Default: the World's frame phases. A scene that overrides it and has systems calls
    // m_World.Update(dt) (or Scene::Update) itself.
    virtual void Update(float dt) { m_World.Update(dt); }
    virtual void Render()         = 0;   // game world, inside the letterboxed game view
    virtual void RenderUI()       {}      // UI pass: native resolution, UI units (UICanvas::Render)

    // Android back button. Return true if handled (suppresses default quit).
    // Default: not handled → Application will call Quit().
    virtual bool HandleBack()     { return false; }

    // Debug overlay (F1 / Android 3-finger tap): world-space debug shapes, currently the Box2D
    // shapes of m_World.physics. Default draws in game space (no camera); scenes with a camera
    // override it and wrap the call in their camera.
    virtual void RenderDebugWorld(Renderer2D& r) { m_World.physics.DebugDraw(r); }

    // Debug overlay: returns the scene's ECS registry (nullptr for UI-only scenes)
    virtual Registry* GetRegistry() { return &m_World.registry; }

    // Registry, pools and phased systems. SceneManager uses it to hand down the debug profiler.
    World& GetWorld() { return m_World; }

protected:
    World     m_World;
    Registry& m_Registry = m_World.registry;   // shorthand; existing scene code keeps compiling
};

} // namespace Zhenzhu
