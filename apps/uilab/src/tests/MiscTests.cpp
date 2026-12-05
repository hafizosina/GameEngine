// Tests 7–8 and the summary: JSON layout, text input, log export.
#include "LabTest.hpp"
#include "platform/AndroidBridge.hpp"
#include "ui/layout/UILayoutLoader.hpp"
#include "ui/widgets/UITextInput.hpp"
#include <ctime>

namespace Zhenzhu {

namespace {

// ── 7. Layout (JSON) ─────────────────────────────────────────────────────────

class LayoutTest : public LabTest {
public:
    std::string Name() const override { return "Layout (JSON)"; }
    std::string Instructions() const override {
        return "This screen is built from config/ui/layout_test.json. Check the toolbar, the side "
               "column, the wrapping tile grid and the anchor strip at the bottom. Toggle "
               "\"Outlines\" to see every box.";
    }
    std::string Expected() const override {
        return "Nothing overlaps or is cut off. Tiles wrap to new lines. In the bottom strip the "
               "labels sit top-left, centre and bottom-right of the LEFT half; the blue box fills the "
               "right half. The Outlines button is in the toolbar.";
    }

    void Build(UINode& area, LabEnv& env) override {
        m_Env = &env;
        UILayoutLoader loader;
        auto root = loader.Load("apps/uilab/config/ui/layout_test.json");
        m_Loaded = root != nullptr;
        if (!root) {
            AddLabel(area, "FAILED to load apps/uilab/config/ui/layout_test.json (see log)", 26,
                     { 217, 83, 79, 255 }, true)->SetStretch(16.f);
            return;
        }
        m_Root = area.AddChild(std::move(root));
        m_Nodes = Count(m_Root);
        for (const char* n : { "tb_back", "tb_menu" })
            if (auto* b = m_Root->Find<UIButton>(n)) b->onClick = [this, n] { m_Last = n; ++m_Clicks; };

        // Outlines toggle lives in the JSON toolbar row, so it never covers the layout under test.
        UINode* bar  = m_Root->FindByName("toolbar");
        auto*   outl = (bar ? bar : m_Root)->Add<UIButton>("Outlines");
        outl->toggle  = true;
        outl->toggled = m_Outlines;
        outl->size    = { 150.f, 60.f };
        outl->onToggle = [this](bool v) { m_Outlines = v; if (m_Env->setDebugLines) m_Env->setDebugLines(v); };
    }

    void Update(float, LabEnv&) override {
        if (!m_Root) return;
        m_Rects.clear();
        for (const char* n : { "toolbar", "sidebar", "grid", "anchors" })
            if (UINode* node = m_Root->FindByName(n)) {
                Rect r = node->ScreenRect();
                m_Rects.push_back({ std::string("rect ") + n,
                                    Fmt(r.x, 0) + ", " + Fmt(r.y, 0) + "  " + Fmt(r.w, 0) + " x " + Fmt(r.h, 0) });
            }
    }

    StatList Stats() const override {
        StatList s = { { "loaded", m_Loaded ? "yes" : "NO" }, { "nodes", std::to_string(m_Nodes) },
                       { "toolbar clicks", std::to_string(m_Clicks) } };
        s.insert(s.end(), m_Rects.begin(), m_Rects.end());
        return s;
    }

private:
    static int Count(const UINode* n) {
        int c = 1;
        for (const auto& ch : n->Children()) c += Count(ch.get());
        return c;
    }
    LabEnv*  m_Env  = nullptr;
    UINode*  m_Root = nullptr;
    bool     m_Loaded = false, m_Outlines = false;
    int      m_Nodes = 0, m_Clicks = 0;
    std::string m_Last;
    StatList m_Rects;
};

// ── 8. Text input ────────────────────────────────────────────────────────────

class TextTest : public LabTest {
public:
    std::string Name() const override { return "Text input"; }
    std::string Instructions() const override {
        return "Tap the field. On the phone a dialog with the keyboard opens: type your name (try an "
               "emoji too) and press OK. Then open it again and press Cancel.";
    }
    std::string Expected() const override {
        return "The keyboard opens, the text shows up in the field after OK, Cancel keeps the old "
               "text, and the game screen comes back full screen (no system bars left over).";
    }

    void Build(UINode& area, LabEnv&) override {
        auto* col = AddColumn(area, 18.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(Edges(24.f, 24.f));
        AddLabel(*col, "Your name:", 26);
        m_Field = col->Add<UITextInput>("Tap to type");
        m_Field->name        = "field";
        m_Field->size        = { 0.f, 72.f };
        m_Field->text        = m_Text;
        m_Field->dialogTitle = "Type your name";
        m_Field->maxLength   = 40;
        m_Field->onChange    = [this](const std::string& t) { m_Text = t; ++m_Changes; };
        m_Field->onSubmit    = [this](const std::string& t) { m_Text = t; ++m_Submits; };
        m_Echo = AddLabel(*col, "", 26, { 224, 165, 38, 255 });
    }

    void Update(float, LabEnv&) override {
        if (!m_Field) return;
        bool f = m_Field->IsFocused();
        if (f && !m_WasFocused) ++m_Focuses;
        m_WasFocused = f;
        m_Echo->text = "Received: \"" + m_Text + "\"";
    }

    StatList Stats() const override {
        return {
            { "text bridge", AndroidBridge::IsAvailable() ? "Android dialog" : "desktop keyboard" },
            { "focus count", std::to_string(m_Focuses) },
            { "changes", std::to_string(m_Changes) },
            { "submits", std::to_string(m_Submits) },
            { "text", "\"" + m_Text + "\" (" + std::to_string(m_Text.size()) + " bytes)" },
        };
    }

private:
    UITextInput* m_Field = nullptr;
    UILabel*     m_Echo  = nullptr;
    std::string  m_Text;
    int  m_Focuses = 0, m_Changes = 0, m_Submits = 0;
    bool m_WasFocused = false;
};

// ── Summary ──────────────────────────────────────────────────────────────────

class SummaryTest : public LabTest {
public:
    std::string Name() const override { return "Summary"; }
    std::string Instructions() const override {
        return "Check the list: every test should have Works or Broken. Optionally type a note about "
               "anything odd. Then tap \"Share log\" and send it to Claude (or paste it into the chat). "
               "\"Save to Downloads\" keeps a copy on the phone.";
    }
    std::string Expected() const override {
        return "The share sheet opens with the report as text. Save shows where the file went.";
    }

