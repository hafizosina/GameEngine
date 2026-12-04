#include "ui/UISystem.hpp"
#include "audio/AudioManager.hpp"
#include "core/ServiceLocator.hpp"
#include "core/Window.hpp"
#include "input/InputManager.hpp"
#include "renderer/Renderer2D.hpp"
#include "utils/Logger.hpp"

namespace Zhenzhu {

void UISystem::Init(const ThemeDB* theme, ResourceManager* rm) {
    m_RM = rm;
    m_Theme.Init(theme, rm);
    LOG_INFO("UISystem initialized");
}

void UISystem::Shutdown() {
    LOG_INFO("UISystem shutdown");
}

void UISystem::BeginFrame(InputManager& input, const Window& window) {
    float w   = (float)window.GetWidth();
    float h   = (float)window.GetHeight();
    float ref = m_Theme.ReferenceHeight();
    if (w <= 0.f || h <= 0.f || ref <= 0.f) return;

    float scale = h / ref;
    SafeArea sa = window.GetSafeArea();
    Edges insets = { sa.left / scale, sa.top / scale, sa.right / scale, sa.bottom / scale };

    // Log every change of the UI space: on a phone this is the first thing to check when the
    // UI is misplaced (rotation, cutout, system bars appearing / hiding).
    if (scale != m_Scale || w / scale != m_ScreenSize.x || insets.left != m_SafeInsets.left
        || insets.top != m_SafeInsets.top || insets.right != m_SafeInsets.right
        || insets.bottom != m_SafeInsets.bottom) {
        LOG_INFO("UISystem: screen " + std::to_string((int)w) + "x" + std::to_string((int)h)
                 + " px → UI " + std::to_string((int)(w / scale)) + "x" + std::to_string((int)ref)
                 + " units, scale " + std::to_string(scale) + ", safe insets px l/t/r/b "
                 + std::to_string(sa.left) + "/" + std::to_string(sa.top) + "/"
                 + std::to_string(sa.right) + "/" + std::to_string(sa.bottom));
    }
    m_Scale      = scale;
    m_ScreenSize = { w / scale, ref };
    m_SafeInsets = insets;

    input.Pointers().SetUIScale(scale);
}

Vec2 UISystem::GameToUI(Vec2 g, const Renderer2D& r) const {
    Vec2  off = r.GetViewportOffset();
    float s   = r.GetScale();
    return { (off.x + g.x * s) / m_Scale, (off.y + g.y * s) / m_Scale };
}

UIContext UISystem::MakeContext(Renderer2D* renderer, InputManager* input) const {
    UIContext ctx;
    ctx.renderer   = renderer;
    ctx.input      = input;
    ctx.resources  = m_RM;
    ctx.audio      = ServiceLocator::Get<AudioManager>();
    ctx.theme      = &m_Theme;
    ctx.pointers   = input ? &input->Pointers() : nullptr;
    ctx.uiScale    = m_Scale;
    ctx.screenSize = m_ScreenSize;
    ctx.safeInsets = m_SafeInsets;
    return ctx;
}

} // namespace Zhenzhu
