#pragma once
#include "utils/Math2D.hpp"
#include "resources/Handle.hpp"
#include <raylib.h>
#include <cstdint>
#include <string>
#include <vector>

namespace Zhenzhu {

class ResourceManager;

// One vertex of a textured mesh: position in the current drawing space, uv in TEXTURE PIXELS
// (normalised at draw time against the texture actually bound, so a fallback still maps).
struct MeshVertex {
    Vec2 pos;
    Vec2 uv;
};

class Renderer2D {
public:
    void Init(int gameW = 1280, int gameH = 720);
    void Shutdown();
    // Where TextureHandle draws resolve their texture (Application wires its ResourceManager).
    // Without one, handle draws are no-ops.
    void SetTextureSource(ResourceManager* resources) { m_Resources = resources; }

    // Offset of the game viewport on the actual screen (non-zero when letterboxed).
    Vec2  GetViewportOffset() const { return {m_OffsetX, m_OffsetY}; }
    // Scale factor applied when compositing the game viewport onto the screen.
    float GetScale()          const { return m_Scale; }
    // screen = game * scale + offset. Use these rather than doing the math by hand.
    Vec2  ScreenToGame(Vec2 s) const { return { (s.x - m_OffsetX) / m_Scale, (s.y - m_OffsetY) / m_Scale }; }
    Vec2  GameToScreen(Vec2 g) const { return { g.x * m_Scale + m_OffsetX, g.y * m_Scale + m_OffsetY }; }
    int   GetGameWidth()  const { return m_GameW; }
    int   GetGameHeight() const { return m_GameH; }

    // Frame:  Begin() → world drawing → End() → BeginUI() → UI → EndUI() → Present()
    void Begin();    // renders into game-resolution RenderTexture
    void End();      // composites RenderTexture centered on screen, black bars (frame stays open)
    void Present();  // ends the frame (swap buffers, poll input)

    // UI pass: draws straight to the screen at native resolution. Coordinates are UI units;
    // one unit = uiScale device pixels. Must be called between End() and Present().
    void  BeginUI(float uiScale);
    void  EndUI();
    float GetUIScale() const { return m_UIScale; }
    bool  InUI()       const { return m_InUI; }

    // Scissor clipping in the current space (UI units inside BeginUI). Nestable; the rect goes
    // through the current transform (PushTransform).
    void PushClip(Rect rect);
    void PopClip();

    // Opacity: every colour drawn until the matching Pop is multiplied by `alpha` (nested
    // pushes multiply). Used for fades.
    void  PushAlpha(float alpha);
    void  PopAlpha();
    float CurrentAlpha() const;

    // Visual transform for what follows: scale around `pivot`, then move by `offset` (current
    // space units). Nestable. Hit-testing is unaffected: it is purely visual.
    void PushTransform(Vec2 offset, float scale, Vec2 pivot);
    void PopTransform();
    Vec2 TransformPoint(Vec2 p) const;   // current space → space before all pushes
    void BeginCamera(const ::Camera2D& cam); // BeginMode2D
    void EndCamera();                      // EndMode2D

    void SetClearColor(Color4 color);

    // Per-frame counters (reset in Begin); RenderQueue::Flush adds to them. Shown by the F3
    // profiler overlay.
    struct FrameStats {
        int spritesDrawn = 0; int spritesCulled = 0;
        int meshesDrawn  = 0; int meshesCulled  = 0;   // RenderQueue mesh commands (skeleton parts)
    };
    FrameStats&       Stats()       { return m_Stats; }
    const FrameStats& Stats() const { return m_Stats; }

    // ── Sprites by TextureHandle (what engine systems, UI and game code use) ─────────────────
    // Each resolves the handle through the texture source at draw time: a stale or null handle
    // draws the fallback checker, never a freed or reused GPU texture. Same parameters as the
    // Texture2D versions below.
    Vec2 GetTextureSize(TextureHandle tex);   // fallback's size for a stale / null handle
    void DrawSprite(TextureHandle tex, Vec2 pos, Color4 tint = {255, 255, 255, 255});
    void DrawTexture(TextureHandle tex, Rect dest, Color4 tint = {255, 255, 255, 255});
    void DrawNineSlice(TextureHandle tex, float left, float top, float right, float bottom,
                       Rect dest, float scale = 1.f, Color4 tint = {255, 255, 255, 255},
                       bool fillCenter = true, bool tiled = false);
    void DrawTextureRegion(TextureHandle tex, Rect src, Rect dest,
                           Color4 tint = {255, 255, 255, 255});
    void DrawTextureTiled(TextureHandle tex, Rect src, Rect dest, float tileW, float tileH,
                          Color4 tint = {255, 255, 255, 255});
    void DrawSpriteEx(TextureHandle tex, Rect src, Vec2 pos, Vec2 origin,
                      float rotation, float scale, Color4 tint = {255, 255, 255, 255});
    // Same quad as DrawSpriteEx, but every texel is `colour.rgb` with alpha texel.a × colour.a:
    // the sprite's silhouette. Drawn over the sprite it mixes it towards the colour (hit flash).
    // Uses a small built-in shader (loaded on first use), so each call breaks the sprite batch.
    void DrawSpriteSilhouette(TextureHandle tex, Rect src, Vec2 pos, Vec2 origin,
                              float rotation, float scale, Color4 colour);
    // Textured triangles (skeleton parts; later skinned meshes). `indices` index `verts`, three
    // per triangle; any winding (each triangle is emitted front-facing). One tint for the mesh.
    void DrawTexturedMesh(TextureHandle tex, const MeshVertex* verts, int vertexCount,
                          const uint16_t* indices, int indexCount,
                          Color4 tint = {255, 255, 255, 255});

