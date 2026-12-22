#include "renderer/Renderer2D.hpp"
#include "resources/ResourceManager.hpp"
#include "utils/Logger.hpp"
#include <raylib.h>
#include <rlgl.h>
#include <cmath>
#include <algorithm>
#include <utility>

namespace Zhenzhu {

namespace {
    // Game-space drawing snaps to whole pixels (pixel art, no seams). UI drawing does not:
    // it runs under a scale transform, where one UI unit can be several device pixels and
    // snapping would make animations and the joystick knob move in visible steps.
    bool  s_Snap  = true;
    float s_Alpha = 1.f;   // product of PushAlpha values

    inline float       Snap(float f)  { return s_Snap ? std::round(f) : f; }
    inline ::Vector2   ToRL(Vec2  v)  { return { Snap(v.x), Snap(v.y) }; }
    inline ::Rectangle ToRL(Rect  r)  { return { Snap(r.x), Snap(r.y), Snap(r.w), Snap(r.h) }; }
    inline ::Color     ToRL(Color4 c) {
        unsigned char a = (s_Alpha >= 1.f) ? c.a : (unsigned char)std::lround((float)c.a * s_Alpha);
        return { c.r, c.g, c.b, a };
    }
}

void Renderer2D::Init(int gameW, int gameH) {
    m_GameW     = gameW;
    m_GameH     = gameH;
    m_RenderTex = LoadRenderTexture(gameW, gameH);
    LOG_INFO("Renderer2D initialized (" + std::to_string(gameW) + "x" + std::to_string(gameH) + ")");
}

void Renderer2D::Shutdown() {
    if (m_Silhouette.id > 0 && m_Silhouette.id != rlGetShaderIdDefault()) UnloadShader(m_Silhouette);
    m_Silhouette = {};
    UnloadRenderTexture(m_RenderTex);
    LOG_INFO("Renderer2D shutdown");
}

void Renderer2D::Begin() {
    m_Stats = {};
    BeginTextureMode(m_RenderTex);
    ClearBackground(ToRL(m_ClearColor));
}

void Renderer2D::End() {
    EndTextureMode();

    // Scale to fill screen while preserving aspect ratio (letterbox with black bars).
    int   screenW = GetScreenWidth();
    int   screenH = GetScreenHeight();
    float scaleX  = (float)screenW / (float)m_GameW;
    float scaleY  = (float)screenH / (float)m_GameH;
    m_Scale       = (scaleX < scaleY) ? scaleX : scaleY;

    float renderedW = m_GameW * m_Scale;
    float renderedH = m_GameH * m_Scale;
    m_OffsetX = (screenW - renderedW) * 0.5f;
    m_OffsetY = (screenH - renderedH) * 0.5f;

    static bool firstFrame = true;
    if (firstFrame) {
        LOG_DEBUG("Renderer2D: screen=" + std::to_string(screenW) + "x" + std::to_string(screenH)
                + " scale=" + std::to_string(m_Scale)
                + " offset=(" + std::to_string(m_OffsetX) + "," + std::to_string(m_OffsetY) + ")");
        firstFrame = false;
    }

    ::Rectangle src  = { 0, 0, (float)m_GameW, -(float)m_GameH }; // flip Y (OpenGL convention)
    ::Rectangle dest = { m_OffsetX, m_OffsetY, renderedW, renderedH };

    BeginDrawing();
    ClearBackground({0, 0, 0, 255});
    DrawTexturePro(m_RenderTex.texture, src, dest, {0, 0}, 0.f, WHITE);
    // Frame stays open: UI and screen-space overlays draw next, then Present().
}

void Renderer2D::Present() {
    EndDrawing();
}

// ── UI pass ──────────────────────────────────────────────────────────────────

void Renderer2D::BeginUI(float uiScale) {
    m_UIScale = uiScale > 0.f ? uiScale : 1.f;
    m_InUI    = true;
    s_Snap    = false;
    ::Camera2D cam = {};
    cam.zoom = m_UIScale;
    BeginMode2D(cam);
}

void Renderer2D::EndUI() {
    while (!m_ClipStack.empty()) PopClip();
    while (!m_XformStack.empty()) PopTransform();
    m_AlphaStack.clear();
    s_Alpha = 1.f;
    EndMode2D();
    m_InUI = false;
    s_Snap = true;
}

void Renderer2D::PushClip(Rect uiRect) {
    // UI units → device pixels, intersected with the current clip.
    float s  = m_InUI ? m_UIScale : 1.f;
    if (!m_XformStack.empty()) {
        const Affine& a = m_XformStack.back();
        uiRect = { uiRect.x * a.k + a.t.x, uiRect.y * a.k + a.t.y, uiRect.w * a.k, uiRect.h * a.k };
    }
    Rect  px = { uiRect.x * s, uiRect.y * s, uiRect.w * s, uiRect.h * s };
    if (!m_ClipStack.empty()) {
        const Rect& top = m_ClipStack.back();
        float x0 = std::max(px.x, top.x), y0 = std::max(px.y, top.y);
        float x1 = std::min(px.x + px.w, top.x + top.w), y1 = std::min(px.y + px.h, top.y + top.h);
        px = { x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0) };
    }
    m_ClipStack.push_back(px);
    BeginScissorMode((int)std::floor(px.x), (int)std::floor(px.y),
                     (int)std::ceil(px.w), (int)std::ceil(px.h));
}

