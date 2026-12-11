// Tests 4–6: joystick + action buttons, radial menu, scroll list + sliders.
#include "UiLabTests.hpp"
#include "input/InputManager.hpp"
#include "ui/widgets/UIJoystick.hpp"
#include "ui/widgets/UIRadialMenu.hpp"
#include "ui/widgets/UIScrollView.hpp"
#include "ui/widgets/UISlider.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

namespace {

// ── 4. Joystick + buttons ────────────────────────────────────────────────────

class JoystickTest : public LabTest {
public:
    std::string Name() const override { return "Joystick + buttons"; }
    std::string Instructions() const override {
        return "Left thumb: touch anywhere in the left zone and move the stick in all directions. "
               "Keep it moving and at the same time tap FIRE and hold JUMP with the right thumb. "
               "Then lift the left thumb first, another time the right thumb first.";
    }
    std::string Expected() const override {
        return "The stick appears under the thumb and follows only that thumb. FIRE/JUMP react "
               "while the stick is held and never move the stick. The stick snaps back to the "
               "centre when its thumb lifts. The axis values reach 1.00 at the ring edge.";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* zone = area.Add<UIPanel>();
        zone->name            = "joy_zone";
        zone->blocksInput     = false;
        zone->backgroundColor = { 255, 255, 255, 12 };
        zone->SetAnchors({0.f, 0.f}, {0.55f, 1.f}, {0.f, 0.f});
        zone->margin = Edges(8.f);
        AddLabel(*zone, "Joystick zone", 20, {154, 163, 178, 255})->SetAnchors({0.5f, 0.f}, {0.5f, 0.f}, {0.5f, 0.f});

        m_Stick = zone->Add<UIJoystick>();
        m_Stick->name         = "stick";
        m_Stick->SetStretch(0.f);
        m_Stick->axisName     = "lab_move";
        m_Stick->idlePosition = { 0.5f, 0.6f };

        auto mkBtn = [&](const std::string& label, Vec2 anchor) {
            auto* b     = area.Add<UIButton>(label);
            b->name     = label;
            b->circular = true;
            b->size     = { 130.f, 130.f };
            b->fontSize = 26;
            b->SetAnchors(anchor, anchor, { 0.5f, 0.5f });
            return b;
        };
        m_Fire = mkBtn("FIRE", { 0.88f, 0.70f });
        m_Jump = mkBtn("JUMP", { 0.70f, 0.82f });
        m_Fire->onClick = [this] { ++m_FireClicks; if (m_Stick && m_Stick->IsActive()) ++m_FireWhileStick; };

        m_Readout = area.Add<UILabel>("");
        m_Readout->fontSize = 24;
        m_Readout->SetAnchors({ 0.78f, 0.12f }, { 0.78f, 0.12f }, { 0.5f, 0.f });
        m_Readout->alignX = 0.5f;
    }

    void Update(float, LabEnv& env) override {
        if (!m_Stick) return;
        Vec2  a   = m_Stick->GetAxis();
        float mag = std::sqrt(a.x * a.x + a.y * a.y);
        m_MaxMag  = std::max(m_MaxMag, mag);
        m_MaxX = std::max(m_MaxX, std::fabs(a.x));
        m_MaxY = std::max(m_MaxY, std::fabs(a.y));
        m_Axis = a;
        m_InputAxis = env.input->GetVirtualAxis("lab_move");

        bool active = m_Stick->IsActive();
        if (active && !m_WasActive) { ++m_StickGrabs; m_StickId = m_Stick->PointerId(); }
        if (active && m_Stick->PointerId() != m_StickId) ++m_WrongFinger;   // switched fingers
        if (!active && m_WasActive) {
            // The stick let go: its finger must really be up.
            const Pointer* p = env.input->Pointers().Find(m_StickId);
            if (p && p->down) ++m_LostFinger;
        }
        m_WasActive = active;

        bool jump = m_Jump->IsHeld();
        if (jump && !m_JumpWas) { ++m_JumpPresses; if (active) ++m_JumpWhileStick; }
        m_JumpWas = jump;

        m_Readout->text = "axis  x " + Fmt(a.x) + "   y " + Fmt(a.y) + "\n" +
                          std::string(jump ? "JUMP held" : "") + "\nFIRE: " + std::to_string(m_FireClicks);
    }

