// Test 9: texture fill modes (UIImage / UIPanel / UIButton): stretch, nine-slice, tile, …
#include "UiLabTests.hpp"
#include "core/ServiceLocator.hpp"
#include "resources/ResourceManager.hpp"
#include "ui/widgets/UIImage.hpp"
#include "ui/widgets/UISlider.hpp"
#include <algorithm>
#include <cstdlib>

namespace Zhenzhu {

namespace {

using Mode = TextureFill::Mode;

// One entry per mode: the texture that shows it best, and its slice lines.
struct ModeDemo {
    Mode        mode;
    const char* label;
    const char* texture;
    Edges       border;
    const char* look;     // what to check, shown under the stage
};

const ModeDemo kDemos[] = {
    { Mode::Stretch,        "Stretch",  "tex.fill.picture", Edges(0.f),
      "Whole picture squashed to the box; the sun and arrow distort." },
    { Mode::Contain,        "Contain",  "tex.fill.picture", Edges(0.f),
      "Whole picture, never distorted; empty bands on two sides." },
    { Mode::Cover,          "Cover",    "tex.fill.picture", Edges(0.f),
      "Box always full, never distorted; the overflow is cut off, never drawn outside." },
    { Mode::Center,         "Center",   "tex.fill.picture", Edges(0.f),
      "Picture at its own size x Scale in the middle; cut at the box edge when bigger." },
    { Mode::Tile,           "Tile",     "tex.fill.brick",   Edges(0.f),
      "Bricks repeat at their size x Scale; the last row and column are cut, not squashed." },
    { Mode::NineSlice,      "9-slice",  "tex.slice.debug",  Edges(16.f),
      "Red corners keep round dots; each green edge has ONE dark tick, stretched wide." },
    { Mode::NineSliceTiled, "9 tiled",  "tex.slice.debug",  Edges(16.f),
      "Corners as 9-slice; green edges and blue centre repeat: MANY thin dark ticks." },
    { Mode::ThreeSliceH,    "3-slice H","tex.fill.pill_h",  Edges(16.f, 0.f),
      "Caps stay round (they grow with the height); only the middle gets longer. Scale: no effect." },
    { Mode::ThreeSliceV,    "3-slice V","tex.fill.pill_v",  Edges(0.f, 16.f),
      "Same, vertical: caps at top and bottom stay round, growing with the width." },
};
constexpr int kDemoCount = (int)(sizeof(kDemos) / sizeof(kDemos[0]));

constexpr const char* kGoldTex    = "tex.slice.gold";         // 96 px, border 32, drawn at 2×
constexpr const char* kBtnTex     = "tex.slice.btn";          // 64 px, border 24, drawn at 2×
constexpr const char* kBtnPressed = "tex.slice.btn_pressed";
const Color4 kDim = { 154, 163, 178, 255 };

class TextureFillTest : public LabTest {
public:
    std::string Name() const override { return "Texture fill"; }
    std::string Instructions() const override {
        return "Pick each mode at the top. For each one drag W, H and Scale: make the box tiny, "
               "very wide and very tall. The grey note next to the sliders says what to look for. Then press "
               "the textured buttons on the right.";
    }
    std::string Expected() const override {
        return "Every mode matches its description below the box. Nothing is ever drawn outside "
               "the thin box outline. Gold frames keep sharp diamonds at every size; the tiny one "
               "shrinks its corners without gaps. A pressed button shows the darker texture; "
               "Disabled is faded.";
    }

    void Build(UINode& area, LabEnv&) override {
        // Dev: UILAB_FILL_MODE=<0..8> opens on that mode (screenshots without clicking).
        if (const char* e = std::getenv("UILAB_FILL_MODE")) m_Mode = std::clamp(std::atoi(e), 0, kDemoCount - 1);
        if (const char* e = std::getenv("UILAB_FILL_SCALE")) m_Scale = (float)std::atof(e);
        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);

        // Mode picker (radio: synced in Update).
        // Buttons share the row: on a phone with a camera cutout the area is narrower than on desktop.
        auto* modes = AddRow(*col, 6.f, Align::Stretch);
        modes->fitContent = false;
        modes->size       = { 0.f, 52.f };
        m_ModeButtons.clear();
        for (int i = 0; i < kDemoCount; ++i) {
            auto* b = AddButton(*modes, kDemos[i].label, { 40.f, 52.f });
            b->grow     = 1.f;
            b->toggle   = true;
            b->fontSize = 18;
            b->name     = std::string("mode_") + kDemos[i].label;
            b->onToggle = [this, i](bool) { m_Mode = i; };
            m_ModeButtons.push_back(b);
        }

        // Sliders.
        auto* controls = AddRow(*col, 14.f, Align::Start);
        auto slider = [&](float lo, float hi, float& value, UILabel*& readout) {
            auto* c = AddColumn(*controls, 2.f, Align::Stretch);
            c->fitContent = false;
            c->size = { 200.f, 70.f };
            readout = AddLabel(*c, "", 18, kDim);
            auto* s = c->Add<UISlider>(lo, hi);
            s->size     = { 0.f, 44.f };
            s->value    = value;
            s->onChange = [&value](float v) { value = v; };
        };
        slider(8.f, 760.f, m_W, m_LabelW);
        slider(8.f, 300.f, m_H, m_LabelH);
        slider(0.25f, 3.f, m_Scale, m_LabelS);
        m_Look = AddLabel(*controls, "", 18, kDim);
        m_Look->wrap = true;
        m_Look->size = { 330.f, 70.f };

        // Stage + extras.
        auto* row = AddRow(*col, 16.f, Align::Stretch);
        row->grow = 1.f;
        m_Stage = row->Add<UINode>();
        m_Stage->grow         = 1.f;
        m_Stage->clipChildren = true;

