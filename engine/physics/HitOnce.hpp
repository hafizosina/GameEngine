#pragma once
#include "ecs/Entity.hpp"
#include <cstdint>

namespace Zhenzhu {

// Fixed-capacity "already hit" set for one-hit-per-activation rules: a sword swing hits each target
// once however many steps its hitbox overlaps it; a piercing shot damages each enemy once. Embed it
// in a component (pure data, no allocation) and Clear() it when the attack (re)activates.
//
//   if (hitbox.hitOnce.TryAdd(target)) ApplyHit(target);   // false: already hit this activation
//
// When full, TryAdd refuses every new entity (no more hits this activation) rather than forgetting
// one and hitting it twice.
template<int N = 16>
struct HitOnce {
    static_assert(N > 0 && N <= 255, "HitOnce capacity must fit in uint8_t");
    static constexpr int kCapacity = N;

    Entity  hit[N] = {};
    uint8_t count  = 0;

    // True if `e` wasn't hit since the last Clear (and records it); false if it was, or if full.
    bool TryAdd(Entity e) {
        if (Contains(e) || count >= N) return false;
        hit[count++] = e;
        return true;
    }
    bool Contains(Entity e) const {
        for (int i = 0; i < count; ++i) if (hit[i] == e) return true;
        return false;
    }
    void Clear()       { count = 0; }
    int  Count() const { return count; }
    bool Full()  const { return count >= N; }
};

} // namespace Zhenzhu
