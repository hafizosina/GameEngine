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
                                  3. hp ≤ 0 → Health::onDied, or destroy
FixedLate      ProjectileSystem   pellets that touched something go back to the pool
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

## Not done yet

- Animation hooks (`hitbox_on` / `hitbox_off` frame events, bone-following hitboxes) and a `hurt`
  trigger to the animator — animation stage 5.
- Enemy projectiles (`enemyAttack` layer exists, nothing uses it), line-of-sight checks, dashes.
- HUD feedback (flash on hit, i-frame blink) and death effects.
