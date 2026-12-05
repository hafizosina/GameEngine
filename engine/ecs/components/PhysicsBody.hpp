#pragma once
#include "utils/Math2D.hpp"
#include <cstdint>

namespace Zhenzhu {

// Runtime link from an entity to its Box2D body. Written ONLY by PhysicsWorld2D: added when the
// body is created (from RigidBody2D + Transform2D + Collider2D), removed — which destroys the body —
// when RigidBody2D or Collider2D is removed / replaced, or the entity is destroyed.
// Game code never adds, edits or removes it; use the Physics:: helpers.
struct PhysicsBody {
    uint64_t id = 0;            // packed b2BodyId (0 = none). Opaque: no Box2D types outside the wrapper.
    Vec2     syncedPos = {};    // Transform2D as last written by the wrapper (debug: outside writes)
    float    syncedRot = 0.f;
    bool     warned    = false; // outside-write warning already logged for this body
};

} // namespace Zhenzhu
