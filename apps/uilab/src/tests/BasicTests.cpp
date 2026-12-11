// Tests 1–3: device & safe area, buttons, raw multi-touch.
#include "UiLabTests.hpp"
#include "core/Window.hpp"
#include "input/InputManager.hpp"
#include "platform/AndroidBridge.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/UISystem.hpp"
#include "ui/style/UITheme.hpp"
#include <algorithm>
#include <map>
#include <set>

namespace Zhenzhu {

namespace {

const Color4 kPalette[] = {
    {  61, 123, 217, 255 }, { 224, 165,  38, 255 }, {  60, 186, 111, 255 }, { 217,  83,  79, 255 },
    { 160,  98, 220, 255 }, {  40, 190, 200, 255 }, { 230, 120, 170, 255 }, { 150, 150, 150, 255 },
};
Color4 PaletteFor(int id) { return kPalette[(id < 0 ? 7 : id) % 8]; }

// ── 1. Device & safe area ────────────────────────────────────────────────────

// Yellow frame drawn exactly on the safe area of the full screen.
class SafeFrame : public UINode {
public:
    void Render(const UIContext& ctx) override {
        const Edges& s = ctx.safeInsets;
        Rect r = { s.left, s.top, ctx.screenSize.x - s.Horizontal(), ctx.screenSize.y - s.Vertical() };
        ctx.renderer->DrawRectLines({ r.x + 2.f, r.y + 2.f, r.w - 4.f, r.h - 4.f }, 4.f, { 255, 215, 0, 230 });
    }
};

class DeviceTest : public LabTest {
public:
    std::string Name() const override { return "Device & safe area"; }
    std::string Instructions() const override {
        return "Look at the four white corner marks: they belong in the real corners of the screen. "
               "The yellow frame is the safe area. If your phone has a notch or camera hole, the frame "
               "must go around it, and all panels of this app must stay inside the frame.";
    }
    std::string Expected() const override {
        return "Corner marks touch the physical corners (maybe cut by rounded corners). "
               "Nothing of the app's panels is hidden under the notch / camera hole. "
               "Text is sharp, not blurry.";
    }

    void Build(UINode& area, LabEnv& env) override {
        m_Env = &env;
        if (m_Device.empty()) m_Device = AndroidBridge::DeviceInfo();

        auto* col = AddColumn(area, 14.f, Align::Start);
        col->SetStretch(24.f);
        col->fitContent = false;
        AddLabel(*col, "Corners & safe area", 34);
        auto* info = AddLabel(*col, "", 22, {154, 163, 178, 255}, true);
        info->alignSelf = Align::Stretch;
        m_Info = info;
        AddLabel(*col, "Sharp text check: The quick brown fox jumps over the lazy dog 0123456789", 20);
        AddLabel(*col, "Small text (16): readable?", 16);

        // Corner marks on the full-screen layer.
        auto mark = [&](Vec2 corner) {
            for (int i = 0; i < 2; ++i) {
                auto* bar = env.fullscreen->Add<UIPanel>();
                bar->blocksInput     = false;
                bar->cornerRadius    = 0.f;
                bar->backgroundColor = { 255, 255, 255, 235 };
                bar->size            = (i == 0) ? Vec2{ 70.f, 8.f } : Vec2{ 8.f, 70.f };
                bar->SetAnchors(corner);
            }
        };
        env.fullscreen->Add<SafeFrame>();
        mark({0.f, 0.f}); mark({1.f, 0.f}); mark({0.f, 1.f}); mark({1.f, 1.f});
    }

    void Update(float, LabEnv&) override {
        if (m_Info) m_Info->text = "Device: " + m_Device;
    }

