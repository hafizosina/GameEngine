#pragma once
#include "world/World.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/PhysicsContacts.hpp"
#include "ecs/components/SensorOverlap.hpp"
#include "ecs/components/Transform2D.hpp"
#include "combat/CombatComponents.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

// Phase::FixedContacts (after PhysicsStepSystem): every active Hitbox × what its area touches this
// step → a Hit queued on the target's Hurtbox, if the target's layer is one of Hitbox::targets.
// CombatSystem applies the queue in FixedGameplay. Also counts down the active windows and melee
// cooldowns. Fixed capacity, no allocation.
class HitboxSystem {
public:
    void Update(World& world, float step) {
        auto& raw = world.registry.Raw();
        for (auto [e, hb] : raw.view<Hitbox>().each()) {
            if (auto* arc = raw.try_get<MeleeArc>(e))
                arc->cooldownLeft = std::max(0.f, arc->cooldownLeft - step);
            if (!hb.IsActive()) continue;

            m_Step.Clear();   // one hit per target per step, whatever lists it shows up in
            if (const auto* arc = raw.try_get<MeleeArc>(e)) {
                QueryArc(world, e, hb, *arc);
            } else {
                if (const auto* c = raw.try_get<PhysicsContacts>(e)) {
                    for (int i = 0; i < c->beginCount; ++i)    Consider(world, e, hb, c->begin[i]);
                    for (int i = 0; i < c->touchingCount; ++i) Consider(world, e, hb, c->touching[i]);
                }
                if (const auto* s = raw.try_get<SensorOverlap>(e)) {
                    for (int i = 0; i < s->enteredCount; ++i)  Consider(world, e, hb, s->entered[i]);
                    for (int i = 0; i < s->insideCount; ++i)   Consider(world, e, hb, s->inside[i]);
                }
            }
            if (!hb.alwaysActive) hb.activeLeft = std::max(0.f, hb.activeLeft - step);
        }
    }

private:
    static constexpr int kQueryMax = 32;

    void QueryArc(World& world, Entity e, Hitbox& hb, const MeleeArc& arc) {
        const Vec2 origin = world.registry.Get<Transform2D>(e).position;
        CollisionFilter filter;
        filter.mask           = hb.targets;
        filter.includeSensors = false;
        filter.ignore         = e;
        const int n = world.physics.OverlapCircle(origin, arc.reach, filter, m_Found, kQueryMax);
        const float cosHalf = std::cos(Math2D::DegreesToRad(arc.arcDegrees * 0.5f));
        for (int i = 0; i < n; ++i) {
            const auto* t = world.registry.Raw().try_get<Transform2D>(m_Found[i]);
            if (!t) continue;
            const Vec2 to = t->position - origin;
            const float len = to.Length();
            if (len > 0.f && (to / len).Dot(arc.aim) < cosHalf) continue;   // outside the arc
            Consider(world, e, hb, m_Found[i]);
        }
    }

    void Consider(World& world, Entity attacker, Hitbox& hb, Entity target) {
        auto& raw = world.registry.Raw();
        if (!raw.valid(target) || target == attacker) return;
        auto* hurt = raw.try_get<Hurtbox>(target);
        const auto* col = raw.try_get<Collider2D>(target);
        if (!hurt || !col || !(col->layer & hb.targets)) return;
        if (!m_Step.TryAdd(target)) return;
        if (hb.oncePerActivation && !hb.hitOnce.TryAdd(target)) return;

        Vec2 dir = hb.knockDir.Normalize();
        if (dir.Length() == 0.f) {
            const auto* ta = raw.try_get<Transform2D>(attacker);
            const auto* tt = raw.try_get<Transform2D>(target);
            if (ta && tt) dir = (tt->position - ta->position).Normalize();
        }
        hurt->Push(Hit{attacker, dir, hb.params});
    }

    Entity          m_Found[kQueryMax] = {};
    HitOnce<kQueryMax> m_Step;
};

} // namespace Zhenzhu
