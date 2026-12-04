#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <memory>
#include <vector>

namespace Zhenzhu {

// One full page of UI (main menu, settings, shop). Lives in a UIScreenStack.
class UIScreen : public UINode {
public:
    UIScreen() { name = "Screen"; SetStretch(); }

    virtual void OnShow() {}            // became the top screen
    virtual void OnHide() {}            // another screen covered it, or it was popped
    // Android Back while this is the top screen. Return true when handled (stay here);
    // false lets the stack pop it (if closeOnBack and it isn't the last one).
    virtual bool OnBack() { return false; }

    bool closeOnBack = true;
};

enum class ScreenTransition { None, Fade, SlideLeft, SlideRight, SlideUp, SlideDown };

// A stack of screens: Push shows a new one on top, Pop goes back. Only the top screen is updated,
// drawn and touchable; during a transition the two screens involved are drawn and neither
// takes input. Call Push / Pop from callbacks (onClick…), not from inside a widget's Update.
class UIScreenStack : public UINode {
public:
    UIScreenStack();

    UIScreen* Push(std::unique_ptr<UIScreen> screen, ScreenTransition t = ScreenTransition::SlideLeft);
    template <class T, class... Args>
    T* Push(ScreenTransition t, Args&&... args) {
        auto s = std::make_unique<T>(std::forward<Args>(args)...);
        T*   raw = s.get();
        Push(std::move(s), t);
        return raw;
    }
    bool      Pop(ScreenTransition t = ScreenTransition::SlideRight);   // false at depth <= 1
    UIScreen* Replace(std::unique_ptr<UIScreen> screen, ScreenTransition t = ScreenTransition::Fade);
    void      Clear();                                                  // remove all, no animation

    UIScreen* Top()    const { return m_Stack.empty() ? nullptr : m_Stack.back(); }
    int       Depth()  const { return (int)m_Stack.size(); }
    bool      IsBusy() const { return m_Anim.active; }

    // Back: busy → swallowed; top->OnBack(); else pop when possible. False = not handled.
    bool HandleBack();

    float duration = 0.28f;                    // seconds per transition
    std::function<void(int depth)> onChanged;  // after every push / pop / replace

    void Update(const UIContext& ctx, float dt) override;

private:
    struct Anim {
        bool             active    = false;
        UIScreen*        in        = nullptr;
        UIScreen*        out       = nullptr;
        bool             removeOut = false;
        ScreenTransition kind      = ScreenTransition::None;
        float            t         = 0.f;
    };
    void Start(UIScreen* in, UIScreen* out, bool removeOut, ScreenTransition t);
    void Apply(float k);
    void Finish();
    static void ResetVisual(UIScreen* s);

    std::vector<UIScreen*> m_Stack;
    Anim                   m_Anim;
};

} // namespace Zhenzhu
