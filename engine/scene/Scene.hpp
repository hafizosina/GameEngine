#pragma once
#include "ecs/Registry.hpp"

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
    // or two fixed steps.
    virtual void FixedUpdate(float /*step*/) {}
    // Once per frame, variable dt, after the fixed steps: input, camera, animation, UI, effects.
    virtual void Update(float dt) = 0;
    virtual void Render()         = 0;   // game world, inside the letterboxed game view
    virtual void RenderUI()       {}      // UI pass: native resolution, UI units (UICanvas::Render)

    // Android back button. Return true if handled (suppresses default quit).
    // Default: not handled → Application will call Quit().
    virtual bool HandleBack()     { return false; }

    // Debug overlay: returns the scene's ECS registry (nullptr for UI-only scenes)
    virtual Registry* GetRegistry() { return &m_Registry; }

protected:
    Registry m_Registry;
};

} // namespace Zhenzhu
