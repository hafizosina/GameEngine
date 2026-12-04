#pragma once
#include "input/InputAction.hpp"
#include "input/Keyboard.hpp"
#include "input/Mouse.hpp"
#include "input/Gamepad.hpp"
#include "input/VirtualJoystick.hpp"
#include "data/KeybindDB.hpp"
#include <unordered_map>
#include <string>

namespace Zhenzhu {

class Renderer2D;

class InputManager {
public:
    void Init(const KeybindDB* keybinds);

    // Poll input and update all action states. Call once per frame before Update().
    void Update();

    // Draw the virtual joystick overlay. Call inside Renderer2D::Begin()/End()
    // after scene render. Safe to call on desktop (no-op when joystick is inactive).
    void RenderOverlays(Renderer2D& r);

    // Returns nullptr if action name is unknown.
    const InputAction* GetAction(const std::string& name) const;

    const Mouse&           GetMouse()    const { return m_Mouse;    }
    const Gamepad&         GetGamepad()  const { return m_Gamepad;  }
    const VirtualJoystick& GetJoystick() const { return m_Joystick; }

private:
    Mouse          m_Mouse;
    Gamepad        m_Gamepad;
    VirtualJoystick m_Joystick;

    std::unordered_map<std::string, InputAction> m_Actions;

    static KeyboardKey ParseKeyboardKey(const std::string& s);
    static GamepadBind ParseGamepadBind(const std::string& s);
    static TouchBind   ParseTouchBind  (const std::string& s);
};

} // namespace Zhenzhu
