#include "Application.hpp"
#include "ServiceLocator.hpp"
#include "utils/Logger.hpp"
#include "renderer/DebugDraw2D.hpp"
#include "anim/SkeletonDebugDraw.hpp"
#include "input/Keyboard.hpp"
#include "scene/Scene.hpp"
#include <raylib.h>

namespace Zhenzhu {

void Application::Init(const std::string& gameRoot) {
    Logger::Init("engine.log");
    LOG_INFO("=== Zhenzhu Engine ===");

    // ── Phase 1: Data first ──────────────────────────
    m_Data.Init(gameRoot);
    m_Text.Init(gameRoot, m_Data.settings.gameplay.language);

    // ── Window reads from SettingsDB ─────────────────
    auto& s = m_Data.settings;
    m_Config.windowWidth  = s.display.width;
    m_Config.windowHeight = s.display.height;
    m_Config.title        = s.display.title;
    m_Config.targetFPS    = s.display.targetFPS;
    m_Config.fullscreen   = s.display.fullscreen;
    m_Config.resizable    = s.display.resizable;
    m_Config.vsync        = s.display.vsync;

    m_Window.Create(m_Config);

    // ── Phase 2 — Boot order matters ─────────────────
    m_Async.Init();
    m_AssetTracker.Init(&m_Data.assets);
    m_AssetTracker.Report();
    m_Resources.Init(&m_AssetTracker, &m_Async);
    m_Skeletons.SetResources(&m_Resources);

    // ── Phase 3 ──────────────────────────────────────
    m_Input.Init(&m_Data.keybinds);
    m_Renderer.Init(m_Config.windowWidth, m_Config.windowHeight);
    m_Renderer.SetTextureSource(&m_Resources);

    // ── Phase 5 ──────────────────────────────────────
    m_Audio.Init(&m_Data.settings);
    m_UI.Init(&m_Data.theme, &m_Resources);
    m_SceneManager.Init();
#ifdef ENGINE_DEBUG
    m_SceneManager.SetProfiler(&m_Profiler);   // F3: one row per World phase of the top scene
#endif

    // ── Register services ────────────────────────────
    ServiceLocator::Register(&m_Window);
    ServiceLocator::Register(&m_Timer);
    ServiceLocator::Register(&m_Data);
    ServiceLocator::Register(&m_Async);
    ServiceLocator::Register(&m_AssetTracker);
    ServiceLocator::Register(&m_Resources);
    ServiceLocator::Register(&m_Skeletons);
    ServiceLocator::Register(&m_Input);
    ServiceLocator::Register(&m_Renderer);
    ServiceLocator::Register(&m_Audio);
    ServiceLocator::Register(&m_SceneManager);
    ServiceLocator::Register(&m_UI);
    ServiceLocator::Register(&m_Text);

    s_Running = true;

#ifdef PLATFORM_ANDROID
    // Disable raylib's default behaviour of setting WindowShouldClose on KEY_BACK.
    // We intercept KEY_BACK manually so scenes can handle it before the app quits.
    SetExitKey(KEY_NULL);
#endif

    LOG_INFO("Application initialized");
}

void Application::Run() {
    LOG_INFO("Entering main loop...");

#ifdef PLATFORM_ANDROID
    bool wasFocused = true;
#endif

    while (s_Running && !m_Window.ShouldClose()) {
        m_Timer.Tick();
        float dt = m_Timer.GetDeltaTime();

#ifdef PLATFORM_ANDROID
        // Detect app backgrounding/foregrounding and dispatch lifecycle hooks.
        // Resuming after a long pause is safe: Timer clamps dt (see Timer::Tick).
        bool focused = IsWindowFocused();
        if (wasFocused && !focused) {
            m_Input.Pointers().CancelAll();   // fingers down when the app left are gone
            m_SceneManager.PauseTop();
            m_Audio.PauseMusic();
            LOG_INFO("App backgrounded — scene paused, music suspended");
        } else if (!wasFocused && focused) {
            m_SceneManager.ResumeTop();
            m_Audio.ResumeMusic();
            LOG_INFO("App foregrounded — scene resumed, music resumed");
        }
        wasFocused = focused;
        if (!focused) {
            // raylib 5.0 only polls events inside EndDrawing, which we skip while unfocused. Poll here
            // or the focus-gained / lifecycle commands are never processed: the loop spins at 100% CPU
            // and the native-glue handshake ends in an ANR. While paused (appEnabled == false) this call
            // blocks until the next system event, so the app sleeps instead of spinning.
            PollInputEvents();
            continue;
        }
#endif

#ifdef ENGINE_DEBUG
        m_Profiler.Reset();   // frame start: fixed steps, Update and Render all count this frame
#endif
        ProcessInput();
        m_Async.Flush();

        // Simulation at a fixed rate (0, 1 or more steps), then the per-frame update.
        while (m_Timer.ShouldFixedUpdate())
            FixedUpdate();

        Update(dt);
        Render();
    }

    LOG_INFO("Main loop exited");
}

void Application::Shutdown() {
    LOG_INFO("Shutting down...");
    m_SceneManager.Shutdown();
    m_Input.Shutdown();
    m_Audio.Shutdown();
    m_UI.Shutdown();
    m_Skeletons.Clear();
    m_Resources.Clear();
    m_Renderer.Shutdown();
    m_Async.Shutdown();
    ServiceLocator::Clear();
    m_Window.Close();
    Logger::Shutdown();
}

void Application::Quit() {
    s_Running = false;
}

void Application::ProcessInput() {
    m_UI.BeginFrame(m_Input, m_Window);   // UI scale first: pointer positions depend on it
    m_Input.Update();

#ifdef PLATFORM_ANDROID
    // Back button: give the active scene a chance to handle it (e.g. pause → back → menu).
    // If not handled, quit. SetExitKey(KEY_NULL) in Init() prevents raylib from auto-exiting.
    if (IsKeyPressed(KEY_BACK)) {
        if (!m_SceneManager.HandleBack())
            Application::Quit();
    }
#endif

#ifdef ENGINE_DEBUG
#ifndef PLATFORM_ANDROID
    // Desktop: F1/F2/F3/F4 toggle each overlay, F5 hot-reloads config.
    if (Keyboard::IsPressed(KEY_F1)) m_ShowColliders = !m_ShowColliders;
    if (Keyboard::IsPressed(KEY_F2)) m_ShowAssets    = !m_ShowAssets;
    if (Keyboard::IsPressed(KEY_F3)) m_ShowProfiler  = !m_ShowProfiler;
    if (Keyboard::IsPressed(KEY_F4)) m_ShowBones     = !m_ShowBones;
    if (Keyboard::IsPressed(KEY_F5)) {
        m_Data.Reload("config/settings.json");
        m_Data.Reload("config/ui_theme.json");
        m_Data.Reload("config/game_config.json");
        m_Data.Reload("config/keybinds.json");
        LOG_INFO("Config hot-reloaded (F5)");
    }
#else
    // Android: 3-finger tap cycles overlays: none → colliders → assets → profiler → none.
    {
        bool threeDown = (m_Input.Pointers().DownCount() >= 3);
        if (threeDown && !m_ThreeFingerWasDown) {
            if      (!m_ShowColliders && !m_ShowAssets && !m_ShowProfiler) {
                m_ShowColliders = true;
            } else if (m_ShowColliders && !m_ShowAssets && !m_ShowProfiler) {
                m_ShowColliders = false; m_ShowAssets = true;
            } else if (m_ShowAssets && !m_ShowProfiler) {
                m_ShowAssets = false; m_ShowProfiler = true;
            } else {
                m_ShowProfiler = false;
            }
        }
        m_ThreeFingerWasDown = threeDown;
    }
#endif
#endif
}

void Application::Update(float dt) {
#ifdef ENGINE_DEBUG
    m_Profiler.Begin("Audio");
#endif
    m_Audio.Update();
#ifdef ENGINE_DEBUG
    m_Profiler.End("Audio");
    m_Profiler.Begin("Scene");
#endif
    m_SceneManager.Update(dt);
#ifdef ENGINE_DEBUG
    m_Profiler.End("Scene");
#endif
}

void Application::FixedUpdate() {
#ifdef ENGINE_DEBUG
    m_Profiler.Begin("Fixed");
#endif
    m_SceneManager.FixedUpdate(m_Timer.GetFixedStep());
#ifdef ENGINE_DEBUG
    m_Profiler.End("Fixed");
#endif
}

void Application::Render() {
    m_Renderer.Begin();

        m_SceneManager.Render();

#ifdef ENGINE_DEBUG
        if (m_Data.settings.gameplay.showFPS)
            DebugDraw2D::DrawFPS({10, 10});

        if (m_ShowColliders) {
            Scene* top = m_SceneManager.Top();
            Registry* reg = top ? top->GetRegistry() : nullptr;
            if (reg) DebugDraw2D::DrawColliders(m_Renderer, *reg);
            if (top) top->RenderDebugWorld(m_Renderer);   // Box2D shapes, in the scene's camera
        }
        if (m_ShowBones) {
            Scene* top = m_SceneManager.Top();
            Registry* reg = top ? top->GetRegistry() : nullptr;
            if (reg) SkeletonDebugDraw::DrawAll(m_Renderer, *reg, m_Timer.GetAlpha());
        }
        if (m_ShowAssets)   DebugDraw2D::DrawAssetStatus(m_Renderer, m_AssetTracker);
        if (m_ShowProfiler) DebugDraw2D::DrawFrameProfile(m_Renderer, m_Profiler);
#endif

    m_Renderer.End();

    // UI pass — native resolution, UI units.
    m_Renderer.BeginUI(m_UI.GetScale());
        m_SceneManager.RenderUI();
    m_Renderer.EndUI();

    m_SceneManager.RenderTransition();
    m_Renderer.Present();
}

} // namespace Zhenzhu
