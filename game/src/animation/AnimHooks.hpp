#pragma once
#include "anim/Skeleton.hpp"
#include "anim/Skeleton2D.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "combat/CombatComponents.hpp"
#include "data/GameConfigDB.hpp"
#include "ecs/Registry.hpp"
#include "ecs/components/SpawnQueue.hpp"
#include "ecs/components/Transform2D.hpp"
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>

namespace Zhenzhu {

// ── Animation events → gameplay (animation stage 5) ──────────────────────────────────────────
// The engine fires skeleton events (AnimEvents, polled); what they *do* is a game rule, so it
// lives here. An animator puts the keys on the timeline, game code never names an animation:
//
//   hit       turn the entity's Hitbox on for the key's float (s), or "animHooks.hitWindow"
//   hit_off   end the Hitbox window early
//   footstep  play the key's string as a sound asset ID (e.g. "sfx.step.grass")
//   spawn     push the entity's SpawnQueue from a socket (its position and X axis)
//
// Event names come from game_config.json "animHooks" and are resolved to indices once per rig
// (BindAnimHooks); per frame AnimHookSystem compares integers only.

struct AnimHookConfig {
    std::string hit         = "hit";
    std::string hitOff      = "hit_off";
    std::string footstep    = "footstep";
    std::string spawn       = "spawn";
    std::string spawnSocket = "muzzle";   // socket a spawn comes from (absent: the entity root)
    float       hitWindow   = 0.12f;      // s, when the hit key has no float
};

// game_config.json "animHooks" → AnimHookConfig (defaults above). Read at spawn.
inline AnimHookConfig LoadAnimHookConfig(const GameConfigDB& cfg) {
    AnimHookConfig c;
    c.hit         = cfg.GetString("animHooks.events.hit",      c.hit);
    c.hitOff      = cfg.GetString("animHooks.events.hitOff",   c.hitOff);
    c.footstep    = cfg.GetString("animHooks.events.footstep", c.footstep);
    c.spawn       = cfg.GetString("animHooks.events.spawn",    c.spawn);
    c.spawnSocket = cfg.GetString("animHooks.spawnSocket",     c.spawnSocket);
    c.hitWindow   = cfg.GetFloat ("animHooks.hitWindow",       c.hitWindow);
    return c;
}

// Per entity: the rig's event / socket indices (-1 = the rig has none), plus counters for the
// debug overlay and tests.
struct AnimHooks {
    int16_t  hit         = -1;
    int16_t  hitOff      = -1;
    int16_t  footstep    = -1;
    int16_t  spawn       = -1;
    int16_t  spawnSocket = -1;
    float    hitWindow   = 0.12f;
    uint32_t hits = 0, hitEnds = 0, footsteps = 0, spawns = 0;
};

inline AnimHooks BindAnimHooks(const SkeletonData& rig, const AnimHookConfig& c) {
    AnimHooks h;
    h.hit         = (int16_t)rig.FindEvent(c.hit);
    h.hitOff      = (int16_t)rig.FindEvent(c.hitOff);
    h.footstep    = (int16_t)rig.FindEvent(c.footstep);
    h.spawn       = (int16_t)rig.FindEvent(c.spawn);
    h.spawnSocket = (int16_t)rig.FindSocket(c.spawnSocket);
    h.hitWindow   = c.hitWindow;
    return h;
}

// FrameAnimation, after SkeletonAnimSystem (which fills AnimEvents) and SkeletonWorldSystem (spawn
// reads a socket's world pose). Hitbox windows opened here are used by HitboxSystem from the next
// fixed step. `playSound(id)`: GameplayScene passes PlaySoundById; null = count only (headless).
class AnimHookSystem {
public:
    using PlaySoundFn = std::function<void(const char* assetId)>;

    explicit AnimHookSystem(PlaySoundFn playSound = {}) : m_PlaySound(std::move(playSound)) {}

    void Update(Registry& reg, float /*dt*/) {
        auto& raw = reg.Raw();
        for (auto [e, events, hooks] : reg.View<AnimEvents, AnimHooks>().each()) {
            for (int i = 0; i < events.count; ++i) {
                const AnimEvent& ev = events.events[i];
                const int id = (int)ev.event;
                if (id == hooks.hit) {
                    if (auto* hb = raw.try_get<Hitbox>(e)) {
                        hb->Activate(ev.floatValue > 0.f ? ev.floatValue : hooks.hitWindow);
                        ++hooks.hits;
                    }
                } else if (id == hooks.hitOff) {
                    if (auto* hb = raw.try_get<Hitbox>(e)) {
                        hb->activeLeft = 0.f;
                        ++hooks.hitEnds;
                    }
                } else if (id == hooks.footstep) {
                    ++hooks.footsteps;
                    if (m_PlaySound && ev.stringValue && *ev.stringValue) m_PlaySound(ev.stringValue);
                } else if (id == hooks.spawn) {
                    auto* q  = raw.try_get<SpawnQueue>(e);
                    auto* sk = raw.try_get<Skeleton2D>(e);
                    auto* t  = raw.try_get<Transform2D>(e);
                    if (!q || !sk || !t) continue;
                    Vec2 origin = t->position;
                    Vec2 dir    = { t->scale.x < 0.f ? -1.f : 1.f, 0.f };
                    if (hooks.spawnSocket >= 0) {
                        const Skeletons::SocketPose s = Skeletons::SocketWorld(
                            *sk, hooks.spawnSocket, Skeletons::RootMatrix(*t, nullptr, 1.f));
                        if (s.valid) {
                            const float r = s.rotation * 3.14159265f / 180.f;
                            origin = s.position;
                            dir    = { std::cos(r), std::sin(r) };
                        }
                    }
                    q->Push(origin, dir);
                    ++hooks.spawns;
                }
            }
        }
    }

private:
    PlaySoundFn m_PlaySound;
};

} // namespace Zhenzhu
