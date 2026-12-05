#pragma once
#include "world/World.hpp"

namespace Zhenzhu {

// Steps the scene's Box2D world (World::physics) once per fixed step, then writes every moving
// body back to Transform2D. Register it in Phase::FixedPhysics to opt in — World never steps
// physics on its own:
//
//   m_World.physics.Init(settings);                       // OnEnter
//   m_World.Add<PhysicsStepSystem>(Phase::FixedPhysics);
//
// Inside one Update: PhysicsContacts / SensorOverlap per-step lists cleared → pending bodies
// created → TimeScale applied → b2World_Step → TimeScale restored → contact / sensor events read
// → body → Transform2D. Systems in FixedContacts and later see this step's events.
// Interpolation keeps working: World::FixedUpdate snapshots positions before any phase runs.
struct PhysicsStepSystem {
    void Update(World& world, float step) {
        world.physics.Step(step);
        world.physics.SyncTransforms();
    }
};

} // namespace Zhenzhu
