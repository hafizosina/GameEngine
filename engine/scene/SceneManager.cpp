#include "scene/SceneManager.hpp"
#include "utils/Logger.hpp"

namespace Zhenzhu {

void SceneManager::Init() {
    LOG_INFO("SceneManager initialized");
}

void SceneManager::Shutdown() {
    // Operations still queued are dropped: their scenes never entered, so they get no OnExit.
    m_Transition.reset();
    m_FrontWaiting    = false;
    m_MidpointReached = false;
    while (!m_Stack.empty()) {
        m_Stack.back()->OnExit();
        m_Stack.pop_back();
    }
    m_Queue.clear();   // after the OnExit calls: they may have queued more
    LOG_INFO("SceneManager shutdown");
}

void SceneManager::FixedUpdate(float step) {
    if (!m_Stack.empty()) {
        m_Stack.back()->GetWorld().SetProfiler(m_Profiler);
        m_Stack.back()->FixedUpdate(step);
    }
}

void SceneManager::Update(float dt) {
    // The midpoint callback only sets a flag; nothing touches the stack until ProcessQueue.
    if (m_Transition)
        m_Transition->Update(dt);

    if (!m_Stack.empty()) {
        m_Stack.back()->GetWorld().SetProfiler(m_Profiler);
        m_Stack.back()->Update(dt);
    }

    ProcessQueue();
}

void SceneManager::Render() {
    for (auto& scene : m_Stack)
        scene->Render();
}

void SceneManager::RenderUI() {
    for (auto& scene : m_Stack)
        scene->RenderUI();
}

void SceneManager::RenderTransition() {
    // Drawn over both the world and the UI, in screen pixels.
    if (m_Transition)
        m_Transition->Render();
}

// ── Public scene operations (all deferred to the end of Update) ──────────────

void SceneManager::Switch(std::unique_ptr<Scene> next,
                          std::unique_ptr<SceneTransition> t) {
    m_Queue.push_back(PendingOp{ Op::Switch, std::move(next), std::move(t) });
}

void SceneManager::Push(std::unique_ptr<Scene> scene,
                        std::unique_ptr<SceneTransition> t) {
    m_Queue.push_back(PendingOp{ Op::Push, std::move(scene), std::move(t) });
}

void SceneManager::Pop(std::unique_ptr<SceneTransition> t) {
    m_Queue.push_back(PendingOp{ Op::Pop, nullptr, std::move(t) });
}

Scene* SceneManager::Top() const {
    return m_Stack.empty() ? nullptr : m_Stack.back().get();
}

bool        SceneManager::Empty() const { return m_Stack.empty(); }
std::size_t SceneManager::Size()  const { return m_Stack.size(); }

void SceneManager::PauseTop() {
    if (!m_Stack.empty()) m_Stack.back()->OnPause();
}

void SceneManager::ResumeTop() {
    if (!m_Stack.empty()) m_Stack.back()->OnResume();
}

bool SceneManager::HandleBack() {
    if (m_Stack.empty()) return false;
    return m_Stack.back()->HandleBack();
}

// ── Private ───────────────────────────────────────────────────────────────────

void SceneManager::ProcessQueue() {
    // Apply() runs OnEnter/OnExit/OnPause/OnResume, which may queue more operations; the loop
    // picks them up in order. Each op is moved out of the queue before it is applied.
    for (;;) {
        if (m_FrontWaiting) {
            if (!m_MidpointReached) return;            // screen not covered yet
            PendingOp op = std::move(m_Queue.front());
            m_Queue.pop_front();
            m_FrontWaiting    = false;
            m_MidpointReached = false;
            Apply(op);
            continue;
        }

        if (m_Transition && m_Transition->IsDone())
            m_Transition.reset();

        if (m_Queue.empty()) return;

        if (!m_Queue.front().transition) {
            PendingOp op = std::move(m_Queue.front());
            m_Queue.pop_front();
            Apply(op);
            continue;
        }

        // The front op has a transition. One still running (its own op already applied) is left
        // to finish; it is never replaced mid-animation.
        if (m_Transition) return;

        m_Transition = std::move(m_Queue.front().transition);
        m_Transition->SetOnComplete([this] { m_MidpointReached = true; });
        m_FrontWaiting    = true;
        m_MidpointReached = false;
        return;                                        // first half runs from the next Update
    }
}

void SceneManager::Apply(PendingOp& op) {
    switch (op.op) {
        case Op::Switch:
            // Every stacked scene exits, top first, before any of them is destroyed.
            for (auto it = m_Stack.rbegin(); it != m_Stack.rend(); ++it)
                (*it)->OnExit();
            while (!m_Stack.empty())
                m_Stack.pop_back();
            if (op.scene) {
                m_Stack.push_back(std::move(op.scene));
                m_Stack.back()->OnEnter();
            }
            break;

        case Op::Push:
            if (!op.scene) break;
            if (!m_Stack.empty())
                m_Stack.back()->OnPause();
            m_Stack.push_back(std::move(op.scene));
            m_Stack.back()->OnEnter();
            break;

        case Op::Pop:
            if (m_Stack.empty()) break;
            m_Stack.back()->OnExit();
            m_Stack.pop_back();
            if (!m_Stack.empty())
                m_Stack.back()->OnResume();
            break;
    }
}

} // namespace Zhenzhu
