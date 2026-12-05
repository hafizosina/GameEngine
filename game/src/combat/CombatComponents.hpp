#pragma once
#include "ecs/Entity.hpp"
#include "physics/HitOnce.hpp"
#include "utils/Math2D.hpp"
#include <cstdint>

// Combat rules of the demo (game code; the engine only provides the mechanisms: contacts, sensor
// overlaps, queries, impulses, TimeScale, HitOnce). Values come from game_config.json "combat"
// (combat/CombatConfig.hpp). How it fits together: docs/guide/combat.md.

namespace Zhenzhu {

// What a hitbox does to what it hits.
struct HitParams {
    int   damage    = 0;
    float knockback = 0.f;   // impulse, kg·px/s, along the hit direction (mass does the rest)
    float hitStop   = 0.f;   // s both attacker and target are frozen (TimeScale 0)
    float stun      = 0.f;   // s the target's CharacterControl is suspended (after the hit-stop)
};

// One landed hit, queued on the target's Hurtbox by HitboxSystem, applied by CombatSystem.
struct Hit {
    Entity    attacker = NullEntity;
    Vec2      dir      = {};    // unit, attacker → target (or the attacker's travel direction)
    HitParams params;
};

// "Can be hit": the target side. Which attacks reach it is decided by its collision layer (its
// Collider2D::layer against Hitbox::targets); the body's own shape is the hurt area.
struct Hurtbox {
    static constexpr int kPending = 8;

    float invulnerability = 0.f;   // s of i-frames after a hit lands (0 = none: every hit lands)

    // Written by HitboxSystem, emptied by CombatSystem every fixed step.
    Hit     pending[kPending] = {};
    uint8_t pendingCount      = 0;

    void Push(const Hit& h) { if (pendingCount < kPending) pending[pendingCount++] = h; }
};

// The attacker side. Its area is, in this order:
//   - a MeleeArc on the same entity (a query in front of it, while active), or
//   - the entity's own body: PhysicsContacts (solid: pellets, contact damage) and / or
//     SensorOverlap (a sensor body).
struct Hitbox {
    HitParams params;
    uint32_t  targets            = 0;       // collision layer bits it hits (CollisionLayers::Bit)
    bool      alwaysActive       = false;   // contact damage; else only during the active window
    float     activeLeft         = 0.f;     // s left in the active window (Activate)
    bool      oncePerActivation  = true;    // each target once per activation (HitOnce); false:
                                            // the target's i-frames gate repeats (contact damage)
    Vec2      knockDir           = {};      // non-zero: hits push this way (a projectile's shot
                                            // direction); zero: attacker centre → target centre
    HitOnce<16> hitOnce;

    void Activate(float window) { activeLeft = window; hitOnce.Clear(); }
    bool IsActive() const       { return alwaysActive || activeLeft > 0.f; }
};

// A melee swing's area: targets whose centre is within `reach` of the attacker's centre and within
// arcDegrees / 2 of `aim`. Drives the Hitbox on the same entity (HitboxSystem queries it each step
// of the active window).
struct MeleeArc {
    float reach        = 64.f;    // px from the attacker's centre
    float arcDegrees   = 120.f;   // full opening angle
    float activeTime   = 0.1f;    // s the swing's hitbox stays active
    float cooldown     = 0.3f;    // s between swings
    float cooldownLeft = 0.f;
    Vec2  aim          = {1.f, 0.f};   // unit
};

// Starts a swing toward `aim` if the cooldown allows: activates the Hitbox for arc.activeTime (each
// target at most once per swing). True if it started.
inline bool StartSwing(Hitbox& hb, MeleeArc& arc, Vec2 aim) {
    if (arc.cooldownLeft > 0.f || aim.Length() == 0.f) return false;
    arc.aim          = aim.Normalize();
    arc.cooldownLeft = arc.cooldown;
    hb.Activate(arc.activeTime);
    return true;
}

// Timed states, counted down by CombatSystem every fixed step and removed at 0.
struct Invulnerable { float timeLeft = 0.f; };   // i-frames: hits are ignored
struct Stunned      { float timeLeft = 0.f; };   // ControlSystem leaves the body alone
struct HitStop      { float timeLeft = 0.f; };   // TimeScale 0 until it runs out

} // namespace Zhenzhu
