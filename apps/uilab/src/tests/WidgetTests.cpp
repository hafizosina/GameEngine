// Tests: toggles & bars, tabs & carousel, big recycled list.
#include "UiLabTests.hpp"
#include "core/ServiceLocator.hpp"
#include "core/Timer.hpp"
#include "platform/AndroidBridge.hpp"
#include "ui/layout/UILayoutLoader.hpp"
#include "ui/widgets/UIPageDots.hpp"
#include "ui/widgets/UIProgressBar.hpp"
#include "ui/widgets/UIRecycleList.hpp"
#include "ui/widgets/UIScrollView.hpp"
#include "ui/widgets/UISlider.hpp"
#include "ui/widgets/UITabs.hpp"
#include "ui/widgets/UIToggle.hpp"
#include <algorithm>

namespace Zhenzhu {

namespace {

const Color4 kDim = { 154, 163, 178, 255 };

// ── Toggles & bars ───────────────────────────────────────────────────────────

class TogglesBarsTest : public LabTest {
public:
    std::string Name() const override { return "Toggles & bars"; }
    std::string Instructions() const override {
        return "Tap each switch and checkbox (also on its label). Press one and slide off: it must "
               "not change. Use Hit / Big hit / Heal on the HP bar. Drag the Stamina slider. "
               "Turn 'Vibration' on (it starts off) and feel the taps, then off again. Tick 'Show FPS'. 'Music' and 'Hard "
               "mode' only switch their value (see Measured): the UI Lab has no sound.";
    }
    std::string Expected() const override {
        return "Switches slide, checkboxes tick; the disabled one never changes. HP drops smoothly; "
               "after a hit a light trail shrinks a moment later. Heal has no trail. The XP bar keeps "
               "round ends at any value. The loading bar fills and restarts. The vertical bar follows "
               "the slider. Buttons buzz briefly with Vibration on, never with it off. Show FPS "
               "shows the frame rate under the toggles.";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* row = AddRow(area, 40.f, Align::Start);
        row->fitContent = false;
        row->SetStretch(14.f);

        auto* left = AddColumn(*row, 14.f, Align::Start);
        AddLabel(*left, "TOGGLES", 18, kDim);
        auto toggle = [&](const std::string& text, bool& state, UIToggle::Style st) {
            auto* t = left->Add<UIToggle>(text, state);
            t->style    = st;
            t->name     = "tg_" + text;
            t->onChange = [this, &state](bool v) { state = v; ++m_Flips; };
            return t;
        };
        m_Vibration = AndroidBridge::HapticsEnabled();   // off by default (theme touch.haptics)
        toggle("Music", m_Music, UIToggle::Style::Switch);
        auto* vib = toggle("Vibration", m_Vibration, UIToggle::Style::Switch);
        vib->onChange = [this](bool v) { m_Vibration = v; ++m_Flips; AndroidBridge::SetHapticsEnabled(v); };
        toggle("Show FPS", m_Fps, UIToggle::Style::Checkbox);
        toggle("Hard mode", m_Hard, UIToggle::Style::Checkbox);
        auto* dis = left->Add<UIToggle>("Disabled", true);
        dis->enabled = false;
        m_FpsLabel = AddLabel(*left, "", 22, { 124, 240, 138, 255 });
        m_FpsLabel->name    = "fps_label";
        m_FpsLabel->visible = m_Fps;

        auto* mid = AddColumn(*row, 12.f, Align::Stretch);
        mid->fitContent = false;
        mid->size = { 520.f, 0.f };
        AddLabel(*mid, "HP (trail)", 18, kDim);
        m_Hp = mid->Add<UIProgressBar>();
        m_Hp->size     = { 0.f, 34.f };
        m_Hp->trail    = true;
        m_Hp->text     = "{value}/{max}";
        m_Hp->fillColor = { 210, 70, 70, 255 };
        auto* hpBtns = AddRow(*mid, 10.f);
        auto hp = [this](float d) { return [this, d] { m_Hp->SetValue(std::clamp(m_Hp->value + d, 0.f, 1.f)); }; };
        AddButton(*hpBtns, "Hit",     { 110.f, 56.f }, hp(-0.15f));
        AddButton(*hpBtns, "Big hit", { 120.f, 56.f }, hp(-0.40f));
        AddButton(*hpBtns, "Heal",    { 110.f, 56.f }, hp(+0.25f));
        AddButton(*hpBtns, "Refill",  { 110.f, 56.f }, [this] { m_Hp->SetValue(1.f); });

        AddLabel(*mid, "XP (texture, 3-slice)", 18, kDim);
        m_Xp = mid->Add<UIProgressBar>();
        m_Xp->size         = { 0.f, 34.f };
        m_Xp->value        = 0.06f;
        m_Xp->trackTexture = "tex.fill.pill_h";
        m_Xp->trackColor   = { 60, 50, 40, 255 };
        m_Xp->fillTexture  = "tex.fill.pill_h";
        m_Xp->text         = "{percent}";
        auto* xpBtns = AddRow(*mid, 10.f);
        AddButton(*xpBtns, "+3% XP",  { 130.f, 56.f }, [this] { m_Xp->SetValue(m_Xp->value + 0.03f); });
        AddButton(*xpBtns, "+30% XP", { 130.f, 56.f }, [this] { m_Xp->SetValue(m_Xp->value + 0.30f); });
        AddButton(*xpBtns, "Reset",   { 110.f, 56.f }, [this] { m_Xp->SetValue(0.f, true); });

        AddLabel(*mid, "Loading", 18, kDim);
        m_Load = mid->Add<UIProgressBar>();
        m_Load->size  = { 0.f, 14.f };
        m_Load->speed = 30.f;
        m_Load->fillColor = { 90, 150, 240, 255 };

        auto* right = AddColumn(*row, 10.f, Align::Center);
        AddLabel(*right, "Stamina", 18, kDim);
        m_Stamina = right->Add<UIProgressBar>();
        m_Stamina->vertical  = true;
        m_Stamina->size      = { 34.f, 240.f };
        m_Stamina->fillColor = { 240, 200, 70, 255 };
        auto* s = right->Add<UISlider>(0.f, 1.f);
        s->size  = { 160.f, 48.f };
        s->value = m_Stamina->value;
        s->onChange = [this](float v) { m_Stamina->value = v; };
    }

