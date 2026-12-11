#pragma once
#include "world/World.hpp"
#include "physics/Physics.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/components/PhysicsBody.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/TimeScale.hpp"
#include "combat/CombatComponents.hpp"
#include "combat/CombatFeedback.hpp"
#include <algorithm>
#include <vector>

namespace Zhenzhu {

// Phase::FixedGameplay (after HitboxSystem). Per fixed step:
//   1. counts down Invulnerable / Stunned / HitStop and removes them at 0 (HitStop's TimeScale too);
//   2. applies every Hit queued on a Hurtbox, unless the target is Invulnerable:
//        damage → Health, knock-back impulse dir × knockback (Δv = J / mass, so heavier moves less),
//        i-frames (Hurtbox::invulnerability), stun (control suspended for hitStop + stun),
//        hit-stop: TimeScale 0 on target AND attacker for hitStop seconds (momentum kept);
//   3. deaths: Health::onDied if set (pools release themselves there), else the entity is destroyed.
// Every applied hit also gets its feedback (combat/CombatFeedback.hpp: flash, i-frame blink, camera
// shake) — effect components only, the outcome above is the same with feedback disabled.
class CombatSystem {
public:
    explicit CombatSystem(const CombatFeedback& feedback = {}) : m_Feedback(feedback) {}
    void SetFeedback(const CombatFeedback& feedback) { m_Feedback = feedback; }
    const CombatFeedback& Feedback() const { return m_Feedback; }

    void Update(World& world, float step) {
        auto& raw = world.registry.Raw();
        Tick<Invulnerable>(raw, step);
        Tick<Stunned>(raw, step);
        m_Expired.clear();
        for (auto [e, hs] : raw.view<HitStop>().each()) {
            hs.timeLeft -= step;
            if (hs.timeLeft <= 1e-6f) m_Expired.push_back(e);
        }
        for (auto e : m_Expired) { raw.remove<HitStop>(e); raw.remove<TimeScale>(e); }

        m_Dead.clear();
        for (auto [target, hurt] : raw.view<Hurtbox>().each()) {
            for (int i = 0; i < hurt.pendingCount; ++i) Apply(world, target, hurt, hurt.pending[i]);
            hurt.pendingCount = 0;
        }

        for (auto e : m_Dead) {
            if (!raw.valid(e)) continue;
            auto& hp = raw.get<Health>(e);
            if (hp.current > 0) continue;   // listed twice, already handled
            if (hp.onDied) { auto fn = hp.onDied; fn(e, world.registry); }   // copy: may destroy e
            else           world.registry.Destroy(e);
        }
    }

private:
    template<typename T>
    void Tick(entt::registry& raw, float step) {
        m_Expired.clear();
        for (auto [e, t] : raw.view<T>().each()) {
            t.timeLeft -= step;
            if (t.timeLeft <= 1e-6f) m_Expired.push_back(e);
        }
        for (auto e : m_Expired) raw.remove<T>(e);
    }

    static void Freeze(entt::registry& raw, Entity e, float seconds) {
        if (!raw.valid(e) || !raw.all_of<RigidBody2D>(e)) return;
        auto& hs = raw.get_or_emplace<HitStop>(e);
        hs.timeLeft = std::max(hs.timeLeft, seconds);
        raw.get_or_emplace<TimeScale>(e).scale = 0.f;
    }

    void Apply(World& world, Entity target, const Hurtbox& hurt, const Hit& hit) {
        auto& raw = world.registry.Raw();
        if (raw.all_of<Invulnerable>(target)) return;
        const HitParams& p = hit.params;

        if (auto* hp = raw.try_get<Health>(target)) {
            hp->current -= p.damage;
            if (hp->current <= 0) m_Dead.push_back(target);
        }
        if (p.knockback > 0.f) Physics::ApplyImpulse(world, target, hit.dir * p.knockback);
        if (hurt.invulnerability > 0.f)
            raw.emplace_or_replace<Invulnerable>(target, Invulnerable{hurt.invulnerability});
        if (p.stun > 0.f) {
            auto& st = raw.get_or_emplace<Stunned>(target);
            st.timeLeft = std::max(st.timeLeft, p.hitStop + p.stun);
        }
        if (p.hitStop > 0.f) {
            Freeze(raw, target, p.hitStop);
            Freeze(raw, hit.attacker, p.hitStop);
        }
        OnHitLanded(world, m_Feedback, target, hurt, hit);   // visuals only (flash, blink, shake)
    }

    CombatFeedback      m_Feedback;
    std::vector<Entity> m_Expired;   // scratch, keep their capacity
    std::vector<Entity> m_Dead;
};

} // namespace Zhenzhu
