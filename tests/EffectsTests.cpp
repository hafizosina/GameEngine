// Stage 6a: the shared tween core (engine/tween/: easing, Tween, noise), the effect components and
// EffectsSystem (engine/ecs/), what RenderSystem2D submits for them, and the demo's combat
// feedback (game/src/combat/CombatFeedback.hpp) through the real pipeline. Headless.
#include "Test.hpp"
#include "DemoFixture.hpp"
#include "ecs/systems/EffectsSystem.hpp"
#include "ecs/systems/RenderSystem2D.hpp"
#include "renderer/RenderQueue.hpp"
#include "tween/Easing.hpp"
#include "tween/Noise.hpp"
#include "tween/Tween.hpp"
#include <cmath>
#include <limits>

using namespace Zhenzhu;
using namespace DemoTest;

namespace {

constexpr float kFrame = 1.f / 60.f;
bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

// The UI's five curves as they were before the move to engine/tween (UITween.cpp): the UI must
// animate exactly as before.
float OldUiEase(Ease e, float t) {
    t = std::clamp(t, 0.f, 1.f);
    switch (e) {
        case Ease::Linear:    return t;
        case Ease::InCubic:   return t * t * t;
        case Ease::OutCubic:  { float u = 1.f - t; return 1.f - u * u * u; }
        case Ease::InOutQuad: return t < 0.5f ? 2.f * t * t : 1.f - std::pow(-2.f * t + 2.f, 2.f) * 0.5f;
        case Ease::OutBack:   {
            const float c1 = 1.70158f, c3 = c1 + 1.f;
            float u = t - 1.f;
            return 1.f + c3 * u * u * u + c1 * u * u;
        }
        default: return t;
    }
}

} // namespace

// ── Easing ──────────────────────────────────────────────────────────────────────────────────────

TEST(Tween_EveryEaseHitsItsEndpoints) {
    for (int i = 0; i < kEaseCount; ++i) {
        const Ease e = static_cast<Ease>(i);
        CHECK_EQ(ApplyEase(e, 0.f), 0.f);
        CHECK_EQ(ApplyEase(e, 1.f), 1.f);
        CHECK_EQ(ApplyEase(e, -3.f), 0.f);                 // clamped
        CHECK_EQ(ApplyEase(e, 7.f), 1.f);
        CHECK_EQ(ApplyEase(e, std::numeric_limits<float>::quiet_NaN()), 0.f);
        CHECK(EaseFromName(EaseName(e), Ease::Count) == e);   // names round-trip
    }
    CHECK(EaseFromName("NoSuchCurve", Ease::OutQuad) == Ease::OutQuad);
}

TEST(Tween_MonotonicCurvesNeverGoBack) {
    int nonMonotonicSeen = 0;
    for (int i = 0; i < kEaseCount; ++i) {
        const Ease e = static_cast<Ease>(i);
        float prev = 0.f;
        bool  monotonic = true, bounded = true;
        for (int k = 1; k <= 1000; ++k) {
            const float v = ApplyEase(e, (float)k / 1000.f);
            if (v < prev - 1e-6f) monotonic = false;
            if (v < -1e-6f || v > 1.f + 1e-6f) bounded = false;
            prev = v;
        }
        if (EaseIsMonotonic(e)) { CHECK(monotonic); CHECK(bounded); }
        else if (!monotonic || !bounded) ++nonMonotonicSeen;   // overshoot / bounce really happens
        else CHECK(!"curve marked non-monotonic but is monotonic and bounded");
    }
    CHECK_EQ(nonMonotonicSeen, 5);   // InBack, OutBack, InOutBack, OutElastic, OutBounce
}

TEST(Tween_UiCurvesUnchanged) {
    for (Ease e : { Ease::Linear, Ease::InCubic, Ease::OutCubic, Ease::InOutQuad, Ease::OutBack })
        for (int k = 0; k <= 100; ++k) {
            const float t = (float)k / 100.f;
            CHECK_EQ(ApplyEase(e, t), OldUiEase(e, t));      // bit-identical
        }
}

