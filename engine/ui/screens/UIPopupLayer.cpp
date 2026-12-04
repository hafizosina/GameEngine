#include "ui/screens/UIPopupLayer.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/UIContext.hpp"
#include <algorithm>

namespace Zhenzhu {

namespace {

// One open popup: full-screen backdrop + the content.
class PopupHost : public UINode {
public:
    PopupHost(std::unique_ptr<UINode> c, PopupOptions o) : options(std::move(o)) {
        name           = "PopupHost";
        interactable   = true;
        blocksInput    = true;
        ignoreSafeArea = true;
        SetStretch();
        content = AddChild(std::move(c));
        // Content left at the default placement is centred (custom anchors override this).
        if (content && content->anchor == Anchor::TopLeft
            && content->position.x == 0.f && content->position.y == 0.f)
            content->anchor = Anchor::Center;
        opacity = 0.f;
        if (content) content->renderScale = 0.92f;
    }

    PopupOptions options;
    UINode*      content = nullptr;
    bool         closing = false;
    bool         appeared = false;
    bool         closeRequested = false;

    void LayoutChildren(const UIContext& ctx) override {
        // Backdrop is full screen; the content goes inside the safe area.
        const Edges& s = ctx.safeInsets;
        Rect safe = { m_ScreenRect.x + s.left, m_ScreenRect.y + s.top,
                      std::max(0.f, m_ScreenRect.w - s.Horizontal()),
                      std::max(0.f, m_ScreenRect.h - s.Vertical()) };
        for (auto& c : m_Children) if (c->visible) c->Layout(safe, ctx);
    }

    void Update(const UIContext& ctx, float dt) override {
        if (!appeared) {
            appeared = true;
            ctx.Tween(this, &opacity, 1.f, 0.18f);
            if (content) ctx.Tween(content, &content->renderScale, 1.f, 0.24f).Ease(Ease::OutBack);
        }
        if (closeRequested && !closing) {
            closing = true;
            UINode* layer = m_Parent;
            auto    cb    = options.onClosed;
            if (content) ctx.Tween(content, &content->renderScale, 0.95f, 0.14f).Ease(Ease::InCubic);
            ctx.Tween(this, &opacity, 0.f, 0.14f).Ease(Ease::InCubic).Then([layer, self = this, cb] {
                if (layer) layer->RemoveChild(self);    // destroys the popup
                if (cb) cb();
            });
        }
        UINode::Update(ctx, dt);
    }

    void Render(const UIContext& ctx) override {
        if (!visible) return;
        unsigned char a = (unsigned char)(std::clamp(options.dim, 0.f, 1.f) * 255.f);
        ctx.renderer->DrawRect(m_ScreenRect, { 0, 0, 0, a });
        UINode::Render(ctx);
    }

    // Backdrop taps: down AND up outside the content closes it.
    int  downId      = -1000;
    bool downOutside = false;
    bool Outside(Vec2 p) const { return !content || !Math2D::PointInRect(p, content->ScreenRect()); }

    bool OnPointerDown(const PointerEvent& e, const UIContext&) override {
        if (downId == -1000) { downId = e.id; downOutside = Outside(e.pos); }
        return true;                               // swallow everything (modal)
    }
    void OnPointerUp(const PointerEvent& e, const UIContext&) override {
        if (e.id != downId) return;
        if (downOutside && Outside(e.pos) && options.closeOnBackdrop && !closing) closeRequested = true;
        downId = -1000;
    }
    void OnPointerCancel(const PointerEvent& e, const UIContext&) override {
        if (e.id == downId) downId = -1000;
    }
};

PopupHost* HostOf(const UINode* layer, const UINode* content) {
    for (const auto& c : layer->Children())
        if (auto* h = dynamic_cast<PopupHost*>(c.get()); h && h->content == content) return h;
    return nullptr;
}

} // namespace

UIPopupLayer::UIPopupLayer() {
    name           = "PopupLayer";
    ignoreSafeArea = true;
    ignoreLayout   = true;
    SetStretch();
}

UINode* UIPopupLayer::Show(std::unique_ptr<UINode> content, PopupOptions options) {
    if (!content) return nullptr;
    auto host = std::make_unique<PopupHost>(std::move(content), std::move(options));
    UINode* c = host->content;
    AddChild(std::move(host));
    return c;
}

bool UIPopupLayer::Close(UINode* content) {
    PopupHost* h = HostOf(this, content);
    if (!h || h->closing || h->closeRequested) return false;
    h->closeRequested = true;
    return true;
}

bool UIPopupLayer::CloseTop() {
    for (auto it = m_Children.rbegin(); it != m_Children.rend(); ++it)
        if (auto* h = dynamic_cast<PopupHost*>(it->get()); h && !h->closing && !h->closeRequested) {
            h->closeRequested = true;
            return true;
        }
    return false;
}

void UIPopupLayer::CloseAll() {
    for (auto& c : m_Children)
        if (auto* h = dynamic_cast<PopupHost*>(c.get())) h->closeRequested = true;
}

int UIPopupLayer::Count() const {
    int n = 0;
    for (const auto& c : m_Children)
        if (auto* h = dynamic_cast<const PopupHost*>(c.get()); h && !h->closing && !h->closeRequested) ++n;
    return n;
}

UINode* UIPopupLayer::TopContent() const {
    for (auto it = m_Children.rbegin(); it != m_Children.rend(); ++it)
        if (auto* h = dynamic_cast<const PopupHost*>(it->get()); h && !h->closing && !h->closeRequested)
            return h->content;
    return nullptr;
}

bool UIPopupLayer::HandleBack() {
    for (auto it = m_Children.rbegin(); it != m_Children.rend(); ++it) {
        auto* h = dynamic_cast<PopupHost*>(it->get());
        if (!h || h->closing || h->closeRequested) continue;
        if (h->options.closeOnBack) h->closeRequested = true;
        return true;                               // the top popup always takes Back
    }
    return false;
}

} // namespace Zhenzhu