    // ── Sprites by raylib texture (renderer layer: render targets, the handle overloads) ──────
    void DrawSprite(Texture2D tex, Vec2 pos,
                    Color4 tint = {255, 255, 255, 255});
    void DrawTexture(Texture2D tex, Rect dest,
                     Color4 tint = {255, 255, 255, 255});
    void DrawTextureNPatch(Texture2D tex, NPatchInfo patch, Rect dest,
                           Vec2 origin = {0, 0}, float rotation = 0.f,
                           Color4 tint = {255, 255, 255, 255});
    // Nine-slice: corners keep their shape, edges stretch along one axis, the centre fills.
    // `left/top/right/bottom` are the slice lines in texture pixels (any can differ);
    // `scale` = drawn size of one texture pixel of the border (UI units in the UI pass).
    // If `dest` is smaller than the borders, the borders shrink proportionally (no overlap).
    // `tiled`: edges and centre repeat at their texture size × scale instead of stretching.
    void DrawNineSlice(Texture2D tex, float left, float top, float right, float bottom,
                       Rect dest, float scale = 1.f, Color4 tint = {255, 255, 255, 255},
                       bool fillCenter = true, bool tiled = false);
    // Repeats the `src` part of a texture over `dest` in tiles of tileW × tileH; the last row
    // and column are cut (not squashed). Capped at kMaxTiles draws.
    // Draws the `src` part of a texture stretched into `dest`.
    void DrawTextureRegion(Texture2D tex, Rect src, Rect dest, Color4 tint = {255, 255, 255, 255});
    void DrawTextureTiled(Texture2D tex, Rect src, Rect dest, float tileW, float tileH,
                          Color4 tint = {255, 255, 255, 255});
    static constexpr int kMaxTiles = 4096;
    // Negative src.w / src.h mirror the same source region horizontally / vertically.
    void DrawSpriteEx(Texture2D tex, Rect src, Vec2 pos, Vec2 origin,
                      float rotation, float scale,
                      Color4 tint = {255, 255, 255, 255});
    void DrawTexturedMesh(Texture2D tex, const MeshVertex* verts, int vertexCount,
                          const uint16_t* indices, int indexCount,
                          Color4 tint = {255, 255, 255, 255});

    // Text
    void DrawText(Font font, const std::string& text,
                  Vec2 pos, float size, float spacing, Color4 color);
    void DrawTextSimple(const std::string& text, Vec2 pos, int size, Color4 color); // uses default font

    // Primitives
    void DrawRect(Rect rect, Color4 color);
    void DrawRectLines(Rect rect, float thick, Color4 color);
    void DrawCircle(Vec2 center, float radius, Color4 color);
    void DrawCircleLines(Vec2 center, float radius, float thick, Color4 color);
    void DrawLine(Vec2 start, Vec2 end, float thick, Color4 color);
    void DrawRectRounded(Rect rect, float radius, Color4 color);
    void DrawRectRoundedLines(Rect rect, float radius, float thick, Color4 color);
    // Angles in degrees, raylib convention: 0 = +x (right), increasing clockwise on screen.
    void DrawRing(Vec2 center, float innerRadius, float outerRadius,
                  float startDeg, float endDeg, Color4 color);
    void DrawCircleSector(Vec2 center, float radius, float startDeg, float endDeg, Color4 color);
    void DrawTriangle(Vec2 a, Vec2 b, Vec2 c, Color4 color);   // counter-clockwise order

    Vec2 MeasureText(Font font, const std::string& text, float size, float spacing) const;
    // alignX / alignY: 0 = left/top, 0.5 = centre, 1 = right/bottom of box
    void DrawTextAligned(Font font, const std::string& text, Rect box, float size,
                         float spacing, Color4 color, float alignX = 0.5f, float alignY = 0.5f);

private:
    bool Resolve(TextureHandle h, Texture2D& out);

    ResourceManager* m_Resources = nullptr;
    Color4          m_ClearColor{20, 20, 25, 255};
    FrameStats      m_Stats;
    RenderTexture2D m_RenderTex  = {};
    Shader          m_Silhouette = {};       // DrawSpriteSilhouette; id 0 = not loaded yet
    bool            m_SilhouetteTried = false;
    int             m_GameW      = 1280;
    int             m_GameH      = 720;
    float           m_OffsetX    = 0.f;
    float           m_OffsetY    = 0.f;
    float           m_Scale      = 1.f;

    float             m_UIScale  = 1.f;
    bool              m_InUI     = false;
    std::vector<Rect> m_ClipStack;   // device pixels
    std::vector<float> m_AlphaStack;
    struct Affine { float k = 1.f; Vec2 t = {}; };   // p' = k * p + t
    std::vector<Affine> m_XformStack;
};

} // namespace Zhenzhu
