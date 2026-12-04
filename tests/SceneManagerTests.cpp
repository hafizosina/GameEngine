// SceneManager: deferred Switch/Push/Pop, lifecycle order, transitions. Headless: scenes and the
// transition here draw nothing, so no window or GL context is needed.
#include "Test.hpp"
#include "scene/SceneManager.hpp"
#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace Zhenzhu;

namespace {

using Log = std::vector<std::string>;

bool Contains(const Log& log, const std::string& entry) {
    return std::find(log.begin(), log.end(), entry) != log.end();
}

// Records every lifecycle call as "<name>.<Hook>" and runs optional hooks.
class RecScene : public Scene {
public:
    RecScene(std::string name, Log& log) : m_Name(std::move(name)), m_Log(log) {}
    ~RecScene() override { m_Log.push_back(m_Name + ".dtor"); }

    void OnEnter()  override { m_Log.push_back(m_Name + ".OnEnter");  if (onEnter)  onEnter(); }
    void OnExit()   override { m_Log.push_back(m_Name + ".OnExit"); }
    void OnPause()  override { m_Log.push_back(m_Name + ".OnPause"); }
    void OnResume() override { m_Log.push_back(m_Name + ".OnResume"); }
    void FixedUpdate(float) override {
        m_Log.push_back(m_Name + ".FixedUpdate");
        if (onFixedUpdate) onFixedUpdate();
    }
    void Update(float) override {
        if (onUpdate) onUpdate();
        // Touch members after the hook: if the hook had destroyed `this`, ASan reports it here.
        ++m_Updates;
        m_Log.push_back(m_Name + ".Update");
    }
    void Render() override {}

    std::function<void()> onEnter, onUpdate, onFixedUpdate;
    int                   m_Updates = 0;

private:
    std::string m_Name;
    Log&        m_Log;
};

// Headless transition: midpoint after `half` Updates, done after 2 * half.
class FakeTransition : public SceneTransition {
public:
    FakeTransition(std::string name, Log& log, int half = 2)
        : m_Name(std::move(name)), m_Log(log), m_Half(half) {}
    ~FakeTransition() override { m_Log.push_back(m_Name + ".dtor"); }

    void Update(float) override {
        ++m_Ticks;
        m_Log.push_back(m_Name + ".Update");
        if (m_Ticks == m_Half) {
            m_Log.push_back(m_Name + ".Midpoint");
            FireComplete();
            m_Log.push_back(m_Name + ".AfterMidpoint");   // `this` must still be alive
        }
    }
    void Render() override {}
    bool IsDone() const override { return m_Ticks >= 2 * m_Half; }
    void Reset()        override { m_Ticks = 0; }

private:
    std::string m_Name;
    Log&        m_Log;
    int         m_Half;
    int         m_Ticks = 0;
};

std::unique_ptr<RecScene> Make(const char* name, Log& log) {
    return std::make_unique<RecScene>(name, log);
}

} // namespace

TEST(Scene_FirstSwitchAppliesOnFirstUpdate) {
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));             // like main.cpp, before the first frame
    CHECK(sm.Empty());                     // deferred
    CHECK_EQ(sm.PendingCount(), std::size_t(1));

    sm.Update(0.016f);                     // frame 1: applied at the end of Update
    CHECK_EQ(sm.Size(), std::size_t(1));
    CHECK(Contains(log, "A.OnEnter"));
    CHECK(!Contains(log, "A.Update"));     // entered after the Update pass, rendered this frame
    sm.Shutdown();
}

