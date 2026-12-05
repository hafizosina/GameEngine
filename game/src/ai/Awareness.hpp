#pragma once
#include "world/World.hpp"
#include "ecs/components/Transform2D.hpp"
#include "physics/CollisionLayers.hpp"
#include <cstdint>

namespace Zhenzhu {

// What an AI entity can see: every body within `radius` that passes `filter` (layers resolved once
// at spawn, e.g. layers.Only({"player"})). Filled by AwarenessSystem each fixed step with a Box2D
// overlap query; AI conditions and steering read seen[] (AIBehaviors::TagSeen / SeekFirst).
struct Awareness {
    static constexpr int kMax = 8;

    float           radius = 200.f;   // px
    CollisionFilter filter;           // which layers it notices (filter.ignore = self, set by the system)

    Entity  seen[kMax] = {};
    uint8_t seenCount  = 0;

    bool Sees(Entity e) const {
        for (int i = 0; i < seenCount; ++i) if (seen[i] == e) return true;
        return false;
    }
};

// Phase::FixedControl, before the AI (FSMSystem): refreshes every Awareness from the physics world
// (positions of the last step). Fixed capacity, no allocation.
struct AwarenessSystem {
    void Update(World& world, float) {
        for (auto [e, a, t] : world.registry.Raw().view<Awareness, Transform2D>().each()) {
            a.filter.ignore = e;
            a.seenCount = (uint8_t)world.physics.OverlapCircle(t.position, a.radius, a.filter,
                                                               a.seen, Awareness::kMax);
        }
    }
};

} // namespace Zhenzhu
