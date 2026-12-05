#pragma once
#include "world/World.hpp"
#include "ecs/systems/FSMSystem.hpp"
#include "ecs/systems/PhysicsStepSystem.hpp"
#include "ecs/systems/TimerSystem.hpp"
#include "ai/Awareness.hpp"
#include "combat/CombatSystem.hpp"
#include "combat/HitboxSystem.hpp"
#include "movement/ControlSystem.hpp"
#include "systems/ProjectileSystem.hpp"

namespace Zhenzhu {

// The demo's fixed-step simulation, in order: control → physics → contacts → combat → late.
// GameplayScene adds its spawners / input around it; the headless tests (tests/DemoTests.cpp) run
// exactly this. Call after world.physics.Init. Systems added to a phase earlier run first.
inline void AddGameplaySystems(World& world)
{
    world.Add<AwarenessSystem>      (Phase::FixedControl);    // AI sensing (overlap queries)
    world.Add<FSMSystem>            (Phase::FixedControl);    // AI decides CharacterControl
    world.Add<ControlSystem>        (Phase::FixedControl);    // CharacterControl → velocity
    world.Add<PhysicsStepSystem>    (Phase::FixedPhysics);    // Box2D step, contacts, body → Transform2D
    world.Add<HitboxSystem>         (Phase::FixedContacts);   // active hitboxes × contacts → Hits
    world.Add<CombatSystem>         (Phase::FixedGameplay);   // Hits → damage, knock-back, i-frames,
                                                              // stun, hit-stop; deaths
    world.Add<TimerSystem>          (Phase::FixedGameplay);   // bullet lifetimes
    world.Add<ProjectileSystem>     (Phase::FixedLate);       // pellets used up on contact
}

} // namespace Zhenzhu
