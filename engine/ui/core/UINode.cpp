#include "ui/core/UINode.hpp"
#include "core/ServiceLocator.hpp"
#include "input/InputManager.hpp"
#include "renderer/Renderer2D.hpp"
#include <algorithm>

namespace Zhenzhu {

UINode::~UINode() {
    // A node may be destroyed while it holds a finger (scene switch from a click handler).
    if (auto* input = ServiceLocator::Get<InputManager>())
        input->Pointers().ReleaseOwner(this);
}

// ── Tree ─────────────────────────────────────────────────────────────────────

UINode* UINode::AddChild(std::unique_ptr<UINode> child) {
    if (!child) return nullptr;
    child->m_Parent = this;
    m_Children.push_back(std::move(child));
    return m_Children.back().get();
}

std::unique_ptr<UINode> UINode::RemoveChild(UINode* child) {
    auto it = std::find_if(m_Children.begin(), m_Children.end(),
                           [child](const auto& c) { return c.get() == child; });
    if (it == m_Children.end()) return nullptr;
    std::unique_ptr<UINode> owned = std::move(*it);
    m_Children.erase(it);
    owned->m_Parent = nullptr;
    return owned;
}

void UINode::RemoveAllChildren() {
    m_Children.clear();
}

UINode* UINode::FindByName(const std::string& targetName) {
    if (name == targetName) return this;
    for (auto& child : m_Children)
        if (UINode* found = child->FindByName(targetName)) return found;
    return nullptr;
}

// ── Placement ────────────────────────────────────────────────────────────────

void UINode::SetAnchors(Vec2 anchorMin, Vec2 anchorMax, Vec2 pivot) {
    m_CustomAnchors = true;
    m_Anchors       = { anchorMin, anchorMax, pivot };
}

void UINode::SetStretch(Edges inset) {
    SetAnchors({0.f, 0.f}, {1.f, 1.f}, {0.f, 0.f});
    margin = inset;
}

AnchorSpec UINode::Anchors() const {
    return m_CustomAnchors ? m_Anchors : AnchorPreset(anchor);
}

Vec2 UINode::PreferredSize(const UIContext& ctx) const {
    Vec2 s = size;
    if (fitContent) {
        if (useLayout) {
            s = MeasureFlexContent(ctx);
        } else {
            s = {};
            for (const auto& c : m_Children) {
                if (!c->visible) continue;
                Vec2 p = c->PreferredSize(ctx);
                s.x = std::max(s.x, c->position.x + p.x);
                s.y = std::max(s.y, c->position.y + p.y);
            }
        }
    }
    return { std::max(s.x, minSize.x), std::max(s.y, minSize.y) };
}

void UINode::ResolveOwnRect(const Rect& p, const UIContext& ctx) {
    AnchorSpec a    = Anchors();
    Vec2       pref = PreferredSize(ctx);

    // Legacy Fill preset: `position` is the inset on every side.
    Edges inset = (!m_CustomAnchors && anchor == Anchor::Fill)
                      ? Edges(position.x, position.y)
                      : margin;
    Vec2 offset = (!m_CustomAnchors && anchor == Anchor::Fill) ? Vec2{} : position;

    auto axis = [](float pStart, float pLen, float aMin, float aMax, float pivot, float off,
                   float len, float in0, float in1, float minLen, float& outStart, float& outLen) {
        if (aMin == aMax) {
            float anchorPt = pStart + pLen * aMin;
            outLen   = len;
            outStart = anchorPt + off - pivot * len;
        } else {
            float a0 = pStart + pLen * aMin + in0;
            float a1 = pStart + pLen * aMax - in1;
            outStart = a0;
            outLen   = std::max(a1 - a0, minLen);
        }
    };

    Rect r;
    axis(p.x, p.w, a.min.x, a.max.x, a.pivot.x, offset.x, pref.x, inset.left, inset.right,
         minSize.x, r.x, r.w);
    axis(p.y, p.h, a.min.y, a.max.y, a.pivot.y, offset.y, pref.y, inset.top, inset.bottom,
         minSize.y, r.y, r.h);
    m_ScreenRect = r;
}

void UINode::Layout(const Rect& parentRect, const UIContext& ctx) {
    ResolveOwnRect(parentRect, ctx);
    LayoutChildren(ctx);
}

void UINode::SetRect(const Rect& rect, const UIContext& ctx) {
    m_ScreenRect = rect;
    LayoutChildren(ctx);
}

void UINode::LayoutChildren(const UIContext& ctx) {
    if (useLayout) {
        const Edges& pad = layout.padding;
        Rect content = { m_ScreenRect.x + pad.left, m_ScreenRect.y + pad.top,
                         std::max(0.f, m_ScreenRect.w - pad.Horizontal()),
                         std::max(0.f, m_ScreenRect.h - pad.Vertical()) };
        LayoutFlex(content, ctx);
        for (auto& child : m_Children)
            if (child->visible && child->ignoreLayout) child->Layout(m_ScreenRect, ctx);
    } else {
        for (auto& child : m_Children)
            if (child->visible) child->Layout(m_ScreenRect, ctx);
    }
}

// ── Flex ─────────────────────────────────────────────────────────────────────

void UINode::LayoutFlex(const Rect& c, const UIContext& ctx) {
    const bool row = (layout.direction == FlexDirection::Row);

    struct Item { UINode* node; float main; float cross; };
    std::vector<Item> items;
    items.reserve(m_Children.size());
    for (auto& child : m_Children) {
        if (!child->visible || child->ignoreLayout) continue;
        Vec2 p = child->PreferredSize(ctx);
        items.push_back({ child.get(), row ? p.x : p.y, row ? p.y : p.x });
    }
    if (items.empty()) return;

    const float mainLen  = row ? c.w : c.h;
    const float crossLen = row ? c.h : c.w;

    // Break into lines.
    std::vector<std::pair<size_t, size_t>> lines;   // [begin, end)
    if (layout.wrap) {
        size_t begin = 0;
        float  used  = 0.f;
        for (size_t i = 0; i < items.size(); ++i) {
            float need = (i == begin ? 0.f : layout.spacing) + items[i].main;
            if (i > begin && used + need > mainLen) {
                lines.push_back({ begin, i });
                begin = i;
                used  = items[i].main;
            } else {
                used += need;
            }
        }
        lines.push_back({ begin, items.size() });
    } else {
        lines.push_back({ 0, items.size() });
    }

    float crossCursor = 0.f;
    for (auto [begin, end] : lines) {
        const size_t n = end - begin;

        float sum = 0.f, growSum = 0.f, lineCross = 0.f;
        for (size_t i = begin; i < end; ++i) {
            sum      += items[i].main;
            growSum  += std::max(0.f, items[i].node->grow);
            lineCross = std::max(lineCross, items[i].cross);
        }
        sum += layout.spacing * (float)(n - 1);
        if (!layout.wrap) lineCross = crossLen;

        float freeSpace = mainLen - sum;
        if (growSum > 0.f && freeSpace > 0.f) {
            for (size_t i = begin; i < end; ++i)
                items[i].main += freeSpace * std::max(0.f, items[i].node->grow) / growSum;
            freeSpace = 0.f;
        }

        float lead = 0.f, gap = layout.spacing;
        float spare = std::max(0.f, freeSpace);
        switch (layout.justify) {
            case Justify::Start:        break;
            case Justify::Center:       lead = freeSpace * 0.5f; break;
            case Justify::End:          lead = freeSpace; break;
            case Justify::SpaceBetween: if (n > 1) gap += spare / (float)(n - 1); break;
            case Justify::SpaceAround:  gap += spare / (float)n; lead = spare / (float)n * 0.5f; break;
            case Justify::SpaceEvenly:  gap += spare / (float)(n + 1); lead = spare / (float)(n + 1); break;
        }

        float cursor = lead;
        for (size_t i = begin; i < end; ++i) {
            Item& it = items[i];
            Align al = (it.node->alignSelf != Align::Auto) ? it.node->alignSelf : layout.align;
            float cs = (al == Align::Stretch) ? lineCross : it.cross;
            // Never wider than the container across (a 560-wide label in a 480-wide column gets
            // 480 and wraps / shrinks there instead of running off screen). Unsized (0) or
            // wrapping containers keep the child's own size.
            if (!layout.wrap && crossLen > 0.f) cs = std::min(cs, crossLen);
            float co = 0.f;
            if (al == Align::Center) co = (lineCross - cs) * 0.5f;
            else if (al == Align::End) co = lineCross - cs;

            Rect r = row ? Rect{ c.x + cursor, c.y + crossCursor + co, it.main, cs }
                         : Rect{ c.x + crossCursor + co, c.y + cursor, cs, it.main };
            it.node->SetRect(r, ctx);
            cursor += it.main + gap;
        }
        crossCursor += lineCross + layout.spacing;
    }
}

Vec2 UINode::MeasureFlexContent(const UIContext& ctx) const {
    const bool row = (layout.direction == FlexDirection::Row);
    float main = 0.f, cross = 0.f;
    int   n    = 0;
    for (const auto& child : m_Children) {
        if (!child->visible || child->ignoreLayout) continue;
        Vec2 p = child->PreferredSize(ctx);
        main  += row ? p.x : p.y;
        cross  = std::max(cross, row ? p.y : p.x);
        ++n;
    }
    if (n > 1) main += layout.spacing * (float)(n - 1);
    Vec2 s = row ? Vec2{ main, cross } : Vec2{ cross, main };
    s.x += layout.padding.Horizontal();
    s.y += layout.padding.Vertical();
    return s;
}

// ── Update / Render ──────────────────────────────────────────────────────────

void UINode::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    for (auto& child : m_Children)
        if (child->visible) child->Update(ctx, dt);
}

