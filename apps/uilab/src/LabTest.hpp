#pragma once
#include "LabLog.hpp"
#include "ui/core/UINode.hpp"
#include "ui/widgets/UIButton.hpp"
#include "ui/widgets/UILabel.hpp"
#include "ui/widgets/UIPanel.hpp"
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Zhenzhu {

class InputManager;
class UISystem;
class Window;
class UICanvas;

// What a test can reach while it builds and runs.
struct LabEnv {
    LabLog*       log        = nullptr;
    UINode*       fullscreen = nullptr;   // full-screen layer (ignores the safe area), cleared per test
    InputManager* input      = nullptr;
    UISystem*     ui         = nullptr;
    Window*       window     = nullptr;
    UICanvas*     canvas     = nullptr;   // popups, toasts, Back
    float         uiUpdateMs = 0.f;       // CPU time of the canvas update / render, smoothed
    float         uiRenderMs = 0.f;
    std::function<void(bool)> setDebugLines;   // toggle the canvas layout outlines
    std::function<std::string()>     report;    // current Markdown report
    std::function<std::vector<std::string>()> testNames;
};

// One screen of the lab. Widgets are rebuilt every time the test is shown; counters live in
// the test object, so going back to a test keeps its numbers.
class LabTest {
public:
    virtual ~LabTest() = default;

    virtual std::string Name()         const = 0;   // short, used in the report
    virtual std::string Instructions() const = 0;   // what the tester does
    virtual std::string Expected()     const = 0;   // what should happen
    virtual void        Build(UINode& area, LabEnv& env) = 0;
    virtual void        Update(float /*dt*/, LabEnv& /*env*/) {}
    virtual StatList    Stats() const = 0;
};

std::vector<std::unique_ptr<LabTest>> MakeLabTests();

// One factory per test (tests/*.cpp).
std::unique_ptr<LabTest> MakeDeviceTest();
std::unique_ptr<LabTest> MakeButtonTest();
std::unique_ptr<LabTest> MakeMultiTouchTest();
std::unique_ptr<LabTest> MakeJoystickTest();
std::unique_ptr<LabTest> MakeRadialTest();
std::unique_ptr<LabTest> MakeScrollSliderTest();
std::unique_ptr<LabTest> MakeLayoutTest();
std::unique_ptr<LabTest> MakeTextTest();
std::unique_ptr<LabTest> MakeSliceTest();
std::unique_ptr<LabTest> MakeDragDropTest();
std::unique_ptr<LabTest> MakeScreensTest();
std::unique_ptr<LabTest> MakeTogglesBarsTest();
std::unique_ptr<LabTest> MakeTabsCarouselTest();
std::unique_ptr<LabTest> MakeBigListTest();
std::unique_ptr<LabTest> MakeHudTest();
std::unique_ptr<LabTest> MakeTranslationsTest();
std::unique_ptr<LabTest> MakeRigLabTest();
std::unique_ptr<LabTest> MakeEffectsLabTest();
std::unique_ptr<LabTest> MakeSummaryTest();

// ── Small helpers for building UI in code ───────────────────────────────────

// Color4{} is opaque black; a zero alpha tells widgets to use the theme colour.
inline constexpr Color4 kThemeText = { 0, 0, 0, 0 };

inline std::string Fmt(float v, int decimals = 2) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.*f", decimals, (double)v);
    return b;
}

inline UILabel* AddLabel(UINode& parent, const std::string& text, int fontSize = 0,
                         Color4 color = kThemeText, bool wrap = false) {
    auto* l     = parent.Add<UILabel>(text);
    l->fontSize = fontSize;
    l->color    = color;
    l->wrap     = wrap;
    return l;
}

inline UIButton* AddButton(UINode& parent, const std::string& label, Vec2 size,
                           std::function<void()> onClick = {}) {
    auto* b    = parent.Add<UIButton>(label);
    b->size    = size;
    b->name    = label;
    b->onClick = std::move(onClick);
    return b;
}

inline UINode* AddRow(UINode& parent, float spacing = 12.f, Align align = Align::Center) {
    auto* n = parent.Add<UINode>();
    n->useLayout        = true;
    n->fitContent       = true;
    n->layout.direction = FlexDirection::Row;
    n->layout.spacing   = spacing;
    n->layout.align     = align;
    return n;
}

inline UINode* AddColumn(UINode& parent, float spacing = 12.f, Align align = Align::Start) {
    auto* n = parent.Add<UINode>();
    n->useLayout        = true;
    n->fitContent       = true;
    n->layout.direction = FlexDirection::Column;
    n->layout.spacing   = spacing;
    n->layout.align     = align;
    return n;
}

} // namespace Zhenzhu
