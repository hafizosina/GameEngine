#pragma once
#include "ui/style/UITheme.hpp"
#include "ui/UIContext.hpp"

namespace Zhenzhu {

class ThemeDB;
class ResourceManager;
class Renderer2D;
class InputManager;
class Window;

// Engine-level service: owns the UI theme and the UI coordinate space.
//
// UI units: the screen height is always the theme's reference height (720 by default); the
// width follows the device aspect ratio. One UI unit = GetScale() device pixels. UI is drawn at
// native resolution in its own pass (Scene::RenderUI), on top of the letterboxed game view.
class UISystem {
public:
    void Init(const ThemeDB* theme, ResourceManager* rm);
    void Shutdown();

    // Once per frame, before InputManager::Update(): recomputes the UI scale / safe area for
    // the current window size and tells the pointer tracker how to convert positions.
    void BeginFrame(InputManager& input, const Window& window);

    UIContext MakeContext(Renderer2D* renderer, InputManager* input) const;

    const UITheme& GetTheme()      const { return m_Theme; }
    float          GetScale()      const { return m_Scale; }       // device px per UI unit
    Vec2           GetScreenSize() const { return m_ScreenSize; }  // UI units
    Edges          GetSafeInsets() const { return m_SafeInsets; }  // UI units

    // A pixel of the letterboxed game image (e.g. GetWorldToScreen2D with the game camera)
    // → UI units, for HUD elements that follow world objects (floating damage numbers).
    Vec2 GameToUI(Vec2 gamePixel, const Renderer2D& renderer) const;

private:
    UITheme          m_Theme;
    ResourceManager* m_RM         = nullptr;
    float            m_Scale      = 1.f;
    Vec2             m_ScreenSize = { 1280.f, 720.f };
    Edges            m_SafeInsets = {};
};

} // namespace Zhenzhu