// ── Tween ───────────────────────────────────────────────────────────────────────────────────────

TEST(Tween_OnceEndsExactlyOnceAtTo) {
    Tween t = Tweens::Make(10.f, 20.f, 0.5f, Ease::OutCubic);
    CHECK_EQ(Tweens::Sample(t), 10.f);
    int finished = 0;
    for (int i = 0; i < 120; ++i) if (Tweens::Advance(t, kFrame)) ++finished;
    CHECK_EQ(finished, 1);
    CHECK(t.done);
    CHECK_EQ(Tweens::Sample(t), 20.f);
    CHECK_EQ(t.elapsed, 0.5f);                 // clamped at the end
    // Midway value follows the curve.
    Tween m = Tweens::Make(0.f, 1.f, 1.f, Ease::InQuad);
    Tweens::Advance(m, 0.5f);
    CHECK(Near(Tweens::Sample(m), 0.25f));
    // Zero duration: done on the first call, even with dt 0.
    Tween z = Tweens::Make(0.f, 5.f, 0.f);
    CHECK(Tweens::Advance(z, 0.f));
    CHECK_EQ(Tweens::Sample(z), 5.f);
}

TEST(Tween_DelayHoldsFromThenRuns) {
    Tween t = Tweens::Make(0.f, 1.f, 1.f, Ease::Linear, TweenMode::Once, 0.5f);
    Tweens::Advance(t, 0.4f);
    CHECK_EQ(Tweens::Sample(t), 0.f);
    Tweens::Advance(t, 0.35f);                 // 0.25 s past the delay (leftover carries over)
    CHECK(Near(Tweens::Sample(t), 0.25f));
    CHECK(!t.done);
    CHECK(Tweens::Advance(t, 0.75f));
    CHECK_EQ(Tweens::Sample(t), 1.f);
}

TEST(Tween_LoopAndPingPong) {
    Tween l = Tweens::Make(0.f, 10.f, 1.f, Ease::Linear, TweenMode::Loop);
    Tweens::Advance(l, 0.25f);
    CHECK(Near(Tweens::Sample(l), 2.5f));
    CHECK(!Tweens::Advance(l, 1.f));           // never "finishes"
    CHECK(Near(Tweens::Sample(l), 2.5f));      // wrapped: 1.25 → 0.25
    CHECK(!l.done);

    Tween p = Tweens::Make(0.f, 10.f, 1.f, Ease::Linear, TweenMode::PingPong);
    Tweens::Advance(p, 0.75f);
    CHECK(Near(Tweens::Sample(p), 7.5f));
    Tweens::Advance(p, 0.5f);                  // 1.25: on the way back
    CHECK(Near(Tweens::Sample(p), 7.5f));
    Tweens::Advance(p, 0.75f);                 // 2.0 → wraps to 0
    CHECK(Near(Tweens::Sample(p), 0.f));
    CHECK(!p.done);

    // Loop with a delay: the delay happens once, cycles wrap after it.
    Tween d = Tweens::Make(0.f, 1.f, 1.f, Ease::Linear, TweenMode::Loop, 2.f);
    Tweens::Advance(d, 3.5f);
    CHECK(Near(Tweens::Sample(d), 0.5f));
    CHECK(Near(d.elapsed, 2.5f));
}

TEST(Tween_BigAndBadDtClamp) {
    Tween o = Tweens::Make(1.f, 3.f, 0.2f, Ease::OutBack);
    CHECK(Tweens::Advance(o, 1e9f));
    CHECK_EQ(Tweens::Sample(o), 3.f);
    CHECK_EQ(o.elapsed, 0.2f);

    for (TweenMode mode : { TweenMode::Loop, TweenMode::PingPong }) {
        Tween t = Tweens::Make(0.f, 1.f, 0.3f, Ease::Linear, mode);
        Tweens::Advance(t, 12345.678f);
        CHECK(t.elapsed >= 0.f && t.elapsed < 0.6f + 1e-4f);   // bounded: wrapped into one cycle
        const float v = Tweens::Sample(t);
        CHECK(v >= 0.f && v <= 1.f);
    }

    Tween n = Tweens::Make(0.f, 1.f, 1.f);
    Tweens::Advance(n, -5.f);
    Tweens::Advance(n, std::numeric_limits<float>::quiet_NaN());
    CHECK_EQ(n.elapsed, 0.f);
    CHECK_EQ(Tweens::Sample(n), 0.f);
}

