#pragma once
#include "ecs/Registry.hpp"
#include "ecs/components/Effects.hpp"
#include "tween/Noise.hpp"
#include "tween/Tween.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace Zhenzhu {

// What the effect components on one entity add to its draw (RenderSystem2D::Submit).
struct RenderFx {
    Color4 flash    = {0, 0, 0, 0};   // silhouette colour; a = its opacity (0 = no flash)
    float  alpha    = 1.f;            // multiplies the sprite tint's alpha
    Vec2   offset   = {};             // world px
    float  scale    = 1.f;            // around the sprite's pivot
    float  rotation = 0.f;            // degrees
};

// Pure functions on the effect components (no registry, headless-testable), and one-line helpers.
namespace Effects {

// ── Per component: Advance returns true only on the call that finishes it ─────────────────────

inline float FlashStrength(const HitFlash& f) {
    if (f.elapsed < f.hold) return 1.f;
    if (f.duration <= 0.f)  return 0.f;
    return std::clamp(1.f - (f.elapsed - f.hold) / f.duration, 0.f, 1.f);
}
inline bool Done(const HitFlash& f) { return f.elapsed >= f.hold + std::max(f.duration, 0.f); }
inline bool Advance(HitFlash& f, float dt) {
    if (Done(f)) return false;                       // already over (or zero length)
    f.elapsed += std::max(dt, 0.f);
    if (!Done(f)) return false;
    f.elapsed = f.hold + std::max(f.duration, 0.f);
    return true;
}

inline float BlinkAlpha(const Blink& b) {
    if (b.remaining <= 0.f || b.period <= 0.f) return 1.f;
    return std::fmod(b.elapsed, b.period) < b.period * 0.5f ? 1.f : b.hiddenAlpha;
}
inline bool Done(const Blink& b) { return b.remaining <= 0.f; }
inline bool Advance(Blink& b, float dt) {
    if (Done(b)) return false;
    dt = std::max(dt, 0.f);
    b.remaining -= dt;
    b.elapsed   += dt;
    if (b.elapsed > 1000.f && b.period > 0.f) b.elapsed = std::fmod(b.elapsed, b.period);
    if (b.remaining > 0.f) return false;
    b.remaining = 0.f;
    return true;
}

inline float FadeAlpha(const AlphaFade& f)  { return std::clamp(Tweens::Sample(f.alpha), 0.f, 1.f); }
inline bool  Advance(AlphaFade& f, float dt) { return Tweens::Advance(f.alpha, dt); }
inline bool  Advance(TweenTransform& t, float dt) { return Tweens::Advance(t.tween, dt); }
inline bool  Done(const AlphaFade& f)       { return f.alpha.done; }
inline bool  Done(const TweenTransform& t)   { return t.tween.done; }

// Trauma decays, then offset = maxOffset · trauma² · noise(time · frequency) per axis.
inline void Advance(CameraShake& s, float dt) {
    dt = std::max(dt, 0.f);
    s.trauma = std::clamp(s.trauma - s.decay * dt, 0.f, 1.f);
    if (s.trauma <= 0.f) {
        s.offset = {};
        if (s.time > 1000.f) s.time = 0.f;   // keep float precision; invisible at rest
        return;
    }
    s.time += dt;
    const float k = s.maxOffset * s.trauma * s.trauma;
    const float x = s.time * s.frequency;
    s.offset = { k * Noise::Value1D(s.seed, x), k * Noise::Value1D(s.seed ^ 0x5BD1E995u, x) };
}

// Everything the effects on `e` add to its draw. No allocation; a few sparse-set lookups.
inline RenderFx Resolve(const entt::registry& raw, Entity e) {
    RenderFx fx;
    if (const auto* f = raw.try_get<HitFlash>(e)) {
        fx.flash   = f->colour;
        fx.flash.a = (unsigned char)std::lround((float)f->colour.a * FlashStrength(*f));
    }
    if (const auto* b = raw.try_get<Blink>(e)) fx.alpha *= BlinkAlpha(*b);
    if (const auto* f = raw.try_get<AlphaFade>(e))  fx.alpha *= FadeAlpha(*f);
    if (const auto* t = raw.try_get<TweenTransform>(e)) {
        const float p = Tweens::Progress(t->tween);
        fx.offset   = t->offsetFrom + (t->offsetTo - t->offsetFrom) * p;
        fx.scale    = t->scaleFrom + (t->scaleTo - t->scaleFrom) * p;
        fx.rotation = t->rotationFrom + (t->rotationTo - t->rotationFrom) * p;
    }
    return fx;
}

// ── One-line helpers ───────────────────────────────────────────────────────────────────────────

// Flash `e` towards `colour` (a = peak mix): full for `hold` s, then fading over `duration` s.
// Restarts a running flash.
inline void Flash(Registry& reg, Entity e, Color4 colour, float duration, float hold = 0.f) {
    if (!reg.IsValid(e)) return;
    reg.Raw().emplace_or_replace<HitFlash>(e, HitFlash{colour, duration, hold, 0.f});
}

// Flicker `e` for `duration` s (i-frames). Restarts a running blink.
inline void BlinkFor(Registry& reg, Entity e, float duration, float period, float hiddenAlpha = 0.2f) {
    if (!reg.IsValid(e)) return;
    reg.Raw().emplace_or_replace<Blink>(e, Blink{period, duration, hiddenAlpha, 0.f});
}

// Alpha from → to over `duration` s. keepAtEnd: stays at `to` (fade-outs), else removed at the end.
inline void FadeAlphaTo(Registry& reg, Entity e, float from, float to, float duration,
                        Ease ease = Ease::Linear, bool keepAtEnd = true) {
    if (!reg.IsValid(e)) return;
    reg.Raw().emplace_or_replace<AlphaFade>(e, AlphaFade{Tweens::Make(from, to, duration, ease), keepAtEnd});
}

// Render-only pop: scale `from` → 1 over `duration` s (e.g. a pickup appearing).
inline void Pop(Registry& reg, Entity e, float from, float duration, Ease ease = Ease::OutBack) {
    if (!reg.IsValid(e)) return;
    TweenTransform t;
    t.tween     = Tweens::Make(0.f, 1.f, duration, ease);
    t.scaleFrom = from;
    reg.Raw().emplace_or_replace<TweenTransform>(e, t);
}

// Add trauma (clamped to 1) to the CameraShake on `e`, or on every CameraShake in the registry.
inline void Shake(Registry& reg, Entity e, float trauma) {
    if (auto* s = reg.IsValid(e) ? reg.Raw().try_get<CameraShake>(e) : nullptr)
        s->trauma = std::clamp(s->trauma + trauma, 0.f, 1.f);
}
inline void Shake(Registry& reg, float trauma) {
    for (auto [e, s] : reg.Raw().view<CameraShake>().each())
        s.trauma = std::clamp(s.trauma + trauma, 0.f, 1.f);
}

// The current shake offset of the CameraShake on `e` ({} if none): Camera2D::SetShakeOffset.
inline Vec2 ShakeOffset(const Registry& reg, Entity e) {
    const auto* s = reg.IsValid(e) ? reg.Raw().try_get<CameraShake>(e) : nullptr;
    return s ? s->offset : Vec2{};
}

// Drop every visual effect on `e` (not CameraShake): e.g. before an entity goes back to a pool.
inline void Clear(Registry& reg, Entity e) {
    if (!reg.IsValid(e)) return;
    reg.Raw().remove<HitFlash, Blink, AlphaFade, TweenTransform>(e);
}

} // namespace Effects

