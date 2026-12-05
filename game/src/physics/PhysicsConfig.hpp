#pragma once
#include "data/GameConfigDB.hpp"
#include "physics/PhysicsWorld2D.hpp"

namespace Zhenzhu {

// game_config.json "physics" → PhysicsSettings (the engine only has defaults). Layer names are
// game data: "layers" lists them (first = bit 0 = Collider2D's default layer), "collides" says
// which layers each one accepts. Read once in OnEnter; F5 hot reload takes effect on scene re-entry.
inline PhysicsSettings LoadPhysicsSettings(const GameConfigDB& cfg) {
    PhysicsSettings s;
    s.gravity        = { cfg.GetFloat("physics.gravityX", 0.f), cfg.GetFloat("physics.gravityY", 0.f) };
    s.subSteps       = cfg.GetInt  ("physics.subSteps",       s.subSteps);
    s.pixelsPerMetre = cfg.GetFloat("physics.pixelsPerMetre", s.pixelsPerMetre);

    for (const auto& name : cfg.GetStringList("physics.layers")) s.layers.Add(name);
    for (const auto& name : cfg.ChildKeys("physics.collides"))
        s.layers.SetCollides(name, cfg.GetStringList("physics.collides." + name));
    return s;
}

} // namespace Zhenzhu
