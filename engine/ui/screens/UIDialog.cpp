#include "ui/screens/UIDialog.hpp"
#include "core/ServiceLocator.hpp"
#include "ui/UISystem.hpp"
#include "ui/core/UICanvas.hpp"
#include "ui/screens/UIPopupLayer.hpp"
#include "ui/widgets/UIButton.hpp"
#include "ui/widgets/UILabel.hpp"
#include "ui/widgets/UIPanel.hpp"
#include <memory>

namespace Zhenzhu {
namespace UIDialog {

namespace {

constexpr float kWidth   = 560.f;
constexpr float kPadding = 28.f;

const UITheme* Theme() {
    auto* ui = ServiceLocator::Get<UISystem>();
    return ui ? &ui->GetTheme() : nullptr;
}

std::unique_ptr<UIPanel> MakePanel(const std::string& title, UILabel** messageOut = nullptr,
                                   const std::string& message = "") {
    const UITheme* th = Theme();
    auto panel = std::make_unique<UIPanel>();
    panel->name             = "Dialog";
    panel->useLayout        = true;
    panel->fitContent       = true;
    panel->layout.direction = FlexDirection::Column;
    panel->layout.spacing   = 18.f;
    panel->layout.padding   = Edges(kPadding);
    panel->layout.align     = Align::Stretch;
    panel->drawBorder       = true;

    auto* t = panel->Add<UILabel>(title);
    t->fontSize = th ? th->FontSizeLarge() : 32;
    t->wrap     = true;
    t->size     = { kWidth - 2.f * kPadding, 0.f };
    if (!message.empty()) {
        auto* m = panel->Add<UILabel>(message);
        m->wrap  = true;
        m->size  = { kWidth - 2.f * kPadding, 0.f };
        m->color = th ? th->TextSecondary() : Color4{ 200, 200, 200, 255 };
        if (messageOut) *messageOut = m;
    }
    return panel;
}

UINode* AddButtonRow(UINode& panel) {
    auto* row = panel.Add<UINode>();
    row->useLayout        = true;
    row->fitContent       = true;
    row->layout.direction = FlexDirection::Row;
    row->layout.justify   = Justify::End;
    row->layout.spacing   = 12.f;
    return row;
}

} // namespace

UINode* Confirm(UICanvas& canvas, const std::string& title, const std::string& message,
                std::function<void(bool)> onResult, const std::string& yes, const std::string& no,
                bool cancelable) {
    auto done  = std::make_shared<bool>(false);
    auto panel = MakePanel(title, nullptr, message);
    UINode* p  = panel.get();
    UIPopupLayer& layer = canvas.Popups();

    auto* row = AddButtonRow(*p);
    row->fitContent = false;
    row->size = { 0.f, 64.f };
    auto* bNo = row->Add<UIButton>(no);
    bNo->name = "dlg_no";
    bNo->size = { 170.f, 64.f };
    bNo->color = { 80, 86, 100, 255 };
    auto* bYes = row->Add<UIButton>(yes);
    bYes->name = "dlg_yes";
    bYes->size = { 170.f, 64.f };

    bYes->onClick = [&layer, p, done, onResult] {
        if (*done) return;
        *done = true;
        layer.Close(p);
        if (onResult) onResult(true);
    };
    bNo->onClick = [&layer, p, done, onResult] {
        if (*done) return;
        *done = true;
        layer.Close(p);
        if (onResult) onResult(false);
    };
    PopupOptions opt;
    opt.closeOnBack = opt.closeOnBackdrop = cancelable;
    opt.onClosed = [done, onResult] { if (!*done) { *done = true; if (onResult) onResult(false); } };
    return layer.Show(std::move(panel), std::move(opt));
}

UINode* Alert(UICanvas& canvas, const std::string& title, const std::string& message,
              std::function<void()> onClosed, const std::string& ok, bool cancelable) {
    auto panel = MakePanel(title, nullptr, message);
    UINode* p  = panel.get();
    UIPopupLayer& layer = canvas.Popups();
    auto* row = AddButtonRow(*p);
    row->fitContent = false;
    row->size = { 0.f, 64.f };
    auto* b = row->Add<UIButton>(ok);
    b->name    = "dlg_ok";
    b->size    = { 170.f, 64.f };
    b->onClick = [&layer, p] { layer.Close(p); };
    PopupOptions opt;
    opt.closeOnBack = opt.closeOnBackdrop = cancelable;
    opt.onClosed = std::move(onClosed);
    return layer.Show(std::move(panel), std::move(opt));
}

UINode* Choice(UICanvas& canvas, const std::string& title, const std::vector<std::string>& options,
               std::function<void(int)> onPick) {
    auto done  = std::make_shared<bool>(false);
    auto panel = MakePanel(title);
    UINode* p  = panel.get();
    UIPopupLayer& layer = canvas.Popups();
    for (size_t i = 0; i < options.size(); ++i) {
        auto* b = p->Add<UIButton>(options[i]);
        b->name = "dlg_choice_" + std::to_string(i);
        b->size = { 0.f, 64.f };
        int idx = (int)i;
        b->onClick = [&layer, p, done, onPick, idx] {
            if (*done) return;
            *done = true;
            layer.Close(p);
            if (onPick) onPick(idx);
        };
    }
    PopupOptions opt;
    opt.onClosed = [done, onPick] { if (!*done) { *done = true; if (onPick) onPick(-1); } };
    return layer.Show(std::move(panel), std::move(opt));
}

} // namespace UIDialog
} // namespace Zhenzhu
