#pragma once
#include "input/InputAction.hpp"
#include "input/Keyboard.hpp"
#include "input/Mouse.hpp"
#include "input/Gamepad.hpp"
#include "input/PointerTracker.hpp"
#include "data/KeybindDB.hpp"
#include <unordered_map>
#include <string>

namespace Zhenzhu {

class InputManager {
public:
    void Init(const KeybindDB* keybinds);
    void Shutdown();

    // Poll input and update all action states. Call once per frame before Update().
    void Update();

    // Returns nullptr if action name is unknown.
    const InputAction* GetAction(const std::string& name) const;

    const Mouse&   GetMouse()   const { return m_Mouse;   }
    const Gamepad& GetGamepad() const { return m_Gamepad; }

    // Every finger / the mouse, with stable ids and UI capture state.
    PointerTracker&       Pointers()       { return m_Pointers; }
    const PointerTracker& Pointers() const { return m_Pointers; }

    // Named analogue axes written by on-screen controls (UIJoystick publishes "move" by
    // default). Touch keybinds such as "joystick_x_negative" read them, so a touch joystick
    // drives the same actions as a keyboard or gamepad. Values persist until overwritten.
    void SetVirtualAxis(const std::string& name, Vec2 value) { m_Axes[name] = value; }
    Vec2 GetVirtualAxis(const std::string& name) const;

private:
    Mouse          m_Mouse;
    Gamepad        m_Gamepad;
    PointerTracker m_Pointers;

    std::unordered_map<std::string, InputAction> m_Actions;
    std::unordered_map<std::string, Vec2>        m_Axes;

    static KeyboardKey ParseKeyboardKey(const std::string& s);
    static GamepadBind ParseGamepadBind(const std::string& s);
    static TouchBind   ParseTouchBind  (const std::string& s);
};

} // namespace Zhenzhu