// ── Effect components ──────────────────────────────────────────────────────────────────────────

TEST(Effects_HitFlashHoldsFadesEndsOnce) {
    HitFlash f{{255, 255, 255, 200}, 0.1f, 0.05f, 0.f};
    CHECK_EQ(Effects::FlashStrength(f), 1.f);
    int ends = 0;
    float prev = 1.f;
    bool fullDuringHold = true, fading = true;
    for (int i = 0; i < 60; ++i) {
        const float before = f.elapsed;
        if (Effects::Advance(f, kFrame)) ++ends;
        const float s = Effects::FlashStrength(f);
        if (f.elapsed < f.hold && s != 1.f) fullDuringHold = false;
        if (before >= f.hold && s > prev + 1e-6f) fading = false;
        prev = s;
    }
    CHECK_EQ(ends, 1);
    CHECK(fullDuringHold);
    CHECK(fading);
    CHECK_EQ(Effects::FlashStrength(f), 0.f);
    CHECK(Effects::Done(f));

    // Through the system: removed exactly when it ends, never before.
    Registry reg;
    Entity e = reg.CreateEntity();
    Effects::Flash(reg, e, {255, 255, 255, 255}, 0.1f);
    EffectsSystem fx;
    int frames = 0;
    while (reg.Has<HitFlash>(e) && frames < 100) { fx.Update(reg, kFrame); ++frames; }
    CHECK_EQ(frames, 6);                       // 0.1 s at 60 fps (float: the 6th frame reaches it)
    // A zero-length flash is dropped on the next update.
    Effects::Flash(reg, e, {255, 0, 0, 255}, 0.f);
    fx.Update(reg, 0.f);
    CHECK(!reg.Has<HitFlash>(e));
}

TEST(Effects_BlinkTogglesAndEndsVisible) {
    Blink b{0.2f, 0.5f, 0.25f, 0.f};
    CHECK_EQ(Effects::BlinkAlpha(b), 1.f);     // visible first
    Effects::Advance(b, 0.15f);
    CHECK_EQ(Effects::BlinkAlpha(b), 0.25f);   // second half of the period: hidden
    Effects::Advance(b, 0.1f);
    CHECK_EQ(Effects::BlinkAlpha(b), 1.f);
    Effects::Advance(b, 0.1f);                 // 0.35: hidden
    CHECK_EQ(Effects::BlinkAlpha(b), 0.25f);
    CHECK(Effects::Advance(b, 0.2f));          // ends (while it would be hidden) ...
    CHECK_EQ(Effects::BlinkAlpha(b), 1.f);     // ... visible
    CHECK(!Effects::Advance(b, 0.2f));         // only once

    Registry reg;
    Entity e = reg.CreateEntity();
    Effects::BlinkFor(reg, e, 0.6f, 0.1f, 0.2f);
    EffectsSystem fx;
    for (int i = 0; i < 40; ++i) fx.Update(reg, kFrame);
    CHECK(!reg.Has<Blink>(e));
    CHECK_EQ(Effects::Resolve(reg.Raw(), e).alpha, 1.f);
}

