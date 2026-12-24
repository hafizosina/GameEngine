# Design — 2D animation (skeletal first)

> **Status: stages 1 to 5 and 6a done (stage 3: 2026-12-23, branch `feat/anim-stage3`)** — stage 1: skeleton core with rigid parts, our JSON
> format, events, mesh draw path, F4 overlay, Rig Lab. Stage 4: 1- and 2-bone IK constraints from JSON
> (bendPositive, mix, stretch, compress, uniform, maxStretch) with runtime targets (`SkeletonTargets`),
> and the procedural layer (`BoneOverrides`: per-bone scale / rotation, volume-preserving squash) plus a
> damped-spring helper. See [../guide/animation.md](../guide/animation.md). Stage 6a: the shared tween /
> easing core lives in `engine/tween/` (not `anim/`), effect components `HitFlash` (silhouette shader),
> `Blink`, `AlphaFade` (not `Fade`: raylib clash), `TweenTransform`, `CameraShake` (trauma model) —
> see [../guide/effects.md](../guide/effects.md). Stage 5: `AnimController` (params, states with
> `interrupt`, transitions with conditions / exit time / priority / force / toSelf; crossfaded
> since stage 2), skins on top of the default + `skinSets`, per-skin `facings`, `sockets` + `SocketFollow`;
> the event hooks (hit window, footstep sound, spawn from a socket) are game code in
> `game/src/animation/AnimHooks.hpp`. Stage 2: crossfades, 4 tracks, bone masks,
> additive tracks, controller layers. Stage 3: `mesh` attachments, CPU skinning, deform timelines (no
> `SkinningSystem` and no per-instance vertex buffer: vertices are skinned straight into the `RenderQueue`
> at submit; no `hull` field, the overlay draws every triangle). Stages 6b, 7 and the importer are not implemented. Deviations: poses are per-instance buffers in `Skeleton2D` (sized at
> spawn), not a `SkeletonPosePool` in `World`; there is no separate `IKSystem` / `BoneOverrideSystem` —
> `SkeletonWorldSystem` runs procedural layer → world pass → IK in one call (same order as designed);
> look-at is a one-bone IK constraint with a runtime target, and velocity stretch / impact squash /
> breathing are game code driving `BoneOverrides` (the engine has no per-effect presets or config keys).
> The per-bone `preserveVolume` / `minScale` / `maxScale` keyframe flags were not added (`BoneOverrides::Squash`
> covers the procedural case; keyed squash still writes both scales).
>
> Design note, written 2026-12-04, revised the same day (scope narrowed — see "Order and size"): characters use
> **2D skeletal animation with stretching and scaling**. Sprite-sheet clips stay, but only for effects
> and small props. Tracked in docket (project GameEngine, item "2D animation system").

Goal: characters built from parts on a bone hierarchy. Bones rotate, move, **scale and stretch**, and
smooth skin (meshes) bends and stretches across joints. Animations are keyframed, blended, driven by a
data-defined state machine, and drive gameplay through frame events. The engine's rules still hold:
data by ID, pure-data components, no per-frame allocation, no EventBus on the hot path, raylib only in
the renderer layer, engine stays generic.

---

## Where we start

| Piece | State |
|---|---|
| `Animator` + `AnimationSystem` | per-entity frame vector, one frame per tick at most, **unused by the game** |
| `UITween` (`engine/ui/animation/`) | float / Vec2 tweens + easing, UI-only |
| `Renderer2D` | sprites, shapes and text; **no textured-triangle (mesh) draw yet** |
| `Transform2D` | position, rotation, `Vec2 scale` — no hierarchy |

Nothing depends on `Animator`, so it is replaced, not migrated.

---

## Concepts (the data model)

The model follows the conventions of the established 2D skeletal tools (bones / slots / attachments /
skins), so the ideas transfer and an importer stays possible. It is our own JSON format.