void Renderer2D::PopClip() {
    if (m_ClipStack.empty()) return;
    m_ClipStack.pop_back();
    if (m_ClipStack.empty()) {
        EndScissorMode();
    } else {
        const Rect& px = m_ClipStack.back();
        BeginScissorMode((int)std::floor(px.x), (int)std::floor(px.y),
                         (int)std::ceil(px.w), (int)std::ceil(px.h));
    }
}

void Renderer2D::PushAlpha(float alpha) {
    m_AlphaStack.push_back(s_Alpha);
    s_Alpha *= std::clamp(alpha, 0.f, 1.f);
}

void Renderer2D::PopAlpha() {
    if (m_AlphaStack.empty()) return;
    s_Alpha = m_AlphaStack.back();
    m_AlphaStack.pop_back();
}

float Renderer2D::CurrentAlpha() const { return s_Alpha; }

void Renderer2D::PushTransform(Vec2 offset, float scale, Vec2 pivot) {
    // Local map: p → scale * p + b, with b = pivot * (1 - scale) + offset.
    Vec2   b   = { pivot.x * (1.f - scale) + offset.x, pivot.y * (1.f - scale) + offset.y };
    Affine cur = m_XformStack.empty() ? Affine{} : m_XformStack.back();
    m_XformStack.push_back({ cur.k * scale, { cur.k * b.x + cur.t.x, cur.k * b.y + cur.t.y } });
    rlPushMatrix();
    rlTranslatef(b.x, b.y, 0.f);
    rlScalef(scale, scale, 1.f);
}

void Renderer2D::PopTransform() {
    if (m_XformStack.empty()) return;
    m_XformStack.pop_back();
    rlPopMatrix();
}

Vec2 Renderer2D::TransformPoint(Vec2 p) const {
    if (m_XformStack.empty()) return p;
    const Affine& a = m_XformStack.back();
    return { p.x * a.k + a.t.x, p.y * a.k + a.t.y };
}

void Renderer2D::BeginCamera(const ::Camera2D& cam) {
    BeginMode2D(cam);
}

void Renderer2D::EndCamera() {
    EndMode2D();
}

void Renderer2D::SetClearColor(Color4 color) {
    m_ClearColor = color;
}

// ── TextureHandle overloads ───────────────────────────────────────────────────────────────────
// Resolved per draw (an index + generation compare into the slot vector, no allocation), so a
// handle unloaded mid-frame draws the fallback rather than a freed GL id.

