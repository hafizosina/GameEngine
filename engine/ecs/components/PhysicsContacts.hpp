#pragma once
#include "ecs/Entity.hpp"
#include <cstdint>

namespace Zhenzhu {

// Solid (non-sensor) Box2D contacts of a body entity, polled. Add it to an entity with a
// RigidBody2D that wants to know what it bumps into. Written by PhysicsWorld2D after every step
// (PhysicsStepSystem); zero allocation, no EventBus.
//
//   begin[]    — entities that STARTED touching during the last fixed step
//   ended[]    — entities that STOPPED touching during the last fixed step
//   touching[] — everything touching now (kept across steps)
//
// begin / ended are cleared at the start of every fixed step. Entries beyond the capacity are
// dropped. A destroyed partner is dropped from touching[] at the next step without an ended[]
// entry (there is no entity left to report).
//
// Not the same as `Contacts` (old CollisionSystem2D trigger overlaps). Physics step 5 ports the
// demo and deletes the old systems; `Contacts` then goes and DamageOnContactSystem reads this.
struct PhysicsContacts {
    static constexpr int kEvents   = 8;
    static constexpr int kTouching = 8;

    Entity  begin[kEvents]      = {};
    uint8_t beginCount          = 0;
    Entity  ended[kEvents]      = {};
    uint8_t endedCount          = 0;
    Entity  touching[kTouching] = {};
    uint8_t touchingCount       = 0;

    bool IsTouching(Entity e) const {
        for (int i = 0; i < touchingCount; ++i) if (touching[i] == e) return true;
        return false;
    }
    bool Began(Entity e) const {
        for (int i = 0; i < beginCount; ++i) if (begin[i] == e) return true;
        return false;
    }
};

} // namespace Zhenzhu
