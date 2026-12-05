#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/PhysicsBody.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Velocity2D.hpp"

namespace Zhenzhu {

// Integrates Velocity2D into Transform2D for entities WITHOUT a Box2D body (old collision path and
// body-less visuals). Body entities are moved by PhysicsStepSystem only.
class MovementSystem2D {
public:
    void Update(Registry& reg, float dt) {
        auto view = reg.Raw().view<Transform2D, Velocity2D>(entt::exclude<PhysicsBody>);
        for (auto [entity, transform, vel] : view.each()) {
            transform.position += vel.linear  * dt;
            transform.rotation += vel.angular * dt;
        }
    }
};

} // namespace Zhenzhu
