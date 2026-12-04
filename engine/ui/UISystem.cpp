#include "ui/UISystem.hpp"
#include "audio/AudioManager.hpp"
#include "core/ServiceLocator.hpp"
#include "renderer/Renderer2D.hpp"
#include "input/Mouse.hpp"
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

UIContext UISystem::MakeContext(Renderer2D* renderer, InputManager* input) const {
    Vec2  offset = renderer ? renderer->GetViewportOffset() : Vec2{};
    float scale  = renderer ? renderer->GetScale() : 1.f;

    // Desktop mouse — always computed for scroll/hover fallback.
    Vec2 raw     = Mouse::GetPosition();
    Vec2 gamePos = { (raw.x - offset.x) / scale, (raw.y - offset.y) / scale };

    // All active touch points converted to game-space.
    // Empty when no touch input so widgets can fall back to mouseGame.
    std::vector<Vec2> touches;
    int count = GetTouchPointCount();
    touches.reserve(count);
    for (int i = 0; i < count; ++i) {
        Vector2 p = GetTouchPosition(i);
        touches.push_back({ (p.x - offset.x) / scale, (p.y - offset.y) / scale });
    }

    return UIContext {
        .renderer    = renderer,
        .input       = input,
        .resources   = m_RM,
        .audio       = ServiceLocator::Get<AudioManager>(),
        .theme       = &m_Theme,
        .mouseGame   = gamePos,
        .touchPoints = std::move(touches)
    };
}

} // namespace Zhenzhu
