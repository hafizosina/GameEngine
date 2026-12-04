#pragma once
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// Render interpolation between fixed simulation steps. The simulation runs at a fixed rate
// (Timer::GetFixedStep); the screen refreshes at its own rate. Drawing lerp(prev, current, alpha),
// alpha = Timer::GetAlpha(), shows smooth motion at any refresh rate.
//
// Written only by InterpolationSystem::Snapshot (start of every fixed step). Added automatically
// to every entity with Transform2D + Velocity2D; add it yourself to anything else the simulation
// moves.
struct Interpolation {
    Vec2  prevPos      = {0.f, 0.f};
    float prevRotation = 0.f;
};

} // namespace Zhenzhu
