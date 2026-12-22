#include "ui/widgets/UIDragDrop.hpp"
#include "renderer/Renderer2D.hpp"
#include "platform/AndroidBridge.hpp"
#include "resources/ResourceManager.hpp"
#include "ui/style/UITheme.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

namespace {
    UINode* RootOf(UINode* n) {
        while (n && n->Parent()) n = n->Parent();
        return n;
    }
    // Front-most zone under p = last one in draw order.
    void CollectZones(UINode* n, Vec2 p, const UINode* skip, UIDropZone*& best) {
        if (!n->visible || !n->enabled || n == skip) return;
        if (auto* z = dynamic_cast<UIDropZone*>(n))
            if (Math2D::PointInRect(p, z->ScreenRect())) best = z;
        for (const auto& c : n->Children()) CollectZones(c.get(), p, skip, best);
    }
    bool InTree(const UINode* root, const UINode* target) {
        if (root == target) return true;
        for (const auto& c : root->Children())
            if (InTree(c.get(), target)) return true;
        return false;
    }
    Color4 Fade(Color4 c, float a) { c.a = (unsigned char)((float)c.a * std::clamp(a, 0.f, 1.f)); return c; }
}

// ── UIDragItem ───────────────────────────────────────────────────────────────

UIDragItem::UIDragItem(const std::string& l, const std::string& k) : kind(k), label(l) {
    name         = "DragItem";
    interactable = true;
    size         = { 84.f, 84.f };
}

bool UIDragItem::OnPointerDown(const PointerEvent& e, const UIContext&) {
    if (m_Pointer != kNoPointer || m_State == State::Dragging) return false;
    m_Pointer = e.id;
    m_State   = State::Pressed;
    m_Held    = 0.f;
    Rect r    = m_ScreenRect;
    m_Center  = { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
    m_Grab    = e.pos - m_Center;
    if (haptic && dragDelay <= 0.f) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);   // with a delay: at pick-up instead
    return true;
}

void UIDragItem::StartDrag(const UIContext&) {
    m_State = State::Dragging;
    if (haptic && dragDelay > 0.f) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);    // the hold picked it up

    if (onDragStart) onDragStart();
}

void UIDragItem::OnPointerMove(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_Pointer) return;
    if (m_State == State::Pressed) {
        float slop = ctx.theme ? ctx.theme->TouchSlop() : 10.f;
        if (e.Travel() < slop) return;
        if (dragDelay > 0.f) { m_State = State::Idle; m_Pointer = kNoPointer; return; }   // a swipe, not a pick-up
        StartDrag(ctx);
    }
    if (m_State != State::Dragging) return;
    m_Center = e.pos - m_Grab;
    SetHover(ZoneAt(e.pos));
}

void UIDragItem::OnPointerUp(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_Pointer) return;
    if (m_State == State::Dragging) { m_Center = e.pos - m_Grab; SetHover(ZoneAt(e.pos)); EndDrag(ctx, true); }
    else m_State = State::Idle;
    m_Pointer = kNoPointer;
}

void UIDragItem::OnPointerCancel(const PointerEvent& e, const UIContext& ctx) {
    if (e.id != m_Pointer) return;
    if (m_State == State::Dragging) EndDrag(ctx, false);
    else m_State = State::Idle;
    m_Pointer = kNoPointer;
}

void UIDragItem::EndDrag(const UIContext& ctx, bool drop) {
    UIDropZone* zone = (drop && m_Hover && m_Hover->Accepts(*this)) ? m_Hover : nullptr;
    SetHover(nullptr);
    m_State = State::Returning;          // ghost glides from the finger to wherever the item ends up

    auto* from = dynamic_cast<UIDropZone*>(m_Parent);
    if (zone) {
        ctx.Post([this, zone, from, c = ctx] {
            if (haptic) AndroidBridge::Haptic(AndroidBridge::HapticKind::Tap);
            if (zone->onDrop) zone->onDrop(*this, from);
            auto end = onDragEnd;
            zone->Receive(*this, c);     // may destroy `this` (trash)
            if (end) end(zone);
        });
    } else if (onDragEnd) {
        ctx.Post([cb = onDragEnd] { cb(nullptr); });
    }
}

UIDropZone* UIDragItem::ZoneAt(Vec2 p) const {
    UIDropZone* best = nullptr;
    CollectZones(RootOf(const_cast<UIDragItem*>(this)), p, this, best);
    return best;
}

void UIDragItem::SetHover(UIDropZone* z) {
    // The old zone may have been removed meanwhile: only touch it if it's still in the tree.
    if (m_Hover && m_Hover != z && InTree(RootOf(this), m_Hover)) {
        if (m_Hover->Accepts(*this)) --m_Hover->hoverOk; else --m_Hover->hoverBad;
        m_Hover->hoverOk  = std::max(0, m_Hover->hoverOk);
        m_Hover->hoverBad = std::max(0, m_Hover->hoverBad);
    }
    if (z && z != m_Hover) {
        if (z->Accepts(*this)) ++z->hoverOk; else ++z->hoverBad;
    }
    m_Hover = z;
}

