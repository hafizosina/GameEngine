# Documentation

Four sets, each with a different job. If you are unsure where something belongs, the question is *"is
this how to use what exists, why the code is shaped this way, what we might build, or where the project
stands?"*

| Folder | Answers | Audience |
|---|---|---|
| [guide/](guide/) | **How do I do X with the engine?** | you, writing game code |
| [rules.md](rules.md) | **What am I not allowed to do, and why?** | anyone touching the codebase |
| [design/](design/) | **How would we build the things that don't exist yet?** | you, before starting a new feature |
| [handoff/](handoff/) | **What is this project and where does it stand?** | a new collaborator or assistant |

---

## guide/ — developer guide

How to use the engine that exists today. One file per subsystem.

| Guide | Contents |
|---|---|
| [README](guide/README.md) | Index + "I want to…" recipe lookup |
| [build](guide/build.md) | Building, project layout, ServiceLocator, logging |
| [assets](guide/assets.md) | Adding assets, config values, hot reload |
| [scenes](guide/scenes.md) | Scene lifecycle, transitions |
| [ecs](guide/ecs.md) | Entities, components, systems, factories, SpawnQueue, TimerComponent |
| [ai](guide/ai.md) | FSM, GOAP, Utility AI, AIBehaviors leaf functions |
| [input](guide/input.md) | Named actions, keyboard, mouse, gamepad |
| [rendering](guide/rendering.md) | Drawing, camera, coordinate spaces |
| [audio](guide/audio.md) | Sound, music, bus volumes |
| [ui](guide/ui.md) | Widgets, layout, canvas |
| [physics](guide/physics.md) | Box2D bodies, contacts, sensors, queries |
| [combat](guide/combat.md) | Demo combat rules: hitbox / hurtbox, knock-back, i-frames, stun, hit-stop |
| [events](guide/events.md) | EventBus, async loading, object pools |
| [tilemap](guide/tilemap.md) | Layers, terrain, autotiling, walkability, tile promotion |
| [animation](guide/animation.md) | Skeletal animation (stage 1): JSON format, components, systems, Rig Lab |
| [debug](guide/debug.md) | F1–F5 overlays, profiler |
| [utils](guide/utils.md) | Math2D, Serializer, UUID |
| [android](guide/android.md) | Android build, touch input, platform-safe code |

## rules.md — architectural rules

Twelve hard rules covering EventBus cost, engine/game separation, vendor encapsulation, data-driven
values, memory and asset lifetimes, logging, `Script` scope, physics ownership, `Contacts` over events,
game-side asset bakers, game-side custom events, and `SpawnQueue`. Check changes against these.

## design/ — not built yet

Design notes for work that has not been implemented. Each states its status at the top.

| Note | About |
|---|---|
| [pathfinding](design/pathfinding.md) | Tile A\* with per-agent costs, frame budget, later LOD nav graphs and view modes |
| [world-simulation](design/world-simulation.md) | Hybrid tilemap/ECS: tile promotion, terrain prototypes, destructible terrain |
| [animation](design/animation.md) | 2D skeletal animation with stretch/scale, meshes, IK, blending, controller; sprite clips for FX (stage 1 built) |
| [physics-combat](design/physics-combat.md) | Box2D v3 world per scene, fixed timestep, polled contacts, layers from JSON, hitbox/hurtbox combat |
| [world](design/world.md) | `World`: registry + physics + pools + phased system schedule (fixed / per-frame); scenes own one |
| [performance](design/performance.md) | Spatial hash broadphase, cache ordering, tuple system scheduler, tilemap GPU path, Tiled import |

## handoff/ — project context transfer

A self-contained pack for handing the project to someone (or some model) new: orientation, the rules
plus where the code breaks them, an engine API reference, a game-layer walkthrough, current state, and
the backlog. Start with [handoff/README.md](handoff/README.md); for ground truth on project status read
[handoff/05-current-state.md](handoff/05-current-state.md).

---

### Conventions

- A doc that describes code says what the code **does today**. If it describes something that does not
  exist, it belongs in `design/` with a status line saying so.
- Phase-by-phase development records are **not kept as documents** — git history is the log. Current
  status lives in one place, `handoff/05-current-state.md`.
- When a feature ships: update its guide, update the status file, and delete the design note (or trim it
  to what is still unbuilt).
