#pragma once
#include "renderer/Renderer2D.hpp"
#include "utils/Math2D.hpp"
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

namespace Zhenzhu {

// ── Render queue ──────────────────────────────────────────────────────────────────────────────
// One sorted list of world-space draw commands for a pass. Producers (RenderSystem2D, SkeletonRenderSystem;
// tile chunks later) Submit commands; the queue culls each against the camera's
// visible world rect, sorts them, and Flush draws them back to front.
//
//   queue.Begin(camera.GetWorldRect(gameW, gameH));   // clears, keeps capacity
//   renderSystem.Submit(reg, queue, alpha);           // + any other producer
//   queue.Flush(renderer);                            // sort + draw, inside BeginMode2D
//
// Order (back to front): layer → y (+ sortOffset; larger y in front, top-down) → texture slot
// (keeps raylib batching among equal y) → tiebreak (caller-chosen stable id, e.g. entity id) →
// sub-index → submission index. Equal keys therefore never reorder from frame to frame.
// Mesh commands of one group (a skeleton) share layer, y and tiebreak and sort by sub-index (slot
// draw order), after the sprites at the same y: a skeleton is never split by another draw.
//
// No per-frame allocation after warm-up: every vector (commands, order, the mesh vertex / index
// arena) is clear()ed, never shrunk.

enum class DrawKind : uint8_t {
    Sprite,
    Mesh,          // textured triangles (skeleton parts): texture + spans into the queue's arena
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
    // Hit flash (effects): after the sprite, its silhouette is drawn in flash.rgb with opacity
    // flash.a (Renderer2D::DrawSpriteSilhouette). a = 0: no second draw.
    Color4    flash = {0, 0, 0, 0};
};

// Room for later kinds: add a payload struct, a union member and a DrawKind value, then a case in
// RenderQueue::Draw. Payloads must stay trivially copyable (spans = pointer + count into buffers
// that outlive the frame, e.g. a pose pool).
// Textured triangles. The vertices and indices live in the queue's own arena (copied in by
// SubmitMesh), so the producer's buffers need not outlive the submit. Indices are relative to
// firstVertex. Texture resolved at Flush, like SpriteDraw.
struct MeshDraw {
    TextureHandle texture;
    uint32_t      firstVertex;
    uint32_t      vertexCount;
    uint32_t      firstIndex;
    uint32_t      indexCount;
    Color4        tint;
};

union DrawPayload {
    DrawPayload() : sprite{} {}
    SpriteDraw sprite;
    MeshDraw   mesh;
    // TileChunkDraw chunk;
};

struct DrawSortKey {
    uint64_t primary   = 0;   // layer (biased to unsigned) << 32 | order-preserving bits of y
    uint64_t secondary = 0;   // texture slot index (or kGroupSlot) << 32 | tiebreak
    uint32_t sub       = 0;   // order inside a group (skeleton slot draw order); 0 for sprites
    uint32_t index     = 0;   // submission index: last resort, makes the order total

    // Texture-slot value of grouped (mesh) commands: above any real slot, so a group draws after
    // the sprites at the same layer and y and stays contiguous.
    static constexpr uint32_t kGroupSlot = 0xFFFFFFFFu;

    // Pure function of the inputs; exposed for tests.
    static DrawSortKey Make(int16_t layer, float sortY, uint32_t textureSlot,
                            uint32_t tiebreak, uint32_t index) {
        DrawSortKey k;
        k.primary   = ((uint64_t)(uint16_t)((int32_t)layer + 32768) << 32) | OrderedBits(sortY);
        k.secondary = ((uint64_t)textureSlot << 32) | tiebreak;
        k.index     = index;
        return k;
    }
    // A part of a group (e.g. one skeleton slot): `sub` = its position inside the group.
    static DrawSortKey MakeGrouped(int16_t layer, float sortY, uint32_t tiebreak, uint32_t sub,
                                   uint32_t index) {
        DrawSortKey k = Make(layer, sortY, kGroupSlot, tiebreak, index);
        k.sub = sub;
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
        if (a.sub       != b.sub)       return a.sub       < b.sub;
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
    // Copies the vertices / indices into the queue's arena. Culled (false) if the vertices' bounds
    // miss the view. All parts of one group (skeleton) pass the same layer, sortY and tiebreak;
    // `sub` orders them inside the group (back to front).
    bool SubmitMesh(TextureHandle texture, const MeshVertex* verts, uint32_t vertexCount,
                    const uint16_t* indices, uint32_t indexCount, Color4 tint,
                    int16_t layer, float sortY, uint32_t tiebreak, uint32_t sub);

    // The same without the copy, for vertices computed on the spot (skinned meshes): BeginMesh gives
    // room for `vertexCount` vertices in the arena; fill all of them, then call EndMesh at once
    // (the pointer dies with the next submit). EndMesh culls like SubmitMesh, giving the room back.
    MeshVertex* BeginMesh(uint32_t vertexCount);
    bool EndMesh(TextureHandle texture, uint32_t vertexCount, const uint16_t* indices,
                 uint32_t indexCount, Color4 tint, int16_t layer, float sortY, uint32_t tiebreak,
                 uint32_t sub);

    // Sorts back to front. Flush calls it; separate so the order can be inspected headless.
    void Sort();
    // Sort, draw everything, then clear. Adds drawn/culled counts to renderer.Stats().
    void Flush(Renderer2D& renderer);

    // Draw order after Sort (key.index = index into Commands()); valid until the next Begin/Flush.
    const std::vector<DrawSortKey>& Order()    const { return m_Order; }
    const std::vector<DrawCommand>& Commands() const { return m_Commands; }
    int SubmittedCount() const { return (int)m_Commands.size(); }
    int CulledCount()    const { return m_Culled; }
    // Mesh arena (MeshDraw spans index into these). Capacities are exposed for allocation tests.
    const std::vector<MeshVertex>& MeshVertices() const { return m_MeshVertices; }
    const std::vector<uint16_t>&   MeshIndices()  const { return m_MeshIndices; }
    size_t ArenaVertexCapacity() const { return m_MeshVertices.capacity(); }
    size_t ArenaIndexCapacity()  const { return m_MeshIndices.capacity(); }
    size_t CommandCapacity()     const { return m_Commands.capacity(); }

    // Conservative visibility: circle around `pivot` that contains the sprite at any rotation.
    static bool SpriteVisible(const SpriteDraw& s, const Rect& view);

private:
    void Draw(const DrawCommand& cmd, Renderer2D& renderer) const;

    std::vector<DrawCommand> m_Commands;
    std::vector<DrawSortKey> m_Order;
    std::vector<MeshVertex>  m_MeshVertices;
    std::vector<uint16_t>    m_MeshIndices;
    Rect                     m_View    = {};
    bool                     m_HasView = false;
    int                      m_Culled  = 0;   // all kinds
    int                      m_MeshesCulled = 0;
};

} // namespace Zhenzhu
