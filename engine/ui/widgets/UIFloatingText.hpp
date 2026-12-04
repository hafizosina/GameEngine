#pragma once
#include "ui/core/UINode.hpp"
#include <string>
#include <vector>

namespace Zhenzhu {

// Short texts that pop up, rise and fade: damage numbers, "+10 gold", "MISS". Put one full-screen
// layer in the HUD canvas (it ignores touches) and Spawn() into it.
//
// For a point in the game world, convert first: UISystem::GameToUI(gamePixel) maps the
// letterboxed game view (after your camera: GetWorldToScreen2D) to UI units.
class UIFloatingText : public UINode {
public:
    UIFloatingText();

    void Spawn(const std::string& text, Vec2 posUI, Color4 color = { 255, 255, 255, 255 },
               float fontSize = 34.f);
    int  Active() const { return (int)m_Items.size(); }
    int  spawnedTotal = 0;

    float lifetime = 0.9f;     // seconds
    float rise     = 80.f;     // UI units travelled up
    float spread   = 18.f;     // random sideways drift

    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;

private:
    struct Item { std::string text; Vec2 pos; Color4 color; float size; float t; float drift; };
    std::vector<Item> m_Items;
    unsigned m_Seed = 12345u;
};

} // namespace Zhenzhu
