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
#include "ui/widgets/UIScrollView.hpp"
#include "utils/Logger.hpp"
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <memory>
#include <fstream>
#include <utility>

namespace Zhenzhu {

namespace {
    constexpr float  kHeaderH  = 72.f;
    constexpr float  kCardW    = 400.f;
    const Color4     kWorks    = {  60, 186, 111, 255 };
    const Color4     kBroken   = { 217,  83,  79, 255 };
    const Color4     kNeutral  = {  70,  76,  92, 255 };
    const Color4     kDim      = { 154, 163, 178, 255 };
}

LabScene::LabScene(LabApp app, bool selfTest) : m_App(std::move(app)), m_SelfTest(selfTest) {}

// ── Setup ────────────────────────────────────────────────────────────────────

void LabScene::OnEnter() {
    if (m_App.makeTests) m_Tests = m_App.makeTests();
    m_Tests.push_back(MakeSummaryTest());

    m_Env.app    = &m_App;
    m_Env.log    = &m_Log;
    m_Env.canvas = &m_Canvas;
    m_Env.input  = ServiceLocator::Get<InputManager>();
    m_Env.ui     = ServiceLocator::Get<UISystem>();
    m_Env.window = ServiceLocator::Get<Window>();
    m_Env.setDebugLines = [this](bool on) { m_Canvas.debugDraw = on; };
    m_Env.report        = [this] { return MakeReport(); };
    m_Env.testNames     = [this] { return TestNames(); };

    m_Log.SetTitle(m_App.title, m_App.logcatTag);
    m_Log.SetInfo("app", m_App.title);
    m_Log.SetInfo("platform", Platform::IsAndroid ? "Android" : "desktop");
    m_Log.SetInfo("device", AndroidBridge::DeviceInfo());
    m_Log.SetInfo("java bridge", AndroidBridge::IsAvailable() ? "yes" : "no");

    BuildFrame();
    int first = 0;
    if (const char* env = std::getenv((m_App.envPrefix + "_SCREEN").c_str())) first = std::atoi(env);   // jump to a screen
    Show(first);
    if (m_SelfTest) {
        m_Script.Wait(10);
        if (m_App.selfTest) m_App.selfTest(m_Script);
        m_Script.At([this] {
            std::string out = "# " + m_App.title + " self test\n\n";
            for (const auto& r : m_Script.Results()) out += r + "\n";
            out += "\n" + std::to_string(m_Script.Failures()) + " failure(s), "
                 + std::to_string(m_Script.Results().size()) + " checks\n";
            std::ofstream(m_App.slug + "-selftest.txt") << out << "\n" << MakeReport();
            s_Failures = m_Script.Failures();
            LOG_INFO("selftest finished: " + std::to_string(s_Failures) + " failure(s), "
                     + std::to_string(m_Script.Results().size()) + " checks");
            Application::Quit();
        });
    }
    LOG_INFO(m_App.title + " ready (" + std::to_string(m_Tests.size()) + " screens)");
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

    if (m_SelfTest) m_Script.RunStep();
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

} // namespace Zhenzhu
