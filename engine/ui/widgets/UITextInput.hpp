#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <string>

namespace Zhenzhu {

// Single-line text field.
//   Desktop: tap/click to focus, type on the keyboard, Enter submits.
//   Android: tap opens the system keyboard in a native text dialog (raylib 5.0 has no way to
//            show the soft keyboard over a NativeActivity); the result is written back here.
class UITextInput : public UINode {
public:
    explicit UITextInput(const std::string& placeholder = "");

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    bool HitTest(Vec2 p, const UIContext& ctx) const override;

    bool OnPointerDown(const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp  (const PointerEvent& e, const UIContext& ctx) override;
    bool IsFocusable() const override { return true; }
    void OnFocusChanged(bool focused, const UIContext& ctx) override;

    std::string text;
    std::string placeholder;
    std::string dialogTitle;      // Android dialog title (defaults to placeholder)
    int         maxLength = 64;
    int         fontSize  = 0;    // 0 = theme normal
    bool        haptic    = true; // buzz on press (theme touch.haptics)
    std::function<void(const std::string&)> onChange;
    std::function<void(const std::string&)> onSubmit;

    bool IsFocused() const { return m_Focused; }

private:
    void SetText(const std::string& t, const UIContext& ctx);

    bool  m_Focused       = false;
    bool  m_WaitingDialog = false;
    int   m_PointerId     = -1000;
    float m_CursorBlink   = 0.f;
};

} // namespace Zhenzhu
