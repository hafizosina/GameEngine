// CollisionSystem2D: trigger overlap with the centre-based collider convention
// (Transform2D::position + Collider2D::offset is the centre; Box spans centre ± size/2).
#include "Test.hpp"
#include "ecs/systems/CollisionSystem2D.hpp"

using namespace Zhenzhu;

namespace {

const Vec2 kWallCentre = { 200.f, 150.f };

Entity MakeWall(Registry& reg, Vec2 centre = kWallCentre, Vec2 size = { 64.f, 64.f }) {
    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, Transform2D{ centre });
    Collider2D c;
    c.shape = ColliderShape::Box;
    c.size  = size;
    reg.Emplace<Collider2D>(e, c);
    return e;
}

Entity MakeTrigger(Registry& reg, Vec2 pos, ColliderShape shape, Vec2 size,
                   Vec2 offset = { 0.f, 0.f }) {
    Entity e = reg.CreateEntity();
    reg.Emplace<Transform2D>(e, Transform2D{ pos });
    Collider2D c;
    c.shape     = shape;
    c.size      = size;
    c.offset    = offset;
    c.isTrigger = true;
    reg.Emplace<Collider2D>(e, c);
    reg.Emplace<IsTrigger>(e);
    return e;
}

bool Touches(Registry& reg, Entity trigger, Entity other) {
    CollisionSystem2D sys;
    sys.Update(reg);
    return reg.Has<Contacts>(trigger) && reg.Get<Contacts>(trigger).Has(other);
}

// A radius-4 circle trigger at kWallCentre + delta, against a 64x64 wall.
bool CircleHitsWall(Vec2 delta, Vec2 offset = { 0.f, 0.f }) {
    Registry reg;
    Entity wall   = MakeWall(reg);
    Entity circle = MakeTrigger(reg, kWallCentre + delta, ColliderShape::Circle,
                                { 4.f, 4.f }, offset);
    return Touches(reg, circle, wall);
}

// A 20x20 box trigger whose centre is `dx` to the right of a 64x64 box's centre.
bool BoxesOverlap(float dx) {
    Registry reg;
    Entity big   = MakeWall(reg);
    Entity small = MakeTrigger(reg, kWallCentre + Vec2{ dx, 0.f }, ColliderShape::Box,
                               { 20.f, 20.f });
    return Touches(reg, small, big);
}

} // namespace

TEST(Collision_CircleAtWallCentreHits)       { CHECK(CircleHitsWall({ 0.f, 0.f })); }
TEST(Collision_CircleJustInsideLeftEdgeHits) { CHECK(CircleHitsWall({ -34.f, 0.f })); }
TEST(Collision_Circle40LeftMisses)           { CHECK(!CircleHitsWall({ -40.f, 0.f })); }
TEST(Collision_CircleOutsideCornerMisses)    { CHECK(!CircleHitsWall({ 50.f, 50.f })); }
TEST(Collision_CircleInsideCornerHits)       { CHECK(CircleHitsWall({ -30.f, -30.f })); }

TEST(Collision_Box40ApartOverlaps)           { CHECK(BoxesOverlap(40.f)); }
TEST(Collision_Box43ApartMisses)             { CHECK(!BoxesOverlap(43.f)); }
TEST(Collision_Box41ApartOverlaps)           { CHECK(BoxesOverlap(41.f)); }

TEST(Collision_ColliderOffsetMovesCircleOut) {
    CHECK(!CircleHitsWall({ 0.f, 0.f }, { 0.f, -50.f }));
}
