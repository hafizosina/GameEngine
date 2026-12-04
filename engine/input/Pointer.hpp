#pragma once
#include "utils/Math2D.hpp"

namespace Zhenzhu {

// One finger (or the desktop mouse) — the unit the UI and touch gameplay work with.
//
// Positions come in two spaces:
//   screenPos  real device pixels (what the OS reports)
//   pos        UI units: screen pixels / UI scale (UI height is a fixed reference, 720 by default)
// Game-world code converts screenPos itself (Renderer2D / Camera2D).

enum class PointerPhase { Down, Move, Up, Cancel };

// The desktop mouse is reported as a pointer with this id. Touch ids are >= 0.
inline constexpr int kMousePointerId = -1;

struct Pointer {
    int    id        = 0;
    Vec2   screenPos = {};
    Vec2   pos       = {};     // UI units
    Vec2   startPos  = {};     // UI units, where it went down
    double downTime  = 0.0;    // seconds (engine clock) when it went down
    bool   down      = true;   // false on the frame it is released / cancelled
    bool   isMouse   = false;

    // Set when a UI control has captured this pointer. Opaque to the input layer:
    // gameplay only needs to know "the UI owns this finger, ignore it".
    const void* owner = nullptr;
};

struct PointerEvent {
    int          id        = 0;
    PointerPhase phase     = PointerPhase::Down;
    Vec2         pos       = {};   // UI units
    Vec2         startPos  = {};   // UI units
    Vec2         delta     = {};   // UI units, since the previous event of this pointer
    Vec2         screenPos = {};
    float        heldTime  = 0.f;  // seconds since Down
    bool         isMouse   = false;

    // Distance travelled from the Down position (UI units).
    float Travel() const { return Math2D::Distance(startPos, pos); }
};

} // namespace Zhenzhu