TEST(Effects_FadeAndTweenTransform) {
    Registry reg;
    EffectsSystem fx;
    Entity out = reg.CreateEntity(), in = reg.CreateEntity(), pop = reg.CreateEntity();
    Effects::FadeAlphaTo(reg, out, 1.f, 0.f, 0.2f);                          // keepAtEnd
    Effects::FadeAlphaTo(reg, in, 0.f, 1.f, 0.2f, Ease::Linear, false);      // removed at the end
    Effects::Pop(reg, pop, 0.5f, 0.2f, Ease::Linear);
    fx.Update(reg, 0.1f);
    CHECK(Near(Effects::Resolve(reg.Raw(), out).alpha, 0.5f));
    CHECK(Near(Effects::Resolve(reg.Raw(), in).alpha, 0.5f));
    CHECK(Near(Effects::Resolve(reg.Raw(), pop).scale, 0.75f));
    fx.Update(reg, 0.2f);
    CHECK(reg.Has<AlphaFade>(out));
    CHECK_EQ(Effects::Resolve(reg.Raw(), out).alpha, 0.f);   // stays faded
    CHECK(!reg.Has<AlphaFade>(in));
    CHECK_EQ(Effects::Resolve(reg.Raw(), in).alpha, 1.f);
    CHECK(!reg.Has<TweenTransform>(pop));
    CHECK_EQ(Effects::Resolve(reg.Raw(), pop).scale, 1.f);
}

TEST(Effects_ShakeDecaysBoundedDeterministic) {
    auto run = [](uint32_t seed, std::vector<Vec2>& out) {
        CameraShake s;
        s.seed = seed; s.maxOffset = 10.f; s.decay = 1.f; s.trauma = 1.f;
        float maxAbs = 0.f;
        for (int i = 0; i < 90; ++i) {
            Effects::Advance(s, kFrame);
            out.push_back(s.offset);
            maxAbs = std::max({ maxAbs, std::fabs(s.offset.x), std::fabs(s.offset.y) });
        }
        return std::make_pair(maxAbs, s);
    };
    std::vector<Vec2> a, b, c;
    auto [maxA, endA] = run(7, a);
    run(7, b);
    run(8, c);
    CHECK(maxA <= 10.f);
    CHECK(maxA > 2.f);                         // it does shake
    CHECK_EQ(endA.trauma, 0.f);                // 1 trauma at decay 1/s: gone after 1 s
    CHECK_EQ(endA.offset.x, 0.f);
    CHECK_EQ(endA.offset.y, 0.f);
    bool same = true, differs = false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].x != b[i].x || a[i].y != b[i].y) same = false;
        if (a[i].x != c[i].x || a[i].y != c[i].y) differs = true;
    }
    CHECK(same);                               // same seed → same shake
    CHECK(differs);                            // another seed → another shake
    for (int i = 0; i < 200; ++i) {            // the noise itself stays in -1..1
        const float x = (float)i * 0.173f;
        CHECK_EQ(Noise::Value1D(3u, x), Noise::Value1D(3u, x));
        const float v = Noise::Value1D(3u, x);
        CHECK(v >= -1.f && v <= 1.f);
    }

    Registry reg;
    Entity cam = reg.CreateEntity();
    reg.Emplace<CameraShake>(cam);
    Effects::Shake(reg, 0.7f);
    Effects::Shake(reg, cam, 0.7f);
    CHECK_EQ(reg.Get<CameraShake>(cam).trauma, 1.f);   // clamped
}

