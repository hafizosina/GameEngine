# Rendering & Camera

---

## Drawing (inside `Render()`)

```cpp
#include "renderer/Renderer2D.hpp"

auto* renderer = ServiceLocator::Get<Renderer2D>();

// Sprites: `texture` is a TextureHandle from ResourceManager::LoadTexture, resolved at draw
// time (stale or null → magenta fallback checker, see assets.md "Texture handles")
renderer->DrawSprite(texture, pos);
renderer->DrawTexture(texture, destRect);
renderer->DrawSpriteEx(texture, srcRect, pos, origin, rotation, scale, tint);
Vec2 size = renderer->GetTextureSize(texture);

// Text
renderer->DrawText(font, "Hello", pos, size, spacing, color);
renderer->DrawTextSimple("Hello", pos, size, color);   // uses default font

// Primitives
renderer->DrawRect({x, y, w, h}, color);
renderer->DrawRectLines({x, y, w, h}, thick, color);
renderer->DrawCircle({cx, cy}, radius, color);
renderer->DrawLine({x1, y1}, {x2, y2}, thick, color);
```

`Renderer2D::Begin()` / `End()` are handled by `Application` — never call them from scene code.

---

## Fixed-Resolution Rendering & Letterboxing

The renderer draws into a fixed-size render texture (game resolution from `settings.json`) then
composites it centered on screen with black bars. Sprites are always 1:1 — the window can be
resized or go fullscreen without stretching.

```cpp
// Convert raw mouse to game-space coordinates
Vec2 rawMouse = input->GetMouse().GetPosition();
Vec2 gamePos  = rawMouse - renderer->GetViewportOffset();

// Query game resolution
int gameW = renderer->GetGameWidth();
int gameH = renderer->GetGameHeight();
```

---

## Camera2D

```cpp
#include "renderer/Camera2D.hpp"
// #include <raylib.h>  — only in .cpp files, never in headers

Camera2D m_Camera;

// Once in OnEnter — use game resolution, not screen size
auto* renderer = ServiceLocator::Get<Renderer2D>();
m_Camera.Init({playerX, playerY},
              {renderer->GetGameWidth() * 0.5f, renderer->GetGameHeight() * 0.5f},
              /*zoom*/ 1.f);

// Every frame in Update
m_Camera.Follow(playerPosition, /*lerpSpeed*/ 5.f, dt);

// Screen shake: a CameraShake component on a camera-rig entity (EffectsSystem advances it);
// hits call Effects::Shake(reg, trauma). After m_World.Update(dt), apply it as a render offset:
m_Camera.SetShakeOffset(Effects::ShakeOffset(m_Registry, m_CameraRig));   // see effects.md

// In Render — world-space drawing (full order: see "Draw order & culling" below)
m_RenderQueue.Begin(m_Camera.GetWorldRect(gameW, gameH));
m_RenderSystem.Submit(m_Registry, m_RenderQueue, timer->GetAlpha());
BeginMode2D(m_Camera.GetRaylibCamera());
    m_RenderQueue.Flush(*renderer);
EndMode2D();
// HUD / screen-space drawing goes AFTER EndMode2D
```

`GetWorldRect(gameW, gameH)` is the world-space rectangle the camera sees (zoom, shake and
rotation included: with rotation it is the bounding box). Tiles and sprites both cull against it.

---

## Draw order & culling

Entities are not drawn in ECS storage order (that reshuffles as bullets come and go, and overlaps
flicker). `RenderSystem2D::Submit` puts every visible `Transform2D + Sprite` into a `RenderQueue`
(`engine/renderer/RenderQueue.hpp`), which culls, sorts and draws.

**World pass, back to front (`GameplayScene::Render`):**

```
tile layers zOrder 0-49      TilemapRenderSystem::RenderLayers(..., 0, 49)    ground, floors
entity queue                 m_RenderQueue.Flush(*renderer)                    sorted, see below
tile layers zOrder 50-99     TilemapRenderSystem::RenderLayers(..., 50, 99)   roofs, canopies
```

Entities always sit between the two tile passes. Within the entity queue the order is:

| Key | From | Meaning |
|---|---|---|
| 1. layer | `Sprite::layer` (`int16_t`, default 0) | higher draws in front, regardless of y |
| 2. y | interpolated `position.y + Sprite::sortOffset` | top-down: lower on screen (larger y) draws in front |
| 3. texture | `Sprite::texture.index` (handle slot) | equal y: same texture stays together, keeps raylib batching |
| 4. entity id | the entity | stable tiebreak: equal keys never swap between frames |

`sortOffset` only moves the sort point, not the image: set it to half the sprite height (when the
origin is the centre) to sort by the feet, so a character behind a crate is drawn behind it. Like
every gameplay value it comes from config, not a literal in game code. The sort y uses the same
interpolated position (`Timer::GetAlpha()`) the sprite is drawn at.

**Culling.** `RenderQueue::Begin(view)` takes the visible world rect. Each sprite gets a bounding
circle around its pivot that covers it at any rotation, scale and origin; a sprite whose circle is
entirely outside the rect is skipped at submit. `Begin()` with no rect culls nothing.

**Cost.** Commands and sort keys live in two member vectors that are `clear()`ed, never shrunk:
no allocation per frame after the first few. Payloads are plain data (`static_assert`ed trivially
copyable).

**Debug.** The F3 profiler overlay (3-finger tap cycle on Android) shows
`Sprites: N drawn, M culled` for the frame, from `Renderer2D::Stats()`.

**Extending.** A command is `{kind, payload}` plus a sort key. Only `DrawKind::Sprite` exists; the
enum and the payload union have commented slots for `Mesh` (skeletal animation: texture + vertex /
uv / index spans, see `docs/design/animation.md`) and `TileChunk`. Adding one = a payload struct, a
union member, an enum value, a `Submit*` function and a case in `RenderQueue::Draw`. Tiles still
draw in their own two passes; they can move into the queue later (as chunk commands on low and high
layers) without changing entity code.

`Sprite::flipX` / `flipY` mirror the image in place (raylib negative source size).

---

## Coordinate Conversion

```cpp
Vec2 worldPos  = m_Camera.ScreenToWorld(mouseScreenPos);
Vec2 screenPos = m_Camera.WorldToScreen(entityWorldPos);
```

**Full mouse → world pipeline:**
```cpp
Vec2 rawMouse   = input->GetMouse().GetPosition();
Vec2 gameSpacePos = rawMouse - renderer->GetViewportOffset();
Vec2 worldPos     = m_Camera.ScreenToWorld(gameSpacePos);
```
