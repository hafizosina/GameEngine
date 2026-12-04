#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/Interpolation.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Velocity2D.hpp"
#include "utils/Math2D.hpp"
#include <vector>

namespace Zhenzhu {

// Call Snapshot() at the START of every fixed step, before anything moves. Rendering then uses
// Position()/Rotation() with Timer::GetAlpha().
class InterpolationSystem {
public:
    void Snapshot(Registry& reg) {
        auto& raw = reg.Raw();

        // New movers get the component with prev = current, so they never streak from the origin.
        m_New.clear();   // keeps its capacity: no allocation once warmed up
        for (auto e : raw.view<Transform2D, Velocity2D>(entt::exclude<Interpolation>))
            m_New.push_back(e);
        for (auto e : m_New) {
            const auto& t = raw.get<Transform2D>(e);
            raw.emplace<Interpolation>(e, Interpolation{t.position, t.rotation});
        }

        for (auto [e, t, in] : raw.view<Transform2D, Interpolation>().each()) {
            in.prevPos      = t.position;
            in.prevRotation = t.rotation;
        }
    }

    static Vec2 Position(const Registry& reg, Entity e, float alpha) {
        const auto& t = reg.Get<Transform2D>(e);
        if (const auto* in = reg.Raw().try_get<Interpolation>(e))
            return Math2D::LerpV(in->prevPos, t.position, alpha);
        return t.position;
    }

private:
    std::vector<Entity> m_New;
};

} // namespace Zhenzhu
