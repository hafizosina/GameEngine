#include <chrono>
#include "LabScene.hpp"
#include "core/Application.hpp"
#include "core/ServiceLocator.hpp"
#include "core/Window.hpp"
#include "input/InputManager.hpp"
#include "platform/AndroidBridge.hpp"
#include "platform/Platform.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/UISystem.hpp"
#include "ui/screens/UIPopupLayer.hpp"
#include "ui/widgets/UIRadialMenu.hpp"
#include "ui/widgets/UIScrollView.hpp"
#include "utils/Logger.hpp"
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <memory>
#include <fstream>

namespace Zhenzhu {

namespace {
    constexpr float  kHeaderH  = 72.f;
    constexpr float  kCardW    = 400.f;
    const Color4     kWorks    = {  60, 186, 111, 255 };
    const Color4     kBroken   = { 217,  83,  79, 255 };
    const Color4     kNeutral  = {  70,  76,  92, 255 };
    const Color4     kDim      = { 154, 163, 178, 255 };
}

LabScene::LabScene(bool selfTest) : m_SelfTest(selfTest) {}

// ── Setup ────────────────────────────────────────────────────────────────────

void LabScene::OnEnter() {
    m_Tests = MakeLabTests();

    m_Env.log    = &m_Log;
    m_Env.canvas = &m_Canvas;
    m_Env.input  = ServiceLocator::Get<InputManager>();
    m_Env.ui     = ServiceLocator::Get<UISystem>();
    m_Env.window = ServiceLocator::Get<Window>();
    m_Env.setDebugLines = [this](bool on) { m_Canvas.debugDraw = on; };
    m_Env.report        = [this] { return MakeReport(); };
    m_Env.testNames     = [this] { return TestNames(); };

    m_Log.SetInfo("app", "Zhenzhu UI Lab");
    m_Log.SetInfo("platform", Platform::IsAndroid ? "Android" : "desktop");
    m_Log.SetInfo("device", AndroidBridge::DeviceInfo());
    m_Log.SetInfo("java bridge", AndroidBridge::IsAvailable() ? "yes" : "no");

    BuildFrame();
    int first = 0;
    if (const char* env = std::getenv("UILAB_SCREEN")) first = std::atoi(env);   // jump to a screen
    Show(first);
    if (m_SelfTest) BuildSelfTest();
    LOG_INFO("UI Lab ready (" + std::to_string(m_Tests.size()) + " screens)");
}

void LabScene::OnExit() {
    m_Canvas.RemoveAllChildren();
    m_Tests.clear();
}

void LabScene::BuildFrame() {
    m_Canvas.useLayout        = true;
    m_Canvas.layout.direction = FlexDirection::Column;
    m_Canvas.layout.spacing   = 10.f;
    m_Canvas.layout.padding   = Edges(12.f);
    m_Canvas.layout.align     = Align::Stretch;

    // Header: ◀ title ▶
    auto* header = m_Canvas.Add<UIPanel>();
    header->size             = { 0.f, kHeaderH };
    header->useLayout        = true;
    header->layout.direction = FlexDirection::Row;
    header->layout.spacing   = 12.f;
    header->layout.padding   = Edges(6.f);
    header->layout.align     = Align::Center;
    m_Prev  = AddButton(*header, "< Back", { 130.f, 60.f }, [this] { Show(m_Current - 1); });
    m_Title = AddLabel(*header, "", 30);
    m_Title->grow   = 1.f;
    m_Title->alignX = 0.5f;
    m_Next  = AddButton(*header, "Next >", { 130.f, 60.f }, [this] { Show(m_Current + 1); });

    // Body: instruction card | test area
    auto* body = m_Canvas.Add<UINode>();
    body->grow             = 1.f;
    body->useLayout        = true;
    body->layout.direction = FlexDirection::Row;
    body->layout.spacing   = 12.f;
    body->layout.align     = Align::Stretch;

    auto* card = body->Add<UIPanel>();
    card->size = { kCardW, 0.f };
    m_Card = card->Add<UIScrollView>();
    m_Card->SetStretch(0.f);
    m_Card->useLayout        = true;
    m_Card->layout.direction = FlexDirection::Column;
    m_Card->layout.spacing   = 10.f;
    m_Card->layout.padding   = Edges(14.f);
    m_Card->layout.align     = Align::Stretch;

    AddLabel(*m_Card, "WHAT TO DO", 18, kDim);
    m_Instr = AddLabel(*m_Card, "", 22, kThemeText, true);
    AddLabel(*m_Card, "SHOULD HAPPEN", 18, kDim);
    m_Expected = AddLabel(*m_Card, "", 22, kThemeText, true);
    auto* verdict = AddRow(*m_Card, 10.f);
    m_Works  = AddButton(*verdict, "Works",  { 175.f, 64.f }, [this] { SetVerdict("Works"); });
    m_Broken = AddButton(*verdict, "Broken", { 175.f, 64.f }, [this] { SetVerdict("Broken"); });
    AddLabel(*m_Card, "MEASURED", 18, kDim);
    m_Stats = AddLabel(*m_Card, "", 18, kDim, true);

    m_Area = body->Add<UINode>();
    m_Area->grow = 1.f;

    // Full-screen layer (corner marks etc.): outside the layout and the safe area, on top.
    m_FullLayer = m_Canvas.Add<UINode>();
    m_FullLayer->ignoreLayout   = true;
    m_FullLayer->ignoreSafeArea = true;
    m_FullLayer->SetStretch(0.f);
    m_Env.fullscreen = m_FullLayer;
}

void LabScene::Show(int index) {
    if (index < 0 || index >= (int)m_Tests.size()) return;
    if (m_Area) m_Log.SetStats(m_Tests[(size_t)m_Current]->Name(), m_Tests[(size_t)m_Current]->Stats());

    m_Current = index;
    LabTest& t = *m_Tests[(size_t)index];
    m_Area->RemoveAllChildren();
    m_FullLayer->RemoveAllChildren();
    m_Canvas.Popups().RemoveAllChildren();   // a test's open popups don't follow to the next test
    m_Canvas.debugDraw = false;
    m_Card->scrollY    = 0.f;

    bool summary = (index == (int)m_Tests.size() - 1);
    m_Title->text    = std::to_string(index + 1) + "/" + std::to_string(m_Tests.size()) + "  " + t.Name();
    m_Instr->text    = t.Instructions();
    m_Expected->text = t.Expected();
    m_Works->visible = m_Broken->visible = !summary;
    m_Prev->enabled  = index > 0;
    m_Next->enabled  = !summary;

    t.Build(*m_Area, m_Env);
    m_Log.Event("screen " + std::to_string(index + 1) + ": " + t.Name());
}

void LabScene::SetVerdict(const std::string& v) {
    m_Log.SetVerdict(m_Tests[(size_t)m_Current]->Name(), v);
    m_Log.SetStats(m_Tests[(size_t)m_Current]->Name(), m_Tests[(size_t)m_Current]->Stats());
}

std::vector<std::string> LabScene::TestNames() const {
    std::vector<std::string> n;
    for (const auto& t : m_Tests) n.push_back(t->Name());
    return n;
}

std::string LabScene::MakeReport() {
    // Only the current screen's widgets exist: refresh its numbers, others were saved on leave.
    m_Log.SetStats(m_Tests[(size_t)m_Current]->Name(), m_Tests[(size_t)m_Current]->Stats());
    auto names = TestNames();
    names.pop_back();   // the summary has no result
    return m_Log.Report(names);
}

// ── Frame ────────────────────────────────────────────────────────────────────

void LabScene::Update(float dt) {
    auto* renderer = ServiceLocator::Get<Renderer2D>();
    UIContext ctx  = m_Env.ui->MakeContext(renderer, m_Env.input);

    auto t0 = std::chrono::steady_clock::now();
    m_Canvas.Update(ctx, dt);
    float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    m_Env.uiUpdateMs += (ms - m_Env.uiUpdateMs) * 0.05f;
    LogPointerEvents();
    if constexpr (!Platform::IsAndroid) {
        if (IsKeyPressed(KEY_ESCAPE)) HandleBack();   // desktop: Escape = Android Back
    }

    LabTest& t = *m_Tests[(size_t)m_Current];
    t.Update(dt, m_Env);

    std::string stats;
    for (const auto& [k, v] : t.Stats()) stats += k + ": " + v + "\n";
    m_Stats->text = stats;

    std::string v = m_Log.Verdict(t.Name());
    m_Works->color  = (v == "Works")  ? kWorks  : kNeutral;
    m_Broken->color = (v == "Broken") ? kBroken : kNeutral;

    if (m_SelfTest) RunSelfTestStep();
}

void LabScene::RenderUI() {
    auto* renderer = ServiceLocator::Get<Renderer2D>();
    UIContext ctx  = m_Env.ui->MakeContext(renderer, m_Env.input);
    renderer->DrawRect({ 0.f, 0.f, ctx.screenSize.x, ctx.screenSize.y }, ctx.theme->Background());
    auto t0 = std::chrono::steady_clock::now();
    m_Canvas.Render(ctx);
    float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    m_Env.uiRenderMs += (ms - m_Env.uiRenderMs) * 0.05f;
}

bool LabScene::HandleBack() {
    if (m_Canvas.HandleBack()) {        // a popup or a screen stack of the current test
        m_Log.Event("Back: handled by the test's UI");
        return true;
    }
    if (m_Current == 0) return false;   // quit
    Show(m_Current - 1);
    return true;
}

void LabScene::LogPointerEvents() {
    const PointerTracker& pt = m_Env.input->Pointers();
    for (const PointerEvent& e : pt.Events()) {
        if (e.phase == PointerPhase::Move) continue;   // too many; travel is logged on Up
        std::string who = e.isMouse ? "mouse" : "finger " + std::to_string(e.id);
        std::string pos = "(" + Fmt(e.pos.x, 0) + ", " + Fmt(e.pos.y, 0) + ")";
        switch (e.phase) {
            case PointerPhase::Down: {
                const Pointer* p = pt.Find(e.id);
                m_Log.Event(who + " down at " + pos + (p && p->owner ? "  [taken by UI]" : "  [free]")
                            + "  fingers=" + std::to_string(pt.DownCount()));
                break;
            }
            case PointerPhase::Up:
                m_Log.Event(who + " up   at " + pos + "  travel=" + Fmt(e.Travel(), 0)
                            + " held=" + Fmt(e.heldTime) + "s");
                break;
            case PointerPhase::Cancel:
                m_Log.Event(who + " CANCEL at " + pos);
                break;
            default: break;
        }
    }
}

// ── Self test ────────────────────────────────────────────────────────────────
//
// Steps run one per frame. Synthetic fingers go through PointerTracker::PushRaw, the same
// entry the Android input hook uses, so dispatch, capture and the widgets run for real.

namespace {
enum { kDown = 0, kMove = 1, kUp = 2 };
constexpr float kFxSpacing = 150.f;   // Effects Lab: coin spacing on the stage (EffectsLabTest.cpp kSpacing)
}

Vec2 LabScene::CenterOf(const std::string& name) {
    UINode* n = m_Canvas.FindByName(name);
    if (!n) { ExpectTrue("find node '" + name + "'", false, "not found"); return {}; }
    Rect r = n->ScreenRect();
    return { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
}

std::string LabScene::StatOf(const std::string& key) const {
    for (const auto& [k, v] : m_Tests[(size_t)m_Current]->Stats())
        if (k == key) return v;
    return "<no stat " + key + ">";
}

void LabScene::Touch(int id, int phase, Vec2 p) {
    float s = m_Env.ui->GetScale();
    PointerPhase ph = phase == kDown ? PointerPhase::Down : phase == kMove ? PointerPhase::Move : PointerPhase::Up;
    m_Env.input->Pointers().PushRaw({ id, ph, p.x * s, p.y * s });
}

void LabScene::ExpectTrue(const std::string& what, bool ok, const std::string& detail) {
    if (!ok) ++s_Failures;
    std::string line = std::string(ok ? "PASS  " : "FAIL  ") + m_Tests[(size_t)m_Current]->Name()
                     + ": " + what + (detail.empty() ? "" : "  (" + detail + ")");
    m_Results.push_back(line);
    if (ok) LOG_INFO("selftest " + line); else LOG_ERROR("selftest " + line);
}

void LabScene::Expect(const std::string& what, const std::string& key, const std::string& want) {
    std::string got = StatOf(key);
    ExpectTrue(what, got == want, key + " = " + got + (got == want ? "" : ", want " + want));
}

void LabScene::RunSelfTestStep() {
    if (m_Script.empty()) return;
    auto step = std::move(m_Script.front());
    m_Script.pop_front();
    step();
}

void LabScene::BuildSelfTest() {
    auto& S    = m_Script;
    auto wait  = [&S](int frames) { for (int i = 0; i < frames; ++i) S.push_back([] {}); };
    auto at    = [&S](std::function<void()> fn) { S.push_back(std::move(fn)); };
    auto go    = [&, this](int i) { at([this, i] { Show(i); }); wait(3); };
    // Finger helpers resolve positions when the step runs (after layout).
    auto down  = [&, this](int id, std::string node, Vec2 off = {}) {
        at([this, id, node, off] { Touch(id, kDown, CenterOf(node) + off); }); };
    auto move  = [&, this](int id, std::string node, Vec2 off) {
        at([this, id, node, off] { Touch(id, kMove, CenterOf(node) + off); }); };
    auto up    = [&, this](int id, std::string node, Vec2 off = {}) {
        at([this, id, node, off] { Touch(id, kUp, CenterOf(node) + off); }); };
    // UILAB_SHOTS=1: save a screenshot at this point (visual checks of popups / transitions).
    auto shot  = [&](std::string file) {
        at([file] { if (std::getenv("UILAB_SHOTS")) TakeScreenshot(("shot_" + file + ".png").c_str()); }); };
    // Drag finger `id` from one node to another (pick up, cross the slop, glide, release).
    auto drag  = [&, this](int id, std::string from, std::string to) {
        down(id, from); wait(2); move(id, from, { 30.f, 0.f }); wait(2);
        at([this, id, to] { Touch(id, kMove, CenterOf(to)); }); wait(2);
        at([this, id, to] { Touch(id, kUp, CenterOf(to)); }); wait(4); };

    wait(10);

    // 2. Buttons
    go(1);
    down(0, "Tap me"); wait(2); up(0, "Tap me"); wait(3);
    at([this] { Expect("tap clicks once", "Tap me clicks", "1"); });
    down(0, "Tap me"); wait(2); move(0, "Tap me", { 0.f, 260.f }); wait(2); up(0, "Tap me", { 0.f, 260.f }); wait(3);
    at([this] { Expect("slide-off does not click", "Tap me clicks", "1"); });
    at([this] { Expect("slide-off counted as cancel", "slide-off cancels", "1"); });
    down(0, "A"); down(1, "B"); wait(3);
    at([this] { Expect("A and B held at the same time", "A+B together", "1"); });
    up(1, "B"); wait(1); up(0, "A"); wait(3);
    down(0, "Hold me"); wait(45); up(0, "Hold me"); wait(3);
    at([this] { Expect("long press fires", "long presses", "1"); });
    at([this] { Expect("long press is not also a click", "Hold me clicks (short taps)", "0"); });
    down(0, "Disabled"); wait(2); up(0, "Disabled"); wait(3);
    at([this] { Expect("disabled never clicks", "disabled clicks (must be 0)", "0"); });

    // 3. Multi-touch: 5 fingers, lift out of order
    go(2);
    for (int i = 0; i < 5; ++i) {
        float x = -300.f + 150.f * (float)i;
        at([this, i, x] { Rect r = m_Area->ScreenRect();
                          Touch(10 + i, kDown, { r.x + r.w * 0.5f + x, r.y + r.h * 0.5f }); });
    }
    wait(3);
    at([this] { Expect("5 fingers tracked", "max fingers at once", "5"); });
    for (int id : { 12, 10, 14 })
        at([this, id] { Rect r = m_Area->ScreenRect();
                        Touch(id, kUp, { r.x + r.w * 0.5f - 300.f + 150.f * (float)(id - 10), r.y + r.h * 0.5f }); });
    wait(3);
    at([this] { Expect("right fingers remain after out-of-order lifts", "fingers on pad now", "11,13"); });
    for (int id : { 11, 13 })
        at([this, id] { Rect r = m_Area->ScreenRect();
                        Touch(id, kUp, { r.x + r.w * 0.5f - 300.f + 150.f * (float)(id - 10), r.y + r.h * 0.5f }); });
    wait(3);
    at([this] { Expect("pad empty after all lifts", "fingers on pad now", "-"); });

    // 4. Joystick + buttons
    go(3);
    down(0, "joy_zone"); wait(2); move(0, "joy_zone", { 120.f, 0.f }); wait(3);
    at([this] { Expect("stick full right", "current axis", "1.00, 0.00"); });
    at([this] { Expect("axis published to InputManager", "InputManager axis 'lab_move'", "1.00, 0.00"); });
    down(1, "FIRE"); wait(2); up(1, "FIRE"); wait(3);
    at([this] { Expect("FIRE works while stick held", "FIRE while stick held", "1"); });
    at([this] { Expect("stick unaffected by FIRE finger", "current axis", "1.00, 0.00"); });
    move(0, "joy_zone", { 0.f, -120.f }); wait(3);
    at([this] { Expect("stick follows its own finger", "current axis", "0.00, -1.00"); });
    up(0, "joy_zone", { 0.f, -120.f }); wait(3);
    at([this] { Expect("stick resets on release", "current axis", "0.00, 0.00"); });
    at([this] { Expect("no finger switching", "stick switched finger (must be 0)", "0"); });
    // Gameplay "free" pointers (fire / aim in the game): the stick finger is never free; a tap on
    // empty space is, and aim goes to it.
    const Vec2 kEmpty = { 0.f, -250.f };      // above FIRE, below the readout
    down(0, "joy_zone");
    at([this] { Vec2 a; auto& P = m_Env.input->Pointers();
                ExpectTrue("stick finger is not a free press", !P.FreePressed(), "");
                ExpectTrue("aim ignores the stick finger",
                           !P.FreeAimScreenPos(a) || P.HasMouse(), "aim found a pointer"); });
    down(1, "FIRE", kEmpty);
    at([this, kEmpty] { Vec2 sp, a; auto& P = m_Env.input->Pointers();
                        Vec2 want = (CenterOf("FIRE") + kEmpty) * m_Env.ui->GetScale();
                        ExpectTrue("tap on empty space is a free press", P.FreePressed(&sp), "");
                        bool aimOk = P.FreeAimScreenPos(a) && std::fabs(a.x - want.x) < 1.f
                                                           && std::fabs(a.y - want.y) < 1.f;
                        ExpectTrue("aim goes to the free finger", aimOk,
                                   "aim " + std::to_string((int)a.x) + "," + std::to_string((int)a.y)
                                   + " want " + std::to_string((int)want.x) + "," + std::to_string((int)want.y)); });
    up(1, "FIRE", kEmpty); up(0, "joy_zone"); wait(3);

    // 5. Radial menu. Angles: 0 = up, clockwise; a full ring centres option 0 on "up",
    //    so 6 options sit every 60° — aim at slice centres, never at an edge.
    go(4);
    const Vec2 kPotion = { 103.9f, 60.f };    // 120° at 120 units → option 2 "Potion"
    down(0, "ring"); wait(3); move(0, "ring", kPotion); wait(3);
    at([this] { auto* r = dynamic_cast<UIRadialMenu*>(m_Canvas.FindByName("ring"));
                ExpectTrue("ring opens and highlights the slice under the finger",
                           r && r->IsOpen() && r->Highlighted() == 2,
                           "highlight " + std::to_string(r ? r->Highlighted() : -9) + ", want 2"); });
    up(0, "ring", kPotion); wait(3);
    at([this] { Expect("release picks that option", "last", "picked Potion"); });
    const Vec2 kMap = { -103.9f, -60.f };     // 300° → option 5 "Map" (disabled)
    down(0, "ring"); wait(3); move(0, "ring", kMap); wait(2); up(0, "ring", kMap); wait(3);
    at([this] { Expect("disabled option is never picked", "pick Map (disabled, must be 0)", "0"); });
    down(0, "ring"); wait(3); move(0, "ring", { 10.f, 5.f }); wait(2); up(0, "ring", { 10.f, 5.f }); wait(3);
    at([this] { std::string c = StatOf("cancels");
                ExpectTrue("release in centre cancels", c == "2", "cancels = " + c + " (disabled slot + centre), want 2"); });
    down(0, "fan"); wait(2); up(0, "fan"); wait(3);
    at([this] { Expect("quick tap is a tap", "taps", "1"); });
    // The fan spans 200°..340° (opens to the left of the right-edge button); 270° = "Left".
    down(0, "fan"); wait(25); move(0, "fan", { -120.f, 0.f }); wait(3); up(0, "fan", { -120.f, 0.f }); wait(3);
    at([this] { Expect("edge fan picks the middle option", "edge pick Left", "1"); });

    // 6. Scroll: dragging from a row scrolls and never clicks it; a tap clicks
    go(5);
    // Row positions change while scrolling: keep the finger path relative to where it started.
    at([this] { m_DragStart = CenterOf("Row 2"); Touch(0, kDown, m_DragStart); });
    for (int i = 1; i <= 6; ++i)
        at([this, i] { Touch(0, kMove, m_DragStart + Vec2{ 0.f, -40.f * (float)i }); });
    at([this] { Touch(0, kUp, m_DragStart + Vec2{ 0.f, -240.f }); });
    wait(60);
    at([this] { Expect("drag did not click the row", "row clicks", "0"); });
    at([this] { std::string s = StatOf("max scroll (units)");
                ExpectTrue("list scrolled", s.rfind("0 ", 0) != 0, s); });
    // Tap a row that is fully visible now.
    at([this] {
        Rect list = m_Canvas.FindByName("list")->ScreenRect();
        m_TapRow.clear();
        for (int i = 1; i <= 30 && m_TapRow.empty(); ++i) {
            std::string n = "Row " + std::to_string(i);
            Rect r = m_Canvas.FindByName(n)->ScreenRect();
            if (r.y >= list.y && r.y + r.h <= list.y + list.h) m_TapRow = n;
        }
        ExpectTrue("a row is visible", !m_TapRow.empty(), m_TapRow);
    });
    at([this] { if (!m_TapRow.empty()) Touch(0, kDown, CenterOf(m_TapRow)); }); wait(2);
    at([this] { if (!m_TapRow.empty()) Touch(0, kUp, CenterOf(m_TapRow)); }); wait(3);
    at([this] { Expect("tap clicks a row", "row clicks", "1"); });

    // 9. Texture fill: textures load, mode buttons switch, textured buttons click
    go(8);
    at([this] { Expect("starts on 9-slice", "mode", "nine_slice"); });
    down(0, "mode_Tile"); wait(2); up(0, "mode_Tile"); wait(3);
    at([this] { Expect("mode button switches", "mode", "tile"); });
    at([this] { Expect("debug slice texture loaded", "texture slice_debug", "48x48"); });
    at([this] { Expect("gold slice texture loaded", "texture panel_gold", "96x96"); });
    down(0, "Play"); wait(2); up(0, "Play"); wait(3);
    at([this] { Expect("textured button clicks", "Play clicks", "1"); });

    // 10. Drag & drop
    go(9);
    drag(0, "item_Sword", "slot_weapon");
    at([this] { Expect("drop into an accepting slot", "weapon slot", "Sword"); });
    drag(0, "item_Gem", "slot_weapon");
    at([this] { Expect("wrong kind is refused", "returned", "1"); });
    at([this] { Expect("refused item does not land", "weapon slot", "Sword"); });
    drag(0, "item_Bow", "slot_weapon");
    at([this] { Expect("full one-item slot swaps", "weapon slot", "Bow"); });
    at([this] { Expect("swap counted", "swaps", "1"); });
    // Two fingers, two potions, at the same time.
    down(0, "item_Potion"); down(1, "item_Potion2"); wait(2);
    move(0, "item_Potion", { 30.f, 0.f }); move(1, "item_Potion2", { 30.f, 0.f }); wait(2);
    at([this] { Touch(0, kMove, CenterOf("slot_belt")); Touch(1, kMove, CenterOf("slot_belt") + Vec2{ 40.f, 0.f }); }); wait(2);
    at([this] { Touch(0, kUp, CenterOf("slot_belt")); Touch(1, kUp, CenterOf("slot_belt") + Vec2{ 40.f, 0.f }); }); wait(4);
    at([this] { Expect("two fingers drag at once", "max at once", "2"); });
    at([this] { Expect("both potions on the belt", "belt", "2"); });
    drag(0, "item_Bomb", "slot_trash");
    at([this] { Expect("trash removes the item", "trashed", "1"); });

    // 11. Screens & popups
    go(10);
    at([this] { Expect("starts at one screen", "screen depth", "1"); });
    down(0, "push_slide_1"); wait(2); up(0, "push_slide_1"); wait(25);
    at([this] { Expect("push adds a screen", "screen depth", "2"); });
    at([this] { Expect("pushed screen is on top", "top screen", "Screen 2"); });
    at([this] { HandleBack(); }); wait(25);
    at([this] { Expect("Back pops the screen", "screen depth", "1"); });
    at([this] { Expect("Back stays on this test", "screen depth", "1"); ExpectTrue("Back does not leave the test", m_Current == 10, "current " + std::to_string(m_Current)); });
    down(0, "open_confirm"); wait(2); up(0, "open_confirm"); wait(20);
    shot("confirm");
    at([this] { Expect("Confirm opens a popup", "popups open", "1"); });
    down(0, "dlg_yes"); wait(2); up(0, "dlg_yes"); wait(20);
    at([this] { Expect("Confirm returns yes", "last result", "yes"); });
    at([this] { Expect("popup closed after answer", "popups open", "0"); });
    down(0, "push_slide_1"); wait(2); up(0, "push_slide_1"); wait(6);
    shot("slide_mid");
    wait(19);
    down(0, "open_alert"); wait(2); up(0, "open_alert"); wait(20);
    at([this] { HandleBack(); }); wait(20);
    at([this] { Expect("Back closes the popup first", "popups open", "0"); });
    at([this] { Expect("...and leaves the screen", "screen depth", "2"); });
    down(0, "open_choice"); wait(2); up(0, "open_choice"); wait(20);
    at([this] { Touch(0, kDown, { 30.f, 30.f }); }); wait(2);
    at([this] { Touch(0, kUp,   { 30.f, 30.f }); }); wait(20);
    at([this] { Expect("backdrop tap cancels", "last result", "choice cancelled"); });
    down(0, "open_locked"); wait(2); up(0, "open_locked"); wait(20);
    at([this] { HandleBack(); }); wait(20);
    at([this] { Expect("locked popup ignores Back", "popups open", "1"); });
    down(0, "dlg_ok"); wait(2); up(0, "dlg_ok"); wait(20);
    at([this] { Expect("locked popup closes by its button", "popups open", "0"); });
    for (int i = 0; i < 5; ++i) { down(0, "toast_one"); wait(1); up(0, "toast_one"); wait(2); }
    wait(10);
    shot("toasts");
    at([this] { Expect("at most 3 toasts at once", "toasts on screen", "3"); });

    // 12. Toggles & bars
    go(11);
    down(0, "tg_Music"); wait(2); up(0, "tg_Music"); wait(3);
    at([this] { Expect("tap turns a switch off", "music", "off"); });
    down(0, "tg_Hard mode"); wait(2); move(0, "tg_Hard mode", { 0.f, 200.f }); wait(2); up(0, "tg_Hard mode", { 0.f, 200.f }); wait(3);
    at([this] { Expect("slide-off does not toggle", "hard mode", "off"); });
    down(0, "Hit"); wait(2); up(0, "Hit"); wait(70);
    at([this] { Expect("Hit lowers HP", "hp", "85/100"); });
    at([this] { Expect("HP bar reaches the value", "hp drawn", "85"); });

    // 13. Tabs & carousel
    go(12);
    down(0, "tab_About"); wait(2); up(0, "tab_About"); wait(3);
    at([this] { Expect("tab switches", "tab", "1"); });
    down(0, "tab_Carousel"); wait(2); up(0, "tab_Carousel"); wait(3);
    // Swipe left starting ON the Play button: page changes, Play must not fire.
    down(0, "play_1"); wait(2);
    move(0, "play_1", { -40.f, 0.f }); wait(1);
    move(0, "play_1", { -250.f, 0.f }); wait(1);
    up(0, "play_1", { -420.f, 0.f }); wait(45);
    at([this] { Expect("swipe goes to the next page", "page", "1"); });
    at([this] { Expect("swiping over Play does not press it", "plays", "0"); });
    down(0, "carousel_dots", { 13.f, 0.f }); wait(2); up(0, "carousel_dots", { 13.f, 0.f }); wait(45);
    at([this] { Expect("dot tap jumps to page 3", "page", "2"); });
    down(0, "shop_list"); wait(2);
    move(0, "shop_list", { 0.f, -40.f }); wait(1);
    move(0, "shop_list", { 0.f, -220.f }); wait(1);
    up(0, "shop_list", { 0.f, -220.f }); wait(30);
    at([this] { ExpectTrue("vertical drag scrolls the inner list", std::atof(StatOf("shop list scroll").c_str()) > 50.f, "scroll " + StatOf("shop list scroll")); });
    at([this] { Expect("...and the page stays", "page", "2"); });
    at([this] { Expect("...and no item was bought", "shop buys", "0"); });

    // 14. Big list
    go(13);
    at([this] { ExpectTrue("only visible rows are built", std::atoi(StatOf("list nodes created").c_str()) <= 20, StatOf("list nodes created")); });
    down(0, "Jump to 500"); wait(2); up(0, "Jump to 500"); wait(4);
    at([this] { int f = std::atoi(StatOf("list first visible").c_str());
                ExpectTrue("jump shows row 500", f >= 490 && f <= 500, "first visible " + std::to_string(f)); });
    down(0, "big_list"); wait(2); up(0, "big_list"); wait(3);
    at([this] { ExpectTrue("tap reports the row under the finger", StatOf("last row tapped").rfind("#50", 0) == 0, StatOf("last row tapped")); });
    at([this] { ExpectTrue("still few nodes after jumping", std::atoi(StatOf("list nodes created").c_str()) <= 20, StatOf("list nodes created")); });

    // 15. HUD
    go(14);
    down(0, "cd_dash"); wait(2); up(0, "cd_dash"); wait(3);
    at([this] { Expect("cooldown button clicks", "dash used", "1"); });
    at([this] { Expect("cooldown starts", "dash cooling", "yes"); });
    down(0, "cd_dash"); wait(2); up(0, "cd_dash"); wait(3);
    at([this] { Expect("tap during cooldown is blocked", "dash used", "1"); });
    at([this] { Expect("blocked tap counted", "dash taps blocked", "1"); });
    for (int i = 0; i < 3; ++i) { down(0, "badge_plus"); wait(1); up(0, "badge_plus"); wait(2); }
    at([this] { Expect("badge counts", "badge", "3"); });
    down(0, "badge_clear"); wait(1); up(0, "badge_clear"); wait(2);
    at([this] { Expect("badge hides at 0", "badge", "hidden"); });
    down(0, "tap_area"); down(1, "tap_area", { 80.f, 40.f }); wait(2);
    up(0, "tap_area"); up(1, "tap_area", { 80.f, 40.f }); wait(4);
    shot("hud");
    at([this] { Expect("each tap floats a text", "floating texts", "2"); });

    // 16. Translations & text
    go(15);
    at([this] { Expect("English text from the language file", "title", "Translations"); });
    down(0, "lang_id"); wait(2); up(0, "lang_id"); wait(3);
    at([this] { Expect("ID switches every label", "title", "Terjemahan"); });
    at([this] { Expect("parameters survive the switch", "coins text", "Kamu punya 120 koin"); });
    at([this] { Expect("missing key falls back to English", "fallback", "This line exists only in English (fallback)"); });
    down(0, "lang_en"); wait(2); up(0, "lang_en"); wait(3);
    at([this] { Expect("back to English", "title", "Translations"); });
    down(0, "width_slider", { 170.f, 0.f }); wait(2);
    move(0, "width_slider", { 0.f, 0.f }); wait(1);
    move(0, "width_slider", { -170.f, 0.f }); wait(2);
    up(0, "width_slider", { -170.f, 0.f }); wait(4);
    shot("text");
    at([this] { ExpectTrue("narrow box shrinks the font", std::atoi(StatOf("shrink font (one line)").c_str()) < 30,
                           StatOf("shrink font (one line)")); });
    at([this] { ExpectTrue("wrapped box shrinks too", std::atoi(StatOf("shrink font (wrapped)").c_str()) < 30,
                           StatOf("shrink font (wrapped)")); });

    // 17. Rig Lab: skeleton from JSON, deterministic pose, events, step / pause / bones
    go(16);
    at([this] { Expect("skeleton loads from JSON", "skeleton", "6 bones, 6 slots, 1 animations, 1 ik"); });
    at([this] { Expect("hand bone world position at t=0.5 s", "hand @ 0.5 s", "59.9, -139.6"); });
    at([this] { Expect("both figures draw every part", "meshes drawn", "12"); });
    wait(100);   // > one 1.2 s loop at 60 fps, or several frames' worth at any rate
    at([this] { std::string n = StatOf("land events");
                ExpectTrue("land event fired", std::atoi(n.c_str()) >= 1, "land events = " + n); });
    at([this] { Expect("land fires exactly once per pass", "land events", StatOf("land expected")); });
    shot("rig");
    down(0, "rig_play"); wait(2); up(0, "rig_play"); wait(3);
    at([this] { Expect("Pause stops the animation", "playing", "no"); });
    down(0, "rig_step"); wait(2); up(0, "rig_step"); wait(3);
    at([this] { Expect("Step advances one 1/60 s frame", "last step (s)", "0.0167"); });
    down(0, "rig_bones"); wait(2); up(0, "rig_bones"); wait(3);
    at([this] { Expect("Bones toggles the overlay", "bones overlay", "off"); });
    shot("rig_nobones");
    // Stage 4 (animation still paused): IK target dragged with the pointer, bend flip, stretch,
    // procedural squash. Pointer positions come from the main figure's skeleton space through
    // the view's mapping, so the checks hold at any window size.
    auto rigPoint = [this](Vec2 skel) {
        Vec2 o{};
        std::sscanf(StatOf("figure origin (ui)").c_str(), "%f, %f", &o.x, &o.y);
        const float k = (float)std::atof(StatOf("ui per unit").c_str());
        return Vec2{ o.x + skel.x * k, o.y + skel.y * k };
    };
    auto rigDrag = [&, rigPoint](Vec2 from, Vec2 to) {
        at([this, rigPoint, from] { Touch(0, kDown, rigPoint(from)); }); wait(2);
        at([this, rigPoint, from, to] { Touch(0, kMove, rigPoint({ (from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f })); }); wait(2);
        at([this, rigPoint, to] { Touch(0, kMove, rigPoint(to)); }); wait(2);
        at([this, rigPoint, to] { Touch(0, kUp, rigPoint(to)); }); wait(3);
    };
    auto handOnTarget = [this](const std::string& what) {
        const std::string e = StatOf("hand error (units)");
        ExpectTrue(what, std::atof(e.c_str()) < 0.5, "hand error " + e + " units, want < 0.5");
    };
    auto elbowBefore = std::make_shared<std::string>();
    const Vec2 kNear = { 30.f, -105.f }, kFar = { 95.f, -105.f };
    at([this] { Expect("IK starts off", "ik", "off"); });
    down(0, "rig_ik"); wait(2); up(0, "rig_ik"); wait(3);
    at([this] { Expect("IK button turns IK on", "ik", "on"); });
    rigDrag({ 0.f, -60.f }, kNear);
    at([this, kNear] {
        Vec2 t{};
        std::sscanf(StatOf("ik target (skeleton)").c_str(), "%f, %f", &t.x, &t.y);
        ExpectTrue("dragged target lands under the pointer (skeleton space)",
                   std::fabs(t.x - kNear.x) < 0.5f && std::fabs(t.y - kNear.y) < 0.5f,
                   "target " + StatOf("ik target (skeleton)") + ", want 30.0, -105.0");
    });
    at([handOnTarget] { handOnTarget("hand reaches a reachable target"); });
    at([this] { Expect("no stretch while reachable", "arm stretch", "1.000"); });
    at([this, elbowBefore] { *elbowBefore = StatOf("elbow side"); });
    shot("rig_ik");
    down(0, "rig_bend"); wait(2); up(0, "rig_bend"); wait(3);
    at([this, elbowBefore] {
        const std::string now = StatOf("elbow side");
        ExpectTrue("Bend flips the elbow to the other side", now != *elbowBefore && now != "straight"
                   && *elbowBefore != "straight", "elbow " + *elbowBefore + " -> " + now);
    });
    at([handOnTarget] { handOnTarget("hand stays on the target after the flip"); });
    shot("rig_ik_bend");
    rigDrag(kNear, kFar);
    at([handOnTarget] { handOnTarget("out-of-reach target is reached with stretch"); });
    at([this] { const std::string s = StatOf("arm stretch");
                ExpectTrue("arm stretches to reach it", std::atof(s.c_str()) > 1.05, "arm stretch " + s); });
    shot("rig_ik_stretch");
    down(0, "rig_ik"); wait(2); up(0, "rig_ik"); wait(3);
    at([this] { Expect("IK button turns IK off", "ik", "off"); });
    at([this] { Expect("without IK the arm is not stretched", "arm stretch", "1.000"); });
    down(0, "rig_squash"); wait(2); up(0, "rig_squash"); wait(2);
    at([this] { const std::string s = StatOf("squash");
                ExpectTrue("Squash starts a procedural squash", std::atof(s.c_str()) > 0.1, "squash " + s); });
    at([this] { Expect("squash keeps the area (sx * sy = 1)", "squash area", "1.0000"); });
    shot("rig_squash");
    wait(150);
    at([this] { const std::string s = StatOf("squash");
                ExpectTrue("squash springs back to rest", std::fabs(std::atof(s.c_str())) < 0.01, "squash " + s); });

    // 18. Effects Lab: tween core + effect components through RenderSystem2D. Effects run on real
    //     frame time, so the waits below are generous (a 0.2 s flash is ~12 frames at 60 fps).
    go(17);
    at([this] { Expect("coin texture loads", "coin texture", "64x64"); });
    at([this] { Expect("every easing hits 0 and 1 exactly", "ease endpoints exact", "17/17"); });
    at([this] { Expect("monotonic easings never go back", "ease monotonic", "12/12"); });
    at([this] { Expect("shake is deterministic per seed and rests at 0", "shake replay",
                       "same, other seed differs, rests at 0"); });
    at([this] { Expect("three coins drawn", "sprites drawn", "3"); });
    down(0, "fx_stage", { -kFxSpacing, 0.f }); wait(1);
    at([this] { Expect("tap flashes the coin", "flashing now", "1"); });
    up(0, "fx_stage", { -kFxSpacing, 0.f }); wait(1);
    at([this] { Expect("the flash is drawn", "flashes drawn", "1"); });
    wait(30);
    at([this] { Expect("the flash ends once", "flashes ended", "1"); });
    at([this] { Expect("...and is removed", "flashing now", "0"); });
    for (float x : { -kFxSpacing, 0.f, kFxSpacing }) {
        down(0, "fx_stage", { x, 0.f }); wait(1); up(0, "fx_stage", { x, 0.f });
    }
    wait(1);
    shot("fx_flash");
    at([this] { Expect("each coin flashes on its own", "coin taps", "4"); });
    wait(30);
    at([this] { Expect("every flash ends exactly once", "flashes ended", "4"); });
    down(0, "fx_stage", { kFxSpacing * 0.5f, 80.f }); wait(1); up(0, "fx_stage", { kFxSpacing * 0.5f, 80.f }); wait(2);
    at([this] { Expect("a tap between coins flashes nothing", "coin taps", "4"); });
    down(0, "fx_fade_out"); wait(1); up(0, "fx_fade_out"); wait(40);
    at([this] { Expect("fade out reaches 0 and stays", "alpha (middle coin)", "0.00"); });
    down(0, "fx_fade_in"); wait(1); up(0, "fx_fade_in"); wait(40);
    at([this] { Expect("fade in returns to 1", "alpha (middle coin)", "1.00"); });
    down(0, "fx_blink"); wait(1); up(0, "fx_blink"); wait(5);
    at([this] { Expect("blink runs", "blinking", "yes"); });
    wait(80);
    at([this] { Expect("blink ends", "blinking", "no"); });
    at([this] { Expect("blink ends visible", "blink ended visible", "yes"); });
    down(0, "fx_pop"); wait(1); up(0, "fx_pop"); wait(3);
    at([this] { Expect("pop runs (render-only transform)", "popping", "yes"); });
    wait(40);
    at([this] { Expect("pop is removed at the end", "popping", "no"); });
    down(0, "fx_shake"); wait(1); up(0, "fx_shake"); wait(3);
    shot("fx_shake");
    at([this] { ExpectTrue("shake adds trauma", std::atof(StatOf("shake trauma").c_str()) > 0.f,
                           "trauma " + StatOf("shake trauma")); });
    at([this] { Expect("shake bounded by maxOffset", "shake within limit", "yes"); });
    wait(120);
    at([this] { Expect("shake decays to zero", "shake trauma", "0.00"); });
    at([this] { Expect("...and the stage is back at rest", "shake offset", "0.0, 0.0"); });
    shot("fx_rest");

    // Done
    at([this] {
        std::string out = "# UI Lab self test\n\n";
        for (const auto& r : m_Results) out += r + "\n";
        out += "\n" + std::to_string(s_Failures) + " failure(s), " + std::to_string(m_Results.size()) + " checks\n";
        std::ofstream("uilab-selftest.txt") << out << "\n" << MakeReport();
        LOG_INFO("selftest finished: " + std::to_string(s_Failures) + " failure(s)");
        Application::Quit();
    });
}

} // namespace Zhenzhu
