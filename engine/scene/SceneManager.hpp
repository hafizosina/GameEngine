#pragma once
#include "scene/Scene.hpp"
#include "scene/transitions/SceneTransition.hpp"
#include <deque>
#include <vector>
#include <memory>

namespace Zhenzhu {

struct FrameProfiler;

// Owns the scene stack.
//
// Switch / Push / Pop never change the stack when called. They queue the operation, and the queue
// is applied at ONE point per frame: the end of Update(), after the transition's Update and the
// top scene's Update. So a scene may call them from its own Update, FixedUpdate, OnEnter/OnExit,
// HandleBack or a UI callback: `this` stays alive until that call has returned.
//
// Operations run in the order they were requested. An operation with a transition starts the
// transition and waits for its midpoint (screen covered); it is then applied at the end of that
// frame's Update. A transition requested while another is running waits until the running one has
// finished: it is never replaced mid-animation, and operations queued behind it wait too.
class SceneManager {
public:
    void Init();
    void Shutdown();
    void FixedUpdate(float step);   // top scene only (paused scenes below don't simulate)
    void Update(float dt);          // transition, top scene, then the queued scene operations
    void Render();            // world pass of every stacked scene
    void RenderUI();          // UI pass of every stacked scene
    void RenderTransition();  // screen-space, after the UI

    // Replace the whole stack: OnExit on every stacked scene (top first), then OnEnter on `next`.
    void Switch(std::unique_ptr<Scene>           next,
                std::unique_ptr<SceneTransition> t = nullptr);
    // Overlay: OnPause on the current top, then OnEnter on `scene`.
    void Push  (std::unique_ptr<Scene>           scene,
                std::unique_ptr<SceneTransition> t = nullptr);
    // OnExit on the top scene, then OnResume on the one below (if any).
    void Pop   (std::unique_ptr<SceneTransition> t = nullptr);

    Scene*      Top()   const;
    bool        Empty() const;
    std::size_t Size()  const;
    std::size_t PendingCount() const { return m_Queue.size(); }   // queued, not yet applied
    bool        InTransition() const { return m_Transition != nullptr; }

    // Android lifecycle: pause/resume the active scene without a stack change.
    void PauseTop();
    void ResumeTop();

    // Android back button: forwards to the active scene's HandleBack().
    // Returns true if the scene handled it (caller should NOT quit).
    bool HandleBack();

    // Debug: the top scene's World reports one profiler row per phase (F3). Null = off.
    void SetProfiler(FrameProfiler* profiler) { m_Profiler = profiler; }

private:
    enum class Op { Switch, Push, Pop };

    struct PendingOp {
        Op                               op;
        std::unique_ptr<Scene>           scene;        // Switch / Push
        std::unique_ptr<SceneTransition> transition;   // null = apply at the next safe point
    };

    void ProcessQueue();          // the safe point: end of Update
    void Apply(PendingOp& op);

    std::vector<std::unique_ptr<Scene>> m_Stack;
    std::deque<PendingOp>               m_Queue;

    // The running transition. While m_FrontWaiting is true it belongs to m_Queue.front(), which is
    // applied once the transition has reported its midpoint (m_MidpointReached).
    std::unique_ptr<SceneTransition> m_Transition;
    bool                             m_FrontWaiting    = false;
    bool                             m_MidpointReached = false;
    FrameProfiler*                   m_Profiler        = nullptr;
};

} // namespace Zhenzhu
