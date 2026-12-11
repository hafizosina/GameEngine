# Tweens & visual effects

> Stage 6a of the animation plan ([../design/animation.md](../design/animation.md)). One tween /
> easing core shared by the UI and gameplay, plus pure-data effect components for hit feedback.
> Try everything in the Anim Lab, screen 2 **Effects Lab** (`scons app=animlab && ANIMLAB_SCREEN=1 ./build/AnimLab`).

| Piece | File |
|---|---|
| Easing curves (`Ease`, `ApplyEase`) | `engine/tween/Easing.hpp` |
| `Tween` value type + `Tweens::Advance / Sample` | `engine/tween/Tween.hpp` |
| Deterministic value noise | `engine/tween/Noise.hpp` |
| Components `HitFlash`, `Blink`, `AlphaFade`, `TweenTransform`, `CameraShake` | `engine/ecs/components/Effects.hpp` |
| `EffectsSystem`, `Effects::` helpers, `RenderFx` | `engine/ecs/systems/EffectsSystem.hpp` |
| Demo wiring (what a hit looks like) | `game/src/combat/CombatFeedback.hpp` — see [combat.md](combat.md#feedback) |

---

## Easing

```cpp
#include "tween/Easing.hpp"
float v = ApplyEase(Ease::OutCubic, t);      // t in 0..1 (clamped)
```

17 curves: `Linear`, `In/Out/InOut` × `Quad`, `Cubic`, `Sine`; `InExpo`, `OutExpo`; `InBack`,
`OutBack`, `InOutBack`; `OutElastic`; `OutBounce`. Every curve returns **exactly 0 at t = 0 and
exactly 1 at t = 1**. Back and Elastic overshoot (leave 0..1), Bounce dips back:
`EaseIsMonotonic(e)` is false for those five. `EaseName(e)` / `EaseFromName("OutBack")` for config
files and labels.

The UI uses the same curves (`UITweener`, screen transitions, floating text): there is one copy.

## Tween

A plain struct — no pointers, no callbacks, no allocation — so it can live inside a component:

```cpp
#include "tween/Tween.hpp"
Tween t = Tweens::Make(/*from*/ 0.f, /*to*/ 1.f, /*duration*/ 0.3f, Ease::OutBack,
                       TweenMode::Once, /*delay*/ 0.f);
if (Tweens::Advance(t, dt)) { /* finished on this call (Once only, exactly once) */ }
float v = Tweens::Sample(t);     // from + (to - from) * eased progress
float p = Tweens::Progress(t);   // eased 0..1;  Fraction(t) = linear 0..1
```

| Mode | At the end |
|---|---|
| `Once` | stops at `to`, `done = true` |
| `Loop` | back to `from`, runs again (never done) |
| `PingPong` | `to` → `from` → `to` …, one cycle = 2 × duration (never done) |

- `delay` happens once, before the first cycle; time past it carries over into the tween.
- Any `dt` is safe: a huge dt finishes a `Once` tween exactly at `to`; loops wrap, so `elapsed`
  stays inside one cycle. Negative or NaN dt counts as 0.
- `duration ≤ 0`: a `Once` tween is done on its first `Advance` (even with dt 0).
- `Tweens::Restart(t)` starts it over.

The UI's `ctx.Tween(node, &value, to, s)` is unchanged; each running UI tween holds one `Tween`.

---

## Effect components

All are pure data in `ecs/components/Effects.hpp`. **None writes `Transform2D` or `Sprite`**:
`RenderSystem2D::Submit` reads them and changes only the submitted draw, so a Box2D-driven body is
never moved, the authored tint and visibility are never overwritten, and removing an effect always
restores the original look.

| Component | Does | Ends |
|---|---|---|
| `HitFlash {colour, duration, hold, elapsed}` | mixes the sprite towards `colour` (`colour.a` = mix at full strength): full for `hold` s, then fades linearly over `duration` s | removed after `hold + duration` |
| `Blink {period, remaining, hiddenAlpha, elapsed}` | alpha toggles 1 ↔ `hiddenAlpha` every half period, visible first | removed when `remaining` runs out — always ends **visible** |
| `AlphaFade {alpha (Tween), keepAtEnd}` | alpha = `Sample(alpha)`, clamped 0..1 | removed when a Once tween ends, unless `keepAtEnd` (fade-outs stay faded) |
| `TweenTransform {tween, offset/scale/rotation From→To, keepAtEnd}` | render-only offset (world px), uniform scale around the sprite's pivot, rotation (deg), driven by the tween's eased progress | same as `AlphaFade` |
| `CameraShake {trauma, decay, maxOffset, frequency, seed, time, offset}` | see [Camera shake](#camera-shake) | never removed (lives on a camera-rig entity) |

`AlphaFade` is not called `Fade` because raylib declares a global `Fade()` function; the name would be
ambiguous in any file that sees `raylib.h`.

### How the hit flash is drawn

raylib tints *multiply* the texture, and white is the neutral tint — a tint lerp towards white does
nothing to a white-tinted sprite. So the flash is drawn as a second pass: the sprite as usual, then
its **silhouette** (`Renderer2D::DrawSpriteSilhouette`: every texel `colour.rgb`, alpha
`texel.a × colour.a × strength`) on top. The result is exactly `mix(sprite, colour, strength)` and
works for any colour on any tint. The silhouette uses a tiny built-in fragment shader (GL 3.3 on
desktop, GLES 2 on Android), loaded on first use; each flashing sprite costs one extra draw call and
breaks the sprite batch, which is fine for the handful of sprites flashing at once. The flash also
follows the sprite's own alpha (a blinking sprite flashes faintly). If the shader fails to compile
the flash falls back to a tinted copy (a warning is logged once).

### EffectsSystem

Register it once, in the frame phase for effects:

```cpp
m_World.Add<EffectsSystem>(Phase::FrameEffects);
```

It advances every effect by the **frame's real dt** — not the fixed step, not a body's `TimeScale` —
and removes the finished ones. A body frozen by hit-stop therefore keeps flashing. Entities that are
destroyed (or released to a pool, which destroys them) lose their effects with them; for an entity
that is kept and re-used, call `Effects::Clear(reg, e)`. No per-frame allocation after warm-up.

The demo registers it in `AddGameplaySystems` (`game/src/systems/GameplaySystems.hpp`).

### One-line helpers (`Effects::`)

```cpp
Effects::Flash(reg, e, {255, 255, 255, 230}, /*fade*/ 0.1f, /*hold*/ 0.05f);  // restarts a running flash
Effects::BlinkFor(reg, e, /*duration*/ 0.6f, /*period*/ 0.1f, /*hiddenAlpha*/ 0.25f);
Effects::FadeAlphaTo(reg, e, 1.f, 0.f, 0.3f, Ease::InQuad, /*keepAtEnd*/ true);
Effects::Pop(reg, e, /*fromScale*/ 0.5f, 0.35f);              // render-only scale pop, OutBack
Effects::Shake(reg, 0.4f);                                     // + trauma on every CameraShake
Effects::Shake(reg, cameraRig, 0.4f);                          // … or on one
Effects::Clear(reg, e);                                        // drop flash / blink / fade / transform
```

For anything else, emplace the component yourself (e.g. a looping `TweenTransform` with
`TweenMode::PingPong` for an idle bob). The pure functions behind the system are public too —
`Effects::Advance(component, dt)`, `Effects::Done(...)`, `FlashStrength`, `BlinkAlpha`,
`FadeAlpha`, `Effects::Resolve(raw, e)` → `RenderFx` — for tests and custom renderers.

---

## Camera shake

Trauma model: hits **add trauma** (0..1, clamped); it falls by `decay` per second; the shake offset is

```
offset = maxOffset · trauma² · (noise(seed, t·frequency), noise(seed', t·frequency))
```

with `noise` = deterministic 1D value noise in −1..1 (`Noise::Value1D`). So small hits barely move
the camera, big ones jolt it, repeated hits stack, |offset| per axis never exceeds `maxOffset`, it
settles to exactly 0, and the same seed replays the same shake.

Apply it as a **render offset**, not to the follow target:

```cpp
// OnEnter: a camera-rig entity owns the CameraShake
m_CameraRig = m_Registry.CreateEntity();
m_Registry.Emplace<CameraShake>(m_CameraRig, CameraShake{ .decay = 1.6f, .maxOffset = 14.f });

// Update, after m_World.Update(dt) (EffectsSystem advanced it)
m_Camera.SetShakeOffset(Effects::ShakeOffset(m_Registry, m_CameraRig));
```

`Camera2D::SetShakeOffset` adds the offset to the camera's screen offset; following, aiming
(`ScreenToWorld`) of the target and the follow lerp are unaffected. (The old
`Camera2D::Shake(intensity, duration)` / `Update(dt)`, which used an unseeded random, are gone.)

---

## Testing

- EngineTests (`tests/EffectsTests.cpp`): easing endpoints / monotonicity / the UI's curves
  bit-identical to before; Once / Loop / PingPong / delay / big dt; flash ends exactly once; blink
  ends visible; fade keep / remove; shake decays to 0, is bounded and deterministic per seed;
  `RenderSystem2D` submit; no per-frame allocation (container capacities stay put); the demo's
  combat feedback through the real pipeline.
- Anim Lab `--selftest`, screen 2 "Effects Lab": taps, fades, blink, pop, shake, plots.
