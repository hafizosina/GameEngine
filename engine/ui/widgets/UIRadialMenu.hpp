#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace Zhenzhu {

// Press-and-drag radial (pie) menu.
//
//   1. Press the trigger (a round button).
//   2. The menu opens around it (or around the finger), after `openDelay` seconds.
//   3. Drag toward an option: the slice under the finger's angle highlights.
//   4. Release: onSelect(index). Release in the centre circle (or outside a fan): onCancel.
//   A release before the menu opened is a tap: onTap.
//
// Angles are degrees, 0 = up, increasing clockwise. `arc` = 360 for a full ring; smaller
// for a fan (e.g. startAngle = 270, arc = 180 for a half ring on the right screen edge).
// With a full ring, option 0 is centred on startAngle.
class UIRadialMenu : public UINode {
public:
    struct Option {
        std::string label;
        bool        enabled = true;
    };
    enum class OpenAt { Trigger, Finger };

    UIRadialMenu();

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    void RenderOverlay(const UIContext& ctx) override;
    bool HitTest(Vec2 p, const UIContext& ctx) const override;

    bool OnPointerDown  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerMove  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp    (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerCancel(const PointerEvent& e, const UIContext& ctx) override;

    std::vector<Option> options;
    std::string label;                    // text on the trigger
    float       radius        = 170.f;    // outer edge of the slices
    float       innerRadius   = 55.f;     // centre "cancel" circle
    float       startAngle    = 0.f;
    float       arc           = 360.f;
    float       openDelay     = 0.f;      // seconds held before opening (0 = immediately)
    OpenAt      openAt        = OpenAt::Trigger;
    bool        clampToScreen = true;     // shift the menu so it stays on screen
    bool        dimBackground = true;
    bool        haptic        = true;     // buzz when it opens, tick per option (theme touch.haptics)

    std::function<void(int)> onSelect;
    std::function<void()>    onCancel;
    std::function<void()>    onTap;
    std::function<void(int)> onHighlight; // -1 = none

    bool IsOpen()      const { return m_Open; }
    int  Highlighted() const { return m_Highlight; }

    // Index of the option at a point while open (-1 = none). Public for tests/tools.
    int OptionAt(Vec2 p) const;

private:
    static constexpr int kNoPointer = -1000;

    void  Open(const UIContext& ctx);
    void  Close();
    void  SetHighlight(int idx, const UIContext& ctx);
    float SliceStep() const;
    float FirstEdge() const;
    Vec2  TriggerCenter() const;

    int   m_PointerId = kNoPointer;
    bool  m_Open      = false;
    float m_Held      = 0.f;
    Vec2  m_Center    = {};
    Vec2  m_Finger    = {};
    int   m_Highlight = -1;
    float m_Anim      = 0.f;   // 0 closed → 1 open
};

} // namespace Zhenzhu