// RenderSystem2D::Submit honours the effects; the components it reads stay untouched.
TEST(Effects_RenderSubmitHonoursEffects) {
    Registry reg;
    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, Vec2{100.f, 50.f});
    Sprite& spr = reg.Emplace<Sprite>(e);
    spr.src    = {0.f, 0.f, 32.f, 32.f};
    spr.origin = {16.f, 16.f};
    spr.tint   = {200, 100, 50, 200};

    RenderSystem2D rs;
    RenderQueue q;
    q.Begin();
    rs.Submit(reg, q);
    const SpriteDraw plain = q.Commands()[0].payload.sprite;
    CHECK_EQ(plain.flash.a, 0);
    CHECK_EQ(plain.tint.a, 200);

    Effects::Flash(reg, e, {255, 255, 255, 255}, 0.1f, 0.05f);
    Effects::BlinkFor(reg, e, 1.f, 0.2f, 0.5f);
    Effects::Advance(reg.Get<Blink>(e), 0.15f);                   // hidden half: alpha 0.5
    TweenTransform tt;
    tt.tween    = Tweens::Make(0.f, 1.f, 1.f, Ease::Linear, TweenMode::Once);
    tt.offsetTo = {0.f, -20.f};
    tt.scaleTo  = 2.f;
    Tweens::Advance(tt.tween, 0.5f);
    reg.Emplace<TweenTransform>(e, tt);

    q.Begin();
    rs.Submit(reg, q);
    const SpriteDraw& d = q.Commands()[0].payload.sprite;
    CHECK_EQ(d.flash.a, 255);                  // in the hold: full strength
    CHECK_EQ(d.tint.a, 100);                   // 200 × 0.5
    CHECK_EQ(d.tint.r, 200);                   // colour as authored
    CHECK(Near(d.pos.y, 40.f));                // offset −10 at half way
    CHECK(Near(d.scale, 1.5f));
    CHECK(Near(d.origin.x, 24.f));             // pivot scales with it
    // Sort key uses the un-offset y: same order as without the effect.
    q.Sort();
    CHECK(q.Order()[0].primary == DrawSortKey::Make(0, 50.f, 0, 0, 0).primary);
    // Nothing written back.
    CHECK_EQ(reg.Get<Transform2D>(e).position.y, 50.f);
    CHECK_EQ(reg.Get<Sprite>(e).tint.a, 200);
    CHECK_EQ(reg.Get<Sprite>(e).scale, 1.f);
}

// After warm-up, a frame of effects (add, advance, remove, submit) allocates nothing: every
// container keeps its capacity.
TEST(Effects_NoPerFrameAllocation) {
    Registry reg;
    std::vector<Entity> ents;
    for (int i = 0; i < 64; ++i) {
        Entity e = reg.CreateEntity();
        reg.Emplace<Transform2D>(e, Vec2{(float)i, 0.f});
        reg.Emplace<Sprite>(e).src = {0.f, 0.f, 8.f, 8.f};
        ents.push_back(e);
    }
    Entity cam = reg.CreateEntity();
    reg.Emplace<CameraShake>(cam);
    EffectsSystem fx;
    RenderSystem2D rs;
    RenderQueue q;
    auto frame = [&](int f) {
        for (size_t i = 0; i < ents.size(); ++i) {
            if ((f + (int)i) % 7 == 0) Effects::Flash(reg, ents[i], {255, 255, 255, 255}, 0.05f);
            if ((f + (int)i) % 11 == 0) Effects::BlinkFor(reg, ents[i], 0.1f, 0.05f);
            if ((f + (int)i) % 13 == 0) Effects::FadeAlphaTo(reg, ents[i], 1.f, 0.f, 0.05f, Ease::Linear, false);
            if ((f + (int)i) % 17 == 0) Effects::Pop(reg, ents[i], 0.5f, 0.05f);
        }
        if (f % 30 == 0) Effects::Shake(reg, 0.5f);
        fx.Update(reg, kFrame);
        q.Begin();
        rs.Submit(reg, q);
        q.Sort();
    };
    for (int f = 0; f < 200; ++f) frame(f);   // warm-up: every pattern seen
    auto& raw = reg.Raw();
    const size_t c0 = fx.ScratchCapacity(), c1 = raw.storage<HitFlash>().capacity(),
                 c2 = raw.storage<Blink>().capacity(), c3 = raw.storage<AlphaFade>().capacity(),
                 c4 = raw.storage<TweenTransform>().capacity(), c5 = q.CommandCapacity();
    for (int f = 200; f < 800; ++f) frame(f);
    CHECK_EQ(fx.ScratchCapacity(), c0);
    CHECK_EQ(raw.storage<HitFlash>().capacity(), c1);
    CHECK_EQ(raw.storage<Blink>().capacity(), c2);
    CHECK_EQ(raw.storage<AlphaFade>().capacity(), c3);
    CHECK_EQ(raw.storage<TweenTransform>().capacity(), c4);
    CHECK_EQ(q.CommandCapacity(), c5);
}

