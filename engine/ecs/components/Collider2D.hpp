#pragma once
#include "utils/Math2D.hpp"
#include <cstdint>

namespace Zhenzhu {

enum class ColliderShape { Box, Circle };

// The shape of a Box2D body: read by PhysicsWorld2D for entities that also have a RigidBody2D
// (and by DebugDraw2D::DrawColliders). Transform2D::position + offset is the CENTRE of the shape.
// A Box spans centre ± size/2; a Circle has radius size.x.
struct Collider2D {
    ColliderShape shape      = ColliderShape::Box;
    Vec2          size       = {32.f, 32.f};      // full w/h for Box; x = radius for Circle
    Vec2          offset     = {0.f,  0.f};        // centre offset from Transform2D position
    Color4        debugColor = {0, 255, 128, 80};  // overlay color — override per entity

    bool     isSensor           = false;        // overlap events (SensorOverlap), no collision response
    bool     enableSensorEvents = true;         // sensors can see this shape (both sides need it)
    uint32_t layer              = 1u;           // category bit(s): CollisionLayers::Bit("player")
    uint32_t collidesWith       = 0xFFFFFFFFu;  // mask: CollisionLayers::Mask("player")
    float    friction           = 0.f;          // top-down: 0 so bodies slide along walls
    float    restitution        = 0.f;          // bounciness 0–1
    float    density            = 1.f;          // kg per m² (64×64 px = 1 m² at the default scale)
};

} // namespace Zhenzhu
