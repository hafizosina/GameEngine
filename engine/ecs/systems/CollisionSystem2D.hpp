#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/Contacts.hpp"
#include "ecs/components/Tags.hpp"
#include "utils/Math2D.hpp"
#include <cmath>

namespace Zhenzhu {

// Trigger-based broad-phase collision.
// Writes results into Contacts components — no EventBus, no allocations.
// Suitable for hundreds of entities per frame (colony sim scale).
//
// Call once per frame from Scene::Update() BEFORE game logic reads Contacts.
//   m_CollisionSystem.Update(m_Registry);
//
// Reading contacts in game code:
//   for (auto [e, contacts] : reg.View<IsTrigger, Contacts>().each()) {
//       for (int i = 0; i < contacts.count; ++i)
//           DoSomething(e, contacts.entities[i]);
//   }
class CollisionSystem2D {
public:
    void Update(Registry& reg) {
        // Clear contacts from last frame
        for (auto [e, c] : reg.View<Contacts>().each())
            c.Clear();

        auto triggers = reg.View<Transform2D, Collider2D, IsTrigger>();
        auto others   = reg.View<Transform2D, Collider2D>();

        for (auto [trigEnt, trigT, trigC] : triggers.each()) {
            for (auto [othEnt, othT, othC] : others.each()) {
                if (trigEnt == othEnt) continue;
                if (!Overlaps(trigT, trigC, othT, othC)) continue;

                // Lazy-emplace Contacts on the trigger entity
                if (!reg.Has<Contacts>(trigEnt))
                    reg.Emplace<Contacts>(trigEnt);
                reg.Get<Contacts>(trigEnt).Add(othEnt);
            }
        }
    }

private:
    // Convention (see Collider2D.hpp): position + offset is the CENTRE of the shape.
    static bool Overlaps(const Transform2D& aT, const Collider2D& aC,
                         const Transform2D& bT, const Collider2D& bC) {
        Vec2 aPos = aT.position + aC.offset;
        Vec2 bPos = bT.position + bC.offset;

        if (aC.shape == ColliderShape::Box && bC.shape == ColliderShape::Box) {
            return std::fabs(aPos.x - bPos.x) * 2.f < aC.size.x + bC.size.x &&
                   std::fabs(aPos.y - bPos.y) * 2.f < aC.size.y + bC.size.y;
        }
        if (aC.shape == ColliderShape::Circle && bC.shape == ColliderShape::Circle) {
            return Math2D::Distance(aPos, bPos) < (aC.size.x + bC.size.x);
        }
        // Box vs Circle: nearest point of the box to the circle's centre
        const Collider2D& box    = (aC.shape == ColliderShape::Box) ? aC : bC;
        const Vec2&       boxPos = (aC.shape == ColliderShape::Box) ? aPos : bPos;
        const Collider2D& cir    = (aC.shape == ColliderShape::Circle) ? aC : bC;
        const Vec2&       cirPos = (aC.shape == ColliderShape::Circle) ? aPos : bPos;

        float hw = box.size.x * 0.5f, hh = box.size.y * 0.5f;
        float nearX = Math2D::Clamp(cirPos.x, boxPos.x - hw, boxPos.x + hw);
        float nearY = Math2D::Clamp(cirPos.y, boxPos.y - hh, boxPos.y + hh);
        float dx = cirPos.x - nearX, dy = cirPos.y - nearY;
        return (dx * dx + dy * dy) < (cir.size.x * cir.size.x);
    }
};

} // namespace Zhenzhu
