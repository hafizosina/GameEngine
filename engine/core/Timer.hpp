#pragma once

namespace Zhenzhu {

class Timer {
public:
    void   Tick();              // call once per frame

    float  GetDeltaTime() const;   // seconds since last frame
    float  GetFixedStep() const;   // fixed physics step (1/60s)
    float  GetElapsed()   const;   // total time since start
    int    GetFPS()        const;

    // Fixed timestep accumulator
    bool   ShouldFixedUpdate();    // call in loop until false
    // How far the clock is into the next fixed step, 0..1. Render interpolation factor:
    // draw lerp(previous step, latest step, alpha).
    float  GetAlpha() const { return m_Accumulator / m_FixedStep; }

private:
    float  m_DeltaTime    = 0.0f;
    float  m_Elapsed      = 0.0f;
    float  m_FixedStep    = 1.0f / 60.0f;
    float  m_Accumulator  = 0.0f;
    float  m_MaxDelta     = 0.1f;               // cap: a hitch or a resume never steps more than this
    int    m_MaxSteps     = 5;                  // cap on fixed steps owed (avoids the spiral of death)
};

} // namespace Zhenzhu
