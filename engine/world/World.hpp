#pragma once
#include "ecs/Registry.hpp"
#include "ecs/systems/InterpolationSystem.hpp"
#include "physics/PhysicsWorld2D.hpp"
#include "pool/PoolManager.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace Zhenzhu {

struct FrameProfiler;

// When a system runs. Fixed phases run from World::FixedUpdate (0..n times per frame, fixed step),
// frame phases from World::Update (once per frame, variable dt). Within a phase, systems run in the
// order they were added.
enum class Phase : uint8_t {
    // fixed step, in this order
    FixedControl,    // intent → velocity (AI sensing and steering)
    FixedPhysics,    // movement / physics step
    FixedContacts,   // read PhysicsContacts / SensorOverlap (hitboxes)
    FixedGameplay,   // combat, damage, timers, spawn waves
    FixedLate,       // cleanup, despawn
    // once per frame, in this order
    FrameInput,      // read "pressed this frame", scripts, spawn requests
    FrameAnimation,  // animation players
    FrameCamera,     // camera follow (interpolated)
    FrameEffects,    // particles, tweens, screen shake
    Count
};

inline constexpr std::size_t kPhaseCount   = static_cast<std::size_t>(Phase::Count);
inline constexpr Phase       kFirstFixed   = Phase::FixedControl;
inline constexpr Phase       kLastFixed    = Phase::FixedLate;
inline constexpr Phase       kFirstFrame   = Phase::FrameInput;
inline constexpr Phase       kLastFrame    = Phase::FrameEffects;

const char* PhaseName(Phase phase);   // "Fixed/Control", "Frame/Input", … (profiler rows)

class World;

// Type-erased system: one virtual call per system per phase run.
struct SystemBase {
    virtual ~SystemBase() = default;
    virtual void Run(World& world, float dt) = 0;
};

// Wraps any system class. Run() calls whichever Update signature S has, so existing systems need no
// base class and no changes: Update(World&, float), Update(Registry&, float) or Update(Registry&).
template<typename S>
struct SystemHolder final : SystemBase {
    template<typename... Args>
    explicit SystemHolder(Args&&... args) : system(std::forward<Args>(args)...) {}
    void Run(World& world, float dt) override;   // defined below World
    S system;
};

// The simulation state of a scene: the ECS registry, object pools and the systems that update them,
// grouped into phases. Presentation (camera, tilemap, render queue, HUD) stays on the scene.
class World {
public:
    Registry       registry;
    PoolManager    pools;
    // Box2D world. Created by physics.Init(settings) (the scene, in OnEnter); stepped only if the
    // scene registers PhysicsStepSystem in Phase::FixedPhysics. Declared after registry: it is
    // destroyed first and disconnects its registry signals.
    PhysicsWorld2D physics{registry};

    World() = default;
    World(const World&)            = delete;
    World& operator=(const World&) = delete;

    // Add a system to a phase; it runs after the systems already in that phase. Returns the system
    // so the scene can wire it (e.g. SpawnSystem::Register). Constructor args are forwarded.
    template<typename S, typename... Args>
    S& Add(Phase phase, Args&&... args) {
        auto holder = std::make_unique<SystemHolder<S>>(std::forward<Args>(args)...);
        S& ref = holder->system;
        m_Phases[static_cast<std::size_t>(phase)].push_back(std::move(holder));
        return ref;
    }

    // First system of type S (in phase order), or nullptr.
    template<typename S>
    S* Find() {
        for (auto& phase : m_Phases)
            for (auto& sys : phase)
                if (auto* h = dynamic_cast<SystemHolder<S>*>(sys.get())) return &h->system;
        return nullptr;
    }

    std::size_t SystemCount(Phase phase) const { return m_Phases[static_cast<std::size_t>(phase)].size(); }

    // One fixed step: Interpolation snapshot first (positions before this step, for rendering),
    // then the Fixed* phases in order.
    void FixedUpdate(float step);
    // Once per frame: the Frame* phases in order. Never runs a fixed phase.
    void Update(float dt);

    // Render interpolation factor (Timer::GetAlpha), 0..1. 1 when no Timer is registered.
    float Alpha() const;

    // Scene exit: systems first (their handlers may capture scene state), then every entity (their
    // Box2D bodies with them), then the pools, then the Box2D world. Entities that point into a
    // pool (PooledBullet) are gone before the pool is.
    void Clear();

    // Debug builds: one profiler row per non-empty phase. Set by SceneManager; null = no profiling.
    void SetProfiler(FrameProfiler* profiler) { m_Profiler = profiler; }

private:
    void RunPhase(Phase phase, float dt);

    std::array<std::vector<std::unique_ptr<SystemBase>>, kPhaseCount> m_Phases;
    InterpolationSystem m_Interpolation;
    FrameProfiler*      m_Profiler = nullptr;
};

template<typename S>
void SystemHolder<S>::Run(World& world, float dt) {
    if constexpr (requires { system.Update(world, dt); })
        system.Update(world, dt);
    else if constexpr (requires { system.Update(world.registry, dt); })
        system.Update(world.registry, dt);
    else if constexpr (requires { system.Update(world.registry); })
        system.Update(world.registry);
    else
        static_assert(!sizeof(S), "World system needs Update(World&, float), "
                                  "Update(Registry&, float) or Update(Registry&)");
}

} // namespace Zhenzhu