    StatList Stats() const override {
        StatList s;
        if (!m_Env) return s;
        int w = m_Env->window->GetWidth(), h = m_Env->window->GetHeight();
        SafeArea sa = m_Env->window->GetSafeArea();
        Vec2 ui = m_Env->ui->GetScreenSize();
        s.push_back({ "device", m_Device });
        s.push_back({ "screen", std::to_string(w) + " x " + std::to_string(h) + " px" });
        s.push_back({ "UI size", Fmt(ui.x, 0) + " x " + Fmt(ui.y, 0) + " units" });
        s.push_back({ "UI scale", Fmt(m_Env->ui->GetScale(), 3) + " px/unit" });
        s.push_back({ "safe insets px (l,t,r,b)", std::to_string(sa.left) + ", " + std::to_string(sa.top)
                      + ", " + std::to_string(sa.right) + ", " + std::to_string(sa.bottom) });
        s.push_back({ "UI update / render (CPU ms)", Fmt(m_Env->uiUpdateMs, 2) + " / " + Fmt(m_Env->uiRenderMs, 2) });
        return s;
    }

private:
    LabEnv*     m_Env  = nullptr;
    UILabel*    m_Info = nullptr;
    std::string m_Device;
};

// ── 2. Buttons ───────────────────────────────────────────────────────────────

class ButtonTest : public LabTest {
public:
    std::string Name() const override { return "Buttons"; }
    std::string Instructions() const override {
        return "1) Tap \"Tap me\" a few times.\n"
               "2) Press \"Tap me\", slide your finger far off it, then release.\n"
               "3) Hold \"Hold me\" for one second.\n"
               "4) Keep \"Repeat +\" pressed.\n"
               "5) Tap \"Toggle\" and \"Disabled\".\n"
               "6) Press A and B at the same time with two fingers.\n"
               "7) Tap the tiny button.";
    }
    std::string Expected() const override {
        return "Taps count once each. Sliding off and releasing does NOT count (\"slide-off cancels\" "
               "goes up instead). Hold fires once after ~0.5 s. Repeat counts up while held. "
               "Disabled never counts. A+B both light up together. The tiny button is easy to hit.";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* col = AddColumn(area, 18.f, Align::Start);
        col->SetStretch(24.f);
        col->fitContent = false;

        auto* r1 = AddRow(*col, 14.f);
        m_Tap = AddButton(*r1, "Tap me", { 170.f, 72.f }, [this] { ++m_TapClicks; m_Last = "Tap me: click"; });
        m_Tap->onHeldChanged = [this](bool h) { if (h && !m_TapWasHeld) ++m_TapPresses; m_TapWasHeld = h; };
        auto* hold = AddButton(*r1, "Hold me", { 170.f, 72.f }, [this] { ++m_HoldClicks; m_Last = "Hold me: click"; });
        hold->onLongPress = [this] { ++m_LongPresses; m_Last = "Hold me: LONG PRESS"; };
        auto* rep = AddButton(*r1, "Repeat +", { 170.f, 72.f }, [this] { ++m_Repeat; m_Last = "Repeat: " + std::to_string(m_Repeat); });
        rep->repeatInterval = 0.12f;

        auto* r2 = AddRow(*col, 14.f);
        auto* tog = AddButton(*r2, "Toggle", { 170.f, 72.f });
        tog->toggle   = true;
        tog->toggled  = m_Toggled;
        tog->onToggle = [this](bool v) { m_Toggled = v; ++m_Toggles; m_Last = std::string("Toggle: ") + (v ? "ON" : "off"); };
        auto* dis = AddButton(*r2, "Disabled", { 170.f, 72.f }, [this] { ++m_DisabledClicks; m_Last = "Disabled clicked (BUG)"; });
        dis->enabled = false;
        auto* tiny = AddButton(*r2, "tiny", { 44.f, 30.f }, [this] { ++m_TinyClicks; m_Last = "tiny: click"; });
        tiny->fontSize = 14;

        auto* r3 = AddRow(*col, 40.f);
        m_A = AddButton(*r3, "A", { 220.f, 110.f }, [this] { m_Last = "A: click"; });
        m_B = AddButton(*r3, "B", { 220.f, 110.f }, [this] { m_Last = "B: click"; });
        m_A->fontSize = m_B->fontSize = 40;

        m_LastLabel = AddLabel(*col, "", 26, { 224, 165, 38, 255 });
        m_Built = true;
    }

    void Update(float, LabEnv&) override {
        if (!m_Built) return;
        bool both = m_A->IsHeld() && m_B->IsHeld();
        if (both && !m_BothWas) { ++m_Simultaneous; m_Last = "A + B held together"; }
        m_BothWas = both;
        m_LastLabel->text = m_Last;
    }

    StatList Stats() const override {
        return {
            { "Tap me presses", std::to_string(m_TapPresses) },
            { "Tap me clicks", std::to_string(m_TapClicks) },
            { "slide-off cancels", std::to_string(std::max(0, m_TapPresses - m_TapClicks)) },
            { "long presses", std::to_string(m_LongPresses) },
            { "Hold me clicks (short taps)", std::to_string(m_HoldClicks) },
            { "repeat count", std::to_string(m_Repeat) },
            { "toggle state", m_Toggled ? "ON" : "off" },
            { "toggles", std::to_string(m_Toggles) },
            { "disabled clicks (must be 0)", std::to_string(m_DisabledClicks) },
            { "A+B together", std::to_string(m_Simultaneous) },
            { "tiny clicks", std::to_string(m_TinyClicks) },
        };
    }

private:
    bool      m_Built = false;
    UIButton* m_Tap = nullptr;
    UIButton* m_A = nullptr;
    UIButton* m_B = nullptr;
    UILabel*  m_LastLabel = nullptr;
    std::string m_Last = "Press something";
    int  m_TapPresses = 0, m_TapClicks = 0, m_LongPresses = 0, m_HoldClicks = 0, m_Repeat = 0;
    int  m_Toggles = 0, m_DisabledClicks = 0, m_Simultaneous = 0, m_TinyClicks = 0;
    bool m_Toggled = false, m_TapWasHeld = false, m_BothWas = false;
};

// ── 3. Multi-touch ───────────────────────────────────────────────────────────

// Captures every finger that lands on it and draws it.
class TouchPad : public UINode {
public:
    struct Finger { Vec2 start, pos; };
    std::map<int, Finger> fingers;
    int maxSimultaneous = 0, downs = 0, cancels = 0;
    std::set<int> idsSeen;

