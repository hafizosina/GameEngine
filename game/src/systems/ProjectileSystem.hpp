#pragma once
#include "world/World.hpp"
#include "ecs/components/PhysicsContacts.hpp"
#include <vector>

namespace Zhenzhu {

// A body that is used up when it touches something solid (a wall, an enemy body). Its own collision
// layer decides what it can touch. `release` returns it to its pool (or destroys it); null = destroy.
struct Projectile {
    void (*release)(entt::registry&, entt::entity) = nullptr;
};

// Phase::FixedLate: every Projectile whose PhysicsContacts got a begin this step is released —
// after the contact phase and combat have read the same contacts. Needs PhysicsContacts on the
// projectile.
class ProjectileSystem {
public:
    void Update(World& world, float) {
        auto& raw = world.registry.Raw();
        m_Done.clear();
        for (auto [e, p, c] : raw.view<Projectile, PhysicsContacts>().each())
            if (c.beginCount > 0) m_Done.push_back(e);
        for (auto e : m_Done) {
            if (!raw.valid(e)) continue;
            auto release = raw.get<Projectile>(e).release;
            if (release) release(raw, e);
            else         raw.destroy(e);
        }
    }

private:
    std::vector<entt::entity> m_Done;   // keeps its capacity
};

} // namespace Zhenzhu