TEST(Scene_SwitchFromOwnUpdateIsDeferred) {
    Log log;
    SceneManager sm;
    auto a = Make("A", log);
    RecScene* aPtr = a.get();
    bool topStillA = false, bEnteredEarly = true;
    a->onUpdate = [&] {
        sm.Switch(Make("B", log));
        topStillA     = (sm.Top() == aPtr);
        bEnteredEarly = Contains(log, "B.OnEnter");
    };
    sm.Switch(std::move(a));
    sm.Update(0.016f);                     // A enters
    log.clear();

    sm.Update(0.016f);                     // A.Update switches to B
    CHECK(topStillA);
    CHECK(!bEnteredEarly);
    const Log expected = { "A.Update", "A.OnExit", "A.dtor", "B.OnEnter" };
    CHECK(log == expected);
    CHECK_EQ(sm.Size(), std::size_t(1));
    sm.Shutdown();
}

TEST(Scene_SwitchFromFixedUpdateIsDeferred) {
    Log log;
    SceneManager sm;
    auto a = Make("A", log);
    a->onFixedUpdate = [&] { sm.Switch(Make("B", log)); };
    sm.Switch(std::move(a));
    sm.Update(0.016f);
    log.clear();

    sm.FixedUpdate(1.f / 60.f);
    CHECK(!Contains(log, "A.OnExit"));
    sm.Update(0.016f);
    const Log expected = { "A.FixedUpdate", "A.Update", "A.OnExit", "A.dtor", "B.OnEnter" };
    CHECK(log == expected);
    sm.Shutdown();
}

TEST(Scene_PopFromCallbackIsDeferred) {
    // A UI button callback runs inside the scene's Update: the Pop takes effect after it returns.
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));
    auto b = Make("B", log);
    std::function<void()> buttonCallback = [&] { sm.Pop(); };
    b->onUpdate = [&] { buttonCallback(); };
    sm.Push(std::move(b));
    sm.Update(0.016f);
    log.clear();

    sm.Update(0.016f);
    const Log expected = { "B.Update", "B.OnExit", "B.dtor", "A.OnResume" };
    CHECK(log == expected);
    CHECK_EQ(sm.Size(), std::size_t(1));
    sm.Shutdown();
}

TEST(Scene_PushPopOrder) {
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));
    sm.Update(0.f);
    CHECK((log == Log{ "A.OnEnter" }));
    log.clear();

    sm.Push(Make("B", log));
    sm.Update(0.f);
    CHECK((log == Log{ "A.Update", "A.OnPause", "B.OnEnter" }));
    CHECK_EQ(sm.Size(), std::size_t(2));
    log.clear();

    sm.Pop();
    sm.Update(0.f);
    CHECK((log == Log{ "B.Update", "B.OnExit", "B.dtor", "A.OnResume" }));
    CHECK_EQ(sm.Size(), std::size_t(1));
    log.clear();

    sm.Pop();
    sm.Pop();                              // popping an empty stack is a no-op
    sm.Update(0.f);
    CHECK((log == Log{ "A.Update", "A.OnExit", "A.dtor" }));
    CHECK(sm.Empty());
    sm.Shutdown();
}

TEST(Scene_OpsQueuedInOneFrameRunInOrder) {
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));
    sm.Push(Make("B", log));
    sm.Push(Make("C", log));
    sm.Update(0.f);
    const Log expected = { "A.OnEnter", "A.OnPause", "B.OnEnter", "B.OnPause", "C.OnEnter" };
    CHECK(log == expected);
    CHECK_EQ(sm.Size(), std::size_t(3));
    sm.Shutdown();
}

TEST(Scene_SwitchExitsEveryStackedScene) {
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));
    sm.Push(Make("B", log));
    sm.Push(Make("C", log));
    sm.Update(0.f);
    CHECK_EQ(sm.Size(), std::size_t(3));
    log.clear();

    sm.Switch(Make("D", log));
    sm.Update(0.f);
    // All three exit, top first, before any is destroyed; then D enters.
    const Log expected = { "C.Update", "C.OnExit", "B.OnExit", "A.OnExit",
                           "C.dtor", "B.dtor", "A.dtor", "D.OnEnter" };
    CHECK(log == expected);
    CHECK_EQ(sm.Size(), std::size_t(1));
    sm.Shutdown();
}

