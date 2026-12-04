#pragma once
#include "tilemap/TileMap.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/Camera2D.hpp"
#include <cmath>
#include <algorithm>
#include <vector>

namespace Zhenzhu {

class TilemapRenderSystem {
public:
    // Render all layers whose zOrder is in [zMin, zMax] (inclusive).
    // Must be called inside BeginMode2D / EndMode2D.
    void RenderLayers(TileMap& map, const Camera2D& cam, Renderer2D& r,
                      int gameW, int gameH, int zMin, int zMax) {
        Rect worldRect = cam.GetWorldRect(gameW, gameH);
        for (auto& layer : map.layers) {
            if (layer.zOrder < zMin || layer.zOrder > zMax) continue;
            if (layer.autotiled)
                RenderAutotiledLayer(layer, map, worldRect, r);
            else
                RenderManualLayer(layer, map, worldRect, r);
        }
    }

private:
    // Render terrain passes in priority order (each terrain type has its own tileset).
    void RenderAutotiledLayer(TileLayer& layer, const TileMap& map,
                              const Rect& worldRect, Renderer2D& r) {
        // Sort terrain types by priority so lowest (base) is drawn first.
        std::vector<std::pair<int, TerrainType>> sorted;
        sorted.reserve(map.terrainRegistry.size());
        for (const auto& [t, info] : map.terrainRegistry)
            sorted.push_back({info.priority, t});
        std::sort(sorted.begin(), sorted.end());

        for (const auto& [prio, terrainT] : sorted) {
            auto visIt = layer.terrainVisuals.find(terrainT);
            if (visIt == layer.terrainVisuals.end()) continue;

            const TerrainInfo& info = map.terrainRegistry.at(terrainT);
            if (!info.tileset.IsValid()) continue;   // no tileset assigned
            int texTileSize = TexTileSize(r, info.tileset, info.tilesetCols);
            float scale = (float)map.tileSize / (float)texTileSize;

            RenderVisualChunks(visIt->second, info.tileset, info.tilesetCols, texTileSize,
                               scale, map.tileSize, worldRect, r);
        }
    }

    // Render non-autotiled layer using the layer's own tileset.
    void RenderManualLayer(TileLayer& layer, const TileMap& map,
                           const Rect& worldRect, Renderer2D& r) {
        if (!layer.tileset.IsValid()) return;   // no tileset assigned
        int texTileSize = TexTileSize(r, layer.tileset, layer.tilesetCols);
        float scale = (float)map.tileSize / (float)texTileSize;
        RenderVisualChunks(layer.visualChunks, layer.tileset, layer.tilesetCols,
                           texTileSize, scale, map.tileSize, worldRect, r);
    }

    // Source tile size in texture pixels. A stale handle resolves to the fallback checker, which
    // still gives a usable (if tiny) size, so the layer draws magenta instead of vanishing.
    static int TexTileSize(Renderer2D& r, TextureHandle tileset, int tilesetCols) {
        int w = (int)r.GetTextureSize(tileset).x;
        return (w > 0 && tilesetCols > 0) ? std::max(1, w / tilesetCols) : 32;
    }

    // Shared render loop: iterates only the chunks that fall within worldRect.
    void RenderVisualChunks(const std::map<ivec2, VisualChunk>& chunks,
                            TextureHandle tileset, int tilesetCols, int texTileSize,
                            float scale, int tileSize,
                            const Rect& worldRect, Renderer2D& r) {
        if (!tileset.IsValid()) return;  // no tileset assigned

        // Tile range visible on screen
        int minTX = (int)std::floor(worldRect.x / tileSize) - 1;
        int minTY = (int)std::floor(worldRect.y / tileSize) - 1;
        int maxTX = (int)std::ceil((worldRect.x + worldRect.w) / tileSize) + 1;
        int maxTY = (int)std::ceil((worldRect.y + worldRect.h) / tileSize) + 1;

        // Chunk range that covers the visible tile range
        int minCX = ChunkCoord(minTX, CHUNK_SIZE);
        int minCY = ChunkCoord(minTY, CHUNK_SIZE);
        int maxCX = ChunkCoord(maxTX, CHUNK_SIZE);
        int maxCY = ChunkCoord(maxTY, CHUNK_SIZE);

        for (int cy = minCY; cy <= maxCY; ++cy) {
            for (int cx = minCX; cx <= maxCX; ++cx) {
                auto it = chunks.find({cx, cy});
                if (it == chunks.end()) continue;
                const VisualChunk& chunk = it->second;

                for (int ly = 0; ly < CHUNK_SIZE; ++ly) {
                    for (int lx = 0; lx < CHUNK_SIZE; ++lx) {
                        TileID id = chunk.tiles[lx][ly];
                        if (id == 0) continue;

                        int frame = id - 1;
                        int col   = frame % tilesetCols;
                        int row   = frame / tilesetCols;
                        Rect src  = { (float)(col * texTileSize), (float)(row * texTileSize),
                                      (float)texTileSize, (float)texTileSize };

                        int worldTX = cx * CHUNK_SIZE + lx;
                        int worldTY = cy * CHUNK_SIZE + ly;
                        Vec2 pos    = { (float)(worldTX * tileSize), (float)(worldTY * tileSize) };

                        r.DrawSpriteEx(tileset, src, pos, {0, 0}, 0.f, scale);
                    }
                }
            }
        }
    }
};

} // namespace Zhenzhu