// ── Combat feedback (demo, real pipeline + game_config.json "feedback") ────────────────────────

namespace {
Entity FxDummy(Demo& d, Vec2 pos) {
    Entity s = SpawnSlimeBody(d.w, d.cfg, pos);
    auto& reg = d.w.registry;
    reg.Remove<FiniteStateMachine>(s);
    reg.Remove<Awareness>(s);
    reg.Get<Health>(s) = Health{1000, 1000, {}};
    return s;
}
}

// A pellet hit: the slime flashes, held through the hit-stop (frozen body still lit — the effects
// run on frame time), then fades and is removed.
TEST(Combat_HitFlashesTargetThroughHitStop) {
    Demo d;
    auto& reg = d.w.registry;
    const HitParams pellet = LoadHitParams(d.cfg, "pellet");
    const CombatFeedback fb = LoadCombatFeedback(d.cfg);
    CHECK(fb.enabled);
    Entity s = FxDummy(d, { 60.f, 0.f });
    SpawnPellet(d.w, d.cfg, d.pool, { 0.f, 0.f }, { 1.f, 0.f });
    int steps = 0;
    while (!reg.Has<HitFlash>(s) && steps < 60) { d.Steps(1); ++steps; }
    CHECK(reg.Has<HitFlash>(s));
    if (!reg.Has<HitFlash>(s)) return;
    CHECK(reg.Has<HitStop>(s));                                  // landed this step: frozen
    const HitFlash& f = reg.Get<HitFlash>(s);
    CHECK(Near(f.hold, pellet.hitStop));
    CHECK(Near(f.duration, fb.flashDuration));
    CHECK_EQ(f.colour.a, fb.flashColour.a);
    // Frames while frozen: full strength. (Run frame + fixed step like the app does.)
    d.w.Update(kFrame);
    CHECK(reg.Has<TimeScale>(s));
    CHECK_EQ(Effects::FlashStrength(reg.Get<HitFlash>(s)), 1.f);
    int frames = 1;
    while (reg.Has<HitFlash>(s) && frames < 120) { d.Steps(1); d.w.Update(kFrame); ++frames; }
    CHECK(!reg.Has<HitFlash>(s));
    CHECK(frames <= (int)std::ceil((pellet.hitStop + fb.flashDuration) * 60.f) + 1);
}

// The player hurt by slime contact: flash + Blink for the i-frames + camera shake; the blink ends
// visible when the i-frames end.
TEST(Combat_HurtPlayerBlinksAndShakes) {
    Demo d;
    auto& reg = d.w.registry;
    Entity cam = reg.CreateEntity();
    reg.Emplace<CameraShake>(cam, LoadCameraShake(d.cfg));
    Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
    reg.Get<Health>(p) = Health{1000, 1000, {}};
    FxDummy(d, { 43.f, 0.f });
    // Contact damage lives on the slime's Hitbox (it stays: no FSM needed).
    int steps = 0;
    while (reg.Get<Health>(p).current == 1000 && steps < 30) { d.Steps(1); ++steps; }
    CHECK(reg.Get<Health>(p).current < 1000);
    const float iframes = reg.Get<Hurtbox>(p).invulnerability;
    CHECK(reg.Has<Blink>(p));
    CHECK(reg.Has<HitFlash>(p));
    if (reg.Has<Blink>(p)) CHECK(Near(reg.Get<Blink>(p).remaining, iframes));
    CHECK(Near(reg.Get<CameraShake>(cam).trauma, LoadCombatFeedback(d.cfg).shakePlayerHurt));
    // Frames: shake decays, blink runs out with the i-frames and leaves the player visible.
    for (int i = 0; i < int(iframes * 60.f) + 2; ++i) d.w.Update(kFrame);
    CHECK(!reg.Has<Blink>(p));
    CHECK_EQ(Effects::Resolve(reg.Raw(), p).alpha, 1.f);
    for (int i = 0; i < 120; ++i) d.w.Update(kFrame);
    CHECK_EQ(reg.Get<CameraShake>(cam).trauma, 0.f);
    CHECK_EQ(reg.Get<CameraShake>(cam).offset.x, 0.f);
}

