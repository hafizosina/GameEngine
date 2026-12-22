#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Zhenzhu {

// What a track does at the end of its animation.
enum class AnimPlayMode : uint8_t {
    Loop,   // wraps to the start; events fire once per pass
    Once,   // plays once, then the track empties (pose returns to setup)
    Hold,   // plays once, then holds the last frame
};

// ── Animation controller (data) ───────────────────────────────────────────────────────────────
// A data-defined state machine that picks the animation a skeleton plays. Loaded from the
// skeleton JSON ("controllers", docs/guide/animation.md), immutable, shared by every instance.
// Separate from the AI FSM: gameplay sets parameters, the controller chooses states. Every name
// is resolved to an index at load; evaluation compares floats only.

enum class AnimParamType : uint8_t {
    Float,
    Int,       // stored as a float holding a whole number
    Bool,      // 0 / 1
    Trigger,   // 0 / 1; reset when a transition that tests it fires (consumed once)
};

struct AnimParamData {
    std::string   name;
    AnimParamType type         = AnimParamType::Float;
    float         defaultValue = 0.f;
};

enum class AnimCompare : uint8_t { Greater, GreaterEqual, Less, LessEqual, Equal, NotEqual, IsSet };

struct AnimCondition {
    uint8_t     param = 0;                      // index into AnimControllerData::params
    AnimCompare op    = AnimCompare::IsSet;
    float       value = 0.f;
};

// When the current state may be left by a transition that has no exit time (and is not `force`).
enum class AnimInterrupt : uint8_t {
    Always,      // any matching transition leaves it
    Never,       // only transitions with an exit time (the state's natural end) or `force`
    AfterTime,   // like Always once the state has played `interruptTime` (normalised), Never before
};

struct AnimStateData {
    std::string   name;
    int16_t       animation     = -1;      // index into SkeletonData::animations; -1 (upper layers
                                           // only) = the layer shows nothing
    float         speed         = 1.f;     // playback speed (≥ 0)
    int16_t       speedParam    = -1;      // float / int param multiplying `speed` (e.g. move speed)
    AnimPlayMode  mode          = AnimPlayMode::Loop;
    AnimInterrupt interrupt     = AnimInterrupt::Always;
    float         interruptTime = 0.f;     // AfterTime: normalised state time (1 = one pass)
};

struct AnimTransitionData {
    int16_t  from           = -1;     // state index, -1 = any state
    int16_t  to             = 0;
    uint16_t firstCondition = 0;      // range in AnimControllerData::conditions (all must hold)
    uint16_t conditionCount = 0;
    float    exitTime       = -1.f;   // normalised state time it waits for (1 = end of one pass); < 0 = none
    float    mix            = 0.f;    // crossfade seconds (default: the layer's "defaultMix"); 0 = cut
    bool     sync           = false;  // start the new animation at the old one's normalised time
    int      priority       = 0;      // higher is checked first
    bool     force          = false;  // ignores the current state's `interrupt` rule
    bool     toSelf         = false;  // any-state only: may re-enter the state it is already in
    uint32_t triggerMask    = 0;      // bit per trigger param tested: reset when this fires
};

// One state machine. Layer i plays on track i, over the layers below it.
struct AnimLayerData {
    std::string                     name;
    std::vector<AnimStateData>      states;
    std::vector<AnimTransitionData> transitions;   // file order
    std::vector<AnimCondition>      conditions;    // flat; transitions own ranges
    // Per state s: transitions to test, already in evaluation order, in
    // candidates[candidateStart[s] .. candidateStart[s + 1]): priority (high first), then
    // any-state before the state's own, then file order. Built at load: no sorting per frame.
    std::vector<uint16_t>           candidateStart;
    std::vector<uint16_t>           candidates;
    int16_t                         start    = 0;       // entry state
    // Upper layers (layer 0 always covers every bone at full weight):
    int16_t                         mask     = -1;      // index into SkeletonData::masks, -1 = all bones
    float                           weight   = 1.f;
    bool                            additive = false;

    int FindState(std::string_view n) const { return Find(states, n); }

protected:
    template<typename V>
    static int Find(const V& v, std::string_view n) {
        for (size_t i = 0; i < v.size(); ++i)
            if (v[i].name == n) return (int)i;
        return -1;
    }
};

// A controller: its own states are layer 0 (the whole body), `layers` are the ones above it. All
// layers share the parameters.
struct AnimControllerData : AnimLayerData {
    static constexpr int kMaxParams = 16;
    static constexpr int kMaxLayers = 4;           // layer 0 included; = tracks per skeleton

    std::vector<AnimParamData>      params;        // ≤ kMaxParams
    std::vector<AnimLayerData>      layers;        // layers 1.. (≤ kMaxLayers - 1)
    int16_t                         facingParam = -1;   // int param that selects the skin facing

    int LayerCount() const { return 1 + (int)layers.size(); }
    const AnimLayerData& Layer(int i) const { return i <= 0 ? *this : layers[(size_t)i - 1]; }
    int FindParam(std::string_view n) const { return Find(params, n); }
    int FindLayer(std::string_view n) const {      // upper layers by name; -1 = none
        const int i = Find(layers, n);
        return i < 0 ? -1 : i + 1;
    }
};

} // namespace Zhenzhu