// Phase::FrameEffects. Advances HitFlash, Blink, AlphaFade, TweenTransform and CameraShake by the
// frame's real dt — not the fixed step, not TimeScale: a body frozen by hit-stop still flashes —
// and removes the finished ones (AlphaFade / TweenTransform with keepAtEnd stay). Destroyed or
// pool-released entities simply lose their components with them. No per-frame allocation after
// warm-up (one scratch list, cleared, never shrunk).
class EffectsSystem {
public:
    void Update(Registry& reg, float dt) {
        auto& raw = reg.Raw();
        Step<HitFlash>(raw, dt, [](const HitFlash&) { return true; });
        Step<Blink>(raw, dt, [](const Blink&) { return true; });
        Step<AlphaFade>(raw, dt, [](const AlphaFade& f) { return !f.keepAtEnd; });
        Step<TweenTransform>(raw, dt, [](const TweenTransform& t) { return !t.keepAtEnd; });
        for (auto [e, s] : raw.view<CameraShake>().each()) Effects::Advance(s, dt);
    }

    size_t ScratchCapacity() const { return m_Done.capacity(); }   // allocation tests

private:
    template<typename C, typename RemoveIf>
    void Step(entt::registry& raw, float dt, RemoveIf removeWhenDone) {
        m_Done.clear();
        for (auto [e, c] : raw.view<C>().each()) {
            Effects::Advance(c, dt);
            if (Effects::Done(c) && removeWhenDone(c)) m_Done.push_back(e);   // zero-length too
        }
        for (Entity e : m_Done) raw.remove<C>(e);
    }

    std::vector<Entity> m_Done;
};

} // namespace Zhenzhu
