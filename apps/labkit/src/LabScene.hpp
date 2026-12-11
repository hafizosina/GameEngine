#pragma once
#include "LabApp.hpp"
#include "LabLog.hpp"
#include "LabScript.hpp"
#include "LabTest.hpp"
#include "scene/Scene.hpp"
#include "ui/core/UICanvas.hpp"
#include <memory>
#include <vector>

namespace Zhenzhu {

class UIScrollView;

// One lab app's frame: one screen per test with an instruction card, Works / Broken verdict
// buttons, live measurements, and a summary screen that exports the report. Which screens and
// which self-test come from the LabApp (UI Lab: apps/uilab, Anim Lab: apps/animlab).
//
// --selftest: runs the app's LabScript with synthetic fingers (PointerTracker::PushRaw), checks
// the measurements, writes <slug>-selftest.txt and quits. Exit code = number of failures.
class LabScene : public Scene {
public:
    LabScene(LabApp app, bool selfTest = false);

    void OnEnter() override;
    void OnExit() override;
    void Update(float dt) override;
    void Render() override {}
    void RenderUI() override;
    bool HandleBack() override;
    Registry* GetRegistry() override { return nullptr; }

    static int SelfTestFailures() { return s_Failures; }

private:
    friend class LabScript;

    void BuildFrame();
    void Show(int index);
    void SetVerdict(const std::string& v);
    void LogPointerEvents();
    std::string MakeReport();
    std::vector<std::string> TestNames() const;
    LabTest& CurrentTest() { return *m_Tests[(size_t)m_Current]; }
    const LabTest& CurrentTest() const { return *m_Tests[(size_t)m_Current]; }

    LabApp   m_App;
    UICanvas m_Canvas;
    LabLog   m_Log;
    LabEnv   m_Env;
    LabScript m_Script{ *this };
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

    bool              m_SelfTest = false;
    static inline int s_Failures = 0;
};

} // namespace Zhenzhu
