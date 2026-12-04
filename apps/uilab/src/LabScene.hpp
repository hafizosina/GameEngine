#pragma once
#include "LabLog.hpp"
#include "LabTest.hpp"
#include "scene/Scene.hpp"
#include "ui/core/UICanvas.hpp"
#include <deque>
#include <functional>
#include <memory>
#include <vector>

namespace Zhenzhu {

class UIScrollView;

// The UI Lab: one screen per test with an instruction card, Works / Broken verdict buttons,
// live measurements, and a summary screen that exports the report.
//
// --selftest: drives the same screens with synthetic fingers (PointerTracker::PushRaw), checks
// the measurements, writes uilab-selftest.txt and quits. Exit code = number of failures.
class LabScene : public Scene {
public:
    explicit LabScene(bool selfTest = false);

    void OnEnter() override;
    void OnExit() override;
    void Update(float dt) override;
    void Render() override {}
    void RenderUI() override;
    bool HandleBack() override;
    Registry* GetRegistry() override { return nullptr; }

    static int SelfTestFailures() { return s_Failures; }

private:
    void BuildFrame();
    void Show(int index);
    void SetVerdict(const std::string& v);
    void LogPointerEvents();
    std::string MakeReport();
    std::vector<std::string> TestNames() const;

    // ── self test ──
    void        BuildSelfTest();
    void        RunSelfTestStep();
    Vec2        CenterOf(const std::string& name);
    std::string StatOf(const std::string& key) const;
    void        Touch(int id, int phase, Vec2 uiPos);
    void        Expect(const std::string& what, const std::string& key, const std::string& want);
    void        ExpectTrue(const std::string& what, bool ok, const std::string& detail);

    UICanvas m_Canvas;
    LabLog   m_Log;
    LabEnv   m_Env;
    std::vector<std::unique_ptr<LabTest>> m_Tests;
    int      m_Current = 0;

    UILabel*      m_Title      = nullptr;
    UILabel*      m_Instr      = nullptr;
    UILabel*      m_Expected   = nullptr;
    UILabel*      m_Stats      = nullptr;
    UIButton*     m_Works      = nullptr;
    UIButton*     m_Broken     = nullptr;
    UIButton*     m_Prev       = nullptr;
    UIButton*     m_Next       = nullptr;
    UIScrollView* m_Card       = nullptr;
    UINode*       m_Area       = nullptr;
    UINode*       m_FullLayer  = nullptr;

    bool                               m_SelfTest = false;
    std::deque<std::function<void()>>  m_Script;
    std::vector<std::string>           m_Results;
    Vec2                               m_DragStart{};
    std::string                        m_TapRow;
    static inline int                  s_Failures = 0;
};

} // namespace Zhenzhu
