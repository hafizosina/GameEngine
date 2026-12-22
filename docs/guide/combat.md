# Combat (demo rules on Box2D)

Combat **rules** are game code (`game/src/combat/`, rule 8): the engine only provides mechanisms —
`PhysicsContacts` / `SensorOverlap`, queries, `Physics::ApplyImpulse`, `TimeScale`, `HitOnce` (see
[physics.md](physics.md)). Every number lives in `game_config.json` `"combat"`; nothing is hard-coded.
Tests: `tests/CombatTests.cpp` (headless, the demo's real pipeline and config).

## The pieces

| Type | File | What it is |
|---|---|---|
| `Hurtbox` | `combat/CombatComponents.hpp` | "can be hit". `invulnerability` = i-frame seconds after a hit lands; `pending[8]` = hits queued this step. Team = the body's `Collider2D::layer`; the hurt area = the body's own shape |
| `Hitbox` | same | the attacker: `HitParams` (damage, knockback, hitStop, stun), `targets` (layer bits), `alwaysActive` or an active window (`Activate(seconds)`), `oncePerActivation` (uses `HitOnce`), `knockDir` (fixed push direction for projectiles) |
| `MeleeArc` | same | the area of a swing on the same entity: `reach`, `arcDegrees`, `activeTime`, `cooldown`, `aim`. `StartSwing(hitbox, arc, aim)` starts one if the cooldown allows |
| `Invulnerable`, `Stunned`, `HitStop` | same | timed states `{ timeLeft }`, counted down by `CombatSystem` |
| `CharacterControl` | `movement/CharacterControl.hpp` | movement intent `{ desiredDir, maxSpeed, accel, decel }`, written by input and AI |
| `HitboxSystem` | `combat/HitboxSystem.hpp` | FixedContacts: active hitbox × what it touches → `Hit` on the target's `Hurtbox` |
| `CombatSystem` | `combat/CombatSystem.hpp` | FixedGameplay: applies hits, ticks the timed states, resolves deaths |
| `ControlSystem` | `movement/ControlSystem.hpp` | FixedControl: `CharacterControl` → velocity, skipped while `Stunned` or frozen |
| `LoadHitParams`, `LoadHurtbox`, `LoadMeleeArc` | `combat/CombatConfig.hpp` | `game_config.json` → the above |
| `CombatFeedback`, `OnHitLanded` | `combat/CombatFeedback.hpp` | visuals of a landed hit (flash, i-frame blink, camera shake) — see [Feedback](#feedback) |

## One hit, step by step

```
FixedControl   ControlSystem      steers every CharacterControl body that isn't Stunned / frozen
FixedPhysics   PhysicsStepSystem  Box2D step → PhysicsContacts / SensorOverlap
FixedContacts  HitboxSystem       for each ACTIVE Hitbox, its candidates this step:
                                    MeleeArc on the entity → OverlapCircle(reach) ∩ arc in front of `aim`
                                    otherwise → PhysicsContacts begin + touching, SensorOverlap entered + inside
                                  keep a candidate if it has a Hurtbox, its layer ∈ targets, it isn't
                                  already hit this step, and (oncePerActivation) hitOnce.TryAdd(it)
                                  → Hurtbox.pending += Hit{attacker, dir, params}
                                  dir = knockDir if set, else attacker centre → target centre
FixedGameplay  CombatSystem       1. tick Invulnerable / Stunned / HitStop (HitStop's end removes TimeScale)
                                  2. per pending Hit, unless the target is Invulnerable:
                                     Health -= damage
                                     ApplyImpulse(dir × knockback)        Δv = J / mass: heavier moves less
                                     Invulnerable{ hurtbox.invulnerability }
                                     Stunned{ hitStop + stun }            control off, damping slows it
                                     HitStop + TimeScale 0 on target AND attacker for hitStop s
                                     OnHitLanded: HitFlash, player Blink, camera shake (visual only)
                                  3. hp ≤ 0 → Health::onDied, or destroy
FixedLate      ProjectileSystem   pellets that touched something go back to the pool
FrameEffects   EffectsSystem      per frame, real dt: flash / blink / shake advance, finished ones removed
```

Hit-stop keeps momentum: `TimeScale` 0 parks the body's velocity (knock-back included) and gives it
back when `CombatSystem` removes the `TimeScale`. Stun covers the hit-stop plus `stun` seconds, so the
knock-back always plays out before control returns.

## The demo's attacks

| Attack | Where | Hitbox | Config |
|---|---|---|---|
| Shotgun pellet | `SpawnPellet` | always on, once (the pellet is used up anyway), `knockDir` = the shot, targets `enemy` | `combat.pellet` |
| Slime contact | `SpawnSlimeBody` | always on, **not** once: the player's i-frames gate repeats, so a slime pressing on the player hurts every `combat.player.invulnerability` s; targets `player` | `combat.slimeContact` |
| Player melee | `SpawnPlayerBody`, swung by the player script on `attack` (J / gamepad X; no touch binding yet) toward the aim | active `activeTime` s per swing, once per swing (`HitOnce`), `MeleeArc` area, targets `enemy` | `combat.melee` |

| Hurtbox | `invulnerability` |
|---|---|
| Player | `combat.player.invulnerability` (0.6 s) |
| Slime | `combat.slime.invulnerability` (0: every pellet of a volley lands) |

Mass and damping are on the bodies (`player.mass` / `linearDamping`, `enemies.slime.*`), so
knock-back distance ≈ `knockback / mass / linearDamping` (minus what the stun cuts off).

## Adding an attack

1. **Config**: a `combat.<name>` object with `damage`, `knockback` (kg·px/s), `hitStop` (s), `stun` (s),
   plus whatever its area needs.
2. **Attacker**: a `Hitbox` with `params = LoadHitParams(cfg, "<name>")` and
   `targets = layers.Bit("<other team>")`. Pick the area:
   - *the attacker's own body* (contact damage, projectiles): it needs `PhysicsContacts` (solid) or
     `SensorOverlap` (a sensor body); set `alwaysActive` or call `Activate(window)`;
   - *a swing*: add a `MeleeArc` (or write a new area component + a branch in `HitboxSystem` for a
     box / ray / circle cast — all engine queries) and call `StartSwing` from input or AI;
   - *from the animation* (skeletal characters): put `hit` (float = window s) and `hit_off` event keys
     on the attack animation and give the entity `AnimHooks` (`BindAnimHooks`): `AnimHookSystem`
     calls `Activate` on the key, so the window matches the swing frames
     ([animation.md](animation.md#events--gameplay-game-hooks));
   - *a projectile*: spawn a body on the attacker team's layer (`playerAttack` / `enemyAttack`) with
     a `Hitbox`, `knockDir` = its direction, `Projectile` + `PhysicsContacts` to be used up on contact,
     `TimerComponent` for its lifetime. Fast ones: `RigidBody2D::bullet = true` and a solid shape
     (Box2D sweeps solid shapes, never sensor shapes).
3. **Targets**: anything with a `Hurtbox` and a body on a layer in `targets`. The layer filter in
   `game_config.json` `physics.collides` must let the two touch (or, for a query, the target's
   layer must be in `targets`).
4. **One hit per activation** comes from `Hitbox::hitOnce` (`oncePerActivation = true`, cleared by
   `Activate`). Repeated hits from a lingering hitbox are limited by the target's i-frames instead.
5. Test it headless in `tests/CombatTests.cpp` with `DemoTest::Demo` (`tests/DemoFixture.hpp`).

## Feedback

What a landed hit *looks like* is kept apart from what it *does*: `CombatSystem` calls
`OnHitLanded` (`game/src/combat/CombatFeedback.hpp`) after it has applied a hit (never for one that
i-frames blocked), and that only adds effect components ([effects.md](effects.md)). With
`feedback.enabled = false` the fight plays out identically (test `Combat_FeedbackDoesNotChangeOutcome`).

| Who | Gets |
|---|---|
| every target | `HitFlash` in `feedback.hitFlash.colour`, **held at full strength for the hit's `hitStop`**, then fading over `feedback.hitFlash.duration` |
| the player, when hurt | `Blink` for its i-frames (`Hurtbox::invulnerability` = `combat.player.invulnerability`) + camera shake `feedback.shake.playerHurt` |
| a target of a melee swing (attacker has a `MeleeArc`) | small camera shake `feedback.shake.meleeHit` (pellet hits don't shake) |

Hit-stop and flash line up: hit-stop freezes the bodies through `TimeScale` in the fixed step, but
`EffectsSystem` runs per frame on real dt, so the frozen body stays lit for the whole freeze and the
flash fades as it starts moving again (`feedback.hitFlash.holdHitStop`). The i-frame blink runs on
frame time and the i-frames on fixed steps; they end within a frame of each other, and the blink
always ends visible.

`game_config.json`:

```json
"feedback": {
    "enabled": true,
    "hitFlash": { "colour": { "r": 255, "g": 255, "b": 255, "a": 230 }, "duration": 0.1, "holdHitStop": true },
    "blink":    { "period": 0.1, "hiddenAlpha": 0.25 },
    "shake":    { "playerHurt": 0.55, "meleeHit": 0.2,
                  "decay": 1.6, "maxOffset": 14.0, "frequency": 22.0, "seed": 7 }
}
```

`hitFlash.colour.a` is the mix at full strength (255 = solid silhouette). `shake.playerHurt` /
`meleeHit` are trauma added (0..1; the offset grows with trauma²); `decay` / `maxOffset` /
`frequency` / `seed` tune the camera rig's `CameraShake` (`LoadCameraShake`). Read at scene start
(`AddGameplaySystems(world, LoadCombatFeedback(cfg))`); F5 applies from the next scene.

Shake goes to every `CameraShake` in the registry: GameplayScene keeps one on a camera-rig entity
and hands its offset to `Camera2D::SetShakeOffset` each frame.

## Not done yet

- Bone-following hitboxes (the `hit` / `hit_off` animation hooks exist, stage 5, but the hitbox
  area does not move with a socket yet); no demo character is skeletal, so nothing sets the
  controller's `hurt` trigger from `CombatSystem` yet.
- Enemy projectiles (`enemyAttack` layer exists, nothing uses it), line-of-sight checks, dashes.
- Death effects (fade / pop on death), hit sparks (particles), damage numbers.