    void Update(float dt, LabEnv&) override {
        if (m_FpsLabel) {
            m_FpsLabel->visible = m_Fps;
            if (auto* t = ServiceLocator::Get<Timer>()) m_FpsLabel->text = std::to_string(t->GetFPS()) + " FPS";
        }
        if (!m_Load) return;
        m_LoadT += dt * 0.35f;
        if (m_LoadT > 1.15f) { m_LoadT = 0.f; m_Load->SetValue(0.f, true); }
        m_Load->value = std::min(1.f, m_LoadT);
    }

    StatList Stats() const override {
        auto on = [](bool b) { return std::string(b ? "on" : "off"); };
        return {
            { "music", on(m_Music) }, { "vibration", on(m_Vibration) },
            { "show fps", on(m_Fps) }, { "hard mode", on(m_Hard) },
            { "toggle changes", std::to_string(m_Flips) },
            { "hp", m_Hp ? Fmt(m_Hp->value * 100.f, 0) + "/100" : "?" },
            { "hp drawn", m_Hp ? Fmt(m_Hp->Shown() * 100.f, 0) : "?" },
            { "xp", m_Xp ? Fmt(m_Xp->value * 100.f, 0) + "%" : "?" },
        };
    }

private:
    UIProgressBar *m_Hp = nullptr, *m_Xp = nullptr, *m_Load = nullptr, *m_Stamina = nullptr;
    UILabel*       m_FpsLabel = nullptr;
    bool  m_Music = true, m_Vibration = false, m_Fps = false, m_Hard = false;
    int   m_Flips = 0;
    float m_LoadT = 0.f;
};

// ── Tabs & carousel ──────────────────────────────────────────────────────────

// Settings page built from JSON: exercises the loader's toggle / progress / scroll keys.
const char* kSettingsJson = R"({
  "type": "scroll", "name": "settings_scroll", "anchor": "fill",
  "layout": { "direction": "column", "spacing": 14, "padding": 16, "align": "start" },
  "children": [
    { "type": "label", "text": "Built from JSON", "fontSize": 18 },
    { "type": "toggle", "name": "json_toggle", "text": "Sound effects", "on": true },
    { "type": "toggle", "text": "Subtitles", "style": "checkbox" },
    { "type": "progress", "name": "json_bar", "size": [420, 26], "value": 0.7, "text": "Volume {percent}" },
    { "type": "progress", "size": [420, 26], "value": 0.35, "trail": true, "fillColor": "#e0a040" }
  ]
})";

