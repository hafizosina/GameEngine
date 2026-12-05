#pragma once
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// Per-body simulation speed, for hit-stop and slow motion on single bodies. Honoured by
// PhysicsStepSystem around every physics step:
//   - before the step the body's velocity is multiplied by `scale`,
//   - after the step it is divided back (scale 0: the saved velocity is put back), so the body
//     keeps its momentum.
// scale = 1 normal, 0.25 quarter speed, 0 frozen in place (it resumes with its old velocity when
// the scale goes back up). Velocity read between steps (Physics::GetVelocity) is always the
// unscaled one. Collisions and damping still act during the step; gravity is not scaled (top-down
// has none). No component = scale 1. Values outside [0, 1] are clamped.
struct TimeScale {
    float scale = 1.f;

    // Engine-owned scratch (PhysicsWorld2D): the unscaled velocity during a step.
    Vec2  savedLinear  = {};
    float savedAngular = 0.f;
};

} // namespace Zhenzhu