bool Renderer2D::Resolve(TextureHandle h, Texture2D& out) {
    if (!m_Resources) return false;
    out = m_Resources->ResolveTexture(h);
    return out.id != 0;
}

Vec2 Renderer2D::GetTextureSize(TextureHandle h) {
    Texture2D t;
    if (!Resolve(h, t)) return { 0.f, 0.f };
    return { (float)t.width, (float)t.height };
}

void Renderer2D::DrawSprite(TextureHandle h, Vec2 pos, Color4 tint) {
    Texture2D t;
    if (Resolve(h, t)) DrawSprite(t, pos, tint);
}

void Renderer2D::DrawTexture(TextureHandle h, Rect dest, Color4 tint) {
    Texture2D t;
    if (Resolve(h, t)) DrawTexture(t, dest, tint);
}

void Renderer2D::DrawNineSlice(TextureHandle h, float left, float top, float right, float bottom,
                               Rect dest, float scale, Color4 tint, bool fillCenter, bool tiled) {
    Texture2D t;
    if (Resolve(h, t)) DrawNineSlice(t, left, top, right, bottom, dest, scale, tint, fillCenter, tiled);
}

void Renderer2D::DrawTextureRegion(TextureHandle h, Rect src, Rect dest, Color4 tint) {
    Texture2D t;
    if (Resolve(h, t)) DrawTextureRegion(t, src, dest, tint);
}

void Renderer2D::DrawTextureTiled(TextureHandle h, Rect src, Rect dest, float tileW, float tileH,
                                  Color4 tint) {
    Texture2D t;
    if (Resolve(h, t)) DrawTextureTiled(t, src, dest, tileW, tileH, tint);
}

void Renderer2D::DrawSpriteEx(TextureHandle h, Rect src, Vec2 pos, Vec2 origin,
                              float rotation, float scale, Color4 tint) {
    Texture2D t;
    if (Resolve(h, t)) DrawSpriteEx(t, src, pos, origin, rotation, scale, tint);
}

namespace {
// Silhouette: the vertex colour's rgb, alpha = texel alpha × vertex alpha (raylib's default vertex
// shader feeds fragTexCoord / fragColor). Desktop runs GL 3.3, Android GLES 2.
#if defined(PLATFORM_ANDROID)
const char* kSilhouetteFs = R"(#version 100
precision mediump float;
varying vec2 fragTexCoord;
varying vec4 fragColor;
uniform sampler2D texture0;
void main() { gl_FragColor = vec4(fragColor.rgb, fragColor.a * texture2D(texture0, fragTexCoord).a); }
)";
#else
const char* kSilhouetteFs = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main() { finalColor = vec4(fragColor.rgb, fragColor.a * texture(texture0, fragTexCoord).a); }
)";
#endif
}

void Renderer2D::DrawSpriteSilhouette(TextureHandle h, Rect src, Vec2 pos, Vec2 origin,
                                      float rotation, float scale, Color4 colour) {
    Texture2D t;
    if (!Resolve(h, t)) return;
    if (!m_SilhouetteTried) {
        m_SilhouetteTried = true;
        m_Silhouette = LoadShaderFromMemory(nullptr, kSilhouetteFs);
        if (!IsShaderReady(m_Silhouette) || m_Silhouette.id == rlGetShaderIdDefault()) {
            LOG_WARN("Renderer2D: silhouette shader failed to compile; hit flashes draw as a tint");
            m_Silhouette = {};
        }
    }
    if (m_Silhouette.id == 0) {   // fallback: tinted copy (darkens instead of whitening, but visible)
        DrawSpriteEx(t, src, pos, origin, rotation, scale, colour);
        return;
    }
    BeginShaderMode(m_Silhouette);
    DrawSpriteEx(t, src, pos, origin, rotation, scale, colour);
    EndShaderMode();
}

// ── Texture2D versions ────────────────────────────────────────────────────────────────────────

