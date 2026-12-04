#pragma once
#include "utils/Math2D.hpp"
#include <raylib.h>
#include <cmath>

namespace Zhenzhu {

// Stateless wrapper over raylib touch and gesture API.
// Mouse input is emulated as touch point 0 on desktop, so these work on all platforms.
class Touch {
public:
    static int  GetPointCount()            { return GetTouchPointCount();       }
    static Vec2 GetPosition(int index = 0) { auto p = GetTouchPosition(index); return {p.x, p.y}; }
    static int  GetGesture()               { return GetGestureDetected();       }

    static bool IsTap()        { return GetGestureDetected() == GESTURE_TAP;        }
    static bool IsDoubleTap()  { return GetGestureDetected() == GESTURE_DOUBLETAP;  }
    static bool IsSwipeLeft()  { return GetGestureDetected() == GESTURE_SWIPE_LEFT; }
    static bool IsSwipeRight() { return GetGestureDetected() == GESTURE_SWIPE_RIGHT;}
    static bool IsSwipeUp()    { return GetGestureDetected() == GESTURE_SWIPE_UP;   }
    static bool IsSwipeDown()  { return GetGestureDetected() == GESTURE_SWIPE_DOWN; }

    // > 1 = pinch open (zoom in), < 1 = pinch close (zoom out), 1 = no pinch
    static float GetPinchScale() {
        int gesture = GetGestureDetected();
        if (gesture != GESTURE_PINCH_IN && gesture != GESTURE_PINCH_OUT) return 1.f;
        Vector2 delta = GetGesturePinchVector();
        float   len   = std::sqrt(delta.x * delta.x + delta.y * delta.y);
        return 1.f + len * 0.01f;
    }
};

} // namespace Zhenzhu
