#include "Timer.hpp"
#include <raylib.h>

namespace Zhenzhu {

void Timer::Tick() {
    // Clamp: a window drag, the splash bake or returning from the background can report seconds of
    // frame time; feeding that to gameplay makes entities tunnel through walls.
    float raw = GetFrameTime();
    m_DeltaTime  = raw < m_MaxDelta ? raw : m_MaxDelta;
    m_Elapsed   += m_DeltaTime;
    m_Accumulator += m_DeltaTime;
    if (m_Accumulator > m_FixedStep * m_MaxSteps) m_Accumulator = m_FixedStep * m_MaxSteps;
}

float Timer::GetDeltaTime()  const { return m_DeltaTime; }
float Timer::GetFixedStep()  const { return m_FixedStep; }
float Timer::GetElapsed()    const { return m_Elapsed; }
int   Timer::GetFPS()        const { return ::GetFPS(); }

bool Timer::ShouldFixedUpdate() {
    if (m_Accumulator >= m_FixedStep) {
        m_Accumulator -= m_FixedStep;
        return true;
    }
    return false;
}

} // namespace Zhenzhu
