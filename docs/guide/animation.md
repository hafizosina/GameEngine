# Skeletal animation (stage 1: rigid parts · stage 2: mixing · stage 3: meshes · stage 4: IK and the procedural layer · stage 5: controller, skins, sockets)

Characters are built from textured parts on a bone hierarchy. Bones move, rotate, **scale and
stretch** (and shear); slots draw region attachments in a draw order; animations key all of it in
seconds and fire events. IK constraints (one-bone aim, two-bone with stretch) correct the pose after
the animation, and a procedural layer lets game code squash / stretch / turn bones on top of it. A
data-defined **controller** picks the animation from parameters, **skins** and **facings** swap parts,
**sockets** carry held items, and game **hooks** turn animation events into hits, sounds and spawns
([Controller, skins, sockets](#controller-skins-facing-and-sockets-stage-5)). Design and later stages: [../design/animation.md](../design/animation.md).

Code: `engine/anim/`. Test app: the **Anim Lab** (`scons app=animlab && ./build/AnimLab`): Rig Lab, Effects Lab,
Controller & Skins, Horse, Mixing, Meshes — see [Anim Lab](#anim-lab-test-app). Playable test case: the
**Anim Proto** (`scons app=animproto && ./build/AnimProto`), see [Anim Proto](#anim-proto-playable-test-case).

---

## Using a skeleton

```cpp
#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonSystems.hpp"
#include "anim/SkeletonRenderSystem.hpp"

// Scene setup — systems in the FrameAnimation phase, in this order:
m_World.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
m_World.Add<SkeletonWorldSystem>(Phase::FrameAnimation);

// Spawn (resolve names to indices once, keep the ints):
const SkeletonData* rig = ServiceLocator::Get<SkeletonLibrary>()->Get(Assets::RIG_HERO);
m_WalkAnim  = rig->FindAnimation("walk");
m_StepEvent = rig->FindEvent("footstep");

Entity e = reg.CreateEntity();
reg.Emplace<Transform2D>(e).position = spawnPos;          // the root: position, rotation, scale
Skeletons::Init(reg.Emplace<Skeleton2D>(e), rig);         // sizes the pose once
Skeletons::Play(reg.Emplace<AnimTracks>(e), m_WalkAnim, AnimPlayMode::Loop);
reg.Emplace<AnimEvents>(e);                               // only if you poll events

// Render (like RenderSystem2D, into the same queue so it Y-sorts with sprites):
m_SkeletonRender.Submit(reg, m_Queue, m_World.Alpha());

// Events, polled like Contacts:
for (auto [e, ev] : reg.View<AnimEvents>().each())
    for (int i = 0; i < ev.count; ++i)
        if (ev.events[i].event == m_StepEvent) PlayFootstep(e);
```

- `SkeletonLibrary` (ServiceLocator) loads a skeleton by asset ID (`"type": "DATA"` in `assets.json`)
  through `ResourceManager::LoadData`, resolves its textures by ID, validates it, and caches the result
  — failures too, so a broken file is logged once with its ID. The pointer stays valid until
  `Clear()` / `Unload(id)`.
- Mirror a character with `Transform2D::scale.x = -1`; the root is applied at render time, interpolated
  with `Interpolation` like sprites.
- Socket position: `Skeletons::BoneWorldPosition(sk, boneIndex, Skeletons::RootMatrix(t, in, alpha))`.

### Components

| Component | Fields |
|---|---|
| `Skeleton2D` | `data` (shared `SkeletonData*`), `pose` (local transforms, world matrices, slot state, draw order — sized once by `Skeletons::Init`), `skin`, `tint`, `layer`, `sortOffset`, `visible` |
| `AnimTracks` | `track[4]`: `animation` (index, -1 = empty), `time` (s), `speed` (≥ 0), `mode`, `paused`, `finished`, `loops`; stage 2: `weight`, `mask` (-1 = all bones), `additive`, the running crossfade (`IsMixing()`, `MixProgress()`) |
| `AnimEvents` | fixed buffer of 16 `AnimEvent {event, animation, track, time, intValue, floatValue, stringValue}` + `count`, `dropped`; cleared every frame |
| `BoneOverrides` | procedural layer, fixed 8 `BoneOverride {bone, scaleX ×, scaleY ×, rotation +}`; `Set`, `SetSquash(bone, s)`, `Remove`, `Clear` — see [IK and the procedural layer](#ik-and-the-procedural-layer) |
| `SkeletonTargets` | runtime IK targets, fixed 4 `IkTarget {constraint, hasPoint, point (skeleton space), mix, bend}`; `Set(c, point, mix)`, `SetMix`, `SetBend`, `Remove`, `Clear` |
| `AnimController` | stage 5: `data`, `state`, `previous`, `lastTransition`, `changed` (this frame), `changes`, `pendingMix`, fixed `params[16]`; stage 2: `Layer(i)`, `mixing` — layer i owns track i; write it only through `AnimControllers::Set*` |
| `SocketFollow` | stage 5: `target` entity, `socket` index, `rotationOffset`, `followRotation`, `flipSprite` — this entity's `Transform2D` follows the socket (render-only) |

Play modes: `Loop` wraps (events once per pass), `Once` plays once then empties the track (pose returns
to setup), `Hold` plays once and holds the last frame. `finished` is set by `Once` / `Hold`.

### Systems

| System | Phase | Does |
|---|---|---|
| `AnimControllerSystem` | FrameAnimation, first | per `AnimController`: at most one transition per layer, each layer's track (animation, crossfade, speed), facing param → skin table |
| `SkeletonAnimSystem` | FrameAnimation | clears `AnimEvents`; per skeleton with `AnimTracks`: advance the tracks (events) → setup pose → each track over it, crossfaded, masked, weighted |
| `SkeletonWorldSystem` | FrameAnimation, after it | `BoneOverrides` → bone world matrices (2×3 affine, one parent-first pass, skeleton space) → IK constraints (with `SkeletonTargets`) |
| `SocketFollowSystem` | FrameAnimation, after the world pass | `SocketFollow` entities take their socket's position / rotation (and `Interpolation`, so they draw in step) |
| `SkeletonRenderSystem::Submit` | scene Render | every slot with an attachment → the `RenderQueue`: a region as a 4-vertex mesh, a mesh skinned here |

Events fire **exactly once** for every key the track passes: a frame covers `[previous, current)`, the
end of a pass is inclusive, and a long frame that wraps fires the rest of this pass, any whole passes
in between (at most 8 per update) and the start of the next. Sampling is a pure function of the track
time, so any `dt` gives the same pose.

Nothing allocates per frame: pose buffers are sized at spawn, `AnimEvents`, `BoneOverrides` and
`SkeletonTargets` are fixed, and the `RenderQueue` reuses its command list and mesh arena.

### Rendering

`RenderQueue::SubmitMesh(texture, verts, vcount, indices, icount, tint, layer, sortY, tiebreak, sub)`
copies the vertices (`MeshVertex {pos, uv}`, uv in texture pixels) into the queue's arena;
`Flush` draws them with `Renderer2D::DrawTexturedMesh` (rlgl triangles, back-face-safe: mirrored parts
draw). A skeleton's parts all use the entity's `(layer, y + sortOffset)` and entity id; `sub` = the
slot's draw-order position, so the skeleton sorts with sprites as one unit and is never split.
`Renderer2D::Stats()` counts `meshesDrawn` / `meshesCulled`.

### Debug

**F4** (desktop, debug builds) toggles the bone overlay for the top scene's registry: mesh wireframes
(each vertex coloured by the bones that pull it), a line per bone
along its X axis (length × stretch), joints, and every active track: index, animation, time, and how far a crossfade is.
`SkeletonDebugDraw::DrawSkeleton(renderer, sk, root, unit)` draws one skeleton anywhere (Rig Lab uses it
inside its view transform).

---

## The JSON format

Our own, format-neutral (an importer for an editor's format would load into the same `SkeletonData`).
**Engine space:** y points down, angles are degrees growing clockwise on screen, times in seconds.

```json
{
  "bones": [
    { "name": "root" },
    { "name": "hip",  "parent": "root", "y": -60, "rotation": -90, "length": 50 },
    { "name": "head", "parent": "hip",  "x": 50, "length": 24, "inherit": "noScale" }
  ],
  "slots": [
    { "name": "torso", "bone": "hip", "attachment": "torso", "color": "#ffffff" }
  ],
  "skins": [
    { "name": "default", "attachments": {
        "torso": { "torso": { "texture": "tex.rig.parts", "src": [0, 0, 20, 56], "x": 25, "rotation": 90 } }
    } }
  ],
  "events": { "land": { "int": 0, "float": 0.7, "string": "" } },
  "animations": {
    "jump": {
      "duration": 1.2,
      "bones": {
        "root": { "translate": [ { "time": 0, "y": 0, "curve": [0.2, 0.6, 0.5, 1] }, { "time": 0.25, "y": -40 } ],
                  "scale":     [ { "time": 0.5, "x": 1, "y": 1 }, { "time": 0.6, "x": 1.4286, "y": 0.7 } ] },
        "hip":  { "rotate":    [ { "time": 0, "value": 0 }, { "time": 0.5, "value": -10, "curve": "stepped" } ],
                  "shear":     [ { "time": 0, "x": 0, "y": 15 } ] }
      },
      "slots": {
        "torso": { "attachment": [ { "time": 0.5, "name": "torso" } ],
                   "color":      [ { "time": 0.5, "color": "#ffb0b0ff" } ] }
      },
      "drawOrder": [ { "time": 0.9, "order": ["torso"] }, { "time": 1.1, "order": [] } ],
      "events":    [ { "time": 0.5, "name": "land", "int": 1 } ]
    }
  }
}
```

| Section | Fields (defaults) |
|---|---|
| `bones[]` | `name` (required, unique), `parent` (none = a root), `length` (0, overlay only), `x`, `y`, `rotation` (0), `scaleX`, `scaleY` (1), `shearX`, `shearY` (0), `inherit`: `normal` · `onlyTranslation` · `noRotation` · `noScale` · `noScaleOrReflection`. Any order in the file; stored parent-first. |
| `slots[]` | `name`, `bone`, `attachment` (setup attachment name, none = empty), `color` (`#RRGGBB[AA]`). Array order = setup draw order, first = back. |
| `skins[]` | `name` (`default` if absent; the default skin is always index 0), `attachments`: slot name → attachment name → attachment, `facings`: facing name → the same map (entries used only in that facing) |
| `facings` | `["side", "front", "back"]` — the first is the default (stage 5) |
| `skinSets` | name → list of skins, back to front: `{ "knight": ["red", "hat"] }` (stage 5) |
| `sockets[]` | `name`, `bone`, `x`, `y`, `rotation` — a point on a bone that held items follow (stage 5) |
| `controllers` | name → state machine, see [Controller JSON](#controller-json) (stage 5) |
| attachment | `type` (`region`, or `mesh`: see [Meshes](#meshes-and-deform-stage-3)), `texture` (asset ID), `src` `[x, y, w, h]` px (whole texture), `x`, `y`, `rotation`, `scaleX`, `scaleY`, `width`, `height` (src size), `pivot` `[px, py]` 0..1 (`[0.5, 0.5]`: the point placed at x, y), `color` |
| `ik[]` | IK constraints — see [IK JSON](#ik-json) |
| `events` | name → `{int, float, string}` defaults |
| `animations` | name → `duration` (last key if longer), `bones`, `slots`, `drawOrder`, `events` |

**Keys:** `time` (s, ≥ 0, strictly increasing per timeline; events may share a time), plus
`curve` = `"linear"` (default) · `"stepped"` · `[cx1, cy1, cx2, cy2]` (normalised cubic bezier like CSS
`cubic-bezier`; cx clamped to 0..1, cy may overshoot). The curve shapes the move **to the next key**.

| Timeline | Key values | Applied as |
|---|---|---|
| bone `rotate` | `value` | added to setup rotation (degrees; no shortest-path wrap, so 0 → 360 spins) |
| bone `translate` | `x`, `y` (0) | added to setup position |
| bone `scale` | `x`, `y` (1) | multiplies setup scale — stretch = `x` > 1; volume-keeping squash = `y` 0.7 with `x` 1/0.7 |
| bone `shear` | `x`, `y` (0) | added to setup shear |
| slot `attachment` | `name` (null = hide) | stepped |
| slot `color` | `color` | replaces setup colour (interpolated per channel) |
| slot `deform` | attachment name → keys with `offsets`, `first` (stage 3) | added to the mesh's vertices |
| `drawOrder` | `order`: every slot once, back to front; `[]` = setup order | stepped |
| `events` | `name`, optional `int` / `float` / `string` overrides | fired once when passed |

Before a timeline's first key the setup value is used; after the last key its value holds.

**Validation** (at load, every message names the asset ID; the skeleton is rejected): missing or
duplicate names, parent that does not exist, parent cycles, slots on unknown bones, unknown attachments
(setup or keyed), unknown bones / slots / events in animations, keys out of order or negative, bad
colours / curves / types. **Warnings** (still loads): missing textures (the fallback checker draws),
bezier handles clamped, zero-size regions.

### Inherit modes

World = parent world ∘ local as a 2×3 matrix; a non-uniformly scaled parent skews rotated children.
The modes choose what a bone takes from its parent (position always follows the parent):

| Mode | Takes |
|---|---|
| `normal` | everything (rotation, scale, shear, reflection) |
| `onlyTranslation` | position only |
| `noRotation` | parent's scale (as a shear-free, unrotated basis), not its rotation / reflection |
| `noScale` | parent's rotation and reflection, not its scale / shear (a head keeps its shape in a squash) |
| `noScaleOrReflection` | parent's rotation only |

The math matches the established 2D skeletal runtimes, so an importer keeps the same results.

---

## IK and the procedural layer

### Order inside a frame

```
SkeletonAnimSystem   sample: setup pose + animation           → pose.local
SkeletonWorldSystem  1. procedural layer: local × BoneOverrides → pose.applied
                     2. world pass, parent-first               → pose.world
                     3. IK constraints in SkeletonData::ik order: each rewrites its bones in
                        pose.applied (rotation; scale for stretch) and recomputes the world of every
                        bone from its first bone on, so children (the hand under the forearm) and
                        later constraints see the corrected pose
SkeletonRenderSystem render from pose.world
```

`pose.local` is never touched after sampling, so overrides and IK do not accumulate: writing the same
`BoneOverrides` every frame gives the same pose, and a skeleton without `AnimTracks` stays stable.
Game code writes `BoneOverrides` / `SkeletonTargets` **before** `SkeletonWorldSystem` runs (in
`FrameInput`, or anywhere earlier in the frame).

### IK JSON

```json
"ik": [
  { "name": "reach", "bones": ["upperArm", "forearm"], "target": "aimBone",
    "bendPositive": false, "mix": 1, "stretch": true, "uniform": false, "maxStretch": 2, "order": 0 },
  { "name": "look", "bones": ["head"], "target": "lookAt" }
]
```

| Field | Default | Meaning |
|---|---|---|
| `name` | required | unique; `SkeletonData::FindIk(name)` gives the index `SkeletonTargets` uses |
| `bones` | required | `[A]` = one-bone aim, `[A, B]` = two-bone; B must be a **direct child** of A and have a `length` (its tip is what reaches the target) |
| `target` | none | a bone whose world origin is the target. None = runtime target only (the constraint does nothing until `SkeletonTargets` gives it a point). Must not be A or below A (it would chase itself). |
| `bendPositive` | `true` | two-bone: which way the elbow / knee bends. Positive = B turned clockwise on screen from the straight chain, measured in A's parent space, so a mirrored character mirrors it. |
| `mix` | `1` | 0..1: rotation and scale blend from the animated pose (0) to the solved one (1) |
| `stretch` | `false` | out of reach: A scales along its X axis (the whole straight chain lengthens) until B's tip reaches the target. One-bone: A scales so its tip (`length`) reaches. |
| `compress` | `false` | one-bone only: a target closer than the tip shrinks A along X |
| `uniform` | `false` | stretch / compress scale Y by the same factor (keeps proportions) |
| `maxStretch` | `0` | cap on the stretch factor (e.g. `1.5`); 0 = no cap |
| `order` | file position | constraints run sorted by it. Put a constraint whose target is moved by another one after it. |

Behaviour: reachable → B's tip lands exactly on the target. Out of reach without `stretch` → the chain
points straight at the target. Too close (inside |A − B|) → folded, pointing at it. The solve runs in
A's parent space, so it stays exact under a mirrored (`scale.x = -1`), rotated or non-uniformly scaled
parent; a non-uniform scale or shear on **A itself** is solved numerically (bisection, ~1e-2 units).
IK assumes `normal` inheritance on A and B; other modes load with a warning.

Validation (rejects the skeleton): missing / duplicate name, 0 or > 2 bones, unknown bones, B not a
direct child of A, B without `length`, unknown target bone, target that is A or below A, negative
`maxStretch`, non-boolean flags. Warnings: `mix` clamped to 0..1, `compress` on a two-bone constraint
(ignored), stretch on a one-bone constraint without `length`, non-`normal` inheritance.

### Runtime targets

```cpp
// Setup: resolve once.
m_AimIk = rig->FindIk("reach");
reg.Emplace<SkeletonTargets>(e);

// Every frame, before SkeletonWorldSystem: point the arm at the aim direction (world point in,
// skeleton space stored — the root's mirror / rotation / scale are undone).
const Affine2 root = Skeletons::RootMatrix(transform, nullptr, 1.f);
auto& t = reg.Get<SkeletonTargets>(e);
t.Set(m_AimIk, Skeletons::WorldToSkeleton(root, transform.position + aimDir * reach), 1.f);
t.SetBend(m_LegIk, facingLeft);              // optional: override bendPositive
t.SetMix(m_LegIk, grounded ? 1.f : 0.f);     // plant a foot only when grounded (data target kept)
t.Remove(m_AimIk);                           // back to the data (target bone / mix / bend)
```

An `IkTarget` replaces the data's target point (when `hasPoint`), mix, and bend (when `bend != 0`).
Fixed buffer of 4; `dropped` counts entries that did not fit. Use the current `Transform2D` (not the
interpolated one) for the conversion — the pose is computed once per frame and the interpolated root
is applied at render.

### Procedural layer (`BoneOverrides`)

Per bone: `scaleX` / `scaleY` multiply the sampled scale, `rotation` is added — after sampling, before
the world pass and IK. **Volume-preserving squash:** `SetSquash(bone, s)` sets `scaleY = 1 - s`,
`scaleX = 1 / (1 - s)` (so `scaleX · scaleY = 1`; s > 0 flattens across the bone and widens along it,
s < 0 stretches; s is capped at 0.9). On a root bone with rotation 0 (X horizontal) that is a landing
squash; a `noScale` head keeps its shape.

The engine provides the mechanism only; game code decides the amounts (from `game_config.json`):

```cpp
#include "anim/Spring.hpp"
// Landing: kick a spring by the impact speed, let it ring out.
if (justLanded) m_Squash.velocity += impactSpeed * cfg.squashPerSpeed;
Springs::Step(m_Squash, 0.f, cfg.squashStiffness,
              Springs::DampingForRatio(cfg.squashStiffness, cfg.squashDampingRatio), dt);
reg.Get<BoneOverrides>(e).SetSquash(m_RootBone, m_Squash.value);
// Velocity stretch along the motion: s = -k · speed on a bone aligned with the velocity.
// Breathing: SetSquash(m_ChestBone, amp * sin(t * rate)).
```

`SpringFloat {value, velocity}` + `Springs::Step(s, target, stiffness, damping, dt)` (semi-implicit
Euler, sub-steps ≤ 1/120 s, so a long frame stays stable), `DampingForRatio(k, ratio)` (1 = no
overshoot, < 1 jiggles), `AtRest(s, target)`.

---

## Mixing, tracks and layers (stage 2)

A skeleton plays up to **4 tracks**, blended bottom to top. Track 0 lies over the setup pose, each
higher one over the result below it. With a controller you never touch tracks: **layer i owns track i**.

- **Crossfade.** A change with a mix time fades from the old animation to the new one (smoothstep). The
  old one keeps moving while it fades, but fires no events. Interrupting a running mix fades from the
  pose on screen, so quick presses never jump. A rotation takes the short way round and keeps its side.
  Attachments and draw order can't blend: they switch when the mix starts.
- **Mask.** A track can be limited to some bones, so the upper body attacks while the legs run.
- **Additive.** A track can add its *change from the setup pose* to whatever is below (flinch, recoil,
  breathing). Make such an animation start and end at no change and it leaves no trace.
- One track with no mix is exactly the plain sampled pose, at the same cost as before.

```cpp
Skeletons::Play(tracks, walk, AnimPlayMode::Loop);                                 // track 0, cut
Skeletons::PlayMixed(tracks, 0, run, AnimPlayMode::Loop, 1.f, 0.2f);               // crossfade 0.2 s
tracks.track[1].mask = (int16_t)rig->FindMask("upper");
Skeletons::PlayMixed(tracks, 1, attack, AnimPlayMode::Hold, 1.f, 0.06f);           // over the walk
Skeletons::Stop(tracks, 1, 0.15f);                                                 // fade it out
```

In data (`"masks"` on the skeleton, the rest on a controller):

```json
"masks": { "upper": { "bones": ["torso", { "name": "head", "weight": 0.5 }], "children": true } },
"controllers": { "fighter": {
  "params": { "speed": {"type": "float"}, "attack": {"type": "trigger"}, "hurt": {"type": "trigger"} },
  "defaultMix": 0.15,
  "states": { "walk": {"animation": "walk"}, "run": {"animation": "run"} },
  "transitions": [ {"from": "walk", "to": "run", "when": [{"param": "speed", "op": ">", "value": 110}], "sync": true} ],
  "layers": [
    { "name": "action", "mask": "upper", "start": "none",
      "states": { "none": {}, "attack": {"animation": "attack", "mode": "hold", "interrupt": "never"} },
      "transitions": [ {"from": "none", "to": "attack", "when": [{"param": "attack"}], "mix": 0.06},
                       {"from": "attack", "to": "none", "exitTime": 1} ] },
    { "name": "react", "additive": true, "start": "none",
      "states": { "none": {}, "flinch": {"animation": "flinch", "mode": "hold"} },
      "transitions": [ {"from": "any", "to": "flinch", "when": [{"param": "hurt"}], "toSelf": true},
                       {"from": "flinch", "to": "none", "exitTime": 1} ] } ] } }
```

| Field | Meaning |
|---|---|
| `masks` | name → `bones` (names, or `{name, weight}`), `children` (default `true`: everything below them too) |
| `defaultMix` | crossfade seconds for transitions without a `mix`; per controller, overridable per layer; missing = 0 = cut |
| transition `sync` | the new animation starts at the old one's normalised time (walk → run keeps the step) |
| `layers` | at most 3 above the base; each has `name`, `mask`, `weight` (1), `additive`, `defaultMix`, `start`, `states`, `transitions`. All layers share the params |
| state without `animation` | upper layers only: the layer shows nothing and what is below comes through |

The controller's own `states` are layer 0, read as `ctrl.state`; `ctrl.Layer(i)` gives any layer. Every
layer looks at the params before triggers are reset, so one trigger can move two layers. A trigger stays
set until a transition uses it: don't set `attack` during a swing unless a second swing should follow.
`ctrl.mixing = false` makes every transition cut, to compare by eye.

**Feet and crossfades.** Mixing blends joint angles, so between two poses with planted feet a foot can
dip below the ground while the mix runs: up to ~2.5 units on the lab's ~100-unit rigs, at the worst
starting phase. Short mixes and `sync` help. The horse keeps a cut wherever a mix would sink a hoof more
than 1 unit. The real cure is a foot IK target held on the ground.

---

## Meshes and deform (stage 3)

A `mesh` attachment is a picture cut into triangles whose points follow several bones, so one image
bends across a knee or a waist. It sits in a skin like a region and works with skins, facings, slot
colour, draw order, IK, squash and mirroring.

```json
"n_thigh": { "thigh": {
  "type": "mesh", "texture": "tex.fighter.parts", "src": [286, 3, 192, 48],
  "vertices": [-4, -6,  21, -6,  44, -6,   -4, 6,  21, 6,  44, 6],
  "uvs":      [0, 0,  0.52, 0,  1, 0,      0, 1,  0.52, 1,  1, 1],
  "triangles": [0, 1, 4,  4, 3, 0,  1, 2, 5,  5, 4, 1],
  "bones":   ["n_thigh", { "name": "n_shin", "x": 21 }],
  "weights": [[0, 1], [0, 0.5, 1, 0.5], [1, 1],  [0, 1], [0, 0.5, 1, 0.5], [1, 1]]
} }
```

| Field | Meaning |
|---|---|
| `texture`, `src`, `color` | as for a region |
| `vertices` | x, y per vertex, in the **slot bone's space** at bind time (3 to 2048 vertices) |
| `uvs` | u, v per vertex, 0..1 inside `src` |
| `triangles` | three vertex indices each, any winding (up to 4096) |
| `bones` | the bones that pull it (up to 16). A name binds the bone where the **setup pose** has it; an object `{name, x, y, rotation}` puts it at that place in the slot bone's space, for a limb drawn straight on a rig that stands with bent knees. Without `bones` the mesh is rigid on the slot's bone. |
| `weights` | per vertex: `[bone, weight, ...]`, bone = index into `bones`, 1 to 4 pairs. Rescaled to add up to 1 (with a warning if they were off). |

A vertex is drawn at Σ weight · World(bone) · bind(bone) · (vertex + deform offset): linear blend
skinning, on the CPU, written straight into the `RenderQueue`'s arena at submit (`BeginMesh` /
`EndMesh`; `Skeletons::SkinMesh` is the plain function). Nothing is stored per instance or allocated.
Give a joint a few extra columns of vertices and blend over about half the limb's width either side.

**Deform** moves single vertices over time (a blink, a wince, cloth):

```json
"slots": { "head": { "deform": { "head": [
    { "time": 1.30 }, { "time": 1.37, "first": 36, "offsets": [0, 0, -1.6, 0] }, { "time": 1.52 } ] } } }
```

`offsets` are x, y pairs in the same space as `vertices`, from vertex `first` (0) on; vertices a key
does not list are at rest. They are applied before skinning, so they turn and stretch with the bones.
Deforms crossfade, obey masks (the weight of the slot's bone) and add up on additive tracks. One
timeline serves every skin's mesh of that (slot, name): they must have the same vertex count. A skin
with a region there simply doesn't deform.

**One image instead of two**: hide the lower part (`"n_shin": { "shin": null }`) and let the upper slot
draw the whole limb. The fighter's `soft` and `soft_red` skin sets do this on the same animations.

Cost: 31 soft fighters (361 vertices each) took 0.6 ms to skin and submit on the desktop debug build,
against 0.3 ms for the rigid parts. Not measured on a phone.

---

## Controller, skins, facing and sockets (stage 5)

### Controller

A controller is a state machine in the skeleton JSON that owns track 0. Gameplay never names an
animation: it writes **parameters** (by index, resolved once), and `AnimControllerSystem` picks the state.

```cpp
#include "anim/AnimController.hpp"
const SkeletonData*       rig  = lib->Get("rig.knight");
const AnimControllerData* ctrl = &rig->controllers[rig->FindController("knight")];
m_Speed  = ctrl->FindParam("speed");                 // once
m_Attack = ctrl->FindParam("attack");
auto& tracks = reg.Emplace<AnimTracks>(e);
AnimControllers::Init(reg.Emplace<AnimController>(e), ctrl, tracks);   // enters "start"

AnimControllers::SetFloat(reg.Get<AnimController>(e), m_Speed, speed);  // every frame
AnimControllers::SetTrigger(reg.Get<AnimController>(e), m_Attack);      // on the press
```

Each frame `AnimControllers::Update` takes **at most one** transition: candidates in priority order
(then any-state before from-state, then file order); the first whose exit time has passed and whose
conditions all hold wins, unless the current state's `interrupt` rule forbids leaving it now (a
transition with `exitTime` or `force` ignores that rule). Triggers a transition tests are reset when it
fires. Then track 0's speed = state `speed` × `speedParam`, and the `facingParam` value becomes the
skin facing. `AnimController::changed` / `previous` / `lastTransition` say what happened this frame.

#### Controller JSON

```json
"controllers": {
  "knight": {
    "params": { "speed": { "type": "float" }, "attack": { "type": "trigger" },
                "hurt": { "type": "trigger" }, "facing": { "type": "int", "default": 0 } },
    "start": "idle",
    "facingParam": "facing",
    "states": {
      "idle":   { "animation": "idle" },
      "walk":   { "animation": "walk", "speedParam": "speed" },
      "attack": { "animation": "attack", "mode": "hold", "interrupt": "never" }
    },
    "transitions": [
      { "from": "idle", "to": "walk", "when": [ { "param": "speed", "op": ">", "value": 0.1 } ] },
      { "from": "any", "to": "attack", "when": [ { "param": "attack" } ], "mix": 0.05 },
      { "from": "attack", "to": "idle", "exitTime": 1 },
      { "from": "any", "to": "hurt", "when": [ { "param": "hurt" } ], "priority": 10, "force": true, "toSelf": true }
    ]
  }
}
```

| Field | Meaning |
|---|---|
| `params` | name → `type` `float` · `int` · `bool` · `trigger`, `default`; at most 16 |
| state | `animation`, `speed` (1), `speedParam` (float / int param multiplying it), `mode` `loop` · `once` · `hold`, `interrupt` `"always"` (default) · `"never"` · a normalised time (leavable after that many passes) |
| transition | `from` (state or `any`), `to`, `when` (all must hold), `exitTime` (normalised: 1 = end of one pass), `mix` (crossfade s; default `defaultMix`, else 0 = cut), `sync`, `priority`, `force`, `toSelf` (any-state may re-enter its own state) |
| condition | `param`, `op` `>` `>=` `<` `<=` `==` `!=`, `value`; no `op` = bool true / trigger set |

### Skins and facing

The attachment a slot draws = the default skin, then each **active skin** in order (a later one wins
for the same slot and name), each with its **facing** entries over its neutral ones. The result is a
per-instance table rebuilt only by these calls (never per frame, no allocation):

```cpp
Skeletons::SetSkin(sk, rig->FindSkin("red"));             // one outfit
Skeletons::SetSkinSet(sk, rig->FindSkinSet("knight"));    // red + hat
Skeletons::SetFacing(sk, rig->FindFacing("front"));       // or the controller's facingParam
Skeletons::SlotAttachment(sk, slot);                      // what the slot draws now
```

Left is the side facing mirrored (`Transform2D::scale.x = -1` on the root); facings never flip.

### Sockets

A socket is a named point on a bone (`"sockets": [{ "name": "grip", "bone": "hand", "x": 3 }]`).
`Skeletons::SocketWorld(sk, socket, root)` gives its world position, X-axis rotation and `mirrored`.
To carry an item, give the item a `Sprite` + `SocketFollow { target, socket }`: `SocketFollowSystem`
moves its transform after the skeleton's world pass (render-only, never a physics body) and, with
`flipSprite`, flips it with a mirrored skeleton.

### Events → gameplay (game hooks)

The engine only fires events; what they do is a game rule in `game/src/animation/AnimHooks.hpp`:

| Event (name from `game_config.json` `animHooks.events`) | Does |
|---|---|
| `hit` | opens the entity's `Hitbox` for the key's `float` seconds (or `animHooks.hitWindow`) |
| `hit_off` | closes it early |
| `footstep` | plays the key's `string` as a sound asset ID (`PlaySoundById`, `engine/audio/SoundById.hpp`) |
| `spawn` | pushes the entity's `SpawnQueue` from socket `animHooks.spawnSocket` (position, X axis as direction; root if absent) |

`BindAnimHooks(rig, cfg)` resolves the names once per rig into an `AnimHooks` component;
`AnimHookSystem` compares integers only. `AddAnimationSystems(world, playSound)`
(`game/src/systems/GameplaySystems.hpp`) registers controller → anim → world → hooks → socket follow
in FrameAnimation. The demo has no skeletal character yet, so `GameplayScene` does not call it.

---

## Anim Lab (test app)

```bash
scons app=animlab && ./build/AnimLab          # desktop, mouse
./build/AnimLab --selftest                    # synthetic touches, 148 checks → animlab-selftest.txt
ANIMLAB_SCREEN=1 ./build/AnimLab              # open screen 2 (Effects Lab) directly
bash scripts/build-android.sh debug animlab   # APK: com.zhenzhu.animlab, label "Anim Lab"
```

The Anim Lab tests **only** the animation framework (`engine/anim`, `engine/tween`, the effect
components); the UI / touch framework has its own app, the UI Lab ([ui.md](ui.md#ui-lab-test-app)).
Both use the shared lab harness `apps/labkit/` (screen frame, Works / Broken verdicts, report,
summary screen, `LabScript` self-test steps) and never include each other. Screens: 1 Rig Lab, 2
Effects Lab ([effects.md](effects.md)), 3 Controller & Skins, 4 Horse, 5 Mixing, 6 summary. Logcat tag `ZhenzhuAnimLab`. New animation screens go here: add a `tests/*.cpp` with a `Make…Test()` factory, list it in
`MakeAnimLabTests()` and add its checks to `BuildAnimLabSelfTest` (`apps/animlab/src/AnimLabApp.cpp`).

## Rig Lab

Anim Lab screen 1 (`./build/AnimLab` opens on it). Two copies of `rig.stickman`
(`apps/animlab/config/rig/stickman.json`, atlas drawn by `apps/art/make_lab_art.py`), the right one
mirrored, play `reach_land`: a jump, a squash on landing (root `scaleY` 0.7 / `scaleX` 1/0.7, the head
`noScale`), a forearm stretch (`scaleX` 1 → 1.4), a hand swap to a fist, a torso colour flash, the arm
moving behind the body (draw order) and `jump` / `land` events. Buttons: Play / Pause, Step (1/60 s),
Bones, IK, Bend, Squash.

Stage 4: the rig has a two-bone IK `reach` (upperArm + forearm, runtime target, `stretch`,
`maxStretch` 2). Dragging on the stage moves a target (cyan crosshair; pointer → stage space →
`Skeletons::WorldToSkeleton` per figure) and turns IK on: both hands reach for it while the bodies keep
animating; out of reach the arms point straight at it and stretch. **Bend** flips the elbow
(`SkeletonTargets::SetBend`), **IK** toggles the constraint, **Squash** kicks a spring-driven
`BoneOverrides::SetSquash` on the root (runs even while paused).

`--selftest` checks the loaded counts (incl. 1 ik), the hand bone's position at t = 0.5 s (59.9, -139.6,
computed by hand from the rig), all 12 parts drawn, `land` firing once per pass, pause, step and the
bones toggle; then, paused: IK on, a pointer drag lands the target at (30, -105) in skeleton space,
the hand reaches it (< 0.5 units) without stretch, Bend flips the elbow side and the hand stays on,
a drag to (95, -105) (out of reach) is reached with the arm stretched, IK off restores the arm,
Squash starts (> 0.1) with area 1.0000 and springs back to rest.

## Controller & Skins

Anim Lab screen 3: `rig.knight` (`apps/animlab/config/rig/knight.json`) driven only through its
controller. Buttons: Walk (speed param), Attack and Hurt (triggers), Facing (side → front → back →
left = side mirrored), Outfit (plain → `red` skin → `knight` skin set = red + hat), Bones. A sword
`Sprite` follows the `grip` socket (`SocketFollow`). The self-test checks the state flow (idle ↔
walk, attack holds and returns at exit time, walk cannot interrupt an attack, hurt `force` cuts it),
the mix time recorded, footsteps and hit windows from events, each facing's head, the mirror (sword
flipped and still on the grip, 0.000 units off), and the skins' body / hat.

## Horse

Anim Lab screen 4: `rig.horse`, a side-view horse (13 bones, 12 slots, far legs tinted darker,
11 animations) driven only through its controller's parameters. Generated by
`apps/animlab/tools/make_horse_rig.py`: a gait is data (cycle time, stride, when each hoof lands, how
long it stays down, how high it lifts); the script places every hoof per key (planted hooves slide back
at ground speed, swinging ones follow an arc) and solves each leg with two-bone IK (front knees bend
forward, hocks backward). One-shot poses blend hoof positions between keyframes and re-solve every
1/30 s, so no hoof ever passes below the ground; the script reports the worst case (0.28 units).

| State | Animation |
|---|---|
| `idle` · `walk` · `run` | stand; four-beat walk (LH LF RH RF); transverse gallop (LH RH LF RF, then all four hooves up) — `speed` 0 / 1 / 2.5 |
| `jump` → `air` → `land` | crouch, `takeoff` event (the lab launches the body), forelegs tucked; reaching for the ground while `vy ≥ 0`; front hooves land first, then back to the gait |
| `stumble` → `struggle` → `fall` → `down` → `getup` | with `badLanding` set: the near foreleg buckles onto the knee, two failed tries to get up, the body goes down (`thud` event), lies breathing; `getUp` trigger: front end first, then the hind |

Parameters: `speed`, `grounded` / `vy` (the lab's vertical physics writes them every frame), `jump`
and `getUp` triggers, `badLanding`. Buttons: Stop, Walk, Run, Jump, Bad jump, Get up, Bones. The ground
marks scroll at the gait's ground speed, keep it through a jump and skid to a stop when the horse
goes down. Every landing and gait hoof fires `footstep` (`int` = leg, `string` = `sfx.hoof`). The
self-test (30 checks) covers the walk order and support, the gallop order and suspension, a clean jump
from the gallop (state trail `jump > air > land > run`, height ≥ 40), the bad landing
(`air > stumble > struggle > fall > down`, one thud, ground stopped, no jump while down), getting up,
and that no hoof ever went below the ground.

## Mixing

Anim Lab screen 5: two `rig.fighter` figures get the same speed; only the right one attacks (upper-body
layer) and flinches (additive layer), so the left one is a live reference. Buttons: Idle, Walk, Run,
Attack, Flinch, Bones, Mixing on / off, and a slider for the mix time. The self-test (26 checks) covers:
no joint jumps when a crossfade starts, and one does with mixing off; the legs of both figures are
identical during an attack (0.000 units); one `hit` event per attack; no trace left by a flinch.

The fighter (`apps/art/make_fighter_rig.py`, 14 bones, 8 animations) is generated like the horse and
written into both apps that use it. Its walk and run divide the `speed` param (units / s) by their own
ground speed, so feet don't skate. `red` is its second skin.

## Meshes

Anim Lab screen 6: two `rig.fighter` figures with the same input, rigid parts on the left and the `soft`
skins on the right. Buttons: Idle, Walk, Run, Attack, Flinch, Fall, Mesh (wireframe and weights), Bones,
Outfit, Slow. The self-test (13 checks) covers: parts drawn; the idle blink, the wince of a flinch and that it
leaves no trace, the eye shut on the ground; the leg's end stays on the ankle joint (0.000 units) in every
pose, and the leg's line turns no more than the knee's bend plus the small overshoot of linear blending.

## Anim Proto (playable test case)

```bash
scons app=animproto && ./build/AnimProto            # WASD, J attack, H hit me, K fall; or the mouse
./build/AnimProto --selftest                        # 27 checks, real touches; exit code = failures
bash scripts/build-android.sh release animproto     # com.zhenzhu.animproto, label "Anim Proto"
```

`apps/animproto` uses the engine only (nothing from `game/`, no lab harness). One arena, a fighter on a
joystick, dummies and a crowd. The fighter is a Box2D body; game code only sets `speed`, `attack`, `hurt`
and `down`. The `hit` event opens the sword's window for as long as its float says; three hits knock a
fighter down. On screen: Soft (meshes) on / off, Mixing on / off, Bones, Crowd 1 / 10 / 30, frame rate, animation and skinning time (also
logged every 5 s). It exists to try animation features in motion: extend it, or replace it, when a new
feature needs a different test case. Numbers: `apps/animproto/config/game_config.json`.

## Lab art

Every lab texture (both apps) is drawn as code in the flat vector style by
`apps/art/make_lab_art.py` (`flatvec.py`: SVG → Inkscape; run from the repo root). Rig parts are
drawn at 4 px per rig unit and packed into one atlas per rig; an attachment names its `"part"` and the
script fills in its `src`, `width` and `height`, and writes the regions to
`apps/animlab/src/LabAtlas.hpp` (the Controller Lab's sword uses it). UI Lab textures keep their exact
sizes and slice borders. Re-run it after changing a part or a rig's parts; never edit `src` by hand.

---

## Not done yet

- **Importer** for an editor format (Spine JSON 4.2 is the leading candidate; decision pending).
- Per-key `preserveVolume` / `minScale` / `maxScale` flags (keyed squash still writes both scales);
  IK softness; transform / path constraints; IK on bones with non-`normal` inheritance is approximate.
- **Mesh authoring**: meshes come from a script (`grid_mesh` in `apps/art/make_fighter_rig.py`); there is no editor.
  At very sharp bends linear blending thins the joint a little.
- **Foot planting during a crossfade** (see [Mixing](#mixing-tracks-and-layers-stage-2)): a foot can dip
  a little; needs foot IK targets.
- **Pose pool** in `World`: poses are per-instance buffers in `Skeleton2D` (sized at spawn, never per
  frame) instead of the design's `SkeletonPosePool` — no destroy hooks needed, at the cost of one
  allocation per spawn. Revisit if pooled-character churn shows up in profiles.
- F4 draws in game space without the scene camera (same as F1's colliders); bone names on hover.
