// World: phased system schedule, the Update-signature adapter, Find, Clear, and the built-in
// Interpolation snapshot. Headless: no window, no ServiceLocator services.
#include "Test.hpp"
#include "world/World.hpp"
#include "scene/SceneManager.hpp"
#include "ecs/components/Interpolation.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Velocity2D.hpp"
#include "pool/ObjectPool.hpp"
#include <string>
#include <vector>

using namespace Zhenzhu;

namespace {

using Log = std::vector<std::string>;

// Records "<name>" every time it runs, plus the dt it got.
struct RecordSystem {
    RecordSystem(std::string n, Log& l) : name(std::move(n)), log(&l) {}
    void Update(World&, float dt) { log->push_back(name); lastDt = dt; }
    std::string name;
    Log*        log;
    float       lastDt = -1.f;
};

// One system per Update signature the adapter supports.
struct WorldSig {
    int calls = 0; float dt = 0.f; World* seen = nullptr;
    void Update(World& w, float d) { ++calls; dt = d; seen = &w; }
};
struct RegistryDtSig {
    int calls = 0; float dt = 0.f; Registry* seen = nullptr;
    void Update(Registry& r, float d) { ++calls; dt = d; seen = &r; }
};
struct RegistrySig {
    int calls = 0; Registry* seen = nullptr;
    void Update(Registry& r) { ++calls; seen = &r; }
};

const Phase kAllPhases[] = {
    Phase::FixedControl, Phase::FixedPhysics, Phase::FixedContacts, Phase::FixedGameplay,
    Phase::FixedLate,    Phase::FrameInput,   Phase::FrameAnimation, Phase::FrameCamera,
    Phase::FrameEffects,
};

bool IsFixed(Phase p) { return p <= Phase::FixedLate; }

// Two recorders per phase ("<Phase>#1", "<Phase>#2"), added in reverse phase order so the run order
// can only come from the phase, not from insertion order across phases.
void AddRecordersEverywhere(World& w, Log& log) {
    for (int i = (int)Phase::Count - 1; i >= 0; --i) {
        Phase p = (Phase)i;
        w.Add<RecordSystem>(p, std::string(PhaseName(p)) + "#1", log);
    }
    for (Phase p : kAllPhases)
        w.Add<RecordSystem>(p, std::string(PhaseName(p)) + "#2", log);
}

} // namespace

TEST(World_FixedUpdateRunsFixedPhasesInOrder) {
    World w; Log log;
    AddRecordersEverywhere(w, log);
    w.FixedUpdate(1.f / 60.f);

    Log expected;
    for (Phase p : kAllPhases)
        if (IsFixed(p)) {
            expected.push_back(std::string(PhaseName(p)) + "#1");
            expected.push_back(std::string(PhaseName(p)) + "#2");
        }
    CHECK_EQ(log.size(), expected.size());
    CHECK(log == expected);
}

TEST(World_UpdateRunsFramePhasesInOrder) {
    World w; Log log;
    AddRecordersEverywhere(w, log);
    w.Update(0.033f);

    Log expected;
    for (Phase p : kAllPhases)
        if (!IsFixed(p)) {
            expected.push_back(std::string(PhaseName(p)) + "#1");
            expected.push_back(std::string(PhaseName(p)) + "#2");
        }
    CHECK_EQ(log.size(), expected.size());
    CHECK(log == expected);
}

TEST(World_FixedAndFramePhasesNeverCross) {
    World w; Log log;
    auto& fixedSys = w.Add<RecordSystem>(Phase::FixedLate,  "fixed", log);
    auto& frameSys = w.Add<RecordSystem>(Phase::FrameInput, "frame", log);

    for (int i = 0; i < 3; ++i) w.Update(0.05f);
    CHECK(log == (Log{ "frame", "frame", "frame" }));
    CHECK_EQ(fixedSys.lastDt, -1.f);

    log.clear();
    for (int i = 0; i < 2; ++i) w.FixedUpdate(0.01f);
    CHECK(log == (Log{ "fixed", "fixed" }));
    CHECK_EQ(fixedSys.lastDt, 0.01f);   // fixed systems get the step
    CHECK_EQ(frameSys.lastDt, 0.05f);   // frame systems got the frame dt, untouched since
}

TEST(World_AdapterCallsEverySignature) {
    World w;
    auto& a = w.Add<WorldSig>     (Phase::FixedPhysics);
    auto& b = w.Add<RegistryDtSig>(Phase::FixedPhysics);
    auto& c = w.Add<RegistrySig>  (Phase::FrameInput);

    w.FixedUpdate(0.25f);
    CHECK_EQ(a.calls, 1);  CHECK_EQ(a.dt, 0.25f);  CHECK(a.seen == &w);
    CHECK_EQ(b.calls, 1);  CHECK_EQ(b.dt, 0.25f);  CHECK(b.seen == &w.registry);
    CHECK_EQ(c.calls, 0);

    w.Update(0.5f);
    CHECK_EQ(c.calls, 1);  CHECK(c.seen == &w.registry);
    CHECK_EQ(a.calls, 1);  CHECK_EQ(b.calls, 1);
}

TEST(World_AddForwardsConstructorArgs) {
    World w; Log log;
    auto& r = w.Add<RecordSystem>(Phase::FrameEffects, "fx", log);
    CHECK_EQ(r.name, std::string("fx"));
    CHECK(r.log == &log);
    CHECK_EQ(w.SystemCount(Phase::FrameEffects), 1u);
}

