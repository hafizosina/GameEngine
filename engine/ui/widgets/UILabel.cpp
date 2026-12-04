#include "ui/widgets/UILabel.hpp"
#include "ui/style/UITheme.hpp"
#include "renderer/Renderer2D.hpp"
#include "utils/Logger.hpp"
#include <algorithm>
#include <sstream>

namespace Zhenzhu {

UILabel::UILabel(const std::string& t) : text(t) {
    name = "Label";
}

void UILabel::SetTextKey(const std::string& key, TrParams params) {
    textKey    = key;
    textParams = std::move(params);
    m_TrVersion = 0;
    RefreshText();
}

void UILabel::RefreshText() {
    if (textKey.empty()) return;
    int v = Localization::Instance() ? Localization::Instance()->Version() : 1;
    if (v == m_TrVersion) return;
    m_TrVersion = v;
    text = Tr(textKey, textParams);
}

void UILabel::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    RefreshText();
    UINode::Update(ctx, dt);
}

float UILabel::FontSize(const UIContext& ctx) const {
    if (fontSize > 0) return (float)fontSize;
    return ctx.theme ? (float)ctx.theme->FontSizeNormal() : 16.f;
}

std::vector<std::string> UILabel::Lines(const UIContext& ctx, float maxWidth, float sz) const {
    std::vector<std::string> out;
    std::stringstream paragraphs(text);
    std::string para;
    while (std::getline(paragraphs, para, '\n')) {
        if (!wrap || !ctx.renderer || !ctx.theme || maxWidth <= 0.f) {
            out.push_back(para);
            continue;
        }
        std::stringstream words(para);
        std::string word, line;
        while (words >> word) {
            std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() &&
                ctx.renderer->MeasureText(ctx.theme->GetFont(), candidate, sz, spacing).x > maxWidth) {
                out.push_back(line);
                line = word;
            } else {
                line = candidate;
            }
        }
        out.push_back(line);
    }
    if (out.empty()) out.push_back("");
    return out;
}

const RichLayout& UILabel::Rich(const UIContext& ctx, float size, float maxWidth) const {
    RichCache& c = m_RichCache;
    if (c.text != text || c.w != maxWidth || c.size != size || c.align != alignX) {
        std::vector<std::string> warnings;
        auto spans = ParseRichText(text, &warnings);
        if (c.text != text)
            for (const auto& w : warnings) LOG_WARN("UILabel '" + name + "': " + w);
        c.layout = LayoutRichText(spans, ctx.theme->GetFont(), *ctx.renderer, size,
                                  (color.a > 0) ? color : ctx.theme->TextPrimary(), spacing,
                                  maxWidth, lineGap, alignX);
        c.text = text; c.w = maxWidth; c.size = size; c.align = alignX;
    }
    return c.layout;
}

Vec2 UILabel::Measure(const UIContext& ctx, float sz, float maxWidth) const {
    if (rich) return Rich(ctx, sz, wrap ? maxWidth : 0.f).size;
    auto  lines = Lines(ctx, maxWidth, sz);
    float w = 0.f;
    for (const auto& l : lines)
        w = std::max(w, ctx.renderer->MeasureText(ctx.theme->GetFont(), l, sz, spacing).x);
    float h = sz * (float)lines.size() + sz * lineGap * (float)(lines.size() - 1);
    return { w, h };
}

float UILabel::FitSize(const UIContext& ctx) const {
    float base = FontSize(ctx);
    if (fit == Fit::None) return base;
    const Rect& r = m_ScreenRect;
    FitCache& c = m_FitCache;
    if (c.text == text && c.w == r.w && c.h == r.h && c.base == base) return c.result;
    float sz = base;
    float lo = (float)std::max(4, std::min(minFontSize, (int)base));
    while (sz > lo) {
        Vec2 m = Measure(ctx, sz, r.w);
        if (m.x <= r.w + 0.5f && m.y <= r.h + 0.5f) break;
        sz = std::max(lo, sz - 1.f);
    }
    c = { text, r.w, r.h, base, sz };
    return sz;
}

Vec2 UILabel::PreferredSize(const UIContext& ctx) const {
    if (!autoSize || fit != Fit::None || !ctx.renderer || !ctx.theme) return UINode::PreferredSize(ctx);
    float maxWidth = wrap ? (m_ScreenRect.w > 0.f ? m_ScreenRect.w : size.x) : 0.f;
    Vec2  m = Measure(ctx, FontSize(ctx), maxWidth);
    if (wrap) m.x = std::max(m.x, maxWidth);
    return { std::max(m.x, minSize.x), std::max(m.y, minSize.y) };
}

void UILabel::Render(const UIContext& ctx) {
    if (!visible) return;
    if (!text.empty() && ctx.renderer && ctx.theme) {
        float sz = FitSize(ctx);
        m_Shown  = sz;
        const Rect& R = m_ScreenRect;
        if (rich) {
            const RichLayout& L = Rich(ctx, sz, wrap ? R.w : 0.f);
            float ox = wrap ? R.x : R.x + (R.w - L.size.x) * alignX;
            float oy = R.y + (R.h - L.size.y) * alignY;
            DrawRichText(L, { ox, oy }, ctx.theme->GetFont(), *ctx.renderer, ctx.resources, spacing);
        } else {
            Color4 c     = (color.a > 0) ? color : ctx.theme->TextPrimary();
            auto   lines = Lines(ctx, R.w, sz);
            float  lineH = sz * (1.f + lineGap);
            float  total = sz * (float)lines.size() + sz * lineGap * (float)(lines.size() - 1);
            float  y     = R.y + (R.h - total) * alignY;
            for (const auto& l : lines) {
                Vec2 m = ctx.renderer->MeasureText(ctx.theme->GetFont(), l, sz, spacing);
                Vec2 p = { R.x + (R.w - m.x) * alignX, y };
                ctx.renderer->DrawText(ctx.theme->GetFont(), l, p, sz, spacing, c);
                y += lineH;
            }
        }
    }
    UINode::Render(ctx);
}

} // namespace Zhenzhu
