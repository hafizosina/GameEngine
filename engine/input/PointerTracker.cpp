#include "input/PointerTracker.hpp"
#include "utils/Logger.hpp"
#include <raylib.h>
#include <algorithm>

#ifdef PLATFORM_ANDROID
  #include <android_native_app_glue.h>
  #include <android/input.h>
  #include <android/native_window.h>

  // Defined (C linkage) in raylib's rcore_android.c, not declared in raylib.h.
  extern "C" struct android_app* GetAndroidApp(void);
#endif

namespace Zhenzhu {

namespace {
    // A frame where Update() is not called (app paused) must not grow this forever.
    constexpr size_t kMaxRawEvents = 1024;
}

#ifdef PLATFORM_ANDROID
// ── Android input hook ───────────────────────────────────────────────────────
// android_app::onInputEvent is a plain C callback, so the hook target has to live in
// file-local state. There is exactly one native activity per process.
namespace {
    PointerTracker* s_HookTarget = nullptr;
    int32_t (*s_PrevHandler)(struct android_app*, AInputEvent*) = nullptr;

    int32_t PointerInputHook(struct android_app* app, AInputEvent* event)
    {
        if (s_HookTarget && AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
            int32_t source = AInputEvent_getSource(event);
            if ((source & AINPUT_SOURCE_CLASS_POINTER) == AINPUT_SOURCE_CLASS_POINTER) {
                // Window pixels → raylib screen pixels (identical when the window was
                // created at native size, which Window::Create does on Android).
                float ratioX = 1.f, ratioY = 1.f;
                if (app && app->window) {
                    int ww = ANativeWindow_getWidth(app->window);
                    int wh = ANativeWindow_getHeight(app->window);
                    if (ww > 0 && wh > 0) {
                        ratioX = (float)GetScreenWidth()  / (float)ww;
                        ratioY = (float)GetScreenHeight() / (float)wh;
                    }
                }

                int32_t action = AMotionEvent_getAction(event);
                int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
                size_t  index  = (size_t)((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)
                                          >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
                size_t  count  = AMotionEvent_getPointerCount(event);

                auto push = [&](size_t i, PointerPhase phase) {
                    if (i >= count) return;
                    s_HookTarget->PushRaw({
                        AMotionEvent_getPointerId(event, i), phase,
                        AMotionEvent_getX(event, i) * ratioX,
                        AMotionEvent_getY(event, i) * ratioY });
                };

                switch (masked) {
                    case AMOTION_EVENT_ACTION_DOWN:         push(0, PointerPhase::Down); break;
                    case AMOTION_EVENT_ACTION_POINTER_DOWN: push(index, PointerPhase::Down); break;
                    case AMOTION_EVENT_ACTION_MOVE:
                        for (size_t i = 0; i < count; ++i) push(i, PointerPhase::Move);
                        break;
                    case AMOTION_EVENT_ACTION_UP:           push(index, PointerPhase::Up); break;
                    case AMOTION_EVENT_ACTION_POINTER_UP:   push(index, PointerPhase::Up); break;
                    case AMOTION_EVENT_ACTION_CANCEL:
                        for (size_t i = 0; i < count; ++i) push(i, PointerPhase::Cancel);
                        break;
                    default: break;
                }
            }
        }
        // Always let raylib see the event too (gestures, its own touch state).
        return s_PrevHandler ? s_PrevHandler(app, event) : 0;
    }
}
#endif

// ── Lifecycle ────────────────────────────────────────────────────────────────

void PointerTracker::Init()
{
#ifdef PLATFORM_ANDROID
    struct android_app* app = GetAndroidApp();
    if (!app) {
        LOG_ERROR("PointerTracker: no android_app — touch input will not work");
        return;
    }
    if (app->onInputEvent != PointerInputHook) {
        s_PrevHandler      = app->onInputEvent;
        app->onInputEvent  = PointerInputHook;
    }
    s_HookTarget = this;
    LOG_INFO("PointerTracker: Android input hook installed");
#else
    LOG_INFO("PointerTracker: desktop mouse input");
#endif
}

void PointerTracker::Shutdown()
{
#ifdef PLATFORM_ANDROID
    struct android_app* app = GetAndroidApp();
    if (app && app->onInputEvent == PointerInputHook) app->onInputEvent = s_PrevHandler;
    s_HookTarget  = nullptr;
    s_PrevHandler = nullptr;
#endif
}

// ── Per frame ────────────────────────────────────────────────────────────────

void PointerTracker::Update()
{
    m_Events.clear();
    m_Wheel = 0.f;

    // Pointers released last frame are gone now.
    std::erase_if(m_Pointers, [](const Pointer& p) { return !p.down; });

    if (m_CancelRequested) {
        m_CancelRequested = false;
        m_Raw.clear();
        for (Pointer& p : m_Pointers) {
            Emit(p, PointerPhase::Cancel, p.screenPos);
            p.down = false;
        }
        return;
    }

#ifndef PLATFORM_ANDROID
    PollMouse();
#endif

    if (m_Raw.size() > kMaxRawEvents) {
        LOG_WARN("PointerTracker: dropped " + std::to_string(m_Raw.size()) + " stale raw events");
        m_Raw.clear();
    }

    for (const RawEvent& raw : m_Raw) {
        Vec2     sp = { raw.x, raw.y };
        Pointer* p  = FindMutable(raw.id);

        switch (raw.phase) {
            case PointerPhase::Down: {
                if (p) { Emit(*p, PointerPhase::Move, sp); break; }   // duplicate Down
                Pointer np;
                np.id        = raw.id;
                np.screenPos = sp;
                np.pos       = sp / m_UIScale;
                np.startPos  = np.pos;
                np.downTime  = GetTime();
                np.isMouse   = (raw.id == kMousePointerId);
                m_Pointers.push_back(np);
                Emit(m_Pointers.back(), PointerPhase::Down, sp);
                break;
            }
            case PointerPhase::Move:
                if (p) Emit(*p, PointerPhase::Move, sp);
                break;
            case PointerPhase::Up:
            case PointerPhase::Cancel:
                if (p) {
                    Emit(*p, raw.phase, sp);
                    p->down = false;   // kept until next frame so owners can still be looked up
                }
                break;
        }
    }
    m_Raw.clear();
}

bool PointerTracker::FreePressed(Vec2* screenPos) const
{
    for (const PointerEvent& e : m_Events) {
        if (e.phase != PointerPhase::Down || IsCaptured(e.id)) continue;
        if (screenPos) *screenPos = e.screenPos;
        return true;
    }
    return false;
}

bool PointerTracker::FreeAimScreenPos(Vec2& out) const
{
    // Newest free pointer that is down (a finger, or the mouse while its button is held)...
    const Pointer* best = nullptr;
    for (const Pointer& p : m_Pointers)
        if (p.down && !p.owner && (!best || p.downTime >= best->downTime)) best = &p;
    if (best) { out = best->screenPos; return true; }
    // ...otherwise the hovering mouse, unless a UI control owns a mouse drag (slider, scroll).
    if (m_HasMouse && !IsCaptured(kMousePointerId)) { out = m_MouseScreenPos; return true; }
    return false;
}

void PointerTracker::PollMouse()
{
    Vector2 m = GetMousePosition();
    m_MouseScreenPos = { m.x, m.y };
    m_MousePos       = m_MouseScreenPos / m_UIScale;
    m_HasMouse       = IsCursorOnScreen();
    m_Wheel          = GetMouseWheelMove();

    bool     moved   = (m_MouseScreenPos.x != m_LastMouseScreen.x ||
                        m_MouseScreenPos.y != m_LastMouseScreen.y);
    m_LastMouseScreen = m_MouseScreenPos;

    Pointer* p = FindMutable(kMousePointerId);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !p) {
        PushRaw({ kMousePointerId, PointerPhase::Down, m.x, m.y });
        p = nullptr;   // Down is queued; it becomes a Pointer below
    } else if (p && moved) {
        PushRaw({ kMousePointerId, PointerPhase::Move, m.x, m.y });
    }

