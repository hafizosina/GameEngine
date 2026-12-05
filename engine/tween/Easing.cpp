#include "tween/Easing.hpp"
#include <cmath>

namespace Zhenzhu {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kC1 = 1.70158f;          // Back overshoot
constexpr float kC2 = kC1 * 1.525f;      // InOutBack overshoot
constexpr float kC3 = kC1 + 1.f;
constexpr float kC4 = (2.f * kPi) / 3.f; // OutElastic period

float BounceOut(float t) {
    constexpr float n1 = 7.5625f, d1 = 2.75f;
    if (t < 1.f / d1)  return n1 * t * t;
    if (t < 2.f / d1)  { t -= 1.5f / d1;  return n1 * t * t + 0.75f; }
    if (t < 2.5f / d1) { t -= 2.25f / d1; return n1 * t * t + 0.9375f; }
    t -= 2.625f / d1;
    return n1 * t * t + 0.984375f;
}

const char* const kNames[kEaseCount] = {
    "Linear",
    "InQuad",  "OutQuad",  "InOutQuad",
    "InCubic", "OutCubic", "InOutCubic",
    "InSine",  "OutSine",  "InOutSine",
    "InExpo",  "OutExpo",
    "InBack",  "OutBack",  "InOutBack",
    "OutElastic",
    "OutBounce",
};

} // namespace

float ApplyEase(Ease e, float t) {
    // Exact endpoints for every curve (NaN fails both compares and counts as 0).
    if (!(t > 0.f)) return 0.f;
    if (t >= 1.f)   return 1.f;
    switch (e) {
        case Ease::Linear:     return t;
        case Ease::InQuad:     return t * t;
        case Ease::OutQuad:    { float u = 1.f - t; return 1.f - u * u; }
        case Ease::InOutQuad:  return t < 0.5f ? 2.f * t * t : 1.f - std::pow(-2.f * t + 2.f, 2.f) * 0.5f;
        case Ease::InCubic:    return t * t * t;
        case Ease::OutCubic:   { float u = 1.f - t; return 1.f - u * u * u; }
        case Ease::InOutCubic: return t < 0.5f ? 4.f * t * t * t : 1.f - std::pow(-2.f * t + 2.f, 3.f) * 0.5f;
        case Ease::InSine:     return 1.f - std::cos(t * kPi * 0.5f);
        case Ease::OutSine:    return std::sin(t * kPi * 0.5f);
        case Ease::InOutSine:  return -(std::cos(kPi * t) - 1.f) * 0.5f;
        case Ease::InExpo:     return std::pow(2.f, 10.f * t - 10.f);
        case Ease::OutExpo:    return 1.f - std::pow(2.f, -10.f * t);
        case Ease::InBack:     return kC3 * t * t * t - kC1 * t * t;
        case Ease::OutBack:    { float u = t - 1.f; return 1.f + kC3 * u * u * u + kC1 * u * u; }
        case Ease::InOutBack:
            return t < 0.5f
                ? (std::pow(2.f * t, 2.f) * ((kC2 + 1.f) * 2.f * t - kC2)) * 0.5f
                : (std::pow(2.f * t - 2.f, 2.f) * ((kC2 + 1.f) * (t * 2.f - 2.f) + kC2) + 2.f) * 0.5f;
        case Ease::OutElastic:
            return std::pow(2.f, -10.f * t) * std::sin((t * 10.f - 0.75f) * kC4) + 1.f;
        case Ease::OutBounce:  return BounceOut(t);
        case Ease::Count:      break;
    }
    return t;
}

bool EaseIsMonotonic(Ease e) {
    switch (e) {
        case Ease::InBack: case Ease::OutBack: case Ease::InOutBack:
        case Ease::OutElastic: case Ease::OutBounce:
            return false;
        default:
            return true;
    }
}

const char* EaseName(Ease e) {
    const int i = static_cast<int>(e);
    return (i >= 0 && i < kEaseCount) ? kNames[i] : "?";
}

Ease EaseFromName(std::string_view name, Ease fallback) {
    for (int i = 0; i < kEaseCount; ++i)
        if (name == kNames[i]) return static_cast<Ease>(i);
    return fallback;
}

} // namespace Zhenzhu
