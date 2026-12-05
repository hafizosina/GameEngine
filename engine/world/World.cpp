#include "world/World.hpp"
#include "core/ServiceLocator.hpp"
#include "core/Timer.hpp"
#include "utils/FrameProfiler.hpp"
#include <string>

namespace Zhenzhu {

namespace {

constexpr const char* kPhaseNames[kPhaseCount] = {
    "Fixed/Control", "Fixed/Physics", "Fixed/Contacts", "Fixed/Gameplay", "Fixed/Late",
    "Frame/Input",   "Frame/Animation", "Frame/Camera", "Frame/Effects",
};

constexpr std::size_t Index(Phase p) { return static_cast<std::size_t>(p); }

} // namespace

const char* PhaseName(Phase phase) {
    return Index(phase) < kPhaseCount ? kPhaseNames[Index(phase)] : "?";
}

void World::RunPhase(Phase phase, float dt) {
    auto& systems = m_Phases[Index(phase)];
    if (systems.empty()) return;

#ifdef ENGINE_DEBUG
    // Built once: the profiler keys by std::string, so don't build one per call.
    static const std::array<std::string, kPhaseCount> names = [] {
        std::array<std::string, kPhaseCount> n;
        for (std::size_t i = 0; i < kPhaseCount; ++i) n[i] = kPhaseNames[i];
        return n;
    }();
    if (m_Profiler) m_Profiler->Begin(names[Index(phase)]);
#endif

    for (auto& sys : systems) sys->Run(*this, dt);

#ifdef ENGINE_DEBUG
    if (m_Profiler) m_Profiler->End(names[Index(phase)]);
#endif
}

void World::FixedUpdate(float step) {
    m_Interpolation.Snapshot(registry);   // first: positions before this step, for rendering
    for (std::size_t i = Index(kFirstFixed); i <= Index(kLastFixed); ++i)
        RunPhase(static_cast<Phase>(i), step);
}

void World::Update(float dt) {
    for (std::size_t i = Index(kFirstFrame); i <= Index(kLastFrame); ++i)
        RunPhase(static_cast<Phase>(i), dt);
}

float World::Alpha() const {
    auto* timer = ServiceLocator::Get<Timer>();
    return timer ? timer->GetAlpha() : 1.f;
}

void World::Clear() {
    for (auto& phase : m_Phases) phase.clear();
    registry.Clear();
    pools.Clear();
    physics.Shutdown();
}

} // namespace Zhenzhu