class TabsCarouselTest : public LabTest {
public:
    std::string Name() const override { return "Tabs & carousel"; }
    std::string Instructions() const override {
        return "Switch tabs. On Carousel swipe left/right between levels, tap the dots, and tap Play "
               "on a card. Level 3 has a list: drag it UP/DOWN (list scrolls) and SIDEWAYS (pages "
               "change). The Settings tab is built from a JSON file.";
    }
    std::string Expected() const override {
        return "The underline slides to the tapped tab. Pages snap to one level; a quick flick moves "
               "one page. Dots follow the page. Swiping over Play does not press it. On Level 3 a "
               "vertical drag scrolls only the list, a sideways drag only changes the page.";
    }

    void Build(UINode& area, LabEnv&) override {
        m_Tabs = area.Add<UITabs>();
        m_Tabs->SetStretch(10.f);
        m_Tabs->onChange = [this](int) { ++m_TabChanges; };

        // Carousel
        UINode* pg = m_Tabs->AddTab("Carousel");
        m_Pager = pg->Add<UIScrollView>();
        m_Pager->name       = "carousel";
        m_Pager->direction  = ScrollAxis::Horizontal;
        m_Pager->childPages = true;
        m_Pager->SetAnchors({ 0.f, 0.f }, { 1.f, 1.f }, { 0.f, 0.f });
        m_Pager->margin = { 0.f, 0.f, 0.f, 50.f };
        m_Pager->onPageChanged = [this](int) { ++m_PageChanges; };
        const Color4 cols[] = { { 50, 90, 150, 255 }, { 120, 70, 140, 255 }, { 40, 120, 90, 255 }, { 150, 90, 40, 255 } };
        for (int i = 0; i < 4; ++i) {
            auto* card = m_Pager->Add<UIPanel>();
            card->backgroundColor = cols[i];
            card->useLayout        = true;
            card->layout.direction = FlexDirection::Column;
            card->layout.padding   = Edges(24.f);
            card->layout.spacing   = 12.f;
            AddLabel(*card, "Level " + std::to_string(i + 1), 40);
            if (i == 2) {
                AddLabel(*card, "Shop (vertical list inside a sideways pager)", 18, { 230, 230, 240, 220 });
                auto* list = card->Add<UIScrollView>();
                list->name = "shop_list";
                list->size = { 420.f, 0.f };
                list->grow = 1.f;
                list->useLayout        = true;
                list->layout.direction = FlexDirection::Column;
                list->layout.spacing   = 8.f;
                list->layout.align     = Align::Stretch;
                m_List = list;
                for (int k = 1; k <= 20; ++k) {
                    auto* b = list->Add<UIButton>("Item " + std::to_string(k) + "  -  " + std::to_string(k * 15) + " gold");
                    b->size    = { 0.f, 54.f };
                    b->onClick = [this] { ++m_Buys; };
                }
            } else {
                AddLabel(*card, "3 stars  -  best 01:42", 20, { 230, 230, 240, 220 });
                auto* play = AddButton(*card, "Play", { 200.f, 64.f }, [this] { ++m_Plays; });
                play->name = "play_" + std::to_string(i + 1);
            }
        }
        auto* dots = pg->Add<UIPageDots>(m_Pager);
        dots->name = "carousel_dots";
        dots->SetAnchors({ 0.f, 1.f }, { 1.f, 1.f }, { 0.f, 1.f });
        dots->size = { 0.f, 44.f };

        // List tab: plain text page.
        UINode* info = m_Tabs->AddTab("About");
        auto* l = AddLabel(*info, "Tabs keep each page's state: switch back to Carousel and the page "
                                  "you were on is still there.", 22, kThemeText, true);
        l->SetAnchors({ 0.f, 0.f }, { 1.f, 0.f }, { 0.f, 0.f });
        l->margin = Edges(20.f);

        // Settings from JSON.
        UILayoutLoader loader;
        auto settings = loader.FromString(kSettingsJson, "settings (lab)");
        m_JsonOk = settings != nullptr;
        if (settings) m_Tabs->AddPage("Settings", std::move(settings));
        else          m_Tabs->AddTab("Settings");
    }

    StatList Stats() const override {
        return {
            { "tab", m_Tabs ? std::to_string(m_Tabs->Selected()) : "?" },
            { "tab changes", std::to_string(m_TabChanges) },
            { "page", m_Pager ? std::to_string(m_Pager->Page()) : "?" },
            { "page changes", std::to_string(m_PageChanges) },
            { "plays", std::to_string(m_Plays) },
            { "shop buys", std::to_string(m_Buys) },
            { "shop list scroll", m_List ? Fmt(m_List->scrollY, 0) : "?" },
            { "json page built", m_JsonOk ? "yes" : "NO" },
        };
    }

private:
    UITabs*       m_Tabs  = nullptr;
    UIScrollView* m_Pager = nullptr;
    UIScrollView* m_List  = nullptr;
    int  m_TabChanges = 0, m_PageChanges = 0, m_Plays = 0, m_Buys = 0;
    bool m_JsonOk = false;
};

