#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/Interpolation.hpp"
#include "ecs/components/Transform2D.hpp"
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// Call Snapshot() at the START of every fixed step, before anything moves. Rendering then uses
// Position()/Rotation() with Timer::GetAlpha().
class InterpolationSystem {
public:
    void Snapshot(Registry& reg) {
        // Box2D bodies get Interpolation when the body is created (prev = current, no streak).
        for (auto [e, t, in] : reg.Raw().view<Transform2D, Interpolation>().each()) {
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
};

} // namespace Zhenzhu
