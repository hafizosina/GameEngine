#pragma once
#include <cmath>

namespace Zhenzhu {

// A damped spring on one float: jiggle, squash recovery, overshoot. Pure data + a step function;
// no allocation. Game code owns the numbers (stiffness, damping from game_config.json).
//
//   SpringFloat m_Squash;                                   // value 0 = rest
//   m_Squash.velocity += landingSpeed * k;                  // kick it
//   Springs::Step(m_Squash, 0.f, stiffness, damping, dt);   // every frame
//   overrides.SetSquash(rootBone, m_Squash.value);
struct SpringFloat {
    float value    = 0.f;
    float velocity = 0.f;
};

namespace Springs {

// Damping for a given ratio: 1 = critically damped (no overshoot), < 1 bounces.
inline float DampingForRatio(float stiffness, float ratio) {
    return 2.f * ratio * std::sqrt(stiffness > 0.f ? stiffness : 0.f);
}

// Moves `s` towards `target`: acceleration = stiffness·(target - value) - damping·velocity.
// Semi-implicit Euler in sub-steps of at most 1/120 s, so a long frame stays stable.
inline void Step(SpringFloat& s, float target, float stiffness, float damping, float dt) {
    constexpr float kMaxSub = 1.f / 120.f;
    constexpr int   kMaxSteps = 32;   // dt above 32/120 s is truncated (a hitch, not a simulation)
    if (dt <= 0.f) return;
    int steps = (int)std::ceil(dt / kMaxSub);
    if (steps > kMaxSteps) steps = kMaxSteps;
    const float h = (steps * kMaxSub < dt) ? kMaxSub : dt / (float)steps;
    for (int i = 0; i < steps; ++i) {
        s.velocity += (stiffness * (target - s.value) - damping * s.velocity) * h;
        s.value    += s.velocity * h;
    }
}

// True when the spring is within `eps` of `target` and nearly still.
inline bool AtRest(const SpringFloat& s, float target, float eps = 1e-3f) {
    return std::fabs(s.value - target) < eps && std::fabs(s.velocity) < eps * 10.f;
}

} // namespace Springs

} // namespace Zhenzhu
