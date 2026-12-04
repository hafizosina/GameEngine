#pragma once
#include "utils/Math2D.hpp"

namespace Zhenzhu {

class Renderer2D;

// Floating touch joystick — anchors where the first left-half touch lands.
// Produces a normalised [-1, 1] Vec2 axis identical in meaning to a gamepad left stick.
// On desktop it is permanently inactive (GetAxis returns {0,0}, Render draws nothing).
class VirtualJoystick {
public:
    float outerRadius = 80.f;  // game pixels
    float innerRadius = 30.f;  // game pixels
    float deadzone    = 0.15f; // axis magnitude below this is zeroed

    // Call every frame from InputManager::Update() before reading GetAxis().
    void Update();

    // Call inside Renderer2D::Begin()/End() after scene render to draw on top of everything.
    void Render(Renderer2D& r);

    // Normalised axis in [-1, 1]. (0, 0) when not active.
    Vec2 GetAxis()   const { return m_Axis;   }
    bool IsActive()  const { return m_Active; }

private:
    bool  m_Active     = false;
    int   m_TouchIndex = -1;
    Vec2  m_Origin     = {};   // screen-space anchor
    Vec2  m_Current    = {};   // screen-space thumb position
    Vec2  m_Axis       = {};   // normalised output

    // Convert a screen-space point to game-space for rendering.
    Vec2 ScreenToGame(Vec2 screen, const Renderer2D& r) const;
};

} // namespace Zhenzhu
