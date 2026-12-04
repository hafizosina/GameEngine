# Scenes & Transitions

---

## Creating a Scene

```cpp
// game/src/scenes/MyScene.hpp
#pragma once
#include "scene/Scene.hpp"
#include "ui/core/UICanvas.hpp"

namespace Zhenzhu {

class MyScene : public Scene {
public:
    void OnEnter()  override;
    void OnExit()   override;
    void OnPause()  override;   // called when another scene is pushed on top
    void OnResume() override;   // called when the scene on top is popped
    void FixedUpdate(float step) override;   // optional: simulation at a fixed 60 Hz
    void Update(float dt) override;
    void Render() override;

private:
    UICanvas m_Canvas;
};

} // namespace Zhenzhu
```

```cpp
// game/src/scenes/MyScene.cpp
#include "scenes/MyScene.hpp"
#include "core/ServiceLocator.hpp"
#include "renderer/Renderer2D.hpp"
#include "input/InputManager.hpp"
#include "ui/UISystem.hpp"
#include "utils/Logger.hpp"

namespace Zhenzhu {

void MyScene::OnEnter() {
    LOG_INFO("MyScene entered");
    // build UI, spawn entities, start music
}

void MyScene::OnExit() {
    LOG_INFO("MyScene exited");
    m_Canvas.RemoveAllChildren();
    m_World.Clear();   // systems, entities, pools
}

void MyScene::OnPause()  { /* pause music, etc. */ }
void MyScene::OnResume() { /* resume music, etc. */ }

void MyScene::Update(float dt) {
    auto* renderer = ServiceLocator::Get<Renderer2D>();
    auto* input    = ServiceLocator::Get<InputManager>();
    auto* ui       = ServiceLocator::Get<UISystem>();
    auto ctx = ui->MakeContext(renderer, input);
    m_Canvas.Update(ctx, dt);
}

void MyScene::Render() {
    auto* renderer = ServiceLocator::Get<Renderer2D>();
    auto* input    = ServiceLocator::Get<InputManager>();
    auto* ui       = ServiceLocator::Get<UISystem>();
    auto ctx = ui->MakeContext(renderer, input);
    m_Canvas.Render(ctx);
}

} // namespace Zhenzhu
```

Every `Scene` owns a `World m_World` (registry, pools, phased systems — see `ecs.md` § Systems and
the World); `m_Registry` is a reference to `m_World.registry`, use either. Register systems in
`OnEnter` with `m_World.Add<S>(Phase::…)`. The defaults `Scene::FixedUpdate` / `Scene::Update` run the
World's fixed / frame phases; if you override `Update` and have systems, call `m_World.Update(dt)` in
it. UI-only scenes (splash, menu) override `Update` and leave the World empty.

### FixedUpdate vs Update

| | `FixedUpdate(step)` | `Update(dt)` |
|---|---|---|
| When | 0, 1 or more times per frame, before `Update`; always the same `step` (1/60 s) | once per frame, `dt` clamped to 0.1 s |
| Put here | movement, collision, AI decisions, damage, game timers, spawn waves | input (`IsPressed`, taps), camera, animation, UI, effects |
| Never | read "pressed this frame" input — it would be missed or doubled | change simulation state that must be frame-rate independent |

Only the top scene gets `FixedUpdate`; a paused scene below an overlay doesn't simulate.

Rendering: `World::FixedUpdate` calls `InterpolationSystem::Snapshot` first thing in every fixed step
(don't call it yourself); pass `m_World.Alpha()` (= `Timer::GetAlpha()`) to `RenderSystem2D::Submit`. Entities with `Velocity2D` get
an `Interpolation` component automatically and draw between their last two steps, so motion is smooth
at any refresh rate. A camera that follows an entity should follow
`InterpolationSystem::Position(reg, e, alpha)`. `GameplayScene` is the reference.

---

## Scene Transitions

```cpp
#include "scene/SceneManager.hpp"
#include "scene/transitions/FadeTransition.hpp"
#include "scene/transitions/SlideTransition.hpp"
#include "scene/transitions/ZoomTransition.hpp"

auto* sm = ServiceLocator::Get<SceneManager>();

// Replace current scene
sm->Switch(std::make_unique<MyScene>(), std::make_unique<FadeTransition>());
sm->Switch(std::make_unique<MyScene>(), std::make_unique<SlideTransition>(SlideDir::Left));
sm->Switch(std::make_unique<MyScene>(), std::make_unique<ZoomTransition>());

// Push overlay (current scene stays alive underneath)
sm->Push(std::make_unique<MyOverlayScene>());   // e.g. a pause menu — none is implemented yet

// Remove overlay, resume scene underneath
sm->Pop();
```

| Method | When to use |
|---|---|
| `Switch` | Replace current scene — menu → game, game → game-over |
| `Push` | Overlay on top — game → pause menu, game → dialog |
| `Pop` | Remove overlay — pause menu → game |

### Scene operations are deferred

`Switch`, `Push` and `Pop` never change the stack when you call them. They are queued, and the queue
is applied once per frame at the end of `SceneManager::Update` (after the transition's and the top
scene's `Update`). So it is safe to call them from a scene's own `Update`/`FixedUpdate`, `OnEnter`,
`HandleBack` or a UI button callback: the calling scene stays alive until that call returns.

- `Top()` / `Size()` still show the old stack right after the call; the new scene's `OnEnter` runs at
  the end of the frame, and it is rendered that same frame (before its first `Update`).
- Several calls in one frame run in order (`Switch(A)` then `Push(B)` gives A under B).
- With a transition, the operation waits for the transition's midpoint (screen covered), then is
  applied at the end of that frame's `Update`.
- A transition requested while another is running waits until the running one has finished; it is
  never replaced mid-animation, and operations queued behind it wait too.
- `Switch` calls `OnExit` on every scene in the stack, top first, before destroying any of them.
- The first `Switch` in `main.cpp` (before `app.Run()`) is applied at the end of the first frame's
  `Update`, so the first scene appears on the first frame.