    StatList Stats() const override {
        return {
            { "current axis", Fmt(m_Axis.x) + ", " + Fmt(m_Axis.y) },
            { "InputManager axis 'lab_move'", Fmt(m_InputAxis.x) + ", " + Fmt(m_InputAxis.y) },
            { "max |axis|", Fmt(m_MaxMag) },
            { "max |x| / |y|", Fmt(m_MaxX) + " / " + Fmt(m_MaxY) },
            { "stick grabs", std::to_string(m_StickGrabs) },
            { "stick switched finger (must be 0)", std::to_string(m_WrongFinger) },
            { "stick dropped a held finger (must be 0)", std::to_string(m_LostFinger) },
            { "FIRE clicks", std::to_string(m_FireClicks) },
            { "FIRE while stick held", std::to_string(m_FireWhileStick) },
            { "JUMP presses", std::to_string(m_JumpPresses) },
            { "JUMP while stick held", std::to_string(m_JumpWhileStick) },
        };
    }

private:
    UIJoystick* m_Stick = nullptr;
    UIButton*   m_Fire = nullptr;
    UIButton*   m_Jump = nullptr;
    UILabel*    m_Readout = nullptr;
    Vec2  m_Axis{}, m_InputAxis{};
    float m_MaxMag = 0.f, m_MaxX = 0.f, m_MaxY = 0.f;
    int   m_StickGrabs = 0, m_WrongFinger = 0, m_LostFinger = 0, m_StickId = -1000;
    int   m_FireClicks = 0, m_FireWhileStick = 0, m_JumpPresses = 0, m_JumpWhileStick = 0;
    bool  m_WasActive = false, m_JumpWas = false;
};

// ── 5. Radial menu ───────────────────────────────────────────────────────────

class RadialTest : public LabTest {
public:
    std::string Name() const override { return "Radial menu"; }
    std::string Instructions() const override {
        return "Press and hold the round \"Items\" button: a ring opens. Without lifting, slide to an "
               "option and release on it. Pick every option once. Then open it and release in the "
               "middle (cancel). Then hold the \"Edge\" button at the right edge (opens after a short "
               "hold) and pick from its fan, and give \"Edge\" one quick tap.";
    }
    std::string Expected() const override {
        return "The option under the finger direction lights up. Release picks exactly that option "
               "(shown below). Release in the middle picks nothing. \"Map\" is disabled and never picked. "
               "The fan opens right at the edge, fully on screen. A quick tap on Edge shows \"Edge: tap\".";
    }

    void Build(UINode& area, LabEnv&) override {
        static const char* kItems[] = { "Sword", "Bow", "Potion", "Bomb", "Shield", "Map" };
        m_Ring = area.Add<UIRadialMenu>();
        m_Ring->name  = "ring";
        m_Ring->label = "Items";
        for (const char* s : kItems) m_Ring->options.push_back({ s, true });
        m_Ring->options[5].enabled = false;   // a disabled slot: must never be picked
        m_Ring->size = { 120.f, 120.f };
        m_Ring->SetAnchors({ 0.4f, 0.5f }, { 0.4f, 0.5f }, { 0.5f, 0.5f });
        m_Ring->onSelect = [this](int i) { ++m_Picks[i]; m_Last = "picked " + m_Ring->options[(size_t)i].label; };
        m_Ring->onCancel = [this] { ++m_Cancels; m_Last = "cancelled"; };
        m_Ring->onTap    = [this] { ++m_Taps; m_Last = "Items: tap"; };

        m_Fan = area.Add<UIRadialMenu>();
        m_Fan->name       = "fan";
        m_Fan->label      = "Edge";
        m_Fan->options    = { { "Up", true }, { "Left", true }, { "Down", true } };
        m_Fan->startAngle = 200.f;   // fan opening to the left: 200° .. 340°
        m_Fan->arc        = 140.f;
        m_Fan->openDelay  = 0.25f;   // a quick tap stays a tap; holding opens the fan
        m_Fan->size       = { 110.f, 110.f };
        m_Fan->SetAnchors({ 1.f, 0.5f }, { 1.f, 0.5f }, { 1.f, 0.5f });
        m_Fan->position   = { -16.f, 0.f };
        m_Fan->onSelect   = [this](int i) { ++m_FanPicks[i]; m_Last = "edge picked " + m_Fan->options[(size_t)i].label; };
        m_Fan->onCancel   = [this] { ++m_Cancels; m_Last = "edge cancelled"; };
        m_Fan->onTap      = [this] { ++m_Taps; m_Last = "Edge: tap"; };

        m_LastLabel = area.Add<UILabel>("");
        m_LastLabel->fontSize = 28;
        m_LastLabel->color    = { 224, 165, 38, 255 };
        m_LastLabel->SetAnchors({ 0.4f, 1.f }, { 0.4f, 1.f }, { 0.5f, 1.f });
        m_LastLabel->position = { 0.f, -20.f };
    }

    void Update(float, LabEnv&) override { if (m_LastLabel) m_LastLabel->text = m_Last; }

