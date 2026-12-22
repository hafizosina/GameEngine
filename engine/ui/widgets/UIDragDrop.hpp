#pragma once
#include "ui/widgets/UIPanel.hpp"
#include <functional>
#include <string>
#include <vector>

namespace Zhenzhu {

class UIDropZone;

// Something a finger can pick up and drop on a UIDropZone (inventory items, cards, tiles).
//
// Press and move past touch.slop → the item lifts and follows that finger (drawn on top of
// everything, a faded copy stays in its slot). Release over a zone that accepts it → the zone's
// onDrop runs and, by default, the item moves into that zone (a full one-item zone swaps). Released
// anywhere else → it slides back. Every finger drags its own item, so two can move at once.
//
// Inside a UIScrollView set dragDelay (long press, e.g. 0.3 s): otherwise the list takes a vertical
// drag as a scroll first.
class UIDragItem : public UINode {
public:
    explicit UIDragItem(const std::string& label = "", const std::string& kind = "");

    std::string kind;                        // matched against UIDropZone::accepts
    std::string label;
    Color4      color   = { 0, 0, 0, 0 };    // a == 0 → theme Primary
    std::string texture;                     // optional asset id, drawn with `fill`
    TextureFill fill    = { TextureFill::Mode::Contain };
    float       dragDelay = 0.f;             // > 0: hold this long (without moving) to pick up
    float       liftScale = 1.08f;           // ghost size while dragged
    bool        haptic    = true;            // buzz on press (or at pick-up with dragDelay) and on drop

    std::function<void()>             onDragStart;
    std::function<void(UIDropZone*)>  onDragEnd;   // zone it was dropped in, nullptr = returned

    bool        IsDragging() const { return m_State == State::Dragging; }
    UIDropZone* HoverZone()  const { return m_Hover; }

    bool OnPointerDown  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerMove  (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerUp    (const PointerEvent& e, const UIContext& ctx) override;
    void OnPointerCancel(const PointerEvent& e, const UIContext& ctx) override;
    bool LocksPointer() const override { return m_State == State::Dragging; }
    void Update(const UIContext& ctx, float dt) override;
    void Render(const UIContext& ctx) override;
    void RenderOverlay(const UIContext& ctx) override;

    // Draws the item's look into `r` (used for the slot, the ghost and by subclasses).
    virtual void DrawBody(const UIContext& ctx, Rect r, float alpha);

private:
    enum class State { Idle, Pressed, Dragging, Returning };
    static constexpr int kNoPointer = -1000;

    void        StartDrag(const UIContext& ctx);
    void        EndDrag(const UIContext& ctx, bool drop);
    UIDropZone* ZoneAt(Vec2 p) const;
    void        SetHover(UIDropZone* z);
    Rect        GhostRect() const;

    friend class UIDropZone;
    void GlideFromHere();   // start a return animation from the current position

    State       m_State    = State::Idle;
    int         m_Pointer  = kNoPointer;
    Vec2        m_Grab     = {};    // finger - item centre at pick-up
    Vec2        m_Center   = {};    // ghost centre (UI units)
    float       m_Held     = 0.f;
    float       m_Lift     = 0.f;   // 0..1 lift animation
    UIDropZone* m_Hover    = nullptr;
};

// A place items can be dropped: an inventory slot, an equipment slot, a trash can, a board.
// Lay out its items with useLayout + layout (a centred one-item slot is set up by default).
class UIDropZone : public UIPanel {
public:
    UIDropZone();

    std::vector<std::string> accepts;        // item kinds; empty = any
    int  capacity     = 1;                   // items it holds; 0 = unlimited
    bool swapWhenFull = true;                // capacity 1 + full → swap with the incoming item
    bool takeItem     = true;                // move the item node in (false: game handles it)
    bool deleteItem   = false;               // trash: destroy the dropped item
    std::function<bool(const UIDragItem&)> canAccept;      // extra rule (after kind / capacity)
    std::function<void(UIDragItem&, UIDropZone* from)> onDrop;   // runs before the item moves

    bool Accepts(const UIDragItem& item) const;            // would a drop here succeed?
    int  ItemCount() const;
    UIDragItem* FirstItem() const;

    void Render(const UIContext& ctx) override;

    // Hover feedback while items are dragged over it (counts: several fingers).
    int hoverOk  = 0;
    int hoverBad = 0;

private:
    friend class UIDragItem;
    void Receive(UIDragItem& item, const UIContext& ctx);   // posted after dispatch
};

} // namespace Zhenzhu