| Concept | What it is |
|---|---|
| **Bone** | parent, length, local `x, y, rotation, scaleX, scaleY, shearX, shearY`, inherit mode |
| **Slot** | a draw-order position attached to a bone; holds the current attachment + colour |
| **Attachment** | what a slot draws. `region` = one textured quad, rigid on its bone. `mesh` = textured triangles whose vertices are **weighted to several bones** (skinning). `point` = a named socket (hand, muzzle). |
| **Skin** | a set of attachments per slot. Swapping skins swaps outfits / facings without new animation. |
| **Animation** | named timelines: per bone (rotate, translate, scale, shear), per slot (attachment, colour), draw order, events. Keys have curves: linear, stepped, bezier. |
| **Constraint** | IK (1- and 2-bone, with stretch), later transform constraints |

`SkeletonData` (shared, immutable, loaded once by asset ID) holds all of it. Names are resolved to
indices at load; nothing looks up strings per frame.

---

## Stretching and scaling — how it works

This is the core of the request, so it is designed in from stage 1, not bolted on.

1. **Bone scale is first-class.** Every bone has `scaleX` (along the bone) and `scaleY` (across it),
   keyable with curves. Scaling a bone along its axis **stretches** its attached image and moves its
   children out to the new end. An arm reaching = forearm `scaleX` 1.0 → 1.4.
2. **Shear** (`shearX`, `shearY`) gives lean and smear frames (a sword slash, a fast turn).
3. **Inherit modes per bone**, because non-uniform scale on a parent turns rotated children into skewed
   shapes:
   `normal` · `onlyTranslation` · `noRotation` · `noScale` · `noScaleOrReflection`.
   A head can follow the torso's squash in position but keep its own proportions.
4. **Volume-preserving squash.** A bone (or key) can set `preserveVolume`: `scaleY = 1 / scaleX`, so a
   landing squash never makes the character fatter overall. Optional per-bone limits (`minScale`,
   `maxScale`).
5. **Meshes for smooth stretching.** A rigid `region` on a stretched bone stretches as one block, and a
   joint between two regions shows a gap or overlap. A `mesh` attachment's vertices are weighted to up
   to 4 bones (linear blend skinning), so the skin bends and stretches smoothly across elbows, knees,
   torso, tail. Skinning runs on the CPU into a per-instance vertex buffer; mobile-safe at tens of
   characters.
6. **IK with stretch.** A 2-bone IK constraint (foot to ground, hand to target). Options: `bendPositive`,
   `mix` (blend with animation), `stretch` (bones lengthen to reach a target past the chain's length, up
   to `maxStretch`), `compress`, `uniform` (scale both axes).
7. **Procedural stretch layer.** After animation and IK, a per-entity override can add to bone scale:
   **velocity stretch** (stretch along the motion direction, squash across it), **impact squash** on
   landing / hit, **breathing** idle. Values from `game_config.json`; uses the shared tween / easing
   core (stage 6).

World transform per bone = parent world ∘ local (with inherit mode) as a 2×3 affine matrix, computed
once per frame in hierarchy order (bones are stored parent-first, so it is a single linear pass).

---

## Runtime shape (ECS)

```
SkeletonData (shared, by ID) ◀── Skeleton2D   { data*, pose index into the scene's SkeletonPosePool }
AnimationData                ◀── AnimTracks   { track[4]: anim, time, speed, weight, mix-in, loop }
                                 AnimParams   { floats, bools, triggers }          (controller input)
                                 AnimEvents   { fixed buffer, polled like Contacts }
                                 BoneOverrides{ fixed list: bone, add rotation/scale, look-at target }
```
- **Pose buffers** (local + world transforms, skinned vertices) live in a `SkeletonPosePool` on the
  scene, sized at spawn and reused by pooled entities. The component holds an index, never a vector —
  zero allocation per frame, cheap entity churn.
