#include "text/RichText.hpp"
#include "renderer/Renderer2D.hpp"
#include "resources/ResourceManager.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace Zhenzhu {

bool ParseColorName(const std::string& s, Color4& out) {
    struct Named { const char* n; Color4 c; };
    static const Named kNames[] = {
        { "white", { 255, 255, 255, 255 } }, { "black", { 0, 0, 0, 255 } },
        { "red", { 235, 80, 80, 255 } },     { "green", { 110, 220, 120, 255 } },
        { "blue", { 100, 160, 255, 255 } },  { "yellow", { 250, 225, 90, 255 } },
        { "gold", { 245, 195, 70, 255 } },   { "orange", { 245, 150, 60, 255 } },
        { "gray", { 150, 155, 165, 255 } },  { "grey", { 150, 155, 165, 255 } },
        { "purple", { 180, 120, 240, 255 } },
    };
    for (const auto& n : kNames) if (s == n.n) { out = n.c; return true; }
    if (s.size() < 2 || s[0] != '#') return false;
    std::string h = s.substr(1);
    for (char c : h) if (!std::isxdigit((unsigned char)c)) return false;
    if (h.size() == 3) h = { h[0], h[0], h[1], h[1], h[2], h[2] };
    if (h.size() != 6 && h.size() != 8) return false;
    unsigned long v = std::strtoul(h.c_str(), nullptr, 16);
    if (h.size() == 6) out = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255 };
    else out = { (unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v };
    return true;
}

std::vector<RichSpan> ParseRichText(const std::string& src, std::vector<std::string>* warnings) {
    std::vector<RichSpan> out;
    std::vector<Color4> colors;
    std::vector<float>  sizes;
    std::string cur;

    auto flush = [&] {
        if (cur.empty()) return;
        RichSpan s;
        s.text = cur;
        if (!colors.empty()) { s.color = colors.back(); s.hasColor = true; }
        if (!sizes.empty()) s.size = sizes.back();
        out.push_back(std::move(s));
        cur.clear();
    };
    auto warn = [&](const std::string& w) { if (warnings) warnings->push_back(w); };

    for (size_t i = 0; i < src.size(); ++i) {
        char c = src[i];
        if (c == '\n') {
            flush();
            RichSpan nl; nl.newline = true;
            out.push_back(nl);
            continue;
        }
        if (c != '[') { cur += c; continue; }
        if (i + 1 < src.size() && src[i + 1] == '[') { cur += '['; ++i; continue; }
        size_t close = src.find(']', i);
        if (close == std::string::npos) { warn("unclosed tag"); cur += c; continue; }
        std::string tag = src.substr(i + 1, close - i - 1);
        std::string key = tag, val;
        if (auto eq = tag.find('='); eq != std::string::npos) { key = tag.substr(0, eq); val = tag.substr(eq + 1); }

        bool ok = true;
        if (key == "color") {
            Color4 col;
            if ((ok = ParseColorName(val, col))) { flush(); colors.push_back(col); }
        } else if (key == "/color") {
            if ((ok = !colors.empty())) { flush(); colors.pop_back(); }
        } else if (key == "size") {
            float s = std::strtof(val.c_str(), nullptr);
            if ((ok = s > 0.f)) { flush(); sizes.push_back(s); }
        } else if (key == "/size") {
            if ((ok = !sizes.empty())) { flush(); sizes.pop_back(); }
        } else if (key == "img") {
            if ((ok = !val.empty())) {
                flush();
                RichSpan s; s.image = val;
                if (!sizes.empty()) s.size = sizes.back();
                out.push_back(s);
            }
        } else {
            ok = false;
        }
        if (!ok) { warn("unknown or broken tag [" + tag + "]"); cur += src.substr(i, close - i + 1); }
        i = close;
    }
    flush();
    return out;
}

