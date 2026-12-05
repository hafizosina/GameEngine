#pragma once
#include "world/World.hpp"
#include "physics/Physics.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/TimeScale.hpp"
#include "movement/CharacterControl.hpp"
#include "combat/CombatComponents.hpp"
#include <algorithm>

namespace Zhenzhu {

// Phase::FixedControl: steers every CharacterControl body toward desiredDir × maxSpeed.
//   v <- lerp(v, target, rate × step)   rate = accel while moving, decel while stopping (0 = instant)
// The result is set with Physics::DriveVelocity, so the body's linearDamping (which slows knock-back
// while control is off) doesn't eat into the top speed. A body under TimeScale steers at that scale;
// a frozen one (scale 0, hit-stop) isn't steered at all, and a Stunned one is left to its momentum
// and damping (knock-back) until the stun runs out.
struct ControlSystem {
    void Update(World& world, float step) {
        auto& raw = world.registry.Raw();
        for (auto [e, c, rb] : raw.view<CharacterControl, RigidBody2D>(entt::exclude<Stunned>).each()) {
            float scale = 1.f;
            if (const auto* ts = raw.try_get<TimeScale>(e)) scale = std::clamp(ts->scale, 0.f, 1.f);
            if (scale <= 0.f) continue;

            Vec2  dir = c.desiredDir;
            float len = dir.Length();
            if (len > 1.f) { dir = dir / len; len = 1.f; }
            const Vec2  target = dir * c.maxSpeed;
            const float rate   = len > 0.f ? c.accel : c.decel;

            Vec2 v = target;
            if (rate > 0.f)
                v = Math2D::LerpV(Physics::GetVelocity(world, e), target, rate * step * scale);
            Physics::DriveVelocity(world, e, v, step);
        }
    }
};

} // namespace Zhenzhu