    StatList Stats() const override {
        static const char* kItems[] = { "Sword", "Bow", "Potion", "Bomb", "Shield", "Map (disabled, must be 0)" };
        static const char* kFan[]   = { "Up", "Left", "Down" };
        StatList s;
        for (int i = 0; i < 6; ++i) s.push_back({ std::string("pick ") + kItems[i], std::to_string(m_Picks[i]) });
        for (int i = 0; i < 3; ++i) s.push_back({ std::string("edge pick ") + kFan[i], std::to_string(m_FanPicks[i]) });
        s.push_back({ "cancels", std::to_string(m_Cancels) });
        s.push_back({ "taps", std::to_string(m_Taps) });
        s.push_back({ "last", m_Last });
        return s;
    }

private:
    UIRadialMenu* m_Ring = nullptr;
    UIRadialMenu* m_Fan  = nullptr;
    UILabel*      m_LastLabel = nullptr;
    int  m_Picks[6] = {}, m_FanPicks[3] = {}, m_Cancels = 0, m_Taps = 0;
    std::string m_Last = "Hold a round button";
};

// ── 6. Scroll + slider ───────────────────────────────────────────────────────

class ScrollSliderTest : public LabTest {
public:
    std::string Name() const override { return "Scroll + slider"; }
    std::string Instructions() const override {
        return "Drag the list up and down starting ON a row button, and fling it. Then tap one row "
               "without dragging. Drag both sliders, also with two fingers at the same time.";
    }
    std::string Expected() const override {
        return "Dragging scrolls and never clicks the row you started on. A real tap clicks it. "
               "The list keeps gliding a bit after a fling and stops at both ends. Each slider "
               "follows only its own finger.";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* row = AddRow(area, 24.f, Align::Stretch);
        row->fitContent = false;
        row->SetStretch(16.f);

        m_Scroll = row->Add<UIScrollView>();
        m_Scroll->name             = "list";
        m_Scroll->size             = { 340.f, 0.f };
        m_Scroll->useLayout        = true;
        m_Scroll->layout.direction = FlexDirection::Column;
        m_Scroll->layout.spacing   = 8.f;
        m_Scroll->layout.padding   = Edges(8.f);
        m_Scroll->layout.align     = Align::Stretch;
        m_Scroll->scrollY          = m_SavedScroll;
        for (int i = 1; i <= 30; ++i) {
            AddButton(*m_Scroll, "Row " + std::to_string(i), { 0.f, 64.f }, [this, i] {
                ++m_RowClicks;
                if (m_DraggedRecently) ++m_ClicksAfterDrag;
                m_Last = "clicked Row " + std::to_string(i);
            });
        }

        auto* col = AddColumn(*row, 24.f, Align::Stretch);
        col->fitContent = false;
        col->grow = 1.f;
        m_ValA = AddLabel(*col, "", 24);
        m_A = col->Add<UISlider>(0.f, 100.f);
        m_A->name = "slider_a"; m_A->size = { 0.f, 60.f }; m_A->value = m_VA;
        m_A->onChange = [this](float v) { m_VA = v; };
        m_ValB = AddLabel(*col, "", 24);
        m_B = col->Add<UISlider>(0.f, 10.f);
        m_B->name = "slider_b"; m_B->size = { 0.f, 60.f }; m_B->step = 1.f; m_B->value = m_VB;
        m_B->onChange = [this](float v) { m_VB = v; };
        m_LastLabel = AddLabel(*col, "", 26, { 224, 165, 38, 255 });
    }

    void Update(float, LabEnv&) override {
        if (!m_Scroll) return;
        bool drag = m_Scroll->IsDragging();
        if (drag && !m_WasDragging) ++m_Drags;
        // A row click right after a drag (same or next frame) means the drag leaked a click.
        m_DraggedRecently = drag || m_WasDragging;
        m_WasDragging = drag;
        m_SavedScroll = m_Scroll->scrollY;
        m_MaxScroll   = std::max(m_MaxScroll, m_Scroll->scrollY);
        if (m_A->IsDragging() && m_B->IsDragging()) m_BothSliders = true;
        m_ValA->text = "Slider A (0-100): " + Fmt(m_VA, 1);
        m_ValB->text = "Slider B (steps 0-10): " + Fmt(m_VB, 0);
        m_LastLabel->text = m_Last;
    }

    StatList Stats() const override {
        return {
            { "list drags", std::to_string(m_Drags) },
            { "max scroll (units)", Fmt(m_MaxScroll, 0) + " of " + (m_Scroll ? Fmt(m_Scroll->MaxScroll(), 0) : "?") },
            { "row clicks", std::to_string(m_RowClicks) },
            { "row clicks right after a drag (must be 0)", std::to_string(m_ClicksAfterDrag) },
            { "slider A", Fmt(m_VA, 1) },
            { "slider B", Fmt(m_VB, 0) },
            { "both sliders dragged at once", m_BothSliders ? "yes" : "no" },
        };
    }

private:
    UIScrollView* m_Scroll = nullptr;
    UISlider*     m_A = nullptr;
    UISlider*     m_B = nullptr;
    UILabel*      m_ValA = nullptr;
    UILabel*      m_ValB = nullptr;
    UILabel*      m_LastLabel = nullptr;
    std::string   m_Last;
    float m_SavedScroll = 0.f, m_MaxScroll = 0.f, m_VA = 50.f, m_VB = 5.f;
    int   m_Drags = 0, m_RowClicks = 0, m_ClicksAfterDrag = 0;
    bool  m_WasDragging = false, m_DraggedRecently = false, m_BothSliders = false;
};

} // namespace

std::unique_ptr<LabTest> MakeJoystickTest()     { return std::make_unique<JoystickTest>(); }
std::unique_ptr<LabTest> MakeRadialTest()       { return std::make_unique<RadialTest>(); }
std::unique_ptr<LabTest> MakeScrollSliderTest() { return std::make_unique<ScrollSliderTest>(); }

} // namespace Zhenzhu