TEST(World_FindReturnsFirstOfTypeOrNull) {
    World w; Log log;
    CHECK(w.Find<RecordSystem>() == nullptr);

    auto& later   = w.Add<RecordSystem>(Phase::FrameEffects, "later", log);
    auto& earlier = w.Add<RecordSystem>(Phase::FixedControl, "earlier", log);   // earlier phase
    auto& sig     = w.Add<RegistrySig>(Phase::FixedLate);

    CHECK(w.Find<RecordSystem>() == &earlier);   // first in phase order, not insertion order
    CHECK(w.Find<RecordSystem>() != &later);
    CHECK(w.Find<RegistrySig>() == &sig);
    CHECK(w.Find<WorldSig>() == nullptr);
}

TEST(World_ClearRemovesSystemsEntitiesAndPools) {
    struct Item { int v = 0; };
    World w; Log log;
    w.Add<RecordSystem>(Phase::FixedControl, "a", log);
    w.Add<RecordSystem>(Phase::FrameInput,   "b", log);
    Entity e = w.registry.CreateEntity();
    w.registry.Emplace<Transform2D>(e);
    w.pools.Register<Item>("items", 4);
    CHECK(w.pools.Get<Item>("items") != nullptr);

    w.Clear();

    CHECK(w.Find<RecordSystem>() == nullptr);
    for (Phase p : kAllPhases) CHECK_EQ(w.SystemCount(p), 0u);
    CHECK(!w.registry.IsValid(e));
    CHECK_EQ(w.registry.View<Transform2D>().size(), 0u);
    CHECK(w.pools.Get<Item>("items") == nullptr);   // pool gone (logs a warning)

    w.FixedUpdate(0.1f);
    w.Update(0.1f);
    CHECK(log.empty());                             // nothing left to run

    // Usable again after Clear (a scene re-entering).
    w.Add<RecordSystem>(Phase::FrameInput, "again", log);
    w.Update(0.1f);
    CHECK(log == (Log{ "again" }));
}

// Pooled entities (like PooledBullet) point into a pool; Clear must not leave a live entity
// pointing at a destroyed pool, and must not touch the pool through them.
TEST(World_ClearDropsPooledEntitiesWithTheirPool) {
    struct Obj { int v = 0; };
    struct PooledRef { ObjectPool<Obj>* pool; Obj* obj; };
    World w;
    w.pools.Register<Obj>("objs", 2);
    auto* pool = w.pools.Get<Obj>("objs");
    for (int i = 0; i < 3; ++i) {
        Entity e = w.registry.CreateEntity();
        w.registry.Emplace<PooledRef>(e, PooledRef{ pool, pool->Acquire() });
    }
    CHECK_EQ(pool->ActiveCount(), 3u);
    w.Clear();   // ASan build: no use-after-free here
    CHECK_EQ(w.registry.View<PooledRef>().size(), 0u);
}

// The snapshot is built into FixedUpdate and runs before FixedControl: a FixedControl system sees
// Interpolation::prevPos already equal to the position before this step.
TEST(World_InterpolationSnapshotRunsBeforeFixedControl) {
    struct Mover {
        Entity e; Vec2 prevSeen{ -1.f, -1.f }; bool hadInterp = false;
        void Update(World& w, float) {
            auto& raw = w.registry.Raw();
            hadInterp = raw.all_of<Interpolation>(e);
            if (hadInterp) prevSeen = raw.get<Interpolation>(e).prevPos;
            w.registry.Get<Transform2D>(e).position.x += 10.f;   // move during the step
        }
    };

    World w;
    Entity e = w.registry.CreateEntity();
    w.registry.Emplace<Transform2D>(e, Transform2D{ Vec2{ 5.f, 0.f } });
    w.registry.Emplace<Velocity2D>(e);
    auto& m = w.Add<Mover>(Phase::FixedControl, Mover{ e });

    w.FixedUpdate(0.1f);
    CHECK(m.hadInterp);                       // snapshot gave the new mover an Interpolation
    CHECK_EQ(m.prevSeen.x, 5.f);
    CHECK_EQ(w.registry.Get<Interpolation>(e).prevPos.x, 5.f);

    w.FixedUpdate(0.1f);
    CHECK_EQ(m.prevSeen.x, 15.f);             // re-snapshotted before the system moved it again

    w.Update(0.1f);                           // frame update never snapshots
    CHECK_EQ(w.registry.Get<Interpolation>(e).prevPos.x, 15.f);
}

// A scene that doesn't override FixedUpdate / Update gets its World's phases from Scene's defaults.
TEST(World_SceneDefaultsDriveTheWorld) {
    struct WorldScene : Scene {
        Log* log = nullptr;
        void OnEnter() override {
            m_World.Add<RecordSystem>(Phase::FixedPhysics, "fixed", *log);
            m_World.Add<RecordSystem>(Phase::FrameInput,   "frame", *log);
        }
        void OnExit() override { m_World.Clear(); }
        void Render() override {}
    };

    Log log;
    SceneManager sm;
    auto scene = std::make_unique<WorldScene>();
    scene->log = &log;
    Scene* raw = scene.get();
    sm.Switch(std::move(scene));
    sm.Update(0.f);                          // applies the Switch: OnEnter registers the systems
    log.clear();

    sm.FixedUpdate(1.f / 60.f);
    sm.Update(0.02f);
    CHECK(log == (Log{ "fixed", "frame" }));
    CHECK(raw->GetRegistry() == &raw->GetWorld().registry);
    sm.Shutdown();
}

TEST(World_PhaseNames) {
    CHECK_EQ(std::string(PhaseName(Phase::FixedControl)), std::string("Fixed/Control"));
    CHECK_EQ(std::string(PhaseName(Phase::FrameEffects)), std::string("Frame/Effects"));
}
