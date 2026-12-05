# Skeletal animation (stage 1: rigid parts)

Characters are built from textured parts on a bone hierarchy. Bones move, rotate, **scale and
stretch** (and shear); slots draw region attachments in a draw order; animations key all of it in
seconds and fire events. Design and later stages: [../design/animation.md](../design/animation.md).

Code: `engine/anim/`. Test screen: **Rig Lab** in the UI Lab (`./build/UILab`, screen 17).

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
| `AnimTracks` | `track[1]`: `animation` (index, -1 = empty), `time` (s), `speed` (≥ 0), `mode`, `paused`, `finished`, `loops` |
| `AnimEvents` | fixed buffer of 16 `AnimEvent {event, animation, time, intValue, floatValue, stringValue}` + `count`, `dropped`; cleared every frame |

Play modes: `Loop` wraps (events once per pass), `Once` plays once then empties the track (pose returns
to setup), `Hold` plays once and holds the last frame. `finished` is set by `Once` / `Hold`.

### Systems

| System | Phase | Does |
|---|---|---|
| `SkeletonAnimSystem` | FrameAnimation | clears `AnimEvents`; per skeleton with `AnimTracks`: setup pose → advance track (events) → sample timelines |
| `SkeletonWorldSystem` | FrameAnimation, after it | bone world matrices (2×3 affine), one parent-first pass, in skeleton space |
| `SkeletonRenderSystem::Submit` | scene Render | every slot with an attachment → a 4-vertex mesh in the `RenderQueue` |

Events fire **exactly once** for every key the track passes: a frame covers `[previous, current)`, the
end of a pass is inclusive, and a long frame that wraps fires the rest of this pass, any whole passes
in between (at most 8 per update) and the start of the next. Sampling is a pure function of the track
time, so any `dt` gives the same pose.

Nothing allocates per frame: pose buffers are sized at spawn, `AnimEvents` is fixed, and the
`RenderQueue` reuses its command list and mesh arena.

### Rendering

`RenderQueue::SubmitMesh(texture, verts, vcount, indices, icount, tint, layer, sortY, tiebreak, sub)`
copies the vertices (`MeshVertex {pos, uv}`, uv in texture pixels) into the queue's arena;
`Flush` draws them with `Renderer2D::DrawTexturedMesh` (rlgl triangles, back-face-safe: mirrored parts
draw). A skeleton's parts all use the entity's `(layer, y + sortOffset)` and entity id; `sub` = the
slot's draw-order position, so the skeleton sorts with sprites as one unit and is never split.
`Renderer2D::Stats()` counts `meshesDrawn` / `meshesCulled`.

### Debug

**F4** (desktop, debug builds) toggles the bone overlay for the top scene's registry: a line per bone
along its X axis (length × stretch), joints, and the playing animation with its time.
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
| `skins[]` | `name` (`default` if absent; the default skin is always index 0), `attachments`: slot name → attachment name → attachment |
| attachment | `type` (`region`, the only one in stage 1), `texture` (asset ID), `src` `[x, y, w, h]` px (whole texture), `x`, `y`, `rotation`, `scaleX`, `scaleY`, `width`, `height` (src size), `pivot` `[px, py]` 0..1 (`[0.5, 0.5]`: the point placed at x, y), `color` |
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

## Rig Lab

UI Lab screen 17 (`UILAB_SCREEN=16 ./build/UILab` opens on it). Two copies of `rig.stickman`
(`apps/uilab/config/rig/stickman.json`, atlas from `apps/uilab/tools/make_rig_texture.py`), the right one
mirrored, play `reach_land`: a jump, a squash on landing (root `scaleY` 0.7 / `scaleX` 1/0.7, the head
`noScale`), a forearm stretch (`scaleX` 1 → 1.4), a hand swap to a fist, a torso colour flash, the arm
moving behind the body (draw order) and `jump` / `land` events. Buttons: Play / Pause, Step (1/60 s),
Bones. `--selftest` checks the loaded counts, the hand bone's position at t = 0.5 s (59.9, -139.6,
computed by hand from the rig), all 12 parts drawn, `land` firing once per pass, pause, step and the
bones toggle.

---

## Not done yet

- **Importer** for an editor format (Spine JSON 4.2 is the leading candidate; decision pending).
- **IK** (2-bone, stretch) and the procedural stretch layer (`BoneOverrides`, `preserveVolume` flag).
- **Meshes / skinning / deform** — `region` is the only attachment type.
- **Mixing**: one track, no crossfade, no additive layers.
- **Animation controller** (state machine), runtime skin swapping helpers, `point` attachments.
- **Pose pool** in `World`: poses are per-instance buffers in `Skeleton2D` (sized at spawn, never per
  frame) instead of the design's `SkeletonPosePool` — no destroy hooks needed, at the cost of one
  allocation per spawn. Revisit if pooled-character churn shows up in profiles.
- F4 draws in game space without the scene camera (same as F1's colliders); bone names on hover.
