#pragma once
#include "input/Pointer.hpp"
#include <vector>

namespace Zhenzhu {

// Turns raw touch / mouse input into per-finger events with stable ids.
//
// Android: hooks the native input queue (android_app::onInputEvent) before raylib sees it, so
// every DOWN / MOVE / UP of every finger is recorded in order — a tap that starts and ends
// inside one frame is still a Down followed by an Up. Fingers are identified by the OS pointer
// id, never by their index in the touch list (indices shift when another finger lifts).
//
// Desktop: the left mouse button is pointer kMousePointerId; the mouse position is also
// available for hover while no button is held.
//
// Owned by InputManager; updated once per frame from InputManager::Update().
class PointerTracker {
public:
    void Init();        // installs the Android input hook (no-op on desktop)
    void Shutdown();

    void Update();

    // Screen pixels per UI unit. Set by UISystem::BeginFrame() before Update().
    void  SetUIScale(float scale) { m_UIScale = scale > 0.f ? scale : 1.f; }
    float GetUIScale() const      { return m_UIScale; }

    // Events produced this frame, in the order they happened.
    const std::vector<PointerEvent>& Events() const { return m_Events; }

    // Pointers known this frame. Includes the ones released this frame (down == false).
    const std::vector<Pointer>& Pointers() const { return m_Pointers; }
    const Pointer*              Find(int id) const;
    int                         DownCount() const;

    // Capture: a UI control claims a pointer; gameplay should then ignore it.
    void        Capture(int id, const void* owner);
    void        Release(int id);
    void        ReleaseOwner(const void* owner);     // a control was destroyed
    const void* OwnerOf(int id) const;
    bool        IsCaptured(int id) const { return OwnerOf(id) != nullptr; }

    // Gameplay ("free") pointers: the ones no UI control has captured. UI controls capture on
    // Down, so call these after the scene's UI has updated this frame.
    // A free pointer went down this frame (a tap or click on the world). Its screen position goes
    // to `screenPos` if given.
    bool FreePressed(Vec2* screenPos = nullptr) const;
    // Where gameplay should aim, in screen pixels: desktop = the mouse (also while hovering);
    // touch = the most recently pressed free finger still down. False when there is none.
    bool FreeAimScreenPos(Vec2& out) const;

    // Cancel every pointer at the start of the next Update (focus lost, app paused).
    void CancelAll() { m_CancelRequested = true; }

    // Desktop mouse (always valid on desktop, even with no button held).
    bool  HasMouse()      const { return m_HasMouse; }
    Vec2  MousePos()      const { return m_MousePos; }       // UI units
    Vec2  MouseScreenPos()const { return m_MouseScreenPos; }
    float WheelDelta()    const { return m_Wheel; }

    // Raw event as recorded by the platform layer (screen pixels).
    struct RawEvent {
        int          id;
        PointerPhase phase;
        float        x, y;
    };
    void PushRaw(const RawEvent& e) { m_Raw.push_back(e); }

private:
    Pointer* FindMutable(int id);
    void     Emit(Pointer& p, PointerPhase phase, Vec2 newScreenPos);
    void     PollMouse();

    std::vector<Pointer>      m_Pointers;
    std::vector<PointerEvent> m_Events;
    std::vector<RawEvent>     m_Raw;

    float m_UIScale         = 1.f;
    bool  m_CancelRequested = false;

    bool  m_HasMouse        = false;
    Vec2  m_MousePos        = {};
    Vec2  m_MouseScreenPos  = {};
    Vec2  m_LastMouseScreen = {};
    float m_Wheel           = 0.f;
};

} // namespace Zhenzhu
