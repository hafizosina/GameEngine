#pragma once
#include "ecs/Entity.hpp"
#include "physics/CollisionLayers.hpp"
#include "utils/Math2D.hpp"
#include <cstdint>
#include <vector>

// Box2D v3 wrapper. No Box2D header here or in any header game code includes: ids are packed into
// integers, box2d.h is included only by engine/physics/*.cpp.

namespace Zhenzhu {

class Registry;
class Renderer2D;

// Passed to PhysicsWorld2D::Init. The engine has defaults only; the game fills it from
// game_config.json "physics" (see game/src/physics/PhysicsConfig.hpp).
struct PhysicsSettings {
    Vec2            gravity        = {0.f, 0.f};   // px/s², +y down. 0 for top-down
    int             subSteps       = 4;            // Box2D sub-steps per step
    float           pixelsPerMetre = 64.f;         // 1 tile = 1 m; Box2D is tuned for 0.1–10 m objects
    CollisionLayers layers;                        // names → bits (empty = everything on bit 0)
};

// Result of RayCast / CircleCast. Units are pixels.
struct PhysicsHit {
    bool   hit      = false;
    Entity entity   = NullEntity;
    Vec2   point    = {};      // contact point on the surface hit
    Vec2   normal   = {};      // surface normal at the point (unit)
    float  fraction = 1.f;     // 0..1 along from → to
};
using RayHit   = PhysicsHit;
using ShapeHit = PhysicsHit;

// One Box2D world per scene, owned by the scene's World (`world.physics`). Units outside: pixels,
// degrees, px/s; inside: metres, radians (converted only in PhysicsWorld2D.cpp).
//
// Lifetime of bodies (see docs/guide/physics.md):
//   - created LAZILY: at the start of every Step() for each entity with RigidBody2D + Transform2D
//     (+ Collider2D for shapes) and no PhysicsBody — or at once by EnsureBody / any Physics::
//     helper. So components may be added in any order during spawn.
//   - destroyed by EnTT signals: removing PhysicsBody destroys the b2 body; removing or replacing
//     RigidBody2D / Collider2D removes PhysicsBody (rebuilt at the next step); destroying the
//     entity removes all of them. Pooled entities therefore never leak bodies.
class PhysicsWorld2D {
public:
    explicit PhysicsWorld2D(Registry& registry) : m_Registry(&registry) {}
    ~PhysicsWorld2D() { Shutdown(); }
    PhysicsWorld2D(const PhysicsWorld2D&)            = delete;
    PhysicsWorld2D& operator=(const PhysicsWorld2D&) = delete;

    // Creates the Box2D world (again, if already created: all bodies are destroyed and rebuilt
    // lazily) and connects the registry signals.
    void Init(const PhysicsSettings& settings = {});
    // Destroys every body and the world; PhysicsBody components are removed. Safe to call twice.
    void Shutdown();
    bool IsInitialized() const { return m_WorldId != 0; }

    // One fixed step: clear event buffers, create pending bodies, TimeScale, b2World_Step,
    // read contact / sensor events into PhysicsContacts / SensorOverlap. No-op before Init.
    void Step(float step);
    // Body → Transform2D (pixels, degrees) for every moving body. Call after Step.
    void SyncTransforms();

    // Creates the body now if the entity qualifies and has none. True if it has a body afterwards.
    bool EnsureBody(Entity e);

    // ── Queries — fixed-capacity results, no allocation. Pixels / degrees. ────────────────────
    RayHit   RayCast(Vec2 from, Vec2 to, const CollisionFilter& filter = {}) const;   // closest
    ShapeHit CircleCast(Vec2 from, Vec2 to, float radius, const CollisionFilter& filter = {}) const;
    // Entities whose shape overlaps the circle / box, each once. Returns how many were written.
    int OverlapCircle(Vec2 centre, float radius, const CollisionFilter& filter,
                      Entity* out, int capacity) const;
    int OverlapBox(Rect box, float angleDeg, const CollisionFilter& filter,
                   Entity* out, int capacity) const;   // box rotated about its centre

    // ── Body access (used by the Physics:: helpers; prefer those in game code) ────────────────
    void  SetVelocity(Entity e, Vec2 pxPerSec);
    Vec2  GetVelocity(Entity e) const;
    void  ApplyImpulse(Entity e, Vec2 impulse);      // kg·px/s at the centre of mass
    void  Teleport(Entity e, Vec2 position);         // no sweep, velocity kept, no render streak
    void  SetEnabled(Entity e, bool enabled);
    bool  IsEnabled(Entity e) const;
    float GetMass(Entity e) const;                   // kg

    // F1 overlay: every shape via b2World_Draw, in world space (call inside the camera).
    void DebugDraw(Renderer2D& renderer) const;

    int                    BodyCount() const;        // live Box2D bodies (b2World_GetCounters)
    float                  PixelsPerMetre() const    { return m_Settings.pixelsPerMetre; }
    const CollisionLayers& Layers() const            { return m_Settings.layers; }
    const PhysicsSettings& Settings() const          { return m_Settings; }
    Registry&              GetRegistry()             { return *m_Registry; }

private:
    void CreateBody(Entity e);
    void PrepareStep();
    void ApplyTimeScale(bool restore);
    void ReadEvents();
    uint64_t BodyOf(Entity e) const;   // 0 if none

    Registry*           m_Registry = nullptr;
    PhysicsSettings     m_Settings;
    uint32_t            m_WorldId  = 0;    // packed b2WorldId, 0 = none
    std::vector<Entity> m_Pending;         // scratch, keeps its capacity
};

} // namespace Zhenzhu
