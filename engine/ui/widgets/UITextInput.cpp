#include "ui/widgets/UITextInput.hpp"
#include "ui/style/UITheme.hpp"
#include "renderer/Renderer2D.hpp"
#include "platform/AndroidBridge.hpp"
#include "platform/Platform.hpp"
#include <raylib.h>
#include <algorithm>

namespace Zhenzhu {

UITextInput::UITextInput(const std::string& p) : placeholder(p) {
    name         = "TextInput";
    size         = { 280.f, 56.f };
    interactable = true;
}

bool UITextInput::HitTest(Vec2 p, const UIContext& ctx) const {
    float minH = ctx.theme ? ctx.theme->TouchMinSize() : 0.f;
    float h    = std::max(m_ScreenRect.h, minH);
    Rect  r    = { m_ScreenRect.x, m_ScreenRect.y + (m_ScreenRect.h - h) * 0.5f, m_ScreenRect.w, h };
    return Math2D::PointInRect(p, r);
}

bool UITextInput::OnPointerDown(const PointerEvent& e, const UIContext&) {
    m_PointerId = e.id;
    if (haptic) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);
    return true;
}

void UITextInput::OnPointerUp(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_PointerId) return;
    m_PointerId = -1000;
    if (!HitTest(e.pos, ctx)) return;                 // slid off: no keyboard
    if constexpr (Platform::IsAndroid) {
        if (!m_WaitingDialog) {
            m_WaitingDialog = AndroidBridge::RequestTextInput(
                dialogTitle.empty() ? placeholder : dialogTitle, text, maxLength);
        }
    }
}

void UITextInput::OnFocusChanged(bool focused, const UIContext&) {
    m_Focused     = focused;
    m_CursorBlink = 0.f;
}

void UITextInput::SetText(const std::string& t, const UIContext& ctx) {
    std::string v = t.size() > (size_t)maxLength ? t.substr(0, (size_t)maxLength) : t;
    if (v == text) return;
    text = v;
    if (onChange) ctx.Post([cb = onChange, v] { cb(v); });
}

void UITextInput::Update(const UIContext& ctx, float dt) {
    if (!visible) return;

    if (m_WaitingDialog) {
        std::string result;
        switch (AndroidBridge::PollTextInput(result)) {
            case AndroidBridge::TextInputState::Done:
                m_WaitingDialog = false;
                SetText(result, ctx);
                if (onSubmit) ctx.Post([cb = onSubmit, v = text] { cb(v); });
                break;
            case AndroidBridge::TextInputState::Cancelled:
            case AndroidBridge::TextInputState::Idle:
                m_WaitingDialog = false;
                break;
            case AndroidBridge::TextInputState::Pending:
                break;
        }
    }

    if (m_Focused && !Platform::IsAndroid) {
        m_CursorBlink += dt;
        if (m_CursorBlink >= 1.f) m_CursorBlink = 0.f;

        std::string t = text;
        for (int ch = GetCharPressed(); ch > 0; ch = GetCharPressed()) {
            if (ch < 32 || t.size() >= (size_t)maxLength) continue;
            // Encode the codepoint as UTF-8.
            int n = 0;
            const char* utf8 = CodepointToUTF8(ch, &n);
            t.append(utf8, (size_t)n);
        }
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !t.empty()) {
            // Remove one UTF-8 codepoint.
            size_t i = t.size() - 1;
            while (i > 0 && ((unsigned char)t[i] & 0xC0) == 0x80) --i;
            t.erase(i);
        }
        SetText(t, ctx);
        if (IsKeyPressed(KEY_ENTER) && onSubmit) ctx.Post([cb = onSubmit, v = text] { cb(v); });
    }

    UINode::Update(ctx, dt);
}

void UITextInput::Render(const UIContext& ctx) {
    if (!visible) return;
    const UITheme* th = ctx.theme;
    float radius = th ? th->CornerRadius() : 4.f;
    bool  active = m_Focused || m_WaitingDialog;

    ctx.renderer->DrawRectRounded(m_ScreenRect, radius, th ? th->Background() : Color4{30, 30, 35, 255});
    ctx.renderer->DrawRectRoundedLines(m_ScreenRect, radius, active ? 2.f : 1.f,
        active ? (th ? th->Primary() : Color4{70, 130, 180, 255})
               : (th ? th->TextSecondary() : Color4{160, 160, 160, 255}));

    if (th) {
        float sz    = (float)(fontSize > 0 ? fontSize : th->FontSizeNormal());
        Rect  inner = { m_ScreenRect.x + 12.f, m_ScreenRect.y, m_ScreenRect.w - 24.f, m_ScreenRect.h };
        ctx.renderer->PushClip(inner);
        bool empty = text.empty();
        ctx.renderer->DrawTextAligned(th->GetFont(), empty ? placeholder : text, inner, sz, 1.f,
                                      empty ? th->TextSecondary() : th->TextPrimary(), 0.f, 0.5f);
        if (m_Focused && !Platform::IsAndroid && m_CursorBlink < 0.5f) {
            float w = empty ? 0.f : ctx.renderer->MeasureText(th->GetFont(), text, sz, 1.f).x;
            ctx.renderer->DrawRect({ inner.x + w + 2.f, inner.y + (inner.h - sz) * 0.5f, 2.f, sz },
                                   th->Primary());
        }
        ctx.renderer->PopClip();
    }

    UINode::Render(ctx);
}

} // namespace Zhenzhu