    TouchPad() { interactable = true; }

    bool OnPointerDown(const PointerEvent& e, const UIContext&) override {
        fingers[e.id] = { e.pos, e.pos };
        ++downs;
        idsSeen.insert(e.id);
        maxSimultaneous = std::max(maxSimultaneous, (int)fingers.size());
        return true;
    }
    void OnPointerMove(const PointerEvent& e, const UIContext&) override {
        auto it = fingers.find(e.id);
        if (it != fingers.end()) it->second.pos = e.pos;
    }
    void OnPointerUp(const PointerEvent& e, const UIContext&) override { fingers.erase(e.id); }
    void OnPointerCancel(const PointerEvent& e, const UIContext&) override { fingers.erase(e.id); ++cancels; }

    void Render(const UIContext& ctx) override {
        ctx.renderer->DrawRectRounded(m_ScreenRect, 12.f, { 27, 30, 38, 255 });
        if (fingers.empty())
            ctx.renderer->DrawTextAligned(ctx.theme->GetFont(), "Touch here with several fingers",
                                          m_ScreenRect, 28.f, 1.f, ctx.theme->TextSecondary());
        for (const auto& [id, f] : fingers) {
            Color4 c = PaletteFor(id);
            ctx.renderer->DrawLine(f.start, f.pos, 3.f, { c.r, c.g, c.b, 120 });
            ctx.renderer->DrawCircle(f.pos, 62.f, { c.r, c.g, c.b, 150 });
            ctx.renderer->DrawCircleLines(f.pos, 62.f, 3.f, { 255, 255, 255, 200 });
            ctx.renderer->DrawTextAligned(ctx.theme->GetFont(), std::to_string(id),
                                          { f.pos.x - 60.f, f.pos.y - 60.f, 120.f, 120.f }, 40.f, 1.f,
                                          { 255, 255, 255, 255 });
        }
        ctx.renderer->DrawTextAligned(ctx.theme->GetFont(),
            "fingers now: " + std::to_string(fingers.size()) + "   max: " + std::to_string(maxSimultaneous),
            { m_ScreenRect.x + 16.f, m_ScreenRect.y + 10.f, m_ScreenRect.w, 30.f }, 24.f, 1.f,
            ctx.theme->TextPrimary(), 0.f, 0.f);
    }
};

class MultiTouchTest : public LabTest {
public:
    std::string Name() const override { return "Multi-touch"; }
    std::string Instructions() const override {
        return "Put 1, then 2, 3, 4, 5 fingers on the dark pad. Move them around. "
               "Lift them in a random order (not the same order you put them down).";
    }
    std::string Expected() const override {
        return "Each finger gets its own coloured circle with its id. A circle always stays under its "
               "own finger, also after other fingers lift. Circles vanish with their finger.";
    }
    void Build(UINode& area, LabEnv&) override {
        m_Pad = area.Add<TouchPad>();
        m_Pad->SetStretch(16.f);
        if (m_Saved.downs) { m_Pad->maxSimultaneous = m_Saved.max; m_Pad->downs = m_Saved.downs;
                             m_Pad->cancels = m_Saved.cancels; m_Pad->idsSeen = m_Saved.ids; }
    }
    void Update(float, LabEnv&) override {
        if (!m_Pad) return;
        std::string now;
        for (const auto& [id, f] : m_Pad->fingers) now += (now.empty() ? "" : ",") + std::to_string(id);
        m_Saved = { m_Pad->maxSimultaneous, m_Pad->downs, m_Pad->cancels, m_Pad->idsSeen, now };
    }
    StatList Stats() const override {
        std::string ids;
        for (int id : m_Saved.ids) ids += (ids.empty() ? "" : ",") + std::to_string(id);
        return {
            { "max fingers at once", std::to_string(m_Saved.max) },
            { "finger downs", std::to_string(m_Saved.downs) },
            { "cancelled by system", std::to_string(m_Saved.cancels) },
            { "pointer ids seen", ids.empty() ? "-" : ids },
            { "fingers on pad now", m_Saved.now.empty() ? "-" : m_Saved.now },
        };
    }
private:
    struct Saved { int max = 0, downs = 0, cancels = 0; std::set<int> ids; std::string now; };
    TouchPad* m_Pad = nullptr;
    Saved     m_Saved;
};

} // namespace

std::unique_ptr<LabTest> MakeDeviceTest()     { return std::make_unique<DeviceTest>(); }
std::unique_ptr<LabTest> MakeButtonTest()     { return std::make_unique<ButtonTest>(); }
std::unique_ptr<LabTest> MakeMultiTouchTest() { return std::make_unique<MultiTouchTest>(); }

} // namespace Zhenzhu