void Renderer2D::DrawSprite(Texture2D tex, Vec2 pos, Color4 tint) {
    ::DrawTexture(tex, (int)pos.x, (int)pos.y, ToRL(tint));
}

void Renderer2D::DrawTexture(Texture2D tex, Rect dest, Color4 tint) {
    Rect src = { 0, 0, (float)tex.width, (float)tex.height };
    ::DrawTexturePro(tex, ToRL(src), ToRL(dest), { 0, 0 }, 0.0f, ToRL(tint));
}

void Renderer2D::DrawTextureNPatch(Texture2D tex, NPatchInfo patch, Rect dest,
                                   Vec2 origin, float rotation, Color4 tint) {
    ::DrawTextureNPatch(tex, patch, ToRL(dest), ToRL(origin), rotation, ToRL(tint));
}

void Renderer2D::DrawNineSlice(Texture2D tex, float left, float top, float right, float bottom,
                               Rect dest, float scale, Color4 tint, bool fillCenter, bool tiled) {
    if (tex.id == 0 || dest.w <= 0.f || dest.h <= 0.f) return;
    const float tw = (float)tex.width, th = (float)tex.height;

    // Slice lines can't cross inside the texture.
    left   = std::clamp(left,   0.f, tw);  right  = std::clamp(right,  0.f, tw - left);
    top    = std::clamp(top,    0.f, th);  bottom = std::clamp(bottom, 0.f, th - top);

    // Drawn border sizes; shrink both sides of an axis together when the box is too small.
    float dl = left * scale, dr = right * scale, dt = top * scale, db = bottom * scale;
    if (dl + dr > dest.w && dl + dr > 0.f) { float k = dest.w / (dl + dr); dl *= k; dr *= k; }
    if (dt + db > dest.h && dt + db > 0.f) { float k = dest.h / (dt + db); dt *= k; db *= k; }

    const float sx[4] = { 0.f, left, tw - right, tw };
    const float sy[4] = { 0.f, top,  th - bottom, th };
    const float dx[4] = { dest.x, dest.x + dl, dest.x + dest.w - dr, dest.x + dest.w };
    const float dy[4] = { dest.y, dest.y + dt, dest.y + dest.h - db, dest.y + dest.h };

    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (row == 1 && col == 1 && !fillCenter) continue;
            Rectangle src = { sx[col], sy[row], sx[col + 1] - sx[col], sy[row + 1] - sy[row] };
            Rectangle dst = { dx[col], dy[row], dx[col + 1] - dx[col], dy[row + 1] - dy[row] };
            if (src.width <= 0.f || src.height <= 0.f || dst.width <= 0.f || dst.height <= 0.f) continue;
            bool corner = (row != 1 && col != 1);
            if (tiled && !corner) {
                // Repeat along the stretch direction(s) at the slice's own drawn size.
                float tw = (col == 1) ? src.width  * scale : dst.width;
                float th = (row == 1) ? src.height * scale : dst.height;
                DrawTextureTiled(tex, { src.x, src.y, src.width, src.height },
                                 { dst.x, dst.y, dst.width, dst.height }, tw, th, tint);
            } else {
                ::DrawTexturePro(tex, src, dst, { 0.f, 0.f }, 0.f, ToRL(tint));
            }
        }
    }
}

void Renderer2D::DrawTextureRegion(Texture2D tex, Rect src, Rect dest, Color4 tint) {
    if (tex.id == 0) return;
    ::DrawTexturePro(tex, { src.x, src.y, src.w, src.h }, { dest.x, dest.y, dest.w, dest.h },
                     { 0.f, 0.f }, 0.f, ToRL(tint));
}

