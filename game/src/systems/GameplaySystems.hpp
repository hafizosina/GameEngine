#pragma once
#include "world/World.hpp"
#include "ecs/systems/EffectsSystem.hpp"
#include "ecs/systems/FSMSystem.hpp"
#include "ecs/systems/PhysicsStepSystem.hpp"
#include "ecs/systems/TimerSystem.hpp"
#include "ai/Awareness.hpp"
#include "anim/SkeletonSystems.hpp"
#include "animation/AnimHooks.hpp"
#include "combat/CombatSystem.hpp"
#include "combat/HitboxSystem.hpp"
#include "movement/ControlSystem.hpp"
#include "systems/ProjectileSystem.hpp"

namespace Zhenzhu {

// The demo's fixed-step simulation, in order: control → physics → contacts → combat → late.
// GameplayScene adds its spawners / input around it; the headless tests (tests/DemoTests.cpp) run
// exactly this. Call after world.physics.Init. Systems added to a phase earlier run first.
// Plus the one frame system the simulation's output needs: EffectsSystem (hit flash, blink, camera
// shake — CombatSystem adds them; `feedback` = LoadCombatFeedback(cfg), game_config "feedback").
inline void AddGameplaySystems(World& world, const CombatFeedback& feedback = {})
{
    world.Add<AwarenessSystem>      (Phase::FixedControl);    // AI sensing (overlap queries)
    world.Add<FSMSystem>            (Phase::FixedControl);    // AI decides CharacterControl
    world.Add<ControlSystem>        (Phase::FixedControl);    // CharacterControl → velocity
    world.Add<PhysicsStepSystem>    (Phase::FixedPhysics);    // Box2D step, contacts, body → Transform2D
    world.Add<HitboxSystem>         (Phase::FixedContacts);   // active hitboxes × contacts → Hits
    world.Add<CombatSystem>         (Phase::FixedGameplay,    // Hits → damage, knock-back, i-frames,
                                     feedback);               // stun, hit-stop; deaths; feedback
    world.Add<TimerSystem>          (Phase::FixedGameplay);   // bullet lifetimes
    world.Add<ProjectileSystem>     (Phase::FixedLate);       // pellets used up on contact
    world.Add<EffectsSystem>        (Phase::FrameEffects);    // per frame, real dt: flash, blink, shake
}

// Skeletal characters, per frame (FrameAnimation, in this order): the controller picks track 0's
// animation from its params → sample + fire events → world pass (procedural layer, IK) → events
// become gameplay (hitbox windows, footsteps, spawns; AnimHooks) → sockets carry followers.
// `playSound` = PlaySoundById in a scene, null in headless tests. Render: SkeletonRenderSystem.
inline void AddAnimationSystems(World& world, AnimHookSystem::PlaySoundFn playSound = {})
{
    world.Add<AnimControllerSystem>(Phase::FrameAnimation);
    world.Add<SkeletonAnimSystem>  (Phase::FrameAnimation);
    world.Add<SkeletonWorldSystem> (Phase::FrameAnimation);
    world.Add<AnimHookSystem>      (Phase::FrameAnimation, std::move(playSound));
    world.Add<SocketFollowSystem>  (Phase::FrameAnimation);
}

} // namespace Zhenzhu
