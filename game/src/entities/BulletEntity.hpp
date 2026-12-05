#pragma once
#include "world/World.hpp"
#include "physics/Physics.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/PhysicsContacts.hpp"
#include "ecs/components/Tags.hpp"
#include "ecs/components/TimerComponent.hpp"
#include "systems/ProjectileSystem.hpp"
#include "combat/CombatComponents.hpp"
#include "combat/CombatConfig.hpp"
#include "resources/ResourceManager.hpp"
#include "data/DataManager.hpp"
#include "data/GameConfigDB.hpp"
#include "core/ServiceLocator.hpp"
#include "pool/ObjectPool.hpp"
#include "pool/PoolManager.hpp"
#include "pool/Poolable.hpp"
#include "assets/AssetIDs.hpp"

namespace Zhenzhu {

class Bullet : public Poolable {
public:
    entt::entity entity = entt::null;
    void OnAcquire() override {}
    void OnRelease() override {}
};

// Stored on the bullet entity so cleanup callbacks are self-contained.
struct PooledBullet {
    ObjectPool<Bullet>* pool;
    Bullet*             object;
};

// Back to the pool, entity (and its Box2D body) destroyed. Lifetime timer and ProjectileSystem.
inline void ReleaseBullet(entt::registry& r, entt::entity e) {
    if (!r.valid(e)) return;
    auto& pb = r.get<PooledBullet>(e);
    pb.pool->Release(pb.object);
    r.destroy(e);
}

// The simulated part of a shotgun pellet: a small dynamic `bullet` body on layer "playerAttack"
// (continuous collision against walls AND moving slimes, so it never tunnels), used up on its
// first solid contact (ProjectileSystem), or after its lifetime (TimerComponent).
// Solid rather than a sensor: Box2D v3.2 sweeps solid shapes, not sensor shapes, so a sensor pellet
// could skip thin geometry. Its mass is tiny, so the contact itself barely pushes a slime.
inline Bullet* SpawnPellet(World& world, const GameConfigDB& cfg, ObjectPool<Bullet>* pool,
                           Vec2 pos, Vec2 dir)
{
    auto& reg      = world.registry;
    float speed    = cfg.GetFloat("bullet.speed",    500.f);
    float lifetime = cfg.GetFloat("bullet.lifetime", 1.5f);

    Bullet* obj = pool->Acquire();
    Entity  e   = obj->entity = reg.CreateEntity();

    reg.Emplace<PooledBullet>(e, PooledBullet{pool, obj});
    reg.Emplace<Transform2D>(e, pos);
    reg.Emplace<IsBullet>(e);

    // Hits the first enemy it touches, once, pushing it along the shot.
    Hitbox hb;
    hb.params       = LoadHitParams(cfg, "pellet");
    hb.targets      = world.physics.Layers().Bit("enemy");
    hb.alwaysActive = true;
    hb.knockDir     = dir;
    reg.Emplace<Hitbox>(e, hb);
    reg.Emplace<Projectile>(e, Projectile{&ReleaseBullet});
    reg.Emplace<TimerComponent>(e, TimerComponent{.timeLeft = lifetime, .onTimeout = &ReleaseBullet});

    Collider2D col;
    col.shape = ColliderShape::Circle;
    col.size  = {cfg.GetFloat("bullet.radius", 8.f), 0.f};
    world.physics.Layers().Apply(col, "playerAttack");
    reg.Emplace<Collider2D>(e, col);

    RigidBody2D rb;
    rb.type   = BodyType::Dynamic;
    rb.bullet = true;
    rb.mass   = cfg.GetFloat("bullet.mass", 0.01f);
    reg.Emplace<RigidBody2D>(e, rb);
    reg.Emplace<PhysicsContacts>(e);

    Physics::SetVelocity(world, e, dir * speed);   // creates the body now
    return obj;
}

inline Bullet* CreateBullet(World& world, ResourceManager* rm, Vec2 pos, Vec2 dir)
{
    Bullet* obj = SpawnPellet(world, ServiceLocator::Get<DataManager>()->gameConfig,
                              world.pools.Get<Bullet>("bullets"), pos, dir);
    Sprite& spr = world.registry.Emplace<Sprite>(obj->entity, rm->LoadTexture(Assets::TEX_BULLET));
    spr.origin  = {16, 16};
    return obj;
}

} // namespace Zhenzhu