TEST(Scene_FixedUpdateOnlyReachesTop) {
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));
    sm.Push(Make("B", log));
    sm.Update(0.f);
    log.clear();

    sm.FixedUpdate(1.f / 60.f);
    sm.FixedUpdate(1.f / 60.f);
    CHECK((log == Log{ "B.FixedUpdate", "B.FixedUpdate" }));
    sm.Shutdown();
}

TEST(Scene_TransitionAppliesAtMidpointAfterUpdate) {
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));
    sm.Update(0.f);
    log.clear();

    sm.Switch(Make("B", log), std::make_unique<FakeTransition>("T", log, 2));
    sm.Update(0.f);                        // transition starts at the end of this frame
    CHECK(sm.InTransition());
    CHECK((log == Log{ "A.Update" }));
    log.clear();

    sm.Update(0.f);                        // T tick 1
    CHECK((log == Log{ "T.Update", "A.Update" }));
    log.clear();

    sm.Update(0.f);                        // T tick 2: midpoint, applied after A.Update
    const Log mid = { "T.Update", "T.Midpoint", "T.AfterMidpoint", "A.Update",
                      "A.OnExit", "A.dtor", "B.OnEnter" };
    CHECK(log == mid);
    log.clear();

    sm.Update(0.f);                        // tick 3
    sm.Update(0.f);                        // tick 4: done, destroyed at the safe point
    CHECK((log == Log{ "T.Update", "B.Update", "T.Update", "B.Update", "T.dtor" }));
    CHECK(!sm.InTransition());
    sm.Shutdown();
}

TEST(Scene_OnEnterPushWithTransitionWaitsForRunningOne) {
    // A enters through transition T1; its OnEnter pushes B with transition T2. T1 must finish
    // (never be replaced while its Update is on the stack); then T2 runs and B is pushed.
    Log log;
    SceneManager sm;
    sm.Switch(Make("Boot", log));
    sm.Update(0.f);

    auto a = Make("A", log);
    a->onEnter = [&] { sm.Push(Make("B", log), std::make_unique<FakeTransition>("T2", log, 1)); };
    sm.Switch(std::move(a), std::make_unique<FakeTransition>("T1", log, 2));
    log.clear();

    for (int i = 0; i < 8; ++i) sm.Update(0.f);

    const Log expected = {
        "Boot.Update",                                  // frame 1: T1 starts at its end
        "T1.Update", "Boot.Update",                     // frame 2
        "T1.Update", "T1.Midpoint", "T1.AfterMidpoint", "Boot.Update",
        "Boot.OnExit", "Boot.dtor", "A.OnEnter",        // frame 3: A enters, queues Push+T2
        "T1.Update", "A.Update",                        // frame 4
        "T1.Update", "A.Update", "T1.dtor",             // frame 5: T1 done -> T2 starts
        "T2.Update", "T2.Midpoint", "T2.AfterMidpoint", "A.Update",
        "A.OnPause", "B.OnEnter",                       // frame 6: B pushed
        "T2.Update", "B.Update", "T2.dtor",             // frame 7: T2 done
        "B.Update",                                     // frame 8
    };
    CHECK(log == expected);
    if (log != expected)
        for (const auto& s : log) std::cout << "      " << s << "\n";
    CHECK_EQ(sm.Size(), std::size_t(2));
    CHECK(!sm.InTransition());
    sm.Shutdown();
}

TEST(Scene_ShutdownExitsStackAndDropsQueue) {
    Log log;
    SceneManager sm;
    sm.Switch(Make("A", log));
    sm.Push(Make("B", log));
    sm.Update(0.f);
    sm.Push(Make("C", log));               // never applied
    log.clear();

    sm.Shutdown();
    const Log expected = { "B.OnExit", "B.dtor", "A.OnExit", "A.dtor", "C.dtor" };
    CHECK(log == expected);
    CHECK(sm.Empty());
    CHECK_EQ(sm.PendingCount(), std::size_t(0));
}
