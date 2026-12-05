#pragma once
#include "data/GameConfigDB.hpp"
#include "combat/CombatComponents.hpp"
#include <string>

namespace Zhenzhu {

// game_config.json "combat.<attack>" → HitParams: { "damage", "knockback", "hitStop", "stun" }.
// Read at spawn; an F5 reload applies to entities spawned afterwards.
inline HitParams LoadHitParams(const GameConfigDB& cfg, const std::string& attack) {
    const std::string k = "combat." + attack + ".";
    HitParams p;
    p.damage    = cfg.GetInt  (k + "damage",    p.damage);
    p.knockback = cfg.GetFloat(k + "knockback", p.knockback);
    p.hitStop   = cfg.GetFloat(k + "hitStop",   p.hitStop);
    p.stun      = cfg.GetFloat(k + "stun",      p.stun);
    return p;
}

// "combat.<who>.invulnerability" → a Hurtbox.
inline Hurtbox LoadHurtbox(const GameConfigDB& cfg, const std::string& who) {
    Hurtbox h;
    h.invulnerability = cfg.GetFloat("combat." + who + ".invulnerability", h.invulnerability);
    return h;
}

// "combat.melee" → the swing's area (MeleeArc); its HitParams come from LoadHitParams(cfg, "melee").
inline MeleeArc LoadMeleeArc(const GameConfigDB& cfg) {
    MeleeArc m;
    m.reach      = cfg.GetFloat("combat.melee.reach",      m.reach);
    m.arcDegrees = cfg.GetFloat("combat.melee.arcDegrees", m.arcDegrees);
    m.activeTime = cfg.GetFloat("combat.melee.activeTime", m.activeTime);
    m.cooldown   = cfg.GetFloat("combat.melee.cooldown",   m.cooldown);
    return m;
}

} // namespace Zhenzhu
