#pragma once
#include "ecs/Entity.hpp"
#include <cstdint>

namespace Zhenzhu {

// Overlaps of a Box2D SENSOR (Collider2D::isSensor on an entity with RigidBody2D), polled.
// Add it to the sensor entity. Written by PhysicsWorld2D after every step; zero allocation.
//
//   entered[] — entities that started overlapping during the last fixed step (once per overlap)
//   exited[]  — entities that stopped overlapping during the last fixed step (once)
//   inside[]  — everything overlapping now (kept across steps)
//
// entered / exited are cleared at the start of every fixed step. Visitors need
// Collider2D::enableSensorEvents (default true) and must pass the layer filter both ways. Sensors
// don't see other sensors. A destroyed visitor is dropped from inside[] at the next step without
// an exited[] entry.
//
// Not the same as `Sensor` (old SensorSystem awareness volume); physics step 5 replaces that one.
struct SensorOverlap {
    static constexpr int kEvents = 8;
    static constexpr int kInside = 16;

    Entity  entered[kEvents] = {};
    uint8_t enteredCount     = 0;
    Entity  exited[kEvents]  = {};
    uint8_t exitedCount      = 0;
    Entity  inside[kInside]  = {};
    uint8_t insideCount      = 0;

    bool IsInside(Entity e) const {
        for (int i = 0; i < insideCount; ++i) if (inside[i] == e) return true;
        return false;
    }
};

} // namespace Zhenzhu
