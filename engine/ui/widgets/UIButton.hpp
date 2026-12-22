#pragma once
#include "ui/core/UINode.hpp"
#include "text/Localization.hpp"
#include "ui/style/TextureFill.hpp"
#include <functional>
#include <string>
#include <vector>

namespace Zhenzhu {

// Touch-first button.
//   press            → shows Pressed
//   slide off        → no longer pressed; releasing outside does NOT click (slide back in to
//                      re-arm, like any phone button)
//   release inside   → onClick
//   hold             → onLongPress after theme longPressTime (then no click on release)
//   repeatInterval   → onClick on press and every interval while held (+/- steppers)
//   toggle           → each click flips `toggled`, onToggle(toggled)
// One finger per button; a second finger on an already pressed button is not taken.
// The hit area is at least the theme's touch minimum size even if the visual is smaller.
// A label that is too wide (other languages) shrinks to half size at most, then breaks into two
// lines if the button is tall enough, and only then is cut with "…" — it never leaves the button.
class UIButton : public UINode {
public:
    explicit UIButton(const std::string& label = "");

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    bool HitTest(Vec2 p, const UIContext& ctx) const override;

    bool OnPointerDown  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerMove  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp    (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerCancel(const PointerEvent& e, const UIContext& ctx) override;
    void OnHoverChanged(bool hovered) override;

    bool IsHeld() const { return m_PointerId != kNoPointer && m_Inside; }

    // Cooldown (skills): no clicks for `seconds`; a dark sweep shows the time left, the
    // button flashes when ready again. Taps during it are counted in CooldownBlocked().
    void  StartCooldown(float seconds);
    bool  IsCoolingDown()   const { return cooldownLeft > 0.f; }
    int   CooldownBlocked() const { return m_Blocked; }
    float cooldownLeft  = 0.f;
    float cooldownTotal = 0.f;

    // Content
    std::string label;
    std::string labelKey;                     // non-empty: label = Tr(labelKey) (follows language)
    void SetLabelKey(const std::string& key, TrParams params = {});
    int         fontSize = 0;                 // 0 = theme normal
    std::string textureNormal, textureHover, texturePressed;   // asset ids, drawn as `fill` says
    TextureFill fill;                                          // default: nine-slice, border 16
    std::string soundHover, soundClick;                        // asset ids

    // Look (a == 0 → theme)
    Color4 color        = {0, 0, 0, 0};
    Color4 colorPressed = {0, 0, 0, 0};
    Color4 textColor    = {0, 0, 0, 0};
    float  cornerRadius = -1.f;               // < 0 → theme
    bool   circular     = false;              // round button (HUD actions)

    // Behaviour
    float repeatInterval = 0.f;               // > 0: auto-repeat while held
    bool  haptic         = true;                // light vibration on press (theme touch.haptics)
    bool  toggle         = false;
    bool  toggled        = false;

    std::function<void()>     onClick;
    std::function<void()>     onLongPress;
    std::function<void(bool)> onToggle;
    std::function<void(bool)> onHeldChanged;   // true on press-inside, false when no longer held

    float m_PressScale = 1.f;   // eased press / hover scale

private:
    static constexpr int kNoPointer = -1000;

    void Fire(const UIContext& ctx);
    void SetHeld(bool held, const UIContext& ctx);
    void Reset(const UIContext& ctx);
    Rect TouchRect(const UIContext& ctx, float extra) const;

    int   m_PointerId   = kNoPointer;
    bool  m_Inside      = false;
    bool  m_WasHeld     = false;
    float m_HoldTime    = 0.f;
    bool  m_LongFired   = false;
    float m_RepeatTimer = 0.f;
    bool  m_PlayHover   = false;
    int   m_Blocked     = 0;
    int   m_TrVersion   = 0;
    TrParams m_LabelParams;

    // Label fitted to the button (cached): shrink → two lines → "…". Sizes at press scale 1.
    struct LabelFit {
        std::string label;
        float w = -1.f, h = -1.f, base = -1.f;
        float size = 0.f;
        std::vector<std::string> lines;
    };
    LabelFit m_Fit;
    static constexpr float kLineGap = 0.15f;   // between the two label lines, × font size
    const LabelFit& FitLabel(const UIContext& ctx, float base);
    float m_ReadyFlash  = 0.f;
};

} // namespace Zhenzhu