- **System order** (after gameplay, before render):
  `AnimControllerSystem` → `SkeletonAnimSystem` (sample + mix tracks → local pose, emit events) →
  `BoneOverrideSystem` (procedural stretch, look-at) → `IKSystem` → `SkeletonWorldSystem` (world
  matrices) → `SkinningSystem` (mesh vertices) → `SkeletonRenderSystem`.
- **Rendering**: a new `Renderer2D::DrawTexturedMesh(tex, verts, uvs, indices, tint)` (rlgl triangles,
  stays inside the renderer layer). Regions go through the same path as 4-vertex meshes so draw order
  is one sorted list. The whole skeleton draws at the entity's Y-sort position in the existing Z passes.
- `Transform2D` stays the root: position, rotation, and scale (flip = `scale.x = -1`).

---

## Stage 1 — skeleton core (rigid parts)

- `SkeletonData` JSON loader (`DATA` asset) with validation: cycles, missing parents, slots on unknown
  bones, attachments with missing textures (logged once with the asset ID).
- Bones with the full transform (incl. scale, shear, inherit modes) and world-matrix pass.
- `region` attachments from texture IDs (or rects in an atlas); slots, draw order, slot colour.
- Animation timelines: rotate / translate / scale / shear / attachment / colour / draw order / event;
  linear, stepped and bezier curves. Correct sampling for any `dt`, events fire exactly once even after
  a hitch, loop / once / hold.
- `DrawTexturedMesh` in `Renderer2D`; `SkeletonRenderSystem`.
- **Debug overlay (F4):** bones as lines with joints, bone names on hover, current animation and time.
- **Rig Lab** (screen 1 of the Anim Lab app, `apps/animlab`): load a skeleton, play / scrub animations, toggle
  bones / meshes overlay. Doubles as the Android device check.
- **Selftest:** world transforms against hand-computed matrices for each inherit mode, curve sampling,
  event exactly-once with fixed and hitching `dt`.

**Done when:** a test character of rigid parts walks with a stretching arm reach and a squash on
landing, from JSON, on Linux and the phone.

## Stage 2 — mixing and tracks  (done 2026-12-22, see status)

- Crossfade between animations (`mix` duration per pair, default in data).
- Up to 4 tracks blended in order with weights: e.g. track 0 = walk (whole body), track 1 = aim / shoot
  (upper-body bones only, via a bone mask), track 2 = additive hit flinch.
- Additive mode for tracks (adds deltas, including scale deltas, to the pose below).

## Stage 3 — meshes and deformation  (done 2026-12-23, see status)

