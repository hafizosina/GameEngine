#pragma once
#include <functional>
#include <string>
#include <vector>

namespace Zhenzhu {

class UICanvas;
class UINode;

// Ready-made popups on a canvas's popup layer, styled by the theme. Back and a backdrop tap
// count as "cancel". Each returns the dialog panel (e.g. to name it for tests).
namespace UIDialog {

// onResult(true) for `yes`, false for `no` / Back / backdrop.
UINode* Confirm(UICanvas& canvas, const std::string& title, const std::string& message,
                std::function<void(bool)> onResult,
                const std::string& yes = "OK", const std::string& no = "Cancel",
                bool cancelable = true);

// cancelable = false: Back and the backdrop do nothing; only the button closes it.
UINode* Alert(UICanvas& canvas, const std::string& title, const std::string& message,
              std::function<void()> onClosed = {}, const std::string& ok = "OK",
              bool cancelable = true);

// onPick(index), or -1 when cancelled.
UINode* Choice(UICanvas& canvas, const std::string& title, const std::vector<std::string>& options,
               std::function<void(int)> onPick);

} // namespace UIDialog
} // namespace Zhenzhu
