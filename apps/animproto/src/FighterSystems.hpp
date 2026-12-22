#pragma once
#include "Fighter.hpp"
#include "world/World.hpp"

namespace Zhenzhu {

// The prototype's gameplay, in the order the scene registers it. Every system holds the scene's
// tuning by pointer (it outlives the world).

// FixedControl: wanderers choose where to go; then wish → body velocity, unless stunned or down.
class WanderSystem {
public:
    explicit WanderSystem(const FighterTuning* t) : m_T(t) {}
    void Update(Registry& reg, float step);
private:
    const FighterTuning* m_T;
};

class FighterMoveSystem {
public:
    explicit FighterMoveSystem(const FighterTuning* t) : m_T(t) {}
    void Update(World& world, float step);
private:
    const FighterTuning* m_T;
};

// FixedContacts: while the sword's window is open, everyone in front of it is hit once per swing.
// The test runs on the floor plane (where the bodies are), not at the blade's height.
class SwordHitSystem {
public:
    explicit SwordHitSystem(const FighterTuning* t) : m_T(t) {}
    void Update(World& world, float step);
    int Hits() const { return m_Hits; }
private:
    const FighterTuning* m_T;
    int m_Hits = 0;
};

// FrameInput: what happened → the controller's parameters. The only link to the animation.
class FighterParamSystem {
public:
    explicit FighterParamSystem(const FighterTuning* t) : m_T(t) {}
    void Update(World& world, float dt);
private:
    const FighterTuning* m_T;
};

// FrameAnimation, after SkeletonAnimSystem: the "hit" event opens the sword's window for as long
// as the animator wrote in it.
class HitEventSystem {
public:
    explicit HitEventSystem(const FighterTuning* t) : m_T(t) {}
    void Update(Registry& reg, float dt);
private:
    const FighterTuning* m_T;
};

} // namespace Zhenzhu