void Renderer2D::DrawTextureTiled(Texture2D tex, Rect src, Rect dest, float tileW, float tileH,
                                  Color4 tint) {
    if (tex.id == 0 || tileW <= 0.f || tileH <= 0.f || dest.w <= 0.f || dest.h <= 0.f) return;
    // Too many tiles (tiny scale, huge box): grow the tiles instead of issuing thousands of draws.
    float cols = std::ceil(dest.w / tileW), rows = std::ceil(dest.h / tileH);
    if (cols * rows > (float)kMaxTiles) {
        float k = std::sqrt(cols * rows / (float)kMaxTiles);
        tileW *= k; tileH *= k;
    }
    for (float y = 0.f; y < dest.h; y += tileH) {
        float h  = std::min(tileH, dest.h - y);
        float sh = src.h * (h / tileH);
        for (float x = 0.f; x < dest.w; x += tileW) {
            float w  = std::min(tileW, dest.w - x);
            float sw = src.w * (w / tileW);
            ::DrawTexturePro(tex, { src.x, src.y, sw, sh }, { dest.x + x, dest.y + y, w, h },
                             { 0.f, 0.f }, 0.f, ToRL(tint));
        }
    }
}

void Renderer2D::DrawSpriteEx(Texture2D tex, Rect src, Vec2 pos,
                               Vec2 origin, float rotation, float scale,
                               Color4 tint) {
    // Negative src.w/h = flipped (raylib); the drawn size is always positive.
    Rect dst{ pos.x, pos.y,
              std::fabs(src.w) * scale,
              std::fabs(src.h) * scale };
    DrawTexturePro(tex, ToRL(src), ToRL(dst), ToRL(origin), rotation, ToRL(tint));
}

void Renderer2D::DrawTexturedMesh(TextureHandle h, const MeshVertex* verts, int vertexCount,
                                  const uint16_t* indices, int indexCount, Color4 tint) {
    Texture2D t;
    if (Resolve(h, t)) DrawTexturedMesh(t, verts, vertexCount, indices, indexCount, tint);
}

void Renderer2D::DrawTexturedMesh(Texture2D tex, const MeshVertex* verts, int vertexCount,
                                  const uint16_t* indices, int indexCount, Color4 tint) {
    if (!verts || !indices || indexCount < 3 || tex.width <= 0 || tex.height <= 0) return;
    const float iw = 1.f / (float)tex.width, ih = 1.f / (float)tex.height;
    const ::Color c = ToRL(tint);

    // rlgl culls back faces. Front-facing on screen (y down) = negative signed area, so each
    // triangle is emitted in that winding: flipped (scale.x < 0) or mirrored parts still draw.
    rlCheckRenderBatchLimit(indexCount);
    // rlgl 5.0: rlBegin with a new mode resets the draw's texture to the default one, and
    // rlSetTexture opening a new draw does not set its mode. Texture → mode → texture leaves the
    // current draw as {RL_TRIANGLES, tex} in every case (and is a no-op when it already is).
    rlSetTexture(tex.id);
    rlBegin(RL_TRIANGLES);
    rlSetTexture(tex.id);
    rlColor4ub(c.r, c.g, c.b, c.a);
    for (int i = 0; i + 2 < indexCount; i += 3) {
        const int i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
        if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount) continue;
        const MeshVertex& a = verts[i0];
        const MeshVertex* b = &verts[i1];
        const MeshVertex* d = &verts[i2];
        const float cross = (b->pos.x - a.pos.x) * (d->pos.y - a.pos.y)
                          - (b->pos.y - a.pos.y) * (d->pos.x - a.pos.x);
        if (cross > 0.f) std::swap(b, d);
        for (const MeshVertex* v : { &a, b, d }) {
            rlTexCoord2f(v->uv.x * iw, v->uv.y * ih);
            rlVertex2f(v->pos.x, v->pos.y);
        }
    }
    rlEnd();
    // Leave the batch in RL_QUADS, the mode raylib's own draws assume. Otherwise the current draw
    // stays {RL_TRIANGLES, tex}: a following DrawTexturePro with the SAME texture skips its
    // rlSetTexture (already current), then its rlBegin(RL_QUADS) changes the mode and resets the
    // texture to the default white one — the sprite draws as a white box.
    rlBegin(RL_QUADS);
    rlEnd();
    rlSetTexture(0);
}

