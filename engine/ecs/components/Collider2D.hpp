#pragma once
#include "utils/Math2D.hpp"
#include <cstdint>

namespace Zhenzhu {

enum class ColliderShape { Box, Circle };

// Convention, used by every system that reads it (CollisionSystem2D, SolidCollisionSystem,
// SensorSystem, DebugDraw2D, Box2D): Transform2D::position + offset is the CENTRE of the shape.
// A Box spans centre ± size/2; a Circle has radius size.x.
//
// Two collision paths read this component until the demo is ported (physics step 5):
//   - the old custom systems (CollisionSystem2D, SolidCollisionSystem, SensorSystem) read
//     shape / size / offset / isTrigger and ignore the Box2D block below;
//   - Box2D (PhysicsWorld2D) reads it only for entities that also have a RigidBody2D, and uses
//     isSensor, never isTrigger.
struct Collider2D {
    ColliderShape shape      = ColliderShape::Box;
    Vec2          size       = {32.f, 32.f};      // full w/h for Box; x = radius for Circle
    Vec2          offset     = {0.f,  0.f};        // centre offset from Transform2D position
    bool          isTrigger  = false;               // OLD systems only: no response, Contacts only
    Color4        debugColor = {0, 255, 128, 80};  // overlay color — override per entity

    // ── Box2D (entities with RigidBody2D) ──────────────────────────────────────────────────────
    bool     isSensor           = false;        // overlap events (SensorOverlap), no collision response
    bool     enableSensorEvents = true;         // sensors can see this shape (both sides need it)
    uint32_t layer              = 1u;           // category bit(s): CollisionLayers::Bit("player")
    uint32_t collidesWith       = 0xFFFFFFFFu;  // mask: CollisionLayers::Mask("player")
    float    friction           = 0.f;          // top-down: 0 so bodies slide along walls
    float    restitution        = 0.f;          // bounciness 0–1
    float    density            = 1.f;          // kg per m² (64×64 px = 1 m² at the default scale)
};

} // namespace Zhenzhu
