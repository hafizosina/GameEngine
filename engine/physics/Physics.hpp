#pragma once
#include "physics/PhysicsWorld2D.hpp"
#include "world/World.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include <cmath>

// Game-facing helpers: the only way game code moves a body. Units are pixels, px/s, kg·px/s.
// Each helper creates the body first if the entity was spawned since the last fixed step
// (RigidBody2D + Transform2D present), so "spawn, then SetVelocity" works in the same frame.
// Entities without a body (or a RigidBody2D) are ignored; getters return 0.
namespace Zhenzhu::Physics {

inline void  SetVelocity (PhysicsWorld2D& p, Entity e, Vec2 v)      { p.SetVelocity(e, v); }
inline Vec2  GetVelocity (PhysicsWorld2D& p, Entity e)              { return p.GetVelocity(e); }
inline void  ApplyImpulse(PhysicsWorld2D& p, Entity e, Vec2 j)      { p.ApplyImpulse(e, j); }
inline void  Teleport    (PhysicsWorld2D& p, Entity e, Vec2 pos)    { p.Teleport(e, pos); }
inline void  SetEnabled  (PhysicsWorld2D& p, Entity e, bool on)     { p.SetEnabled(e, on); }
inline bool  IsEnabled   (PhysicsWorld2D& p, Entity e)              { return p.IsEnabled(e); }
inline float GetMass     (PhysicsWorld2D& p, Entity e)              { p.EnsureBody(e); return p.GetMass(e); }

inline void  SetVelocity (World& w, Entity e, Vec2 v)               { w.physics.SetVelocity(e, v); }
inline Vec2  GetVelocity (World& w, Entity e)                       { return w.physics.GetVelocity(e); }
inline void  ApplyImpulse(World& w, Entity e, Vec2 j)               { w.physics.ApplyImpulse(e, j); }
inline void  Teleport    (World& w, Entity e, Vec2 pos)             { w.physics.Teleport(e, pos); }
inline void  SetEnabled  (World& w, Entity e, bool on)              { w.physics.SetEnabled(e, on); }
inline bool  IsEnabled   (World& w, Entity e)                       { return w.physics.IsEnabled(e); }
inline float GetMass     (World& w, Entity e)                       { return GetMass(w.physics, e); }

// For controllers that set the velocity every fixed step (character control): sets the velocity
// so that the body moves at `v` at the END of the next step of length `step`, i.e. with its
// RigidBody2D::linearDamping undone. Box2D damps once per sub-step (v /= 1 + h·damping), so a plain
// SetVelocity on a damped body would settle well below `v`. Damping still acts on everything the
// controller doesn't set (knock-back while the controller is suspended).
inline void DriveVelocity(World& w, Entity e, Vec2 v, float step) {
    const auto* rb = w.registry.Raw().try_get<RigidBody2D>(e);
    float comp = 1.f;
    if (rb && rb->linearDamping > 0.f && step > 0.f) {
        const int   n = w.physics.Settings().subSteps;
        const float h = step / float(n);
        comp = std::pow(1.f + h * rb->linearDamping, float(n));
    }
    w.physics.SetVelocity(e, v * comp);
}

} // namespace Zhenzhu::Physics
