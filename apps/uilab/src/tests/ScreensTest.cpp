// Test 10: screens, popups, dialogs, toasts and the Back button.
#include "UiLabTests.hpp"
#include "ui/core/UICanvas.hpp"
#include "ui/screens/UIDialog.hpp"
#include "ui/screens/UIPopupLayer.hpp"
#include "ui/screens/UIScreen.hpp"
#include "ui/screens/UIToast.hpp"

namespace Zhenzhu {

namespace {

const Color4 kDim = { 154, 163, 178, 255 };
const Color4 kScreenColors[] = {
    { 40, 70, 120, 255 }, { 110, 60, 120, 255 }, { 50, 110, 80, 255 }, { 130, 80, 40, 255 },
};

class ScreensTest;

// One demo page: shows its number and lets you go deeper.
class DemoScreen : public UIScreen {
public:
    DemoScreen(ScreensTest& t, int number);
    bool OnBack() override;
    int  number;
    bool trapBack = false;     // "Back is blocked on this screen" switch
private:
    ScreensTest& m_Test;
};

class ScreensTest : public LabTest {
public:
    std::string Name() const override { return "Screens & popups"; }
    std::string Instructions() const override {
        return "In the box: push screens with each transition, then use the PHONE's Back gesture "
               "to go back one at a time. Open each dialog and answer it, also with Back and by "
               "tapping the dark area. Open 'Stacked' and close both. Tap 'Toast' many times.";
    }
    std::string Expected() const override {
        return "Screens slide or fade smoothly; during a slide nothing is clickable. Back closes "
               "the top popup first, then pops a screen, then goes to the previous lab test - the "
               "app never quits from here. 'Locked' ignores Back and the dark area. At most 3 "
               "toasts show; tapping one hides it.";
    }

    void Build(UINode& area, LabEnv& env) override {
        m_Env = &env;
        auto* row = AddRow(area, 16.f, Align::Stretch);
        row->fitContent = false;
        row->SetStretch(10.f);

        // Left: the screen stack in a framed box.
        auto* frame = row->Add<UIPanel>();
        frame->grow       = 1.f;
        frame->drawBorder = true;
        m_Stack = frame->Add<UIScreenStack>();
        m_Stack->onChanged = [this](int) { ++m_Changes; };
        m_Stack->Push(std::make_unique<DemoScreen>(*this, 1), ScreenTransition::None);

        // Right: dialogs and toasts.
        auto* side = AddColumn(*row, 10.f, Align::Stretch);
        side->fitContent = false;
        side->size = { 300.f, 0.f };
        AddLabel(*side, "POPUPS", 18, kDim);
        UICanvas& canvas = *env.canvas;
        AddButton(*side, "Confirm", { 0.f, 60.f }, [this, &canvas] {
            UIDialog::Confirm(canvas, "Delete save?", "This cannot be undone. Your progress in slot 2 "
                              "will be lost.", [this](bool ok) { m_Result = ok ? "yes" : "cancel"; ++m_Results; },
                              "Delete", "Keep");
        })->name = "open_confirm";
        AddButton(*side, "Alert", { 0.f, 60.f }, [this, &canvas] {
            UIDialog::Alert(canvas, "Level up!", "You reached level 5. New skills are unlocked.",
                            [this] { m_Result = "alert closed"; ++m_Results; });
        })->name = "open_alert";
        AddButton(*side, "Choice", { 0.f, 60.f }, [this, &canvas] {
            UIDialog::Choice(canvas, "Pick a class", { "Warrior", "Ranger", "Mage" }, [this](int i) {
                static const char* names[] = { "Warrior", "Ranger", "Mage" };
                m_Result = i < 0 ? "choice cancelled" : names[i];
                ++m_Results;
            });
        })->name = "open_choice";
        AddButton(*side, "Stacked", { 0.f, 60.f }, [&canvas] {
            UIDialog::Alert(canvas, "First popup", "Open a second one on top of me.", {}, "Close");
            UINode* top = canvas.Popups().TopContent();
            if (top) {
                auto* b = top->Add<UIButton>("Open another");
                b->size = { 0.f, 60.f };
                b->onClick = [&canvas] { UIDialog::Alert(canvas, "Second popup", "Back closes me first."); };
            }
        });
        AddButton(*side, "Locked", { 0.f, 60.f }, [&canvas] {
            UIDialog::Alert(canvas, "Locked popup", "Back and the dark area do nothing. Use the button.",
                            {}, "Close", /*cancelable*/ false);
        })->name = "open_locked";
        auto* toasts = AddRow(*side, 10.f, Align::Stretch);
        toasts->fitContent = false;
        toasts->size = { 0.f, 60.f };
        auto* t1 = AddButton(*toasts, "Toast", { 0.f, 60.f }, [this, &canvas] {
            canvas.Toast("Saved (" + std::to_string(++m_ToastN) + ")");
        });
        t1->grow = 1.f;
        t1->name = "toast_one";
        auto* t5 = AddButton(*toasts, "x5", { 90.f, 60.f }, [this, &canvas] {
            for (int i = 0; i < 5; ++i) canvas.Toast("Quick toast " + std::to_string(++m_ToastN), 1.5f);
        });
        (void)t5;
    }

