// Test: HUD helpers - cooldowns, badges, floating text, vibration.
#include "UiLabTests.hpp"
#include "platform/AndroidBridge.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/widgets/UIBadge.hpp"
#include "ui/widgets/UIFloatingText.hpp"

namespace Zhenzhu {

namespace {

const Color4 kDim = { 154, 163, 178, 255 };

// Tap anywhere inside: floating "+10" (or a crit) where the finger lifted. Any number of fingers.
class TapArea : public UIPanel {
public:
    std::function<void(Vec2)> onTap;
    TapArea() { interactable = true; backgroundColor = { 255, 255, 255, 10 }; drawBorder = true; }
    bool OnPointerDown(const PointerEvent&, const UIContext&) override { return true; }
    void OnPointerUp(const PointerEvent& e, const UIContext&) override { if (onTap) onTap(e.pos); }
};

class HudTest : public LabTest {
public:
    std::string Name() const override { return "HUD"; }
    std::string Instructions() const override {
        return "Press Dash and Heal, then keep tapping them while they recharge. Use +1 / +10 / -1 / "
               "Clear on the Mail badge. Tap the big area with one or several fingers. Vibration is off "
               "by default: turn it on in 'Toggles & bars' first, then press each vibration button "
               "and say in your note which ones you felt.";
    }
    std::string Expected() const override {
        return "A dark sweep (round) or drain (square) shows the time left with a countdown; taps during "
               "it do nothing; a white flash when ready. The badge pops when it grows, shows 99+ above "
               "99 and hides at 0. Each tap floats a number that rises and fades. Tap = short click, "
               "Heavy = stronger, Tick = faint, Buzz = 0.3 s.";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* row = AddRow(area, 28.f, Align::Start);
        row->fitContent = false;
        row->SetStretch(14.f);

        auto* left = AddColumn(*row, 14.f, Align::Start);
        AddLabel(*left, "COOLDOWNS", 18, kDim);
        auto* cds = AddRow(*left, 20.f);
        m_Dash = AddButton(*cds, "Dash", { 120.f, 120.f }, [this] { ++m_Dashes; m_Dash->StartCooldown(3.f); });
        m_Dash->fontSize = 22;
        m_Dash->circular = true;
        m_Dash->name     = "cd_dash";
        m_Heal = AddButton(*cds, "Heal", { 160.f, 100.f }, [this] { ++m_Heals; m_Heal->StartCooldown(5.f); });
        m_Heal->name = "cd_heal";

        AddLabel(*left, "BADGE", 18, kDim);
        auto* mailRow = AddRow(*left, 10.f);
        auto* mail = AddButton(*mailRow, "Mail", { 140.f, 64.f });
        m_Badge = UIBadge::Attach(*mail);
        m_Badge->name = "mail_badge";
        AddButton(*mailRow, "+1",  { 70.f, 56.f }, [this] { m_Badge->SetCount(m_Badge->Count() + 1); })->name = "badge_plus";
        AddButton(*mailRow, "+10", { 80.f, 56.f }, [this] { m_Badge->SetCount(m_Badge->Count() + 10); });
        AddButton(*mailRow, "-1",  { 70.f, 56.f }, [this] { m_Badge->SetCount(m_Badge->Count() - 1); });
        AddButton(*mailRow, "Clear", { 100.f, 56.f }, [this] { m_Badge->SetCount(0); })->name = "badge_clear";

        AddLabel(*left, "VIBRATION", 18, kDim);
        auto* vib = AddRow(*left, 10.f);
        using K = AndroidBridge::HapticKind;
        AddButton(*vib, "Tap",   { 100.f, 56.f }, [this] { ++m_Vibes; })->haptic = true;     // button's own tap
        auto* heavy = AddButton(*vib, "Heavy", { 110.f, 56.f }, [this] { ++m_Vibes; AndroidBridge::Haptic(K::Heavy); });
        heavy->haptic = false;
        auto* tick = AddButton(*vib, "Tick",  { 100.f, 56.f }, [this] { ++m_Vibes; AndroidBridge::Haptic(K::Tick); });
        tick->haptic = false;
        auto* buzz = AddButton(*vib, "Buzz",  { 100.f, 56.f }, [this] { ++m_Vibes; AndroidBridge::Vibrate(300); });
        buzz->haptic = false;

        // Right: tap area + floating text layer on top of everything in the area.
        auto* right = AddColumn(*row, 8.f, Align::Stretch);
        right->fitContent = false;
        right->grow       = 1.f;
        right->alignSelf  = Align::Stretch;      // full height of the row
        AddLabel(*right, "TAP HERE (floating text)", 18, kDim);
        auto* tap = right->Add<TapArea>();
        tap->name = "tap_area";
        tap->grow = 1.f;
        tap->onTap = [this](Vec2 p) {
            ++m_Taps;
            bool crit = (m_Taps % 5 == 0);
            m_Float->Spawn(crit ? "CRIT 50!" : "+10", p, crit ? Color4{ 255, 200, 60, 255 } : Color4{ 120, 255, 140, 255 },
                           crit ? 44.f : 34.f);
        };
        m_Float = area.Add<UIFloatingText>();
    }

    StatList Stats() const override {
        return {
            { "dash used", std::to_string(m_Dashes) },
            { "dash cooling", m_Dash && m_Dash->IsCoolingDown() ? "yes" : "no" },
            { "dash taps blocked", m_Dash ? std::to_string(m_Dash->CooldownBlocked()) : "?" },
            { "heal used", std::to_string(m_Heals) },
            { "badge", m_Badge ? (m_Badge->Text().empty() ? "hidden" : m_Badge->Text()) : "?" },
            { "floating texts", m_Float ? std::to_string(m_Float->spawnedTotal) : "?" },
            { "vibration", AndroidBridge::HapticsEnabled() ? "on" : "off (turn on in Toggles & bars)" },
            { "vibration buttons", std::to_string(m_Vibes) },
            { "haptics enabled", AndroidBridge::HapticsEnabled() ? "yes" : "no" },
        };
    }

private:
    UIButton*       m_Dash  = nullptr;
    UIButton*       m_Heal  = nullptr;
    UIBadge*        m_Badge = nullptr;
    UIFloatingText* m_Float = nullptr;
    int m_Dashes = 0, m_Heals = 0, m_Taps = 0, m_Vibes = 0;
};

} // namespace

std::unique_ptr<LabTest> MakeHudTest() { return std::make_unique<HudTest>(); }

} // namespace Zhenzhu
