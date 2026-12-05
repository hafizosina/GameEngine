#pragma once
#include "tween/Tween.hpp"
#include "utils/Math2D.hpp"
#include <cstdint>

// Visual feedback components (stage 6a). Pure data: EffectsSystem (Phase::FrameEffects) advances
// them on real frame time and removes the finished ones; RenderSystem2D reads them at submit.
// None of them writes Transform2D or Sprite: a Box2D-synced body, its authored tint and its
// visibility are never touched, so removing an effect always restores the original look.
// Helpers that add them in one line: ecs/systems/EffectsSystem.hpp (Effects::Flash, …).
// Guide: docs/guide/effects.md.

namespace Zhenzhu {

// Hit flash: the sprite is mixed towards `colour` — drawn normally, then its silhouette in `colour`
// on top with opacity `colour.a × strength`. (A plain tint lerp cannot flash white: raylib tints
// multiply, and white is the neutral tint.) Strength is 1 for `hold` seconds (e.g. the hit-stop, so
// the frozen body stays lit), then fades linearly to 0 over `duration`; then the component is
// removed. A new flash on a flashing entity restarts it.
struct HitFlash {
    Color4 colour   = {255, 255, 255, 255};   // a = mix at full strength (255 = solid silhouette)
    float  duration = 0.1f;                   // s of fade after the hold
    float  hold     = 0.f;                    // s at full strength first
    float  elapsed  = 0.f;
};

// Blink (i-frame flicker): the sprite's alpha toggles between 1 and `hiddenAlpha` every half
// `period`, visible first, for `remaining` seconds. Removed at the end, so it always ends visible.
struct Blink {
    float period      = 0.1f;   // s for one visible + hidden cycle
    float remaining   = 0.6f;   // s left
    float hiddenAlpha = 0.2f;   // alpha of the hidden half
    float elapsed     = 0.f;
};

// Alpha fade: alpha = Sample(alpha) (0..1, `alpha.from` → `alpha.to`, any ease / mode). Removed when
// a Once tween ends unless `keepAtEnd` (a fade-out to 0 should stay faded). Not called `Fade`:
// raylib has a global Fade() function, and the name would be ambiguous wherever raylib.h is seen.
struct AlphaFade {
    Tween alpha     = Tweens::Make(1.f, 0.f, 0.3f);
    bool  keepAtEnd = false;
};

// Render-only transform: offset (world px), uniform scale (around the sprite's pivot) and rotation
// (degrees) added at submit, interpolated from *From to *To by `tween`'s eased progress (`tween`'s
// own from / to are ignored). For pops, squash, bobbing (PingPong), recoil. Removed when a Once
// tween ends unless `keepAtEnd`.
struct TweenTransform {
    Tween tween        = Tweens::Make(0.f, 1.f, 0.2f, Ease::OutBack);
    Vec2  offsetFrom   = {};
    Vec2  offsetTo     = {};
    float scaleFrom    = 1.f;
    float scaleTo      = 1.f;
    float rotationFrom = 0.f;
    float rotationTo   = 0.f;
    bool  keepAtEnd    = false;
};

// Camera shake, trauma model: `trauma` (0..1) is added by hits and falls by `decay` per second;
// the shake offset = maxOffset × trauma² × noise(t), noise = deterministic value noise (`seed`)
// sampled at `frequency` Hz, in -1..1 per axis — so |offset.x|, |offset.y| ≤ maxOffset. Lives on
// any entity (the scene's camera rig); it is long-lived (never removed). The scene hands `offset`
// to Camera2D::SetShakeOffset (render offset only: the follow target is not moved).
struct CameraShake {
    float    trauma    = 0.f;
    float    decay     = 1.5f;    // trauma lost per second
    float    maxOffset = 16.f;    // px (game space) at trauma 1
    float    frequency = 25.f;    // noise samples per second
    uint32_t seed      = 1;
    float    time      = 0.f;     // s, advanced by EffectsSystem
    Vec2     offset    = {};      // output, written by EffectsSystem
};

} // namespace Zhenzhu