    void Update(float, LabEnv&) override {}

    StatList Stats() const override {
        UICanvas* c = m_Env ? m_Env->canvas : nullptr;
        return {
            { "screen depth", m_Stack ? std::to_string(m_Stack->Depth()) : "?" },
            { "top screen", m_Stack && m_Stack->Top() ? "Screen " + std::to_string(static_cast<DemoScreen*>(m_Stack->Top())->number) : "-" },
            { "stack changes", std::to_string(m_Changes) },
            { "popups open", c ? std::to_string(c->Popups().Count()) : "?" },
            { "dialog results", std::to_string(m_Results) },
            { "last result", m_Result.empty() ? "-" : m_Result },
            { "screen Back blocked", std::to_string(m_Blocked) },
            { "toasts shown", c ? std::to_string(c->Toasts().shownTotal) : "?" },
            { "toasts on screen", c ? std::to_string(c->Toasts().Count()) : "?" },
        };
    }

    UIScreenStack* Stack() { return m_Stack; }
    void Blocked() { ++m_Blocked; if (m_Env && m_Env->canvas) m_Env->canvas->Toast("Back is blocked on this screen"); }

private:
    LabEnv*        m_Env   = nullptr;
    UIScreenStack* m_Stack = nullptr;
    std::string    m_Result;
    int            m_Results = 0, m_Changes = 0, m_ToastN = 0, m_Blocked = 0;
};

DemoScreen::DemoScreen(ScreensTest& t, int n) : number(n), m_Test(t) {
    name = "screen_" + std::to_string(n);
    auto* bg = Add<UIPanel>();
    bg->SetStretch();
    bg->backgroundColor = kScreenColors[(n - 1) % 4];
    bg->useLayout        = true;
    bg->layout.direction = FlexDirection::Column;
    bg->layout.padding   = Edges(20.f);
    bg->layout.spacing   = 12.f;
    bg->layout.align     = Align::Start;

    AddLabel(*bg, "Screen " + std::to_string(n), 40);
    AddLabel(*bg, n == 1 ? "The first screen: Back here goes to the previous lab test."
                         : "Back (or Pop) returns to screen " + std::to_string(n - 1) + ".", 20, { 230, 230, 240, 220 });

    auto* r1 = AddRow(*bg, 10.f);
    auto push = [this, n](ScreenTransition tr) {
        return [this, n, tr] { m_Test.Stack()->Push(std::make_unique<DemoScreen>(m_Test, n + 1), tr); };
    };
    AddButton(*r1, "Push slide", { 170.f, 60.f }, push(ScreenTransition::SlideLeft))->name = "push_slide_" + std::to_string(n);
    AddButton(*r1, "Push fade",  { 170.f, 60.f }, push(ScreenTransition::Fade));
    AddButton(*r1, "Push up",    { 170.f, 60.f }, push(ScreenTransition::SlideUp));
    auto* r2 = AddRow(*bg, 10.f);
    if (n > 1) {
        AddButton(*r2, "Pop", { 170.f, 60.f }, [this] { m_Test.Stack()->Pop(); })->name = "pop_" + std::to_string(number);
        AddButton(*r2, "Pop down", { 170.f, 60.f }, [this] { m_Test.Stack()->Pop(ScreenTransition::SlideDown); });
    }
    AddButton(*r2, "Replace", { 170.f, 60.f }, [this, n] {
        m_Test.Stack()->Replace(std::make_unique<DemoScreen>(m_Test, n + 1));
    });
    auto* trap = AddButton(*bg, "Block Back here", { 240.f, 56.f });
    trap->toggle   = true;
    trap->onToggle = [this](bool v) { trapBack = v; };
}

bool DemoScreen::OnBack() {
    if (!trapBack) return false;
    m_Test.Blocked();
    return true;
}

} // namespace

std::unique_ptr<LabTest> MakeScreensTest() { return std::make_unique<ScreensTest>(); }

} // namespace Zhenzhu
