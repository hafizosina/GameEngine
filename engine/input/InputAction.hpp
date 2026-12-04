#pragma once
#include <string>
#include <raylib.h>
#include "input/Keyboard.hpp"
#include "input/Gamepad.hpp"
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// Touch binding for a single action.
// State (active / wasActive) is written each frame by InputManager::Update().
struct TouchBind {
    enum class Type {
        None,
        JoystickXPos,  // left-stick analogue: axis.x >  threshold
        JoystickXNeg,  // left-stick analogue: axis.x < -threshold
        JoystickYPos,  // left-stick analogue: axis.y >  threshold (down)
        JoystickYNeg,  // left-stick analogue: axis.y < -threshold (up)
        TapZone,       // finger held anywhere inside tapZone (game-space rect)
    };

    Type        type      = Type::None;
    std::string axis      = "move";  // virtual axis read by the Joystick* types
    Rect        tapZone   = {};      // game-space rect; only used for TapZone
    float       threshold = 0.3f;    // deadzone for joystick types

    // Written by InputManager::Update() — do not set manually.
    bool active    = false;
    bool wasActive = false;

    bool IsActive()      const { return active; }
    bool IsJustPressed() const { return active && !wasActive; }
};

// Gamepad binding — supports both digital buttons and analog stick directions
struct GamepadBind {
    enum class Type { Button, AxisPositive, AxisNegative, None };

    Type          type      = Type::None;
    GamepadButton button    = GAMEPAD_BUTTON_UNKNOWN;
    GamepadAxis   axis      = GAMEPAD_AXIS_LEFT_X;
    float         threshold = 0.5f;

    bool IsActive(int id = 0) const {
        switch (type) {
            case Type::Button:      return Gamepad::IsButtonDown(button, id);
            case Type::AxisPositive:return Gamepad::GetAxis(axis, id) >  threshold;
            case Type::AxisNegative:return Gamepad::GetAxis(axis, id) < -threshold;
            default:                return false;
        }
    }
    bool IsJustPressed(int id = 0) const {
        if (type == Type::Button) return Gamepad::IsButtonPressed(button, id);
        return false; // axis directions don't have a "just pressed" state
    }
};

struct InputAction {
    std::string  name;
    KeyboardKey  key  = KEY_NULL;
    GamepadBind  gamepad;
    TouchBind    touch;

    bool IsDown() const {
        return Keyboard::IsDown(key) ||
               (Gamepad::IsAvailable() && gamepad.IsActive()) ||
               touch.IsActive();
    }
    bool IsPressed() const {
        return Keyboard::IsPressed(key) ||
               (Gamepad::IsAvailable() && gamepad.IsJustPressed()) ||
               touch.IsJustPressed();
    }
};

} // namespace Zhenzhu
