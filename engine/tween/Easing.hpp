#pragma once
#include <cstdint>
#include <string_view>

namespace Zhenzhu {

// The engine's one set of easing curves, shared by the UI (UITweener, screen transitions,
// floating text) and gameplay (Tween, effect components). Formulas follow the usual
// easings.net definitions.
//
// Every curve maps t = 0 → exactly 0 and t = 1 → exactly 1; t outside 0..1 is clamped.
// In between, the Back / Elastic curves overshoot (go below 0 or above 1) and OutBounce dips:
// EaseIsMonotonic() says which ones never go backwards.
enum class Ease : uint8_t {
    Linear,
    InQuad,  OutQuad,  InOutQuad,
    InCubic, OutCubic, InOutCubic,
    InSine,  OutSine,  InOutSine,
    InExpo,  OutExpo,
    InBack,  OutBack,  InOutBack,
    OutElastic,
    OutBounce,
    Count
};

inline constexpr int kEaseCount = static_cast<int>(Ease::Count);

float       ApplyEase(Ease e, float t);    // eased fraction for t in 0..1 (no allocation)
bool        EaseIsMonotonic(Ease e);       // false: Back*, OutElastic, OutBounce
const char* EaseName(Ease e);              // "OutCubic", … (config files, Effects Lab plot labels)
// Name → curve, as EaseName spells it (case-sensitive); unknown → `fallback`.
Ease        EaseFromName(std::string_view name, Ease fallback = Ease::Linear);

} // namespace Zhenzhu
