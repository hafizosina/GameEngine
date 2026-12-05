#pragma once
#include <vector>
#include <entt/entt.hpp>
#include "ecs/Registry.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/components/DealsDamage.hpp"
#include "ecs/components/PhysicsContacts.hpp"

namespace Zhenzhu {

// Applies DealsDamage to the Health of every body a DealsDamage body STARTS touching (Box2D solid
// contacts, PhysicsContacts::begin). Register in a fixed phase after PhysicsStepSystem.
// DealsDamage::targets filters by the target's Collider2D::layer (default: every layer).
//
// Death resolution per entity (when health.current <= 0):
//   onDied set → copy + call it (responsible for cleanup and optional destroy)
//   onDied null → registry.Destroy(entity)
class DamageOnContactSystem {
public:
    void Update(Registry& reg) {
        auto& raw = reg.Raw();
        m_ToKill.clear();

        for (auto [self, deals, contacts] : raw.view<DealsDamage, PhysicsContacts>().each()) {
            for (int i = 0; i < contacts.beginCount; ++i) {
                entt::entity target = contacts.begin[i];
                if (!raw.valid(target) || !raw.all_of<Health>(target)) continue;
                const auto* col = raw.try_get<Collider2D>(target);
                if (!col || !(col->layer & deals.targets)) continue;

                auto& hp = raw.get<Health>(target);
                hp.current -= deals.amount;
                if (hp.current <= 0) m_ToKill.push_back(target);
            }
        }

        for (entt::entity e : m_ToKill) {
            if (!raw.valid(e)) continue;
            auto& hp = raw.get<Health>(e);
            if (hp.current > 0) continue;   // listed twice, already handled
            if (hp.onDied) {
                auto fn = hp.onDied; // copy before entity destruction invalidates the component
                fn(e, reg);
            } else {
                reg.Destroy(e);
            }
        }
    }

private:
    std::vector<entt::entity> m_ToKill;
};

} // namespace Zhenzhu