// ── Big recycled list ────────────────────────────────────────────────────────

class BigListTest : public LabTest {
public:
    std::string Name() const override { return "Big list"; }
    std::string Instructions() const override {
        return "Fling both lists fast, top to bottom. Tap rows and grid cells. Use 'Jump to 500' and "
               "'Top'. Watch 'nodes created' in Measured.";
    }
    std::string Expected() const override {
        return "Both scroll smoothly with 1000 items. Every row shows its own number (no repeats, no "
               "blanks while flinging). A tap reports the number you tapped. Nodes created stays "
               "small (about 15-40), no matter how far you scroll.";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* row = AddRow(area, 16.f, Align::Stretch);
        row->fitContent = false;
        row->SetStretch(10.f);

        auto* left = AddColumn(*row, 8.f, Align::Stretch);
        left->fitContent = false;
        left->grow = 1.f;
        auto* bar = AddRow(*left, 10.f);
        AddButton(*bar, "Jump to 500", { 180.f, 56.f }, [this] { m_List->ScrollTo(499); });
        AddButton(*bar, "Top", { 100.f, 56.f }, [this] { m_List->ScrollTo(0); m_Grid->ScrollTo(0); });
        m_List = left->Add<UIRecycleList>();
        m_List->name      = "big_list";
        m_List->grow      = 1.f;
        m_List->itemCount = 1000;
        m_List->itemSize  = { 0.f, 64.f };
        m_List->makeItem  = [this] {
            auto b = std::make_unique<UIButton>();
            UIButton* raw = b.get();
            b->onClick = [this, raw] { m_LastRow = m_List->IndexOf(raw); ++m_Taps; };
            return b;
        };
        m_List->bindItem = [this](UINode& n, int i) {
            auto& b = static_cast<UIButton&>(n);
            b.label = "Row #" + std::to_string(i + 1) + "   -   " + std::to_string((i * 37) % 900 + 100) + " pts";
            b.color = (i % 2) ? Color4{ 52, 58, 72, 255 } : Color4{ 44, 49, 61, 255 };
            ++m_Binds;
        };

        m_Grid = row->Add<UIRecycleList>();
        m_Grid->name      = "big_grid";
        m_Grid->size      = { 420.f, 0.f };
        m_Grid->itemCount = 1000;
        m_Grid->columns   = 4;
        m_Grid->itemSize  = { 0.f, 92.f };
        m_Grid->makeItem  = [this] {
            auto b = std::make_unique<UIButton>();
            UIButton* raw = b.get();
            b->onClick = [this, raw] { m_LastCell = m_Grid->IndexOf(raw); ++m_Taps; };
            return b;
        };
        m_Grid->bindItem = [](UINode& n, int i) {
            auto& b = static_cast<UIButton&>(n);
            b.label = std::to_string(i + 1);
            unsigned char h = (unsigned char)((i * 47) % 160 + 60);
            b.color = { h, (unsigned char)(220 - h / 2), (unsigned char)(120 + h / 3), 255 };
        };
    }

    StatList Stats() const override {
        return {
            { "list nodes created", m_List ? std::to_string(m_List->NodesCreated()) : "?" },
            { "grid nodes created", m_Grid ? std::to_string(m_Grid->NodesCreated()) : "?" },
            { "list first visible", m_List ? std::to_string(m_List->FirstVisible() + 1) : "?" },
            { "binds", std::to_string(m_Binds) },
            { "last row tapped", m_LastRow < 0 ? "-" : "#" + std::to_string(m_LastRow + 1) },
            { "last cell tapped", m_LastCell < 0 ? "-" : std::to_string(m_LastCell + 1) },
            { "taps", std::to_string(m_Taps) },
        };
    }

private:
    UIRecycleList* m_List = nullptr;
    UIRecycleList* m_Grid = nullptr;
    int m_LastRow = -1, m_LastCell = -1, m_Taps = 0, m_Binds = 0;
};

} // namespace

std::unique_ptr<LabTest> MakeTogglesBarsTest()  { return std::make_unique<TogglesBarsTest>(); }
std::unique_ptr<LabTest> MakeTabsCarouselTest() { return std::make_unique<TabsCarouselTest>(); }
std::unique_ptr<LabTest> MakeBigListTest()      { return std::make_unique<BigListTest>(); }

} // namespace Zhenzhu
