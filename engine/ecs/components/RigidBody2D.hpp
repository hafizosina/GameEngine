#pragma once

namespace Zhenzhu {

enum class BodyType { Dynamic, Static, Kinematic };

// What the Box2D body should be (authored, pure data). An entity with RigidBody2D + Transform2D
// (+ usually Collider2D) gets a body from PhysicsWorld2D at the start of the next fixed step, or at
// once when a Physics:: helper touches it — so components can be added in any order. From then on
// the BODY owns the position: Transform2D is written from the body after every step. Move it with
// Physics::SetVelocity / ApplyImpulse / Teleport, never by writing Transform2D.
//
// Changing a field after the body exists: registry replace / patch rebuilds the body (velocity is
// lost). Writing the field through get<>() has no effect on the body.
struct RigidBody2D {
    BodyType type           = BodyType::Dynamic;
    float    linearDamping  = 0.f;    // velocity loss per second (top-down "floor friction")
    float    angularDamping = 0.f;
    float    mass           = 0.f;    // kg; 0 = Collider2D::density × area (1 m = PixelsPerMetre px)
    float    gravityScale   = 1.f;
    bool     fixedRotation  = true;   // characters don't spin
    bool     bullet         = false;  // continuous collision against dynamic bodies too (fast shots)
};

} // namespace Zhenzhu