void Renderer2D::DrawText(Font font, const std::string& text,
                           Vec2 pos, float size, float spacing, Color4 color) {
    DrawTextEx(font, text.c_str(), ToRL(pos), size, spacing, ToRL(color));
}

void Renderer2D::DrawRect(Rect rect, Color4 color) {
    DrawRectangleRec(ToRL(rect), ToRL(color));
}

void Renderer2D::DrawRectLines(Rect rect, float thick, Color4 color) {
    DrawRectangleLinesEx(ToRL(rect), thick, ToRL(color));
}

void Renderer2D::DrawCircle(Vec2 center, float radius, Color4 color) {
    DrawCircleV(ToRL(center), radius, ToRL(color));
}

void Renderer2D::DrawLine(Vec2 start, Vec2 end, float thick, Color4 color) {
    DrawLineEx(ToRL(start), ToRL(end), thick, ToRL(color));
}

void Renderer2D::DrawCircleLines(Vec2 center, float radius, float thick, Color4 color) {
    ::DrawRing(ToRL(center), radius - thick * 0.5f, radius + thick * 0.5f,
               0.f, 360.f, 36, ToRL(color));
}

void Renderer2D::DrawRectRounded(Rect rect, float radius, Color4 color) {
    float m = std::min(rect.w, rect.h);
    if (radius <= 0.f || m <= 0.f) { DrawRect(rect, color); return; }
    float roundness = std::min(1.f, 2.f * radius / m);
    DrawRectangleRounded(ToRL(rect), roundness, 8, ToRL(color));
}

void Renderer2D::DrawRectRoundedLines(Rect rect, float radius, float thick, Color4 color) {
    float m = std::min(rect.w, rect.h);
    if (radius <= 0.f || m <= 0.f) { DrawRectLines(rect, thick, color); return; }
    float roundness = std::min(1.f, 2.f * radius / m);
    DrawRectangleRoundedLines(ToRL(rect), roundness, 8, thick, ToRL(color));
}

void Renderer2D::DrawRing(Vec2 center, float innerRadius, float outerRadius,
                          float startDeg, float endDeg, Color4 color) {
    int segments = std::max(6, (int)(std::abs(endDeg - startDeg) / 6.f));
    ::DrawRing(ToRL(center), innerRadius, outerRadius, startDeg, endDeg, segments, ToRL(color));
}

void Renderer2D::DrawCircleSector(Vec2 center, float radius, float startDeg, float endDeg,
                                  Color4 color) {
    int segments = std::max(6, (int)(std::abs(endDeg - startDeg) / 6.f));
    ::DrawCircleSector(ToRL(center), radius, startDeg, endDeg, segments, ToRL(color));
}

void Renderer2D::DrawTriangle(Vec2 a, Vec2 b, Vec2 c, Color4 color) {
    ::DrawTriangle(ToRL(a), ToRL(b), ToRL(c), ToRL(color));
}

Vec2 Renderer2D::MeasureText(Font font, const std::string& text, float size, float spacing) const {
    ::Vector2 v = MeasureTextEx(font, text.c_str(), size, spacing);
    return { v.x, v.y };
}

void Renderer2D::DrawTextAligned(Font font, const std::string& text, Rect box, float size,
                                 float spacing, Color4 color, float alignX, float alignY) {
    Vec2 m   = MeasureText(font, text, size, spacing);
    Vec2 pos = { box.x + (box.w - m.x) * alignX, box.y + (box.h - m.y) * alignY };
    DrawText(font, text, pos, size, spacing, color);
}

void Renderer2D::DrawTextSimple(const std::string& text, Vec2 pos, int size, Color4 color) {
    ::DrawText(text.c_str(), (int)pos.x, (int)pos.y, size, ToRL(color));
}

} // namespace Zhenzhu
