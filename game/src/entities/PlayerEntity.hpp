#pragma once
#include "world/World.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/Health.hpp"
#include "ecs/components/Tags.hpp"
#include "ecs/components/Script.hpp"
#include "ecs/components/SpawnQueue.hpp"
#include "movement/CharacterControl.hpp"
#include "combat/CombatComponents.hpp"
#include "combat/CombatConfig.hpp"
#include "input/InputManager.hpp"
#include "resources/ResourceManager.hpp"
#include "data/DataManager.hpp"
#include "data/GameConfigDB.hpp"
#include "core/ServiceLocator.hpp"
#include "assets/AssetIDs.hpp"
#include "assets/SpawnTypes.hpp"
#include "utils/Logger.hpp"

namespace Zhenzhu {

struct PlayerController {
    float speed       = 250.f;   // px/s walking
    float runSpeed    = 450.f;   // px/s with "run" held
    float accelFactor = 0.04f;   // CharacterControl::accel = current speed × this (per second)
    float decelFactor = 0.09f;   // CharacterControl::decel = current speed × this
};

// Scene writes aimWorld each frame (camera-converted mouse position).
// Script reads it to compute shoot direction.
struct AimPosition {
    Vec2 world = {};
};

// The simulated part of the player: a dynamic circle on layer "player" with fixed rotation,
// steered through CharacterControl. No rendering, no input: headless tests build it too.
inline Entity SpawnPlayerBody(World& world, const GameConfigDB& cfg, Vec2 pos)
{
    auto& reg = world.registry;
    PlayerController pc;
    pc.speed       = cfg.GetFloat("player.speed",       pc.speed);
    pc.runSpeed    = cfg.GetFloat("player.runSpeed",    pc.runSpeed);
    pc.accelFactor = cfg.GetFloat("player.accelFactor", pc.accelFactor);
    pc.decelFactor = cfg.GetFloat("player.decelFactor", pc.decelFactor);
    int health     = cfg.GetInt  ("player.health",      100);

    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, pos);
    reg.Emplace<PlayerController>(e, pc);
    reg.Emplace<CharacterControl>(e, CharacterControl{{}, pc.speed, pc.speed * pc.accelFactor,
                                                      pc.speed * pc.decelFactor});
    reg.Emplace<IsPlayer>(e);
    reg.Emplace<Hurtbox>(e, LoadHurtbox(cfg, "player"));   // enemies' contact hitboxes target it

    // Melee: a swing (StartSwing, "attack") activates this hitbox; MeleeArc is its area.
    Hitbox melee;
    melee.params  = LoadHitParams(cfg, "melee");
    melee.targets = world.physics.Layers().Bit("enemy");
    reg.Emplace<Hitbox>(e, melee);
    reg.Emplace<MeleeArc>(e, LoadMeleeArc(cfg));

    Health& hp = reg.Emplace<Health>(e, Health{health, health, {}});
    hp.onDied = [health](entt::entity ent, Registry& r) {
        LOG_INFO("Player died! Game over.");
        r.Get<Health>(ent).current = health;  // reset for demo
    };

    Collider2D col;
    col.shape = ColliderShape::Circle;
    col.size  = {cfg.GetFloat("player.radius", 24.f), 0.f};
    world.physics.Layers().Apply(col, "player");
    reg.Emplace<Collider2D>(e, col);

    RigidBody2D rb;
    rb.type          = BodyType::Dynamic;
    rb.fixedRotation = true;
    rb.linearDamping = cfg.GetFloat("player.linearDamping", 8.f);
    rb.mass          = cfg.GetFloat("player.mass",          1.f);
    reg.Emplace<RigidBody2D>(e, rb);
    return e;
}

inline Entity CreatePlayer(World& world, ResourceManager* rm)
{
    auto& reg = world.registry;
    Entity e = SpawnPlayerBody(world, ServiceLocator::Get<DataManager>()->gameConfig, Vec2{0, 0});
    reg.Emplace<AimPosition>(e);
    SpawnQueue& sq = reg.Emplace<SpawnQueue>(e);
    sq.typeId = SpawnTypes::BULLET;

    Sprite& spr = reg.Emplace<Sprite>(e, rm->LoadTexture(Assets::TEX_PLAYER));
    spr.origin = {32, 32};

    // Input only: writes the movement intent (ControlSystem moves the body), melee swings and spawn
    // requests.
    reg.Emplace<Script>(
        e, Script{[](entt::registry& r, Entity self, float /*dt*/) {
            auto* input = ServiceLocator::Get<InputManager>();
            auto& pc    = r.get<PlayerController>(self);
            auto& ctrl  = r.get<CharacterControl>(self);

            // Movement
            Vec2 moveDir = {0, 0};
            if (input->GetAction("move_up")->IsDown()) moveDir.y -= 1.0f;
            if (input->GetAction("move_down")->IsDown()) moveDir.y += 1.0f;
            if (input->GetAction("move_left")->IsDown()) moveDir.x -= 1.0f;
            if (input->GetAction("move_right")->IsDown()) moveDir.x += 1.0f;

            float currentSpeed = input->GetAction("run")->IsDown() ? pc.runSpeed : pc.speed;
            ctrl.desiredDir = moveDir.Normalize();
            ctrl.maxSpeed   = currentSpeed;
            ctrl.accel      = currentSpeed * pc.accelFactor;
            ctrl.decel      = currentSpeed * pc.decelFactor;

            auto& trans = r.get<Transform2D>(self);
            auto& aim   = r.get<AimPosition>(self);
            Vec2  dir   = (aim.world - trans.position).Normalize();

            // Melee swing toward the aim (HitboxSystem / CombatSystem do the rest).
            if (input->GetAction("attack")->IsPressed())
                StartSwing(r.get<Hitbox>(self), r.get<MeleeArc>(self), dir);

            // Request spawn — SpawnSystem dispatches to registered handler
            // Fire: a click / tap on the world (not one the HUD captured, e.g. the joystick) or the key.
            if (input->Pointers().FreePressed() || input->GetAction("jump")->IsPressed()) {
                auto* dm2   = ServiceLocator::Get<DataManager>();
                int   pellets = dm2->gameConfig.GetInt  ("player.shotgun.pellets", 5);
                float spread  = dm2->gameConfig.GetFloat("player.shotgun.spread",  0.3f);

                auto& q     = r.get<SpawnQueue>(self);

                for (int i = 0; i < pellets; ++i) {
                    float angle = (pellets > 1)
                        ? -spread * 0.5f + spread * (i / float(pellets - 1))
                        : 0.f;
                    Vec2 spreadDir = Math2D::Rotate(dir, angle);
                    q.Push(trans.position + spreadDir * 36.f, spreadDir);
                }
            }
        }});

    return e;
}

}  // namespace Zhenzhu
