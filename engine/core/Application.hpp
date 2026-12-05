#pragma once
#include "Window.hpp"
#include "Timer.hpp"
#include "EngineConfig.hpp"
#include "data/DataManager.hpp"

// Phase 2
#include "assets/AssetTracker.hpp"
#include "async/AsyncManager.hpp"
#include "resources/ResourceManager.hpp"
#include "anim/SkeletonLibrary.hpp"

// Phase 3
#include "renderer/Renderer2D.hpp"
#include "input/InputManager.hpp"

// Phase 5
#include "audio/AudioManager.hpp"
#include "scene/SceneManager.hpp"
#include "ui/UISystem.hpp"
#include "text/Localization.hpp"

// Phase 7
#include "utils/FrameProfiler.hpp"

namespace Zhenzhu {

class Application {
public:
    void Init(const std::string& gameRoot = "");
    void Run();
    void Shutdown();

    static void Quit();

private:
    void ProcessInput();
    void Update(float dt);
    void FixedUpdate();
    void Render();

    Window        m_Window;
    Localization  m_Text;
    Timer         m_Timer;
    EngineConfig  m_Config;
    DataManager   m_Data;

    // Phase 2
    AssetTracker    m_AssetTracker;
    AsyncManager    m_Async;
    ResourceManager m_Resources;
    SkeletonLibrary m_Skeletons;   // skeletons by asset ID (ServiceLocator)

    // Phase 3
    Renderer2D   m_Renderer;
    InputManager m_Input;

    // Phase 5
    AudioManager  m_Audio;
    SceneManager  m_SceneManager;
    UISystem      m_UI;

    // Phase 7 — debug overlays (stripped in release)
    [[maybe_unused]] bool          m_ShowColliders      = false;
    [[maybe_unused]] bool          m_ShowAssets         = false;
    [[maybe_unused]] bool          m_ShowProfiler       = false;
    [[maybe_unused]] bool          m_ShowBones          = false; // F4: skeleton bones
    [[maybe_unused]] bool          m_ThreeFingerWasDown = false; // Android: 3-finger tap cycles overlays
    [[maybe_unused]] FrameProfiler m_Profiler;

    static inline bool s_Running = false;
};

} // namespace Zhenzhu
