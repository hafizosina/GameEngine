#pragma once
#include "tween/Easing.hpp"
#include <cmath>
#include <cstdint>

namespace Zhenzhu {

// How a tween behaves at its end.
//   Once     — stops at `to`, sets `done` (Advance returns true on that call, exactly once).
//   Loop     — jumps back to `from` and runs again, forever (never done).
//   PingPong — runs to `to`, then back to `from`, forever (never done). One cycle = 2 × duration.
enum class TweenMode : uint8_t { Once, Loop, PingPong };

// One animated float, as plain data: no pointers, no callbacks, no allocation. Embed it in a
// component (Fade, TweenTransform) or a widget and drive it with Tweens::Advance / Sample.
// The UI's UITweener and the gameplay effect components both run on this.
//
//   Tween t = Tweens::Make(0.f, 1.f, 0.3f, Ease::OutCubic);
//   if (Tweens::Advance(t, dt)) { … finished this frame … }
//   float v = Tweens::Sample(t);
struct Tween {
    float     from     = 0.f;
    float     to       = 1.f;
    float     duration = 1.f;                // s; ≤ 0 = jumps straight to the end
    float     elapsed  = 0.f;                // s since the start, delay included
    float     delay    = 0.f;                // s before it starts moving (only before the first cycle)
    Ease      ease     = Ease::Linear;
    TweenMode mode     = TweenMode::Once;
    bool      done     = false;              // Once only: reached `to`
};

namespace Tweens {

inline Tween Make(float from, float to, float duration, Ease ease = Ease::Linear,
                  TweenMode mode = TweenMode::Once, float delay = 0.f) {
    Tween t;
    t.from = from; t.to = to; t.duration = duration; t.ease = ease; t.mode = mode; t.delay = delay;
    return t;
}

inline void Restart(Tween& t) { t.elapsed = 0.f; t.done = false; }

// Moves the tween on by dt seconds (negative or NaN dt counts as 0; any large dt is fine: Once
// clamps at its end, Loop / PingPong wrap, so `elapsed` stays bounded). Returns true only on the
// call that finishes a Once tween.
inline bool Advance(Tween& t, float dt) {
    if (t.done) return false;
    if (!(dt > 0.f)) dt = 0.f;
    t.elapsed += dt;
    const float local = t.elapsed - t.delay;
    if (local < 0.f) return false;                       // still in the delay

    if (t.mode == TweenMode::Once) {
        if (t.duration <= 0.f || local >= t.duration) {   // zero duration: done on the first call
            t.elapsed = t.delay + (t.duration > 0.f ? t.duration : 0.f);
            t.done    = true;
            return true;
        }
        return false;
    }
    // Loop / PingPong: keep only the position inside the current cycle.
    const float cycle = t.mode == TweenMode::PingPong ? 2.f * t.duration : t.duration;
    if (cycle <= 0.f)       t.elapsed = t.delay;
    else if (local >= cycle) t.elapsed = t.delay + std::fmod(local, cycle);
    return false;
}

// Linear position 0..1 inside the current cycle (PingPong: 1 → 0 on the way back), before easing.
inline float Fraction(const Tween& t) {
    if (t.done) return 1.f;
    const float local = t.elapsed - t.delay;
    if (local <= 0.f) return t.duration <= 0.f && t.mode != TweenMode::Once ? 1.f : 0.f;
    if (t.duration <= 0.f) return 1.f;
    float f = local / t.duration;
    if (t.mode == TweenMode::PingPong && f > 1.f) f = 2.f - f;
    return f < 0.f ? 0.f : (f > 1.f ? 1.f : f);
}

inline float Progress(const Tween& t) { return ApplyEase(t.ease, Fraction(t)); }   // eased fraction
inline float Sample(const Tween& t)   { return t.from + (t.to - t.from) * Progress(t); }

} // namespace Tweens

} // namespace Zhenzhu
