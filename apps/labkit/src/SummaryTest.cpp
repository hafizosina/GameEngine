// The summary screen every lab ends with: verdict list, tester note, share / save the report.
#include "LabApp.hpp"
#include "LabTest.hpp"
#include "platform/AndroidBridge.hpp"
#include "ui/widgets/UIScrollView.hpp"
#include "ui/widgets/UITextInput.hpp"
#include <ctime>

namespace Zhenzhu {

namespace {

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

    // Controls first, the verdict list below in its own scroll view: a lab with many screens
    // must not push Share / Save off the bottom.
    void Build(UINode& area, LabEnv& env) override {
        m_Env = &env;
        auto* col = AddColumn(area, 14.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(Edges(24.f, 16.f));
        m_Count = AddLabel(*col, "", 24);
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

        auto* scroll = col->Add<UIScrollView>();
        scroll->grow             = 1.f;
        scroll->name             = "summary_list";
        scroll->useLayout        = true;
        scroll->layout.direction = FlexDirection::Column;
        scroll->layout.align     = Align::Stretch;
        m_List = AddLabel(*scroll, "", 22, kThemeText, true);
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
        m_Count->text = std::to_string(rated) + " of " + std::to_string(n) + " rated, "
                      + std::to_string(broken) + " broken";
        m_List->text  = t;
        m_Status->text = m_StatusText;
    }

    StatList Stats() const override { return {}; }

private:
    std::string FileName() const {
        std::time_t now = std::time(nullptr);
        char b[64];
        std::strftime(b, sizeof(b), "-%Y%m%d-%H%M%S.md", std::localtime(&now));
        return "zhenzhu-" + (m_Env->app ? m_Env->app->slug : std::string("lab")) + b;
    }
    void Share() {
        std::string r = m_Env->report();
        if (AndroidBridge::ShareText((m_Env->app ? m_Env->app->title : std::string("Zhenzhu Lab")) + " report", r)) {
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
    UILabel*    m_Count  = nullptr;
    UILabel*    m_List   = nullptr;
    UILabel*    m_Status = nullptr;
    std::string m_Note, m_StatusText;
};

} // namespace

std::unique_ptr<LabTest> MakeSummaryTest() { return std::make_unique<SummaryTest>(); }

} // namespace Zhenzhu
