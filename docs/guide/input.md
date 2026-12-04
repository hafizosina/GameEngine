# Input

---

## Named Actions (preferred)

Actions are configured in `game/config/keybinds.json`. Use them by name:

```cpp
#include "input/InputManager.hpp"

auto* input = ServiceLocator::Get<InputManager>();

const InputAction* jump = input->GetAction("jump");
const InputAction* left = input->GetAction("move_left");

if (jump && jump->IsPressed())  { /* one-shot: just became pressed */ }
if (left && left->IsDown())     { /* held down */ }
if (left && left->IsReleased()) { /* just let go */ }
```

---

## Direct Keyboard / Mouse

For debug or UI code that doesn't need a named action:

```cpp
#include "input/Keyboard.hpp"
#include "input/Mouse.hpp"

if (Keyboard::IsPressed(KEY_ESCAPE)) { /* ... */ }
if (Keyboard::IsDown(KEY_SPACE))     { /* ... */ }

Vec2 mousePos = input->GetMouse().GetPosition();
bool leftBtn  = input->GetMouse().IsDown(MOUSE_BUTTON_LEFT);
```

> For mouse coordinates in world space, subtract the viewport offset and convert through the camera.
> See [rendering.md](rendering.md) — Coordinate conversion.

---

## Touch and pointers

`InputManager::Pointers()` is a `PointerTracker`: every finger (and the mouse, id `-1`) with a stable
id, in UI units. On Android an input hook records every down/move/up, so a tap that starts and ends
within one frame is not lost.

```cpp
const PointerTracker& pt = input->Pointers();
for (const PointerEvent& e : pt.Events()) {          // this frame, in order
    if (e.phase == PointerPhase::Down && !pt.IsCaptured(e.id)) { /* finger not used by the UI */ }
}
for (const Pointer& p : pt.Pointers()) { /* p.id, p.pos, p.startPos, p.down, p.owner */ }
```

A finger owned by a UI control (`owner != nullptr`) should be ignored by game code. Most games never
read pointers directly: put a `UIJoystick` / `UIButton` on a HUD canvas and keep using actions.

### Touch binds and virtual axes

Touch binds in `keybinds.json` read **virtual axes** that `UIJoystick` publishes
(`InputManager::SetVirtualAxis(name, Vec2)`; read with `GetVirtualAxis(name)`):

| `touch` value | Meaning |
|---|---|
| `joystick_x_negative` / `_x_positive` / `_y_negative` / `_y_positive` | axis `move` past the threshold |
| `<axis>:x_negative` (etc.) | any named axis, e.g. `aim:y_negative` |
| tap zone | a rect in game space; fingers owned by the UI are ignored |

See [ui.md](ui.md) for the widgets.
