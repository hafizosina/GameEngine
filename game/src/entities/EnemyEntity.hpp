#pragma once
#include "world/World.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/PhysicsContacts.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/components/Tags.hpp"
#include "ecs/components/FiniteStateMachine.hpp"
#include "ai/AIBehaviors.hpp"
#include "ai/Awareness.hpp"
#include "movement/CharacterControl.hpp"
#include "combat/CombatComponents.hpp"
#include "combat/CombatConfig.hpp"
#include "resources/ResourceManager.hpp"
#include "data/DataManager.hpp"
#include "data/GameConfigDB.hpp"
#include "core/ServiceLocator.hpp"
#include "assets/AssetIDs.hpp"

namespace Zhenzhu {

struct EnemyAI {
    float walkSpeed = 50.f;
    float runSpeed  = 120.f;
};

// The simulated part of a slime: a dynamic circle on layer "enemy", an FSM that writes
// CharacterControl, Awareness of the player for sensing, a Hurtbox and a contact Hitbox. No rendering: headless tests build it.
inline Entity SpawnSlimeBody(World& world, const GameConfigDB& cfg, Vec2 pos)
{
    auto& reg = world.registry;
    const auto& layers   = world.physics.Layers();
    float walkSpeed      = cfg.GetFloat("enemies.slime.walkSpeed",       60.f);
    float runSpeed       = cfg.GetFloat("enemies.slime.runSpeed",        130.f);
    int   health         = cfg.GetInt  ("enemies.slime.health",          30);
    float detectionRange = cfg.GetFloat("enemies.slime.detectionRadius", 200.f);

    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, pos);
    reg.Emplace<EnemyAI>(e, EnemyAI{walkSpeed, runSpeed});
    reg.Emplace<CharacterControl>(e, CharacterControl{{}, walkSpeed,
                                                      cfg.GetFloat("enemies.slime.accel", 0.f),
                                                      cfg.GetFloat("enemies.slime.decel", 0.f)});
    reg.Emplace<IsEnemy>(e);
    reg.Emplace<Health>(e, Health{health, health, {}});
    reg.Emplace<Hurtbox>(e, LoadHurtbox(cfg, "slime"));

    // Contact damage: the slime's own body is an always-on hitbox against the player. Repeats are
    // gated by the player's i-frames, not HitOnce (a slime pressing on the player keeps hurting).
    Hitbox contact;
    contact.params            = LoadHitParams(cfg, "slimeContact");
    contact.targets           = layers.Bit("player");
    contact.alwaysActive      = true;
    contact.oncePerActivation = false;
    reg.Emplace<Hitbox>(e, contact);

    // Sensing: a physics overlap query for the player only (AwarenessSystem).
    Awareness& aware = reg.Emplace<Awareness>(e);
    aware.radius = detectionRange;
    aware.filter = layers.Only({"player"});

    reg.Emplace<WanderBehavior>(e);

    auto& fsm = reg.Emplace<FiniteStateMachine>(e);

    // State 0: Wander — roam randomly until the player is seen.
    // Box2D keeps slimes out of walls and each other, so there is no separation steering.
    fsm.AddState({
        0, "Wander",
        nullptr,
        [](entt::registry& r, Entity self, float dt) {
            AIBehaviors::Wander(r, self, dt, r.get<EnemyAI>(self).walkSpeed);
        },
        nullptr
    });

    // State 1: Chase — seek the player at full speed.
    fsm.AddState({
        1, "Chase",
        nullptr,
        [](entt::registry& r, Entity self, float dt) {
            AIBehaviors::SeekFirst<IsPlayer>(r, self, dt, r.get<EnemyAI>(self).runSpeed, 5.f);
        },
        nullptr
    });

    // Wander → Chase when the player is seen; Chase → Wander when it isn't any more.
    fsm.AddTransition({0, 1, [](entt::registry& r, Entity self, float dt) {
        return AIBehaviors::TagSeen<IsPlayer>(r, self, dt);
    }});
    fsm.AddTransition({1, 0, [](entt::registry& r, Entity self, float dt) {
        return !AIBehaviors::TagSeen<IsPlayer>(r, self, dt);
    }});

    Collider2D col;
    col.shape = ColliderShape::Circle;
    col.size  = {cfg.GetFloat("enemies.slime.radius", 20.f), 0.f};
    layers.Apply(col, "enemy");
    reg.Emplace<Collider2D>(e, col);

    RigidBody2D rb;
    rb.type          = BodyType::Dynamic;
    rb.fixedRotation = true;
    rb.linearDamping = cfg.GetFloat("enemies.slime.linearDamping", 6.f);
    rb.mass          = cfg.GetFloat("enemies.slime.mass",          1.f);
    reg.Emplace<RigidBody2D>(e, rb);
    reg.Emplace<PhysicsContacts>(e);
    return e;
}

inline Entity CreateEnemy(World& world, ResourceManager* rm, Vec2 pos)
{
    Entity e = SpawnSlimeBody(world, ServiceLocator::Get<DataManager>()->gameConfig, pos);
    Sprite& spr = world.registry.Emplace<Sprite>(e, rm->LoadTexture(Assets::TEX_ENEMY));
    spr.origin  = {32, 32};
    return e;
}

} // namespace Zhenzhu
