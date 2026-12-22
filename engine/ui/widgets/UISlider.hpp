#pragma once
#include "ui/core/UINode.hpp"
#include <functional>

namespace Zhenzhu {

// Horizontal slider. Follows only the finger that grabbed it.
class UISlider : public UINode {
public:
    UISlider(float min = 0.f, float max = 1.f);

    void Render(const UIContext& ctx) override;
    bool HitTest(Vec2 p, const UIContext& ctx) const override;
    bool OnPointerDown  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerMove  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp    (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerCancel(const PointerEvent& e, const UIContext& ctx) override;

    bool IsDragging() const { return m_PointerId != kNoPointer; }

    float minVal = 0.f;
    float maxVal = 1.f;
    float value  = 0.f;
    float step   = 0.f;   // > 0: snap to multiples of step
    bool  haptic = true;  // buzz on press (theme touch.haptics)
    std::function<void(float)> onChange;

private:
    static constexpr int kNoPointer = -1000;
    void SetFromPos(Vec2 p, const UIContext& ctx);
    int  m_PointerId = kNoPointer;
};

} // namespace Zhenzhu
