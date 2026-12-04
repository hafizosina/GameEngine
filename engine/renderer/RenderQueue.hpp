#pragma once
#include "renderer/Renderer2D.hpp"
#include "utils/Math2D.hpp"
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

namespace Zhenzhu {

// ── Render queue ──────────────────────────────────────────────────────────────────────────────
// One sorted list of world-space draw commands for a pass. Producers (RenderSystem2D today;
// skeletons and tile chunks later) Submit commands; the queue culls each against the camera's
// visible world rect, sorts them, and Flush draws them back to front.
//
//   queue.Begin(camera.GetWorldRect(gameW, gameH));   // clears, keeps capacity
//   renderSystem.Submit(reg, queue, alpha);           // + any other producer
//   queue.Flush(renderer);                            // sort + draw, inside BeginMode2D
//
// Order (back to front): layer → y (+ sortOffset; larger y in front, top-down) → texture slot
// (keeps raylib batching among equal y) → tiebreak (caller-chosen stable id, e.g. entity id) →
// submission index. Equal keys therefore never reorder from frame to frame.
//
// No per-frame allocation after warm-up: both vectors are clear()ed, never shrunk.

enum class DrawKind : uint8_t {
    Sprite,
    // Mesh,       // textured triangles (skeletal animation): texture + vertex/uv/index spans
    // TileChunk,  // one visible tile chunk of a TileMap layer
};

// One textured quad. Same parameters as Renderer2D::DrawSpriteEx, flips applied at draw time.
// Plain, trivially copyable data so it can live in the payload union.
// The texture is a handle, resolved at Flush (draw time): a texture unloaded between submit and
// flush then draws the fallback instead of a freed GL id. Resolving is an index + generation
// compare per command, no allocation; the handle is also 12 bytes smaller than a Texture2D.
struct SpriteDraw {
    TextureHandle texture;
    Rect      src;        // texture pixels, w/h > 0
    Vec2      pos;        // world position of the pivot
    Vec2      origin;     // pivot inside the drawn rect
    float     rotation;   // degrees
    float     scale;
    Color4    tint;
    bool      flipX;
    bool      flipY;
};

// Room for later kinds: add a payload struct, a union member and a DrawKind value, then a case in
// RenderQueue::Draw. Payloads must stay trivially copyable (spans = pointer + count into buffers
// that outlive the frame, e.g. a pose pool).
union DrawPayload {
    DrawPayload() : sprite{} {}
    SpriteDraw sprite;
    // MeshDraw      mesh;
    // TileChunkDraw chunk;
};

struct DrawSortKey {
    uint64_t primary   = 0;   // layer (biased to unsigned) << 32 | order-preserving bits of y
    uint64_t secondary = 0;   // texture slot index << 32 | tiebreak
    uint32_t index     = 0;   // submission index: last resort, makes the order total

    // Pure function of the inputs; exposed for tests.
    static DrawSortKey Make(int16_t layer, float sortY, uint32_t textureSlot,
                            uint32_t tiebreak, uint32_t index) {
        DrawSortKey k;
        k.primary   = ((uint64_t)(uint16_t)((int32_t)layer + 32768) << 32) | OrderedBits(sortY);
        k.secondary = ((uint64_t)textureSlot << 32) | tiebreak;
        k.index     = index;
        return k;
    }

    // Maps a float to a uint32 with the same ordering (-0 < +0; NaNs sort after +inf, never
    // break the comparator).
    static uint32_t OrderedBits(float f) {
        uint32_t u;
        std::memcpy(&u, &f, sizeof u);
        return (u & 0x80000000u) ? ~u : (u | 0x80000000u);
    }

    friend bool operator<(const DrawSortKey& a, const DrawSortKey& b) {
        if (a.primary   != b.primary)   return a.primary   < b.primary;
        if (a.secondary != b.secondary) return a.secondary < b.secondary;
        return a.index < b.index;
    }
};

struct DrawCommand {
    DrawKind    kind = DrawKind::Sprite;
    DrawPayload payload;
};
static_assert(std::is_trivially_copyable_v<DrawCommand>, "draw payloads must be plain data");

class RenderQueue {
public:
    // Start a pass. `view` = visible world rect (Camera2D::GetWorldRect); commands fully outside
    // it are culled at submit. Without a view (default), nothing is culled.
    void Begin(Rect view);
    void Begin();

    // Returns false if culled. `tiebreak` should be stable across frames (entity id).
    bool SubmitSprite(const SpriteDraw& sprite, int16_t layer, float sortY, uint32_t tiebreak);

    // Sorts back to front. Flush calls it; separate so the order can be inspected headless.
    void Sort();
    // Sort, draw everything, then clear. Adds drawn/culled counts to renderer.Stats().
    void Flush(Renderer2D& renderer);

    // Draw order after Sort (key.index = index into Commands()); valid until the next Begin/Flush.
    const std::vector<DrawSortKey>& Order()    const { return m_Order; }
    const std::vector<DrawCommand>& Commands() const { return m_Commands; }
    int SubmittedCount() const { return (int)m_Commands.size(); }
    int CulledCount()    const { return m_Culled; }

    // Conservative visibility: circle around `pivot` that contains the sprite at any rotation.
    static bool SpriteVisible(const SpriteDraw& s, const Rect& view);

private:
    void Draw(const DrawCommand& cmd, Renderer2D& renderer) const;

    std::vector<DrawCommand> m_Commands;
    std::vector<DrawSortKey> m_Order;
    Rect                     m_View    = {};
    bool                     m_HasView = false;
    int                      m_Culled  = 0;
};

} // namespace Zhenzhu