    void Build(UINode& area, LabEnv& env) override {
        m_Env = &env;
        auto* col = AddColumn(area, 14.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(Edges(24.f, 16.f));
        m_List = AddLabel(*col, "", 22, kThemeText, true);
        auto* note = col->Add<UITextInput>("Note for Claude (optional)");
        note->size        = { 0.f, 64.f };
        note->text        = m_Note;
        note->maxLength   = 300;
        note->dialogTitle = "Note for Claude";
        note->onChange    = [this](const std::string& t) { m_Note = t; m_Env->log->SetNote(t); };

        auto* row = AddRow(*col, 16.f);
        auto* share = AddButton(*row, "Share log", { 220.f, 72.f }, [this] { Share(); });
        share->color = { 60, 186, 111, 255 };
        AddButton(*row, "Save to Downloads", { 280.f, 72.f }, [this] { Save(); });
        m_Status = AddLabel(*col, m_StatusText, 22, { 224, 165, 38, 255 }, true);
    }

    void Update(float, LabEnv& env) override {
        if (!m_List) return;
        std::string t;
        int rated = 0, broken = 0, n = 0;
        for (const auto& name : env.testNames()) {
            if (name == Name()) continue;
            std::string v = env.log->Verdict(name);
            ++n;
            if (!v.empty()) ++rated;
            if (v == "Broken") ++broken;
            t += (v.empty() ? "  -  " : (v == "Works" ? "  ok  " : "  XX  ")) + name
               + (v.empty() ? "   (not rated)" : "   " + v) + "\n";
        }
        m_List->text = std::to_string(rated) + " of " + std::to_string(n) + " rated, "
                     + std::to_string(broken) + " broken\n\n" + t;
        m_Status->text = m_StatusText;
    }

    StatList Stats() const override { return {}; }

private:
    static std::string FileName() {
        std::time_t now = std::time(nullptr);
        char b[64];
        std::strftime(b, sizeof(b), "zhenzhu-uilab-%Y%m%d-%H%M%S.md", std::localtime(&now));
        return b;
    }
    void Share() {
        std::string r = m_Env->report();
        if (AndroidBridge::ShareText("Zhenzhu UI Lab report", r)) {
            m_StatusText = "Share sheet opened (" + std::to_string(r.size()) + " bytes).";
        } else {
            m_StatusText = "No share sheet on this platform: saved instead -> " + AndroidBridge::SaveToDownloads(FileName(), r);
        }
        m_Env->log->Event("summary: share pressed");
    }
    void Save() {
        std::string where = AndroidBridge::SaveToDownloads(FileName(), m_Env->report());
        m_StatusText = where.empty() ? "Save FAILED (see logcat)" : "Saved: " + where;
        m_Env->log->Event("summary: saved to " + where);
    }

    LabEnv*     m_Env    = nullptr;
    UILabel*    m_List   = nullptr;
    UILabel*    m_Status = nullptr;
    std::string m_Note, m_StatusText;
};

} // namespace

std::unique_ptr<LabTest> MakeLayoutTest()  { return std::make_unique<LayoutTest>(); }
std::unique_ptr<LabTest> MakeTextTest()    { return std::make_unique<TextTest>(); }
std::unique_ptr<LabTest> MakeSummaryTest() { return std::make_unique<SummaryTest>(); }

std::vector<std::unique_ptr<LabTest>> MakeLabTests() {
    std::vector<std::unique_ptr<LabTest>> t;
    t.push_back(MakeDeviceTest());
    t.push_back(MakeButtonTest());
    t.push_back(MakeMultiTouchTest());
    t.push_back(MakeJoystickTest());
    t.push_back(MakeRadialTest());
    t.push_back(MakeScrollSliderTest());
    t.push_back(MakeLayoutTest());
    t.push_back(MakeTextTest());
    t.push_back(MakeSliceTest());
    t.push_back(MakeDragDropTest());
    t.push_back(MakeScreensTest());
    t.push_back(MakeTogglesBarsTest());
    t.push_back(MakeTabsCarouselTest());
    t.push_back(MakeBigListTest());
    t.push_back(MakeHudTest());
    t.push_back(MakeTranslationsTest());
    t.push_back(MakeRigLabTest());
    t.push_back(MakeEffectsLabTest());
    t.push_back(MakeSummaryTest());
    return t;
}

} // namespace Zhenzhu
