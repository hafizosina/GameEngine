#pragma once
#include "world/World.hpp"
#include "data/GameConfigDB.hpp"
#include "ecs/components/Tags.hpp"
#include "ecs/systems/EffectsSystem.hpp"
#include "combat/CombatComponents.hpp"

namespace Zhenzhu {

// What a landed hit looks like (game_config.json "feedback"). Feedback only: CombatSystem calls
// OnHitLanded after it has applied a hit and nothing here changes the combat outcome. The effect
// components it adds run on real frame time (EffectsSystem, Phase::FrameEffects), so a body
// frozen by hit-stop (TimeScale 0) keeps flashing.
//   - every target:            HitFlash, held at full strength for the hit's hitStop (the freeze),
//                              then fading over flashDuration — flash and freeze end together;
//   - a hurt player:           Blink for its i-frames (Hurtbox::invulnerability) + camera shake;
//   - a melee hit (attacker has a MeleeArc): small camera shake.
// Camera shake goes to every CameraShake in the registry (the scene's camera rig; none in the
// headless tests unless a test adds one).
struct CombatFeedback {
    bool   enabled          = true;
    Color4 flashColour      = {255, 255, 255, 230};   // a = peak mix
    float  flashDuration    = 0.1f;                   // s of fade after the hold
    bool   flashHoldHitStop = true;                   // hold full strength during the hit-stop
    float  blinkPeriod      = 0.1f;
    float  blinkHiddenAlpha = 0.25f;
    float  shakePlayerHurt  = 0.55f;                  // trauma added
    float  shakeMeleeHit    = 0.2f;
};

// game_config.json "feedback" → CombatFeedback (defaults above for missing keys).
inline CombatFeedback LoadCombatFeedback(const GameConfigDB& cfg) {
    CombatFeedback f;
    auto channel = [&cfg](const char* c, unsigned char def) {
        return (unsigned char)std::clamp(cfg.GetInt(std::string("feedback.hitFlash.colour.") + c, def), 0, 255);
    };
    f.enabled          = cfg.GetBool ("feedback.enabled",               f.enabled);
    f.flashColour      = { channel("r", f.flashColour.r), channel("g", f.flashColour.g),
                           channel("b", f.flashColour.b), channel("a", f.flashColour.a) };
    f.flashDuration    = cfg.GetFloat("feedback.hitFlash.duration",     f.flashDuration);
    f.flashHoldHitStop = cfg.GetBool ("feedback.hitFlash.holdHitStop",  f.flashHoldHitStop);
    f.blinkPeriod      = cfg.GetFloat("feedback.blink.period",          f.blinkPeriod);
    f.blinkHiddenAlpha = cfg.GetFloat("feedback.blink.hiddenAlpha",     f.blinkHiddenAlpha);
    f.shakePlayerHurt  = cfg.GetFloat("feedback.shake.playerHurt",      f.shakePlayerHurt);
    f.shakeMeleeHit    = cfg.GetFloat("feedback.shake.meleeHit",        f.shakeMeleeHit);
    return f;
}

// "feedback.shake" tuning → the camera rig's CameraShake (GameplayScene).
inline CameraShake LoadCameraShake(const GameConfigDB& cfg) {
    CameraShake s;
    s.decay     = cfg.GetFloat("feedback.shake.decay",     s.decay);
    s.maxOffset = cfg.GetFloat("feedback.shake.maxOffset", s.maxOffset);
    s.frequency = cfg.GetFloat("feedback.shake.frequency", s.frequency);
    s.seed      = (uint32_t)cfg.GetInt("feedback.shake.seed", (int)s.seed);
    return s;
}

// A hit was just applied to `target` (it was not invulnerable).
inline void OnHitLanded(World& world, const CombatFeedback& fb, Entity target, const Hurtbox& hurt,
                        const Hit& hit) {
    if (!fb.enabled) return;
    Registry& reg = world.registry;
    const float hold = fb.flashHoldHitStop ? hit.params.hitStop : 0.f;
    Effects::Flash(reg, target, fb.flashColour, fb.flashDuration, hold);

    if (reg.Has<IsPlayer>(target)) {
        if (hurt.invulnerability > 0.f)
            Effects::BlinkFor(reg, target, hurt.invulnerability, fb.blinkPeriod, fb.blinkHiddenAlpha);
        Effects::Shake(reg, fb.shakePlayerHurt);
    } else if (reg.IsValid(hit.attacker) && reg.Has<MeleeArc>(hit.attacker)) {
        Effects::Shake(reg, fb.shakeMeleeHit);
    }
}

} // namespace Zhenzhu
