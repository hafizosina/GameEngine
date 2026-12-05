# AI Systems — FSM, GOAP, Utility AI

Three composable AI paradigms. Use one or combine them per entity.

| Paradigm | Best for | Header |
|---|---|---|
| **FSM** | Distinct modes (Idle → Chase → Attack) | `ecs/components/FiniteStateMachine.hpp` |
| **GOAP** | Goal-directed sequences of actions | `ecs/components/GOAPAgent.hpp` |
| **Utility AI** | Continuous scoring, smooth action blending | `ecs/components/UtilityAIAgent.hpp` |

`AIBehaviors` provides reusable leaf functions that plug into any of the three.

---

## FSM — Finite State Machine

Use `FiniteStateMachine` for anything with discrete modes (Idle, Chase, Attack, Flee).

**Key types**
- `StateID` — integer state identifier
- `FSMAction` — `void(entt::registry&, Entity, float dt)` — called on `onEnter`, `onUpdate`, `onExit`
- `FSMCondition` — `bool(entt::registry&, Entity, float dt)` — returns true to fire a transition

```cpp
#include "ecs/components/FiniteStateMachine.hpp"
#include "ai/AIBehaviors.hpp"   // game layer: game/src/ai/

constexpr StateID WANDER = 0;
constexpr StateID CHASE  = 1;

FiniteStateMachine fsm;

fsm.AddState({ WANDER, "Wander", nullptr,
    [](entt::registry& r, Entity e, float dt) { AIBehaviors::Wander(r, e, dt, walkSpeed); },
    nullptr
});
fsm.AddState({ CHASE, "Chase", nullptr,
    [](entt::registry& r, Entity e, float dt) { AIBehaviors::SeekFirst<IsPlayer>(r, e, dt, runSpeed); },
    nullptr
});
fsm.AddTransition({ WANDER, CHASE, [](entt::registry& r, Entity e, float dt) {
    return  AIBehaviors::TagSeen<IsPlayer>(r, e, dt); } });
fsm.AddTransition({ CHASE, WANDER, [](entt::registry& r, Entity e, float dt) {
    return !AIBehaviors::TagSeen<IsPlayer>(r, e, dt); } });

m_Registry.Emplace<FiniteStateMachine>(entity, std::move(fsm));
```

AI never moves a body itself: it writes `CharacterControl` (`game/src/movement/`), and
`ControlSystem` turns that into velocity. Register in this order (the demo's `AddGameplaySystems`):

```cpp
m_World.Add<AwarenessSystem>(Phase::FixedControl);   // sensing first
m_World.Add<FSMSystem>      (Phase::FixedControl);   // decide
m_World.Add<ControlSystem>  (Phase::FixedControl);   // move
```

**Tips**
- Transitions are evaluated in insertion order — put high-priority transitions first.
- Use `from = FSM_NULL_STATE` for global transitions (e.g. low-HP → Flee from any state).
- Hysteresis: make "exit" distance slightly larger than "enter" to stop flickering.

---

## GOAP — Goal-Oriented Action Planning

Use `GOAPAgent` when the entity must sequence actions to satisfy a goal.
`GOAPSystem` picks the highest-priority unsatisfied goal, finds the cheapest valid action, and drives it.

```cpp
#include "ecs/components/GOAPAgent.hpp"

GOAPAgent agent;

agent.AddGoal({
    "Survive", /*priority*/ 2.f,
    [](entt::registry& r, Entity e) {
        return r.get<Health>(e).current > 30;
    }
});

agent.AddAction({
    "Flee",
    /*cost*/    1.f,
    /*precond*/ [](entt::registry& r, Entity e) { return r.get<Health>(e).current <= 30; },
    /*effect*/  [](entt::registry& r, Entity e) { return r.get<Health>(e).current > 30; },
    /*onUpdate*/[](entt::registry& r, Entity e, float dt) { /* move away */ },
    /*onEnter*/ nullptr,
    /*onExit*/  nullptr,
});

m_Registry.Emplace<GOAPAgent>(entity, std::move(agent));
```

```cpp
m_World.Add<GOAPSystem>(Phase::FixedControl);   // before ControlSystem
```

---

## Utility AI

Use `UtilityAIAgent` for continuous action selection based on scored desirability.
`UtilityAISystem` scores every action each frame and switches when the gap exceeds `hysteresis`.

```cpp
#include "ecs/components/UtilityAIAgent.hpp"

UtilityAIAgent agent;
agent.hysteresis = 0.1f;   // prevents rapid flickering

agent.AddAction({
    "Chase",
    /*score*/   [](entt::registry& r, Entity e) -> float {
        float dist = Math2D::Distance(...);
        return 1.f - std::clamp(dist / 400.f, 0.f, 1.f);
    },
    /*onUpdate*/[speed](entt::registry& r, Entity e, float dt) {
        AIBehaviors::SeekFirst<IsPlayer>(r, e, dt, speed);
    },
    nullptr, nullptr
});

m_Registry.Emplace<UtilityAIAgent>(entity, std::move(agent));
```

```cpp
m_World.Add<UtilityAISystem>(Phase::FixedControl);   // before ControlSystem
```

---

## AIBehaviors — reusable leaf functions

All methods are `static`. Pass them directly into FSM / GOAP / Utility `onUpdate` lambdas.

```cpp
#include "ai/AIBehaviors.hpp"   // game layer: game/src/ai/

// Steer toward the first seen entity with Tag (stops within arrivalRadius / when none is seen)
AIBehaviors::SeekFirst<IsPlayer>(reg, entity, dt, speed, /*arrivalRadius*/ 5.f);

// Wander: pick a random direction, change it every WanderBehavior::changeEvery seconds
AIBehaviors::Wander(reg, entity, dt, speed);

// FSM condition: true if any seen entity has the tag
AIBehaviors::TagSeen<IsPlayer>(reg, entity, dt);
```

Steering writes `CharacterControl { desiredDir, maxSpeed }`. Sensing reads `Awareness`
(`game/src/ai/Awareness.hpp`): `{ radius, filter }` set at spawn (e.g.
`filter = layers.Only({"player"})`), `seen[8]` filled every fixed step by `AwarenessSystem` with a
Box2D `OverlapCircle`. There is no separation steering any more: bodies can't overlap, Box2D pushes
them apart.
