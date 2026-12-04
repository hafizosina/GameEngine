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
