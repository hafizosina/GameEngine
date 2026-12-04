#pragma once
#include "scene/Scene.hpp"
#include "ui/UISystem.hpp"
#include "ui/core/UICanvas.hpp"

namespace Zhenzhu {

class MainMenuScene : public Scene {
public:
    void OnEnter()  override;
    void OnExit()   override;
    void Update(float dt) override;
    void Render() override {}
    void RenderUI() override;
    bool HandleBack() override { return m_Canvas.HandleBack(); }   // popups first; else quit
    // No ECS registry — this scene is UI-only, no game entities.
    Registry* GetRegistry() override { return nullptr; }

private:
    UICanvas m_Canvas;
};

} // namespace Zhenzhu