// A melee hit shakes a little; a pellet hit does not shake.
TEST(Combat_MeleeHitShakesSmall) {
    Demo d;
    auto& reg = d.w.registry;
    Entity cam = reg.CreateEntity();
    reg.Emplace<CameraShake>(cam, LoadCameraShake(d.cfg));
    Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
    Entity s = FxDummy(d, { 60.f, 0.f });
    reg.Get<RigidBody2D>(s).mass = 50.f;
    d.Steps(1);
    CHECK(StartSwing(reg.Get<Hitbox>(p), reg.Get<MeleeArc>(p), { 1.f, 0.f }));
    d.Steps(int(reg.Get<MeleeArc>(p).activeTime * 60.f) + 2);
    CHECK(reg.Get<Health>(s).current < 1000);
    CHECK(reg.Has<HitFlash>(s));
    CHECK(Near(reg.Get<CameraShake>(cam).trauma, LoadCombatFeedback(d.cfg).shakeMeleeHit));
    CHECK(!reg.Has<Blink>(s));                 // only the player blinks

    Demo d2;
    Entity cam2 = d2.w.registry.CreateEntity();
    d2.w.registry.Emplace<CameraShake>(cam2);
    Entity s2 = FxDummy(d2, { 60.f, 0.f });
    SpawnPellet(d2.w, d2.cfg, d2.pool, { 0.f, 0.f }, { 1.f, 0.f });
    d2.Steps(30);
    CHECK(d2.w.registry.Get<Health>(s2).current < 1000);
    CHECK_EQ(d2.w.registry.Get<CameraShake>(cam2).trauma, 0.f);
}

// Feedback is visuals only: the same fight with feedback disabled ends the same.
TEST(Combat_FeedbackDoesNotChangeOutcome) {
    auto fight = [](bool enabled) {
        Demo d;
        CombatFeedback fb = LoadCombatFeedback(d.cfg);
        fb.enabled = enabled;
        d.w.Find<CombatSystem>()->SetFeedback(fb);
        Entity p = SpawnPlayerBody(d.w, d.cfg, { 0.f, 0.f });
        d.w.registry.Get<Health>(p) = Health{1000, 1000, {}};
        Entity s = FxDummy(d, { 43.f, 0.f });
        for (float y : { -10.f, 0.f, 10.f }) SpawnPellet(d.w, d.cfg, d.pool, { -150.f, y + 200.f }, { 1.f, 0.f });
        for (int i = 0; i < 120; ++i) { d.Steps(1); d.w.Update(kFrame); }
        return std::make_tuple(d.w.registry.Get<Health>(p).current, d.w.registry.Get<Health>(s).current,
                               d.Pos(p).x, d.Pos(p).y, d.Pos(s).x, d.Pos(s).y,
                               d.w.registry.Has<HitFlash>(s) || d.w.registry.Has<HitFlash>(p));
    };
    auto on = fight(true), off = fight(false);
    CHECK_EQ(std::get<0>(on), std::get<0>(off));
    CHECK_EQ(std::get<1>(on), std::get<1>(off));
    CHECK_EQ(std::get<2>(on), std::get<2>(off));
    CHECK_EQ(std::get<3>(on), std::get<3>(off));
    CHECK_EQ(std::get<4>(on), std::get<4>(off));
    CHECK_EQ(std::get<5>(on), std::get<5>(off));
    CHECK(std::get<0>(on) < 1000);             // there was a fight
    CHECK(!std::get<6>(off));                  // disabled: no effect components at all
}