        m_Outline = m_Stage->Add<UIPanel>();          // box outline, drawn above the image
        m_Image   = m_Stage->Add<UIImage>();
        m_Image->name = "fill_image";
        m_Box     = m_Stage->Add<UIPanel>();
        m_Box->drawBackground = false;
        m_Box->drawBorder     = true;
        m_Box->borderColor    = { 255, 220, 0, 200 };
        m_Box->blocksInput    = false;
        m_Outline->backgroundColor = { 255, 255, 255, 14 };
        m_Outline->blocksInput     = false;
        for (UINode* n : { (UINode*)m_Outline, (UINode*)m_Image, (UINode*)m_Box }) {
            n->anchor   = Anchor::TopLeft;
            n->position = { 6.f, 6.f };
        }

        auto* right = AddColumn(*row, 10.f, Align::Start);
        right->fitContent = false;
        right->size = { 300.f, 0.f };
        AddLabel(*right, "Gold 9-slice, 2x art, scale 0.5", 18, kDim);
        auto* frames = AddRow(*right, 10.f, Align::Start);
        auto gold = [&](UINode& parent, Vec2 size, const std::string& text) {
            auto* p = parent.Add<UIPanel>();
            p->backgroundTexture = kGoldTex;
            p->fill.border       = Edges(32.f);
            p->fill.scale        = 0.5f;
            p->size              = size;
            p->blocksInput       = false;
            if (!text.empty()) AddLabel(*p, text, 18)->SetAnchors({ 0.5f, 0.5f });
            return p;
        };
        gold(*frames, { 24.f, 24.f }, "");          // smaller than its corners (2 × 16)
        gold(*frames, { 100.f, 100.f }, "square");
        gold(*frames, { 80.f, 130.f }, "tall");

        auto skin = [&](UIButton* b) {
            b->textureNormal  = kBtnTex;
            b->textureHover   = kBtnTex;
            b->texturePressed = kBtnPressed;
            b->fill.border    = Edges(24.f);
            b->fill.scale     = 0.5f;
        };
        auto* buttons = AddRow(*right, 10.f);
        skin(AddButton(*buttons, "Play", { 140.f, 60.f }, [this] { ++m_Clicks; }));
        auto* off = AddButton(*buttons, "Disabled", { 140.f, 60.f });
        off->enabled = false;
        skin(off);
    }

    void Update(float, LabEnv&) override {
        if (!m_Image) return;
        const ModeDemo& d = kDemos[m_Mode];
        for (int i = 0; i < (int)m_ModeButtons.size(); ++i) m_ModeButtons[i]->toggled = (i == m_Mode);

        // The box can't leave the stage (the stage clips anyway; this keeps the outline visible).
        Rect  st = m_Stage->ScreenRect();
        float w  = std::min(m_W, std::max(8.f, st.w - 12.f));
        float h  = std::min(m_H, std::max(8.f, st.h - 12.f));
        for (UINode* n : { (UINode*)m_Outline, (UINode*)m_Image, (UINode*)m_Box }) n->size = { w, h };

        m_Image->assetId     = d.texture;
        m_Image->fill.mode   = d.mode;
        m_Image->fill.border = d.border;
        m_Image->fill.scale  = m_Scale;

        m_LabelW->text = "W " + Fmt(w, 0);
        m_LabelH->text = "H " + Fmt(h, 0);
        m_LabelS->text = "Scale " + Fmt(m_Scale);
        m_Look->text   = d.look;
        m_Seen |= 1u << m_Mode;
    }

    StatList Stats() const override {
        auto* rm = ServiceLocator::Get<ResourceManager>();
        auto  texInfo = [rm](const char* id) {
            if (!rm) return std::string("?");
            TextureInfo t = rm->GetTextureInfo(rm->LoadTexture(id));
            return t.fallback ? std::string("NOT LOADED") : std::to_string(t.width) + "x" + std::to_string(t.height);
        };
        std::string seen;
        for (int i = 0; i < kDemoCount; ++i)
            if (m_Seen & (1u << i)) seen += (seen.empty() ? "" : ", ") + std::string(TextureFill::ModeName(kDemos[i].mode));
        const ModeDemo& d = kDemos[m_Mode];
        return {
            { "mode", TextureFill::ModeName(d.mode) },
            { "box", Fmt(m_Image ? m_Image->size.x : m_W, 0) + " x " + Fmt(m_Image ? m_Image->size.y : m_H, 0)
                     + ", scale " + Fmt(m_Scale) },
            { "texture", std::string(d.texture) + " " + texInfo(d.texture) },
            { "modes tried", seen.empty() ? "-" : seen },
            { "texture slice_debug", texInfo("tex.slice.debug") },
            { "texture panel_gold", texInfo(kGoldTex) },
            { "texture button", texInfo(kBtnTex) + " / pressed " + texInfo(kBtnPressed) },
            { "Play clicks", std::to_string(m_Clicks) },
        };
    }

private:
    std::vector<UIButton*> m_ModeButtons;
    UINode*  m_Stage   = nullptr;
    UIPanel* m_Outline = nullptr;
    UIImage* m_Image   = nullptr;
    UIPanel* m_Box     = nullptr;
    UILabel* m_LabelW  = nullptr;
    UILabel* m_LabelH  = nullptr;
    UILabel* m_LabelS  = nullptr;
    UILabel* m_Look    = nullptr;
    int      m_Mode    = 5;                 // start on 9-slice
    float    m_W = 380.f, m_H = 200.f, m_Scale = 1.f;
    int      m_Clicks  = 0;
    unsigned m_Seen    = 0;
};

} // namespace

std::unique_ptr<LabTest> MakeSliceTest() { return std::make_unique<TextureFillTest>(); }

} // namespace Zhenzhu
