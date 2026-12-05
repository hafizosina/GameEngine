#pragma once
#include <cmath>
#include <cstdint>

namespace Zhenzhu {

// Deterministic 1D value noise for effects (camera shake, wobble): smooth in x, in -1..1, the same
// value for the same (seed, x) on every platform and every run. No state, no allocation.
namespace Noise {

// Integer hash → -1..1 (lowbias32 by Chris Wellons).
inline float Hash(uint32_t seed, int32_t i) {
    uint32_t x = seed * 0x9E3779B9u ^ (uint32_t)i;
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (float)(x & 0xFFFFFFu) / (float)0xFFFFFF * 2.f - 1.f;
}

// Random values at whole x, smoothstep between them: continuous, bounded by -1..1.
inline float Value1D(uint32_t seed, float x) {
    const float   fl = std::floor(x);
    const int32_t i  = (int32_t)fl;
    const float   f  = x - fl;
    const float   s  = f * f * (3.f - 2.f * f);
    const float   a  = Hash(seed, i), b = Hash(seed, i + 1);
    return a + (b - a) * s;
}

} // namespace Noise

} // namespace Zhenzhu