    bool hadDown = p || IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (hadDown && (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || !IsMouseButtonDown(MOUSE_BUTTON_LEFT)))
        PushRaw({ kMousePointerId, PointerPhase::Up, m.x, m.y });
}

void PointerTracker::Emit(Pointer& p, PointerPhase phase, Vec2 newScreenPos)
{
    Vec2 newPos = newScreenPos / m_UIScale;

    if (phase == PointerPhase::Move) {
        if (newPos.x == p.pos.x && newPos.y == p.pos.y) return;
        // Coalesce consecutive moves of the same pointer.
        if (!m_Events.empty() && m_Events.back().id == p.id
            && m_Events.back().phase == PointerPhase::Move) {
            PointerEvent& last = m_Events.back();
            last.delta    += newPos - p.pos;
            last.pos       = newPos;
            last.screenPos = newScreenPos;
            last.heldTime  = (float)(GetTime() - p.downTime);
            p.pos       = newPos;
            p.screenPos = newScreenPos;
            return;
        }
    }

    PointerEvent e;
    e.id        = p.id;
    e.phase     = phase;
    e.delta     = (phase == PointerPhase::Down) ? Vec2{} : newPos - p.pos;
    e.pos       = newPos;
    e.startPos  = p.startPos;
    e.screenPos = newScreenPos;
    e.heldTime  = (float)(GetTime() - p.downTime);
    e.isMouse   = p.isMouse;

    p.pos       = newPos;
    p.screenPos = newScreenPos;
    m_Events.push_back(e);
}

// ── Queries / capture ────────────────────────────────────────────────────────

Pointer* PointerTracker::FindMutable(int id)
{
    for (Pointer& p : m_Pointers)
        if (p.id == id && p.down) return &p;
    return nullptr;
}

const Pointer* PointerTracker::Find(int id) const
{
    const Pointer* released = nullptr;
    for (const Pointer& p : m_Pointers) {
        if (p.id != id) continue;
        if (p.down) return &p;
        released = &p;
    }
    return released;
}

int PointerTracker::DownCount() const
{
    int n = 0;
    for (const Pointer& p : m_Pointers) if (p.down && !p.isMouse) ++n;
    return n;
}

void PointerTracker::Capture(int id, const void* owner)
{
    for (Pointer& p : m_Pointers)
        if (p.id == id && p.down) { p.owner = owner; return; }
}

void PointerTracker::Release(int id)
{
    for (Pointer& p : m_Pointers)
        if (p.id == id) p.owner = nullptr;
}

void PointerTracker::ReleaseOwner(const void* owner)
{
    if (!owner) return;
    for (Pointer& p : m_Pointers)
        if (p.owner == owner) p.owner = nullptr;
}

const void* PointerTracker::OwnerOf(int id) const
{
    const Pointer* p = Find(id);
    return p ? p->owner : nullptr;
}

} // namespace Zhenzhu
