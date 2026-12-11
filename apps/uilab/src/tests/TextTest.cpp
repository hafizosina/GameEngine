// Test: translations, shrink-to-fit, rich text.
#include "UiLabTests.hpp"
#include "renderer/Renderer2D.hpp"
#include "text/Localization.hpp"
#include "ui/widgets/UISlider.hpp"

namespace Zhenzhu {

namespace {

const Color4 kDim = { 154, 163, 178, 255 };

// Label with its rect outlined, so "fits inside" can be seen.
class FramedLabel : public UILabel {
public:
    using UILabel::UILabel;
    void Render(const UIContext& ctx) override {
        if (ctx.renderer) ctx.renderer->DrawRectLines(m_ScreenRect, 1.5f, { 120, 140, 170, 200 });
        UILabel::Render(ctx);
    }
};

class TextTest : public LabTest {
public:
    std::string Name() const override { return "Translations & text"; }
    std::string Instructions() const override {
        return "Press EN and ID to switch language. Drag the Width slider to squeeze the boxes. "
               "Read the rich text sample: colours, a bigger word and coin icons inside the line.";
    }
    std::string Expected() const override {
        return "All texts on the left change language at once, the coin count stays in the sentence. "
               "The English-only line stays English in ID. The long button text shrinks to fit its "
               "button. The two shrink boxes keep all text inside the frame and the font gets "
               "smaller as the box narrows (below minFontSize it would overflow; the slider stops before). Icons sit on the text line and wrap with it.";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* row = AddRow(area, 30.f, Align::Start);
        row->fitContent = false;
        row->SetStretch(14.f);

        // Left: translations
        auto* left = AddColumn(*row, 12.f, Align::Start);
        left->fitContent = false;
        left->size = { 520.f, 0.f };
        AddLabel(*left, "TRANSLATIONS", 18, kDim);
        auto* langs = AddRow(*left, 10.f);
        AddButton(*langs, "EN", { 90.f, 56.f }, [this] { SetLang("en"); })->name = "lang_en";
        AddButton(*langs, "ID", { 90.f, 56.f }, [this] { SetLang("id"); })->name = "lang_id";
        AddButton(*langs, "+coins", { 120.f, 56.f }, [this] { m_Coins += 25; UpdateCoins(); });
        m_Title = AddLabel(*left, "", 34);
        m_Title->SetTextKey("text.title");
        m_Title->name = "tr_title";
        auto* hello = AddLabel(*left, "", 22, kThemeText, true);
        hello->SetTextKey("text.hello");
        hello->size = { 500.f, 0.f };
        m_CoinsLabel = AddLabel(*left, "", 22);
        m_CoinsLabel->name = "tr_coins";
        UpdateCoins();
        auto* en = AddLabel(*left, "", 18, kDim);
        en->SetTextKey("text.only_en");
        auto* btns = AddRow(*left, 10.f);
        AddButton(*btns, "", { 120.f, 60.f })->SetLabelKey("text.play");
        AddButton(*btns, "", { 150.f, 60.f })->SetLabelKey("text.settings");
        auto* lb = AddButton(*btns, "", { 210.f, 60.f });
        lb->SetLabelKey("text.long_button");
        lb->name = "long_button";

        // Right: shrink + rich
        auto* right = AddColumn(*row, 12.f, Align::Start);
        right->fitContent = false;
        right->grow = 1.f;
        right->alignSelf = Align::Stretch;
        AddLabel(*right, "SHRINK TO FIT  (frame = label rect)", 18, kDim);
        auto* sl = right->Add<UISlider>(0.45f, 1.f);
        sl->size  = { 360.f, 44.f };
        sl->value = 1.f;
        sl->name  = "width_slider";
        sl->onChange = [this](float v) { m_Width = v; };

        m_Shrink1 = right->Add<FramedLabel>("Legendary Sword of the Northern Kingdom");
        m_Shrink1->fontSize = 40;
        m_Shrink1->fit = UILabel::Fit::Shrink;
        m_Shrink1->minFontSize = 12;
        m_Shrink1->alignY = 0.5f;
        m_Shrink1->name = "shrink_one";
        m_Shrink2 = right->Add<FramedLabel>("A wrapped description that also has to fit: the font gets "
                                            "smaller until every line fits in the box, down to the minimum size.");
        m_Shrink2->fontSize = 30;
        m_Shrink2->wrap     = true;
        m_Shrink2->fit = UILabel::Fit::Shrink;
        m_Shrink2->minFontSize = 12;
        m_Shrink2->name = "shrink_wrap";

        AddLabel(*right, "RICH TEXT", 18, kDim);
        m_Rich = AddLabel(*right, "Buy the [color=gold]Golden Shield[/color] for 120 [img=tex.icon.coin] or "
                                  "[size=32][color=#7cf08a]trade[/color][/size] 3 [color=red]Fire Gems[/color]. "
                                  "Price drops to 90[img=tex.icon.coin] tomorrow. [[not a tag] [bogus]", 24,
                          kThemeText, true);
        m_Rich->rich = true;
        m_Rich->name = "rich_label";
        m_Rich->size = { 560.f, 0.f };
    }

    void Update(float, LabEnv&) override {
        float w = 560.f * m_Width;
        if (m_Shrink1) m_Shrink1->size = { w, 60.f };
        if (m_Shrink2) m_Shrink2->size = { w, 110.f };
    }

    StatList Stats() const override {
        auto* L = Localization::Instance();
        return {
            { "language", L ? L->Language() : "?" },
            { "title", m_Title ? m_Title->text : "?" },
            { "coins text", m_CoinsLabel ? m_CoinsLabel->text : "?" },
            { "fallback", Tr("text.only_en") },
            { "box width", Fmt(560.f * m_Width, 0) },
            { "shrink font (one line)", m_Shrink1 ? Fmt(m_Shrink1->ShownFontSize(), 0) + " of 40" : "?" },
            { "shrink font (wrapped)", m_Shrink2 ? Fmt(m_Shrink2->ShownFontSize(), 0) + " of 30" : "?" },
        };
    }

private:
    void SetLang(const std::string& code) {
        if (auto* L = Localization::Instance()) L->SetLanguage(code);
        UpdateCoins();
    }
    void UpdateCoins() {
        if (m_CoinsLabel) m_CoinsLabel->SetTextKey("text.coins", { { "n", std::to_string(m_Coins) } });
    }

    UILabel *m_Title = nullptr, *m_CoinsLabel = nullptr, *m_Shrink1 = nullptr, *m_Shrink2 = nullptr,
            *m_Rich = nullptr;
    int   m_Coins = 120;
    float m_Width = 1.f;
};

} // namespace

std::unique_ptr<LabTest> MakeTranslationsTest() { return std::make_unique<TextTest>(); }

} // namespace Zhenzhu