void UINode::Render(const UIContext& ctx) {
    if (!visible) return;
    RenderChildren(ctx);
}

void UINode::Draw(const UIContext& ctx) {
    if (!visible || opacity <= 0.002f) return;
    Renderer2D* r = ctx.renderer;
    bool alpha = r && opacity < 1.f;
    bool xform = r && (renderScale != 1.f || renderOffset.x != 0.f || renderOffset.y != 0.f);
    if (alpha) r->PushAlpha(opacity);
    if (xform) r->PushTransform(renderOffset, renderScale,
                                { m_ScreenRect.x + m_ScreenRect.w * 0.5f, m_ScreenRect.y + m_ScreenRect.h * 0.5f });
    Render(ctx);
    if (xform) r->PopTransform();
    if (alpha) r->PopAlpha();
}

float UINode::EffectiveOpacity() const {
    float a = 1.f;
    for (const UINode* n = this; n; n = n->m_Parent) a *= n->opacity;
    return a;
}

void UINode::RenderChildren(const UIContext& ctx) {
    if (m_Children.empty()) return;
    if (clipChildren && ctx.renderer) ctx.renderer->PushClip(m_ScreenRect);
    for (auto& child : m_Children)
        if (child->visible) child->Draw(ctx);
    if (clipChildren && ctx.renderer) ctx.renderer->PopClip();
}

bool UINode::HitTest(Vec2 p, const UIContext&) const {
    return Math2D::PointInRect(p, m_ScreenRect);
}

} // namespace Zhenzhu
