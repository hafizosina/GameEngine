#pragma once
#include "utils/Math2D.hpp"
#include <vector>

namespace Zhenzhu {

class Renderer2D;
class InputManager;
class ResourceManager;
class UITheme;
class AudioManager;

struct UIContext {
    Renderer2D*      renderer  = nullptr;
    InputManager*    input     = nullptr;
    ResourceManager* resources = nullptr;
    AudioManager*    audio     = nullptr;
    const UITheme*   theme     = nullptr;
    // Mouse position in game-space (desktop fallback when no touch active).
    Vec2              mouseGame   = {};
    // All active touch points in game-space. Empty on desktop (use mouseGame).
    // Has one entry per simultaneous finger — enables multi-touch button support.
    std::vector<Vec2> touchPoints = {};
};

} // namespace Zhenzhu
