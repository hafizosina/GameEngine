#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <string>

namespace Zhenzhu {

// On/off control with a label: a sliding switch or a checkbox. The whole row (control + label)
// is the touch target; a press that slides off does not toggle.
class UIToggle : public UINode {
public:
    enum class Style { Switch, Checkbox };
    explicit UIToggle(const std::string& label = "", bool on = false);

    std::string label;
    bool        isOn  = false;
    Style       style = Style::Switch;
    int         fontSize = 0;                     // 0 = theme normal
    std::function<void(bool)> onChange;

    void SetOn(bool on, const UIContext* ctx = nullptr);   // no callback

    bool OnPointerDown  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp    (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerCancel(const PointerEvent& e, const UIContext& ctx) override;
    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    bool HitTest(Vec2 p, const UIContext& ctx) const override;

private:
    int   m_Pointer = -1000;
    float m_Knob    = 0.f;     // 0 off … 1 on, eased
    bool  m_Init    = false;
};

} // namespace Zhenzhu
