#pragma once
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// Top-down movement intent of a body entity. Player input and AI only write this; ControlSystem
// (Phase::FixedControl) turns it into the body's velocity. Pure data.
struct CharacterControl {
    Vec2  desiredDir = {};    // where to go; length <= 1 (longer is normalised), {0,0} = stop
    float maxSpeed   = 0.f;   // px/s at |desiredDir| = 1
    float accel      = 0.f;   // 1/s: share of the gap to the target velocity closed per second
                              //      while desiredDir != 0; 0 = reach it at once
    float decel      = 0.f;   // the same while desiredDir = 0 (stopping)
};

} // namespace Zhenzhu
