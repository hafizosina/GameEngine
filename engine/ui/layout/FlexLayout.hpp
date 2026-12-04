#pragma once

namespace Zhenzhu {

// Insets on four sides (UI units). Converts from a single float: `padding = 16.f` → all sides.
struct Edges {
    float left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;

    constexpr Edges() = default;
    constexpr Edges(float all) : left(all), top(all), right(all), bottom(all) {}
    constexpr Edges(float horizontal, float vertical)
        : left(horizontal), top(vertical), right(horizontal), bottom(vertical) {}
    constexpr Edges(float l, float t, float r, float b) : left(l), top(t), right(r), bottom(b) {}

    float Horizontal() const { return left + right; }
    float Vertical()   const { return top + bottom; }
};

enum class FlexDirection { Row, Column };

// Main-axis distribution of free space.
enum class Justify { Start, Center, End, SpaceBetween, SpaceAround, SpaceEvenly };

// Cross-axis placement. Auto (only meaningful on a child's alignSelf) = use the container's.
enum class Align { Auto, Start, Center, End, Stretch };

// Arranges a node's children in a row or a column. Enable with `node.useLayout = true`.
//
//   direction  Row (left→right) or Column (top→bottom)
//   spacing    gap between children on the main axis
//   padding    inset inside the container
//   justify    where leftover main-axis space goes
//   align      cross-axis placement (Stretch fills the cross axis)
//   wrap       start a new line when children do not fit
//
// Children take their PreferredSize(); a child with `grow > 0` shares leftover main-axis space
// in proportion to its grow value. A child with `ignoreLayout = true` is placed by its own
// anchors instead (overlays, badges).
struct FlexLayout {
    FlexDirection direction = FlexDirection::Row;
    float         spacing   = 4.f;
    Edges         padding   = {};
    Justify       justify   = Justify::Start;
    Align         align     = Align::Start;
    bool          wrap      = false;
};

} // namespace Zhenzhu
