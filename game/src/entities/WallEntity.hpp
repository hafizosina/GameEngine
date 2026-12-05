#pragma once
#include "world/World.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/Tags.hpp"
#include "resources/ResourceManager.hpp"
#include "assets/AssetIDs.hpp"

namespace Zhenzhu {

inline constexpr float kWallTile = 64.f;   // px, the wall texture's size

// The simulated part of a wall: one static box on layer "world". `centre` / `size` in px.
inline Entity SpawnWallBody(World& world, Vec2 centre, Vec2 size)
{
    auto& reg = world.registry;
    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, centre);
    reg.Emplace<IsWall>(e);

    Collider2D col;
    col.shape      = ColliderShape::Box;
    col.size       = size;
    col.debugColor = {255, 220, 0, 200};
    world.physics.Layers().Apply(col, "world");
    reg.Emplace<Collider2D>(e, col);

    RigidBody2D rb;
    rb.type = BodyType::Static;
    reg.Emplace<RigidBody2D>(e, rb);
    return e;
}

// A straight wall of `count` 64×64 tiles starting at the tile centre `start`: one static body for
// the whole run (no seams for characters to catch on), plus one sprite entity per tile.
inline void CreateWallSegment(World& world, ResourceManager* rm, Vec2 start, int count, bool vertical)
{
    const Vec2 step   = vertical ? Vec2{0.f, kWallTile} : Vec2{kWallTile, 0.f};
    const Vec2 centre = start + step * ((count - 1) * 0.5f);
    const Vec2 size   = vertical ? Vec2{kWallTile, kWallTile * count} : Vec2{kWallTile * count, kWallTile};
    SpawnWallBody(world, centre, size);

    auto& reg = world.registry;
    for (int i = 0; i < count; ++i) {
        Entity tile = reg.CreateEntity();
        reg.Emplace<Transform2D>(tile, start + step * float(i));
        Sprite& spr = reg.Emplace<Sprite>(tile, rm->LoadTexture(Assets::TEX_WALL));
        spr.origin  = {kWallTile * 0.5f, kWallTile * 0.5f};
    }
}

} // namespace Zhenzhu