- `mesh` attachments: vertices, UVs, triangles, bone weights (≤4 per vertex), hull for the overlay.
- `SkinningSystem` (CPU linear blend skinning into the pose pool's vertex buffer).
- Deform timelines (per-vertex offsets, keyed) for facial expressions and cloth.
- Overlay shows mesh wireframes and weights.

## Stage 4 — IK and the procedural stretch layer  (done 2026-12-05, see status)

- 2-bone IK with `bendPositive`, `mix`, `stretch`, `compress`, `uniform`, `maxStretch`.
- `BoneOverrides`: look-at (head / gun follows a target), velocity stretch, impact squash, breathing,
  each with volume preservation and limits. Values from `game_config.json`.

## Stage 5 — controller, events, skins, sockets  (done 2026-12-11, see status)

- **Controller**: animation-only state machine (separate from the AI FSM). Gameplay sets params
  (`speed`, `facing`, `attacking`, `hurt`, `dead`); JSON transitions with conditions, priority,
  `interrupt` (`always` / `never` / `afterTime t`), `exitOnFinish`, and per-transition mix time. Game
  code never names animations.
- **Events** on `AnimEvents` (fixed buffer, polled): `hit` enables a damage sensor, `footstep` plays a
  sound, `spawn` pushes to `SpawnQueue`.
- **Skins**: outfit swap at runtime; mix-and-match skins (body + hat + weapon).
- **Facing** for the top-down game: skins per facing (`front`, `back`, `side`) on one skeleton; left =
  side + `scale.x = -1`. The controller picks the skin from `facing`.
- **Sockets**: `point` attachments and bones give world positions to game code (weapon, muzzle flash,
  bullet origin, particles).

## Stage 6 — tweens, sprite clips, effects

- Move easing + tween core from `UITween` to `engine/anim/Tween.hpp`, shared by UI, bone overrides and
  ECS components: `TweenTransform`, `HitFlash` (tint, or a white-flash shader), `Shake` (also
  `Camera2D`), `Fade`.
- **Sprite-sheet clips** (the old stage 1, slimmed) for effects, pickups and projectiles: clips from
  JSON, per-frame durations, multi-frame advance, the same `AnimEvents`. Replaces `Animator`.

## Stage 7 — authoring and robustness

- **Authoring path** (open question below). Whatever the tool, the engine reads one format.
- **Hot reload (F5)** of skeletons and animations; live instances re-bind by name.
- **Placeholder rig**: a missing skeleton bakes to coloured capsules per bone at `SplashScene`, so the
  game runs before art exists.
- **Performance budget** in the F3 profiler: bones / vertices / draw calls per frame. Target: 30
  characters × 40 bones × 400 mesh vertices at 60 fps on the SM-A175F.

---

## Order and size

| Stage | Depends on | Rough size |
|---|---|---|
| 1 Skeleton core (rigid, scale / shear / inherit, keys, events, overlay, Rig Lab, selftest) | — | 1–1.5 weeks |
| 2 Mixing + tracks | 1 | 3–4 days |
| 3 Meshes + skinning + deform | 1 | 4–5 days |
| 4 IK (stretch) + procedural stretch layer | 1 | 3–4 days |
| 5 Controller, events, skins, facing, sockets | 1–2 | 4–5 days |
| 6 Tween core, sprite clips, effects | — (parallel) | 2–3 days |
| 7 Authoring, hot reload, placeholder rig, budget | 1 | depends on the authoring choice |

**Re-scoped 2026-12-04** (architecture direction note): a runtime with no way to make rigs and clips
produces nothing, so **authoring comes first** — a **DragonBones JSON importer** (free editor, open
format). Then build only what the playable slice (top-down arena) needs:

> **Update, same day (research):** DragonBones turned out to be dead as an *editor* (Windows/Mac only,
> abandoned since ~2018; successor LoongBones unverified). The leading option is **Spine JSON 4.2 read
> by our own clean-room runtime**, authored in **Rigby2D** (open source, Linux, but a new beta) with
> **Spine Essential** as the paid fallback — pending the user's decision and a licence check (docket
> "Skeleton importer"). The runtime keeps a **format-neutral internal skeleton** (bones, slots, keys in
> seconds), so stage 1 proceeds while the importer format is decided.

**importer → 1 → 4 → 6**, then stage 5's events / skins / sockets as combat needs them.
Rigid parts suit the flat-vector, thick-outline art style. Stages **2 (mixing), 3 (meshes / skinning)
and 7 (tooling)** wait until a character really needs a bending limb or blended animations.

---

## Open questions

1. **Authoring.** Options, in order of my preference:
   - **Own JSON + a small in-engine rig editor** (Rig Lab grows bone / key editing). Full control, no
     licence issues, most work.
   - **Generate rigs from code**: the `flat-vector-assets` SVG generator already draws body parts in
     layers; it can also emit the skeleton JSON (bones, slots, regions, pivots). Animations still need
     keying somewhere.
   - **Importer from an existing editor.** DragonBones (free, open JSON format) is the safe one. Spine
     is the industry standard but its runtime licence requires every user to hold a Spine licence;
     importing its JSON into our own runtime needs a licence check first.
2. **Facing:** skins per facing (front / back / side) as above, or side view only?
3. **Meshes on mobile:** CPU skinning is the plan; GPU skinning in a vertex shader only if the budget
   in stage 7 fails on the phone.