RichLayout LayoutRichText(const std::vector<RichSpan>& spans, Font font, const Renderer2D& r,
                          float baseSize, Color4 baseColor, float spacing, float maxWidth,
                          float lineGap, float alignX) {
    struct Token { RichPiece p; bool space; bool breakBefore; bool newline; };
    std::vector<Token> tokens;
    bool afterSpace = true;
    for (const auto& s : spans) {
        if (s.newline) { tokens.push_back({ {}, false, true, true }); afterSpace = true; continue; }
        float  sz  = s.size > 0.f ? s.size : baseSize;
        Color4 col = s.hasColor ? s.color : baseColor;
        if (!s.image.empty()) {
            tokens.push_back({ { "", s.image, col, sz, { 0.f, 0.f, sz * 1.1f, sz } }, false, afterSpace, false });
            afterSpace = false;
            continue;
        }
        size_t i = 0;
        while (i < s.text.size()) {
            bool   sp = s.text[i] == ' ';
            size_t j  = i;
            while (j < s.text.size() && (s.text[j] == ' ') == sp) ++j;
            std::string t = s.text.substr(i, j - i);
            float w = r.MeasureText(font, t, sz, spacing).x;
            if (sp) w = r.MeasureText(font, "x" + t + "x", sz, spacing).x - r.MeasureText(font, "xx", sz, spacing).x;
            tokens.push_back({ { t, "", col, sz, { 0.f, 0.f, w, sz } }, sp, afterSpace, false });
            afterSpace = sp;
            i = j;
        }
    }

    RichLayout out;
    struct Line { size_t begin, end; float w, h; };
    std::vector<Line> lines;
    Line cur{ 0, 0, 0.f, 0.f };
    auto endLine = [&](size_t at) {
        // trailing spaces don't count
        size_t e = at;
        while (e > cur.begin && tokens[e - 1].space) { cur.w -= tokens[e - 1].p.box.w; --e; }
        cur.end = e;
        if (cur.h <= 0.f) cur.h = baseSize;
        lines.push_back(cur);
    };
    for (size_t k = 0; k < tokens.size(); ++k) {
        Token& t = tokens[k];
        if (t.newline) { endLine(k); cur = { k + 1, k + 1, 0.f, 0.f }; continue; }
        bool lineHasContent = cur.w > 0.f;
        if (t.space && !lineHasContent) { cur.begin = k + 1; continue; }     // no leading spaces
        if (maxWidth > 0.f && !t.space && t.breakBefore && lineHasContent && cur.w + t.p.box.w > maxWidth + 0.5f) {
            endLine(k);
            cur = { k, k, 0.f, 0.f };
        }
        t.p.box.x = cur.w;
        cur.w += t.p.box.w;
        cur.h  = std::max(cur.h, t.p.size);
    }
    endLine(tokens.size());

    float widest = 0.f;
    for (const auto& l : lines) widest = std::max(widest, l.w);
    float boxW = maxWidth > 0.f ? maxWidth : widest;
    float y = 0.f;
    for (size_t li = 0; li < lines.size(); ++li) {
        const Line& l = lines[li];
        float x0 = (boxW - l.w) * alignX;
        for (size_t k = l.begin; k < l.end; ++k) {
            if (tokens[k].newline) continue;
            RichPiece p = tokens[k].p;
            if (tokens[k].space) continue;
            p.box.x += x0;
            p.box.y  = y + (l.h - p.size) * 0.85f;   // roughly a shared baseline
            out.pieces.push_back(std::move(p));
        }
        y += l.h;
        if (li + 1 < lines.size()) y += l.h * lineGap;
    }
    out.size = { widest, y };
    return out;
}

void DrawRichText(const RichLayout& layout, Vec2 o, Font font, Renderer2D& r,
                  ResourceManager* resources, float spacing) {
    for (const auto& p : layout.pieces) {
        Rect b = { o.x + p.box.x, o.y + p.box.y, p.box.w, p.box.h };
        if (!p.image.empty()) {
            if (!resources) continue;
            TextureHandle tex = resources->LoadTexture(p.image);
            TextureInfo   ti  = resources->GetTextureInfo(tex);
            if (ti.width <= 0 || ti.height <= 0) continue;
            float s  = std::min(b.w / (float)ti.width, b.h / (float)ti.height);
            float dw = (float)ti.width * s, dh = (float)ti.height * s;
            r.DrawTextureRegion(tex, { 0.f, 0.f, (float)ti.width, (float)ti.height },
                                { b.x + (b.w - dw) * 0.5f, b.y + (b.h - dh) * 0.5f, dw, dh },
                                { 255, 255, 255, p.color.a });
        } else {
            r.DrawText(font, p.text, { b.x, b.y }, p.size, spacing, p.color);
        }
    }
}

} // namespace Zhenzhu
