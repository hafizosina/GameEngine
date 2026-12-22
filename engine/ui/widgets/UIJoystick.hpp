#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <string>

namespace Zhenzhu {

class InputManager;

// On-screen analogue stick.
//
//   Floating (default): the node's rect is a touch *zone* (e.g. the left half of the screen,
//                       via anchors). The stick appears where the finger lands.
//   Fixed:              the stick sits at the centre of the node; touch it to use it.
//
// Output: axis in [-1, 1]² (x right, y down), after deadzone. It is published every frame to
// InputManager as a virtual axis (`axisName`, "move" by default), so keybinds such as
// "joystick_x_negative" drive actions exactly like a gamepad stick. Sizes are UI units.
// The stick owns exactly one finger, tracked by id — other fingers are free for buttons.
class UIJoystick : public UINode {
public:
    enum class Mode { Floating, Fixed };

    UIJoystick();
    ~UIJoystick() override;

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    bool HitTest(Vec2 p, const UIContext& ctx) const override;

    bool OnPointerDown  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerMove  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp    (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerCancel(const PointerEvent& e, const UIContext& ctx) override;

    Mode        mode         = Mode::Floating;
    float       radius       = 90.f;    // knob travel
    float       knobRadius   = 40.f;
    float       deadzone     = 0.12f;   // fraction of radius
    bool        followFinger = false;   // floating: base follows a finger that goes past the edge
    bool        showWhenIdle = true;    // draw a faint stick at the rest position when unused
    bool        haptic       = true;    // one buzz on press (global switch: theme touch.haptics)
    Vec2        idlePosition = {0.5f, 0.6f};   // rest position, 0..1 of the zone (floating)
    std::string axisName     = "move";  // InputManager virtual axis ("" = don't publish)
    std::function<void(Vec2)> onChange; // axis changed (posted)

    Vec2 GetAxis()   const { return m_Axis; }
    bool IsActive()  const { return m_PointerId != kNoPointer; }
    int  PointerId() const { return m_PointerId; }

private:
    static constexpr int kNoPointer = -1000;

    Vec2 RestCenter() const;
    void Recompute(const UIContext& ctx);
    void Release(const UIContext& ctx);

    int           m_PointerId = kNoPointer;
    Vec2          m_Origin    = {};
    Vec2          m_Finger    = {};
    Vec2          m_KnobDraw  = {};     // drawn knob position
    bool          m_Returning = false;  // easing back to rest after a release (only then animated)
    Vec2          m_Axis      = {};
    InputManager* m_Input     = nullptr;
};

} // namespace Zhenzhu