void UIDragItem::Update(const UIContext& ctx, float dt) {
    if (!visible) return;
    if (m_State == State::Pressed && dragDelay > 0.f) {
        m_Held += dt;
        if (m_Held >= dragDelay) StartDrag(ctx);
    }
    float liftTarget = (m_State == State::Dragging) ? 1.f : 0.f;
    m_Lift += (liftTarget - m_Lift) * (1.f - std::exp(-20.f * dt));

    if (m_State == State::Returning) {
        Rect  r    = m_ScreenRect;
        Vec2  home = { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
        m_Center   = Math2D::LerpV(m_Center, home, 1.f - std::exp(-16.f * dt));
        if ((m_Center - home).Length() < 0.75f) m_State = State::Idle;
    }
    UINode::Update(ctx, dt);
}

Rect UIDragItem::GhostRect() const {
    float k = 1.f + (liftScale - 1.f) * m_Lift;
    float w = m_ScreenRect.w * k, h = m_ScreenRect.h * k;
    return { m_Center.x - w * 0.5f, m_Center.y - h * 0.5f, w, h };
}

void UIDragItem::Render(const UIContext& ctx) {
    if (!visible) return;
    if (m_State == State::Dragging || m_State == State::Returning) {
        if (m_State == State::Dragging) DrawBody(ctx, m_ScreenRect, 0.25f);   // where it came from
        ctx.PushOverlay(this);
    } else {
        DrawBody(ctx, m_ScreenRect, 1.f);
    }
    UINode::Render(ctx);
}

void UIDragItem::RenderOverlay(const UIContext& ctx) {
    Rect g = GhostRect();
    if (m_Lift > 0.01f)
        ctx.renderer->DrawRectRounded({ g.x + 6.f, g.y + 8.f, g.w, g.h }, 12.f, Fade({ 0, 0, 0, 110 }, m_Lift));
    DrawBody(ctx, g, 1.f);
}

void UIDragItem::DrawBody(const UIContext& ctx, Rect r, float alpha) {
    const UITheme* th = ctx.theme;
    Color4 bg = color.a ? color : (th ? th->Primary() : Color4{ 70, 130, 180, 255 });
    float  radius = th ? th->CornerRadius() : 8.f;
    ctx.renderer->DrawRectRounded(r, radius, Fade(bg, alpha));
    if (!texture.empty() && ctx.resources) {
        TextureFill f = fill;
        f.tint = Fade(f.tint, alpha);
        Rect in = { r.x + 6.f, r.y + 6.f, r.w - 12.f, r.h - 12.f };
        f.Draw(*ctx.renderer, *ctx.resources, texture, in);
    }
    if (!label.empty() && th)
        ctx.renderer->DrawTextAligned(th->GetFont(), label, r, (float)th->FontSizeSmall(), 1.f,
                                      Fade(th->TextPrimary(), alpha));
}

void UIDragItem::GlideFromHere() {
    if (m_State == State::Dragging) return;
    Rect r   = m_ScreenRect;
    m_Center = { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
    m_State  = State::Returning;
}

// ── UIDropZone ───────────────────────────────────────────────────────────────

UIDropZone::UIDropZone() {
    name             = "DropZone";
    blocksInput      = true;
    useLayout        = true;
    layout.direction = FlexDirection::Row;
    layout.justify   = Justify::Center;
    layout.align     = Align::Center;
    layout.spacing   = 8.f;
    layout.padding   = Edges(6.f);
    size             = { 96.f, 96.f };
    drawBorder       = true;
    borderColor      = { 255, 255, 255, 50 };
}

int UIDropZone::ItemCount() const {
    int n = 0;
    for (const auto& c : m_Children) if (dynamic_cast<const UIDragItem*>(c.get())) ++n;
    return n;
}

UIDragItem* UIDropZone::FirstItem() const {
    for (const auto& c : m_Children) if (auto* i = dynamic_cast<UIDragItem*>(c.get())) return i;
    return nullptr;
}

bool UIDropZone::Accepts(const UIDragItem& item) const {
    if (!enabled) return false;
    if (!accepts.empty() && std::find(accepts.begin(), accepts.end(), item.kind) == accepts.end())
        return false;
    if (item.Parent() == this) return true;                       // dropped back where it was
    if (capacity > 0 && !deleteItem && ItemCount() >= capacity) {
        // Full: a one-item slot can swap, if the occupant may go where the incoming item came from.
        auto* from = dynamic_cast<const UIDropZone*>(item.Parent());
        UIDragItem* occupant = FirstItem();
        if (!(swapWhenFull && capacity == 1 && from && occupant && occupant != &item)) return false;
        bool fromTakes = from->accepts.empty()
            || std::find(from->accepts.begin(), from->accepts.end(), occupant->kind) != from->accepts.end();
        if (!fromTakes) return false;
    }
    return !canAccept || canAccept(item);
}

void UIDropZone::Receive(UIDragItem& item, const UIContext&) {
    UINode* from = item.Parent();
    if (!from || from == this) return;
    if (deleteItem) { from->RemoveChild(&item); return; }          // unique_ptr dropped: gone
    if (!takeItem) return;

    if (capacity == 1 && swapWhenFull) {
        if (UIDragItem* occupant = FirstItem()) {
            occupant->GlideFromHere();
            std::unique_ptr<UINode> moved = RemoveChild(occupant);
            if (moved) from->AddChild(std::move(moved));
        }
    }
    std::unique_ptr<UINode> owned = from->RemoveChild(&item);
    if (owned) AddChild(std::move(owned));
}

void UIDropZone::Render(const UIContext& ctx) {
    if (!visible) return;
    Color4 saved = borderColor;
    bool   savedDraw = drawBorder;
    float  savedThick = borderThick;
    if (hoverBad > 0)     { borderColor = { 230, 80, 80, 255 };  drawBorder = true; borderThick = 3.f; }
    else if (hoverOk > 0) { borderColor = { 90, 210, 120, 255 }; drawBorder = true; borderThick = 3.f; }
    UIPanel::Render(ctx);
    borderColor = saved; drawBorder = savedDraw; borderThick = savedThick;
}

} // namespace Zhenzhu
