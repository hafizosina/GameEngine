#include "physics/PhysicsWorld2D.hpp"
#include "ecs/Registry.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/Interpolation.hpp"
#include "ecs/components/PhysicsBody.hpp"
#include "ecs/components/PhysicsContacts.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/components/SensorOverlap.hpp"
#include "ecs/components/TimeScale.hpp"
#include "ecs/components/Transform2D.hpp"
#include "renderer/Renderer2D.hpp"
#include "utils/Logger.hpp"
#include <box2d/box2d.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace Zhenzhu {

namespace {

// ── Id packing (no Box2D types in headers) ───────────────────────────────────────────────────
uint32_t PackWorld(b2WorldId id)   { return (uint32_t(id.index1) << 16) | id.generation; }
b2WorldId UnpackWorld(uint32_t v)  { return b2WorldId{ uint16_t(v >> 16), uint16_t(v & 0xFFFFu) }; }

// Entity in Box2D user data (shapes and bodies).
void*  ToUserData(Entity e)   { return reinterpret_cast<void*>(static_cast<uintptr_t>(entt::to_integral(e))); }
Entity FromUserData(void* p)  {
    return static_cast<Entity>(static_cast<entt::id_type>(reinterpret_cast<uintptr_t>(p)));
}
Entity ShapeEntity(b2ShapeId s) { return FromUserData(b2Shape_GetUserData(s)); }

constexpr float kDegToRad = 3.14159265358979f / 180.f;
constexpr float kRadToDeg = 180.f / 3.14159265358979f;

// ── Registry signals ─────────────────────────────────────────────────────────────────────────
// PhysicsBody removed (directly, via the handlers below, or by entity destroy) → body destroyed.
void OnPhysicsBodyDestroyed(entt::registry& reg, entt::entity e) {
    b2BodyId id = b2LoadBodyId(reg.get<PhysicsBody>(e).id);
    if (b2Body_IsValid(id)) b2DestroyBody(id);
}
// RigidBody2D / Collider2D removed or replaced, Collider2D added → drop the body; Step() rebuilds
// it from the current components if the entity still qualifies.
void OnAuthoringChanged(entt::registry& reg, entt::entity e) {
    reg.remove<PhysicsBody>(e);
}

template<typename Sink>
void Connect(Sink&& sink, bool on) {
    if (on) sink.template connect<&OnAuthoringChanged>();
    else    sink.template disconnect<&OnAuthoringChanged>();
}

void ConnectSignals(entt::registry& reg, bool on) {
    if (on) reg.on_destroy<PhysicsBody>().connect<&OnPhysicsBodyDestroyed>();
    else    reg.on_destroy<PhysicsBody>().disconnect<&OnPhysicsBodyDestroyed>();
    Connect(reg.on_destroy<RigidBody2D>(),  on);
    Connect(reg.on_update<RigidBody2D>(),   on);
    Connect(reg.on_construct<Collider2D>(), on);
    Connect(reg.on_update<Collider2D>(),    on);
    Connect(reg.on_destroy<Collider2D>(),   on);
}

// ── Fixed-capacity buffer helpers ────────────────────────────────────────────────────────────
template<std::size_t N>
void Push(Entity (&arr)[N], uint8_t& count, Entity e) {
    if (count < N) arr[count++] = e;
}
template<std::size_t N>
void PushUnique(Entity (&arr)[N], uint8_t& count, Entity e) {
    for (int i = 0; i < count; ++i) if (arr[i] == e) return;
    Push(arr, count, e);
}
template<std::size_t N>
bool Erase(Entity (&arr)[N], uint8_t& count, Entity e) {
    for (int i = 0; i < count; ++i)
        if (arr[i] == e) { arr[i] = arr[--count]; return true; }
    return false;
}
// Drop entries whose entity is gone or lost its body.
template<std::size_t N>
void Prune(const entt::registry& reg, Entity (&arr)[N], uint8_t& count) {
    for (int i = 0; i < count;) {
        if (!reg.valid(arr[i]) || !reg.all_of<PhysicsBody>(arr[i])) arr[i] = arr[--count];
        else ++i;
    }
}

// ── Query contexts ───────────────────────────────────────────────────────────────────────────
struct CastContext {
    const CollisionFilter* filter;
    float                  ppm;
    PhysicsHit             best;
};

float ClosestCallback(b2ShapeId shape, b2Pos point, b2Vec2 normal, float fraction, void* ctx) {
    auto* c = static_cast<CastContext*>(ctx);
    Entity e = ShapeEntity(shape);
    if (e == c->filter->ignore) return -1.f;
    if (!c->filter->includeSensors && b2Shape_IsSensor(shape)) return -1.f;
    c->best.hit      = true;
    c->best.entity   = e;
    c->best.point    = { float(point.x) * c->ppm, float(point.y) * c->ppm };
    c->best.normal   = { normal.x, normal.y };
    c->best.fraction = fraction;
    return fraction;   // clip: later callbacks only report closer hits
}

struct OverlapContext {
    const CollisionFilter* filter;
    Entity*                out;
    int                    capacity;
    int                    count;
};

bool OverlapCallback(b2ShapeId shape, void* ctx) {
    auto* c = static_cast<OverlapContext*>(ctx);
    Entity e = ShapeEntity(shape);
    if (e == c->filter->ignore) return true;
    if (!c->filter->includeSensors && b2Shape_IsSensor(shape)) return true;
    for (int i = 0; i < c->count; ++i) if (c->out[i] == e) return true;
    c->out[c->count++] = e;
    return c->count < c->capacity;   // stop when full
}

b2QueryFilter ToB2(const CollisionFilter& f) {
    b2QueryFilter q = b2DefaultQueryFilter();
    q.categoryBits = f.category;
    q.maskBits     = f.mask;
    return q;
}

// ── Debug draw (metres → pixels, Renderer2D shape calls) ─────────────────────────────────────
struct DrawContext {
    Renderer2D* r;
    float       ppm;
};
constexpr float kLine = 1.5f;

Color4 ToColor(b2HexColor c, unsigned char alpha = 220) {
    auto v = static_cast<uint32_t>(c);
    return { (unsigned char)((v >> 16) & 0xFF), (unsigned char)((v >> 8) & 0xFF),
             (unsigned char)(v & 0xFF), alpha };
}
Vec2 Px(b2Pos p, float ppm) { return { float(p.x) * ppm, float(p.y) * ppm }; }

void DrawPoly(b2WorldTransform xf, const b2Vec2* v, int n, b2HexColor color, void* ctx) {
    auto* d = static_cast<DrawContext*>(ctx);
    Color4 col = ToColor(color);
    for (int i = 0; i < n; ++i) {
        Vec2 a = Px(b2TransformWorldPoint(xf, v[i]), d->ppm);
        Vec2 b = Px(b2TransformWorldPoint(xf, v[(i + 1) % n]), d->ppm);
        d->r->DrawLine(a, b, kLine, col);
    }
}
void DrawPolygonFcn(b2WorldTransform xf, const b2Vec2* v, int n, b2HexColor color, void* ctx) {
    DrawPoly(xf, v, n, color, ctx);
}
void DrawSolidPolygonFcn(b2WorldTransform xf, const b2Vec2* v, int n, float, b2HexColor color, void* ctx) {
    DrawPoly(xf, v, n, color, ctx);
}
void DrawCircleFcn(b2Pos centre, float radius, b2HexColor color, void* ctx) {
    auto* d = static_cast<DrawContext*>(ctx);
    d->r->DrawCircleLines(Px(centre, d->ppm), radius * d->ppm, kLine, ToColor(color));
}
void DrawSolidCircleFcn(b2WorldTransform xf, b2Vec2 centre, float radius, b2HexColor color, void* ctx) {
    auto* d = static_cast<DrawContext*>(ctx);
    Vec2 c = Px(b2TransformWorldPoint(xf, centre), d->ppm);
    float r = radius * d->ppm;
    d->r->DrawCircle(c, r, ToColor(color, 40));
    d->r->DrawCircleLines(c, r, kLine, ToColor(color));
    d->r->DrawLine(c, { c.x + xf.q.c * r, c.y + xf.q.s * r }, kLine, ToColor(color));   // rotation
}
void DrawSolidCapsuleFcn(b2Pos p1, b2Pos p2, float radius, b2HexColor color, void* ctx) {
    auto* d = static_cast<DrawContext*>(ctx);
    Vec2 a = Px(p1, d->ppm), b = Px(p2, d->ppm);
    float r = radius * d->ppm;
    Color4 col = ToColor(color);
    d->r->DrawCircleLines(a, r, kLine, col);
    d->r->DrawCircleLines(b, r, kLine, col);
    Vec2 axis = (b - a).Normalize();
    Vec2 n = { -axis.y * r, axis.x * r };
    d->r->DrawLine(a + n, b + n, kLine, col);
    d->r->DrawLine(a - n, b - n, kLine, col);
}
void DrawLineFcn(b2Pos p1, b2Pos p2, b2HexColor color, void* ctx) {
    auto* d = static_cast<DrawContext*>(ctx);
    d->r->DrawLine(Px(p1, d->ppm), Px(p2, d->ppm), kLine, ToColor(color));
}
void DrawPointFcn(b2Pos p, float size, b2HexColor color, void* ctx) {
    auto* d = static_cast<DrawContext*>(ctx);
    d->r->DrawCircle(Px(p, d->ppm), size * 0.5f, ToColor(color));
}

} // namespace

// ── Lifetime ─────────────────────────────────────────────────────────────────────────────────

void PhysicsWorld2D::Init(const PhysicsSettings& settings) {
    Shutdown();
    m_Settings = settings;
    if (m_Settings.pixelsPerMetre <= 0.f) m_Settings.pixelsPerMetre = 64.f;
    if (m_Settings.subSteps < 1)          m_Settings.subSteps       = 1;

    const float ppm = m_Settings.pixelsPerMetre;
    b2WorldDef def = b2DefaultWorldDef();
    def.gravity     = { m_Settings.gravity.x / ppm, m_Settings.gravity.y / ppm };
    def.workerCount = 1;   // deterministic, no threads
    m_WorldId = PackWorld(b2CreateWorld(&def));

    ConnectSignals(m_Registry->Raw(), true);
}

void PhysicsWorld2D::Shutdown() {
    if (!IsInitialized()) return;
    auto& reg = m_Registry->Raw();
    ConnectSignals(reg, false);
    reg.clear<PhysicsBody>();                 // handlers are off: the world takes the bodies with it
    b2DestroyWorld(UnpackWorld(m_WorldId));
    m_WorldId = 0;
}

int PhysicsWorld2D::BodyCount() const {
    if (!IsInitialized()) return 0;
    return b2World_GetCounters(UnpackWorld(m_WorldId)).bodyCount;
}

uint64_t PhysicsWorld2D::BodyOf(Entity e) const {
    const auto* pb = m_Registry->Raw().try_get<PhysicsBody>(e);
    return pb ? pb->id : 0;
}

bool PhysicsWorld2D::EnsureBody(Entity e) {
    if (!IsInitialized() || !m_Registry->IsValid(e)) return false;
    auto& reg = m_Registry->Raw();
    if (reg.all_of<PhysicsBody>(e)) return true;
    if (!reg.all_of<RigidBody2D, Transform2D>(e)) return false;
    CreateBody(e);
    return true;
}

void PhysicsWorld2D::CreateBody(Entity e) {
    auto& reg = m_Registry->Raw();
    const auto& rb = reg.get<RigidBody2D>(e);
    const auto& t  = reg.get<Transform2D>(e);
    const float ppm = m_Settings.pixelsPerMetre;

    b2BodyDef bd = b2DefaultBodyDef();
    bd.type     = rb.type == BodyType::Static    ? b2_staticBody
                : rb.type == BodyType::Kinematic ? b2_kinematicBody
                                                 : b2_dynamicBody;
    bd.position            = b2ToPos(b2Vec2{ t.position.x / ppm, t.position.y / ppm });
    bd.rotation            = b2MakeRot(t.rotation * kDegToRad);
    bd.linearDamping       = rb.linearDamping;
    bd.angularDamping      = rb.angularDamping;
    bd.gravityScale        = rb.gravityScale;
    bd.motionLocks.angularZ = rb.fixedRotation;
    bd.isBullet            = rb.bullet;
    bd.userData            = ToUserData(e);
    b2BodyId body = b2CreateBody(UnpackWorld(m_WorldId), &bd);

    if (const auto* col = reg.try_get<Collider2D>(e)) {
        b2ShapeDef sd = b2DefaultShapeDef();
        sd.userData             = ToUserData(e);
        sd.material.friction    = col->friction;
        sd.material.restitution = col->restitution;
        sd.density              = col->density;
        sd.filter.categoryBits  = col->layer;
        sd.filter.maskBits      = col->collidesWith;
        sd.isSensor             = col->isSensor;
        sd.enableSensorEvents   = col->enableSensorEvents;
        sd.enableContactEvents  = !col->isSensor;   // PhysicsContacts on either side gets them
        const b2Vec2 offset = { col->offset.x / ppm, col->offset.y / ppm };
        constexpr float kMinHalf = 0.25f;           // px; Box2D rejects degenerate shapes
        if (col->shape == ColliderShape::Circle) {
            b2Circle circle{ offset, std::max(col->size.x, kMinHalf) / ppm };
            b2CreateCircleShape(body, &sd, &circle);
        } else {
            b2Polygon box = b2MakeOffsetBox(std::max(col->size.x * 0.5f, kMinHalf) / ppm,
                                            std::max(col->size.y * 0.5f, kMinHalf) / ppm,
                                            offset, b2Rot_identity);
            b2CreatePolygonShape(body, &sd, &box);
        }
    }

    if (rb.mass > 0.f && rb.type == BodyType::Dynamic) {
        b2MassData md = b2Body_GetMassData(body);
        md.rotationalInertia = md.mass > 0.f ? md.rotationalInertia * (rb.mass / md.mass) : 0.f;
        md.mass = rb.mass;
        b2Body_SetMassData(body, md);
    }

    reg.emplace<PhysicsBody>(e, PhysicsBody{ b2StoreBodyId(body), t.position, t.rotation, false });
    // Bodies move in the fixed step, so they render interpolated (no streak from the origin).
    if (!reg.all_of<Interpolation>(e))
        reg.emplace<Interpolation>(e, Interpolation{ t.position, t.rotation });
}

// ── Step ─────────────────────────────────────────────────────────────────────────────────────

void PhysicsWorld2D::PrepareStep() {
    auto& reg = m_Registry->Raw();

    // Event buffers: this step's begin / end lists start empty; persistent lists lose dead entries.
    for (auto [e, c] : reg.view<PhysicsContacts>().each()) {
        c.beginCount = 0;
        c.endedCount = 0;
        Prune(reg, c.touching, c.touchingCount);
    }
    for (auto [e, s] : reg.view<SensorOverlap>().each()) {
        s.enteredCount = 0;
        s.exitedCount  = 0;
        Prune(reg, s.inside, s.insideCount);
    }

    // Lazy creation: everything spawned since the last step, whatever order its components came in.
    m_Pending.clear();
    for (auto e : reg.view<RigidBody2D, Transform2D>(entt::exclude<PhysicsBody>))
        m_Pending.push_back(e);
    for (auto e : m_Pending) CreateBody(e);

#ifdef ENGINE_DEBUG
    // Position authority: Transform2D of a body entity is written by the sync only.
    for (auto [e, pb, t] : reg.view<PhysicsBody, Transform2D>().each()) {
        if (pb.warned) continue;
        const bool fixedRot = reg.get<RigidBody2D>(e).fixedRotation;
        if (std::fabs(t.position.x - pb.syncedPos.x) > 0.01f ||
            std::fabs(t.position.y - pb.syncedPos.y) > 0.01f ||
            (!fixedRot && std::fabs(t.rotation - pb.syncedRot) > 0.01f)) {
            pb.warned = true;
            LOG_WARN("Physics: Transform2D of entity " + std::to_string(entt::to_integral(e)) +
                     " was written outside the physics sync; it is overwritten by the body. "
                     "Use Physics::Teleport / SetVelocity / ApplyImpulse.");
        }
    }
#endif
}

void PhysicsWorld2D::ApplyTimeScale(bool restore) {
    auto& reg = m_Registry->Raw();
    for (auto [e, pb, ts] : reg.view<PhysicsBody, TimeScale>().each()) {
        const float s = std::clamp(ts.scale, 0.f, 1.f);
        if (s >= 1.f) continue;
        b2BodyId id = b2LoadBodyId(pb.id);
        if (b2Body_GetType(id) == b2_staticBody) continue;
        if (!restore) {
            b2Vec2 v = b2Body_GetLinearVelocity(id);
            ts.savedLinear  = { v.x, v.y };
            ts.savedAngular = b2Body_GetAngularVelocity(id);
            b2Body_SetLinearVelocity(id, { v.x * s, v.y * s });
            b2Body_SetAngularVelocity(id, ts.savedAngular * s);
        } else if (s > 1e-4f) {
            b2Vec2 v = b2Body_GetLinearVelocity(id);
            b2Body_SetLinearVelocity(id, { v.x / s, v.y / s });
            b2Body_SetAngularVelocity(id, b2Body_GetAngularVelocity(id) / s);
        } else {
            b2Body_SetLinearVelocity(id, { ts.savedLinear.x, ts.savedLinear.y });
            b2Body_SetAngularVelocity(id, ts.savedAngular);
        }
    }
}

void PhysicsWorld2D::ReadEvents() {
    auto& reg = m_Registry->Raw();
    const b2WorldId world = UnpackWorld(m_WorldId);

    const b2ContactEvents ce = b2World_GetContactEvents(world);
    for (int i = 0; i < ce.beginCount; ++i) {
        const auto& ev = ce.beginEvents[i];
        if (!b2Shape_IsValid(ev.shapeIdA) || !b2Shape_IsValid(ev.shapeIdB)) continue;
        Entity a = ShapeEntity(ev.shapeIdA), b = ShapeEntity(ev.shapeIdB);
        if (auto* c = reg.try_get<PhysicsContacts>(a)) {
            Push(c->begin, c->beginCount, b);
            PushUnique(c->touching, c->touchingCount, b);
        }
        if (auto* c = reg.try_get<PhysicsContacts>(b)) {
            Push(c->begin, c->beginCount, a);
            PushUnique(c->touching, c->touchingCount, a);
        }
    }
    for (int i = 0; i < ce.endCount; ++i) {
        const auto& ev = ce.endEvents[i];
        // A destroyed shape has no user data left; its partner is pruned at the next step.
        if (!b2Shape_IsValid(ev.shapeIdA) || !b2Shape_IsValid(ev.shapeIdB)) continue;
        Entity a = ShapeEntity(ev.shapeIdA), b = ShapeEntity(ev.shapeIdB);
        if (auto* c = reg.try_get<PhysicsContacts>(a))
            if (Erase(c->touching, c->touchingCount, b)) Push(c->ended, c->endedCount, b);
        if (auto* c = reg.try_get<PhysicsContacts>(b))
            if (Erase(c->touching, c->touchingCount, a)) Push(c->ended, c->endedCount, a);
    }

    const b2SensorEvents se = b2World_GetSensorEvents(world);
    for (int i = 0; i < se.beginCount; ++i) {
        const auto& ev = se.beginEvents[i];
        if (!b2Shape_IsValid(ev.sensorShapeId) || !b2Shape_IsValid(ev.visitorShapeId)) continue;
        Entity visitor = ShapeEntity(ev.visitorShapeId);
        if (auto* s = reg.try_get<SensorOverlap>(ShapeEntity(ev.sensorShapeId))) {
            Push(s->entered, s->enteredCount, visitor);
            PushUnique(s->inside, s->insideCount, visitor);
        }
    }
    for (int i = 0; i < se.endCount; ++i) {
        const auto& ev = se.endEvents[i];
        if (!b2Shape_IsValid(ev.sensorShapeId) || !b2Shape_IsValid(ev.visitorShapeId)) continue;
        Entity visitor = ShapeEntity(ev.visitorShapeId);
        if (auto* s = reg.try_get<SensorOverlap>(ShapeEntity(ev.sensorShapeId)))
            if (Erase(s->inside, s->insideCount, visitor)) Push(s->exited, s->exitedCount, visitor);
    }
}

void PhysicsWorld2D::Step(float step) {
    if (!IsInitialized()) return;
    PrepareStep();
    ApplyTimeScale(false);
    b2World_Step(UnpackWorld(m_WorldId), step, m_Settings.subSteps);
    ApplyTimeScale(true);
    ReadEvents();
}

void PhysicsWorld2D::SyncTransforms() {
    if (!IsInitialized()) return;
    auto& reg = m_Registry->Raw();
    const float ppm = m_Settings.pixelsPerMetre;
    for (auto [e, pb, t, rb] : reg.view<PhysicsBody, Transform2D, RigidBody2D>().each()) {
        if (rb.type == BodyType::Static) continue;
        b2BodyId id = b2LoadBodyId(pb.id);
        b2Pos p = b2Body_GetPosition(id);
        t.position = { float(p.x) * ppm, float(p.y) * ppm };
        if (!rb.fixedRotation) t.rotation = b2Rot_GetAngle(b2Body_GetRotation(id)) * kRadToDeg;
        pb.syncedPos = t.position;
        pb.syncedRot = t.rotation;
    }
}

// ── Body access ──────────────────────────────────────────────────────────────────────────────

void PhysicsWorld2D::SetVelocity(Entity e, Vec2 v) {
    if (!EnsureBody(e)) return;
    const float ppm = m_Settings.pixelsPerMetre;
    b2Body_SetLinearVelocity(b2LoadBodyId(BodyOf(e)), { v.x / ppm, v.y / ppm });
}

Vec2 PhysicsWorld2D::GetVelocity(Entity e) const {
    uint64_t id = BodyOf(e);
    if (!id) return {};
    b2Vec2 v = b2Body_GetLinearVelocity(b2LoadBodyId(id));
    return { v.x * m_Settings.pixelsPerMetre, v.y * m_Settings.pixelsPerMetre };
}

void PhysicsWorld2D::ApplyImpulse(Entity e, Vec2 j) {
    if (!EnsureBody(e)) return;
    const float ppm = m_Settings.pixelsPerMetre;
    b2Body_ApplyLinearImpulseToCenter(b2LoadBodyId(BodyOf(e)), { j.x / ppm, j.y / ppm }, true);
}

void PhysicsWorld2D::Teleport(Entity e, Vec2 pos) {
    if (!EnsureBody(e)) return;
    auto& reg = m_Registry->Raw();
    b2BodyId id = b2LoadBodyId(BodyOf(e));
    const float ppm = m_Settings.pixelsPerMetre;
    b2Body_SetTransform(id, b2ToPos(b2Vec2{ pos.x / ppm, pos.y / ppm }), b2Body_GetRotation(id));

    auto& t  = reg.get<Transform2D>(e);
    auto& pb = reg.get<PhysicsBody>(e);
    t.position   = pos;
    pb.syncedPos = pos;
    if (auto* in = reg.try_get<Interpolation>(e)) in->prevPos = pos;   // no streak across the map
}

void PhysicsWorld2D::SetEnabled(Entity e, bool enabled) {
    if (!EnsureBody(e)) return;
    b2BodyId id = b2LoadBodyId(BodyOf(e));
    if (enabled) b2Body_Enable(id);
    else         b2Body_Disable(id);
}

bool PhysicsWorld2D::IsEnabled(Entity e) const {
    uint64_t id = BodyOf(e);
    return id && b2Body_IsEnabled(b2LoadBodyId(id));
}

float PhysicsWorld2D::GetMass(Entity e) const {
    uint64_t id = BodyOf(e);
    return id ? b2Body_GetMass(b2LoadBodyId(id)) : 0.f;
}

// ── Queries ──────────────────────────────────────────────────────────────────────────────────

RayHit PhysicsWorld2D::RayCast(Vec2 from, Vec2 to, const CollisionFilter& filter) const {
    CastContext ctx{ &filter, m_Settings.pixelsPerMetre, {} };
    if (!IsInitialized()) return ctx.best;
    const float ppm = m_Settings.pixelsPerMetre;
    b2World_CastRay(UnpackWorld(m_WorldId), b2ToPos(b2Vec2{ from.x / ppm, from.y / ppm }),
                    { (to.x - from.x) / ppm, (to.y - from.y) / ppm }, ToB2(filter),
                    &ClosestCallback, &ctx);
    return ctx.best;
}

ShapeHit PhysicsWorld2D::CircleCast(Vec2 from, Vec2 to, float radius,
                                    const CollisionFilter& filter) const {
    CastContext ctx{ &filter, m_Settings.pixelsPerMetre, {} };
    if (!IsInitialized()) return ctx.best;
    const float ppm = m_Settings.pixelsPerMetre;
    b2Vec2 centre = { from.x / ppm, from.y / ppm };
    b2ShapeProxy proxy = b2MakeProxy(&centre, 1, radius / ppm);
    b2World_CastShape(UnpackWorld(m_WorldId), b2Pos_zero, &proxy,
                      { (to.x - from.x) / ppm, (to.y - from.y) / ppm }, ToB2(filter),
                      &ClosestCallback, &ctx);
    return ctx.best;
}

int PhysicsWorld2D::OverlapCircle(Vec2 centre, float radius, const CollisionFilter& filter,
                                  Entity* out, int capacity) const {
    if (!IsInitialized() || !out || capacity <= 0) return 0;
    const float ppm = m_Settings.pixelsPerMetre;
    b2Vec2 c = { centre.x / ppm, centre.y / ppm };
    b2ShapeProxy proxy = b2MakeProxy(&c, 1, radius / ppm);
    OverlapContext ctx{ &filter, out, capacity, 0 };
    b2World_OverlapShape(UnpackWorld(m_WorldId), b2Pos_zero, &proxy, ToB2(filter),
                         &OverlapCallback, &ctx);
    return ctx.count;
}

int PhysicsWorld2D::OverlapBox(Rect box, float angleDeg, const CollisionFilter& filter,
                               Entity* out, int capacity) const {
    if (!IsInitialized() || !out || capacity <= 0) return 0;
    const float ppm = m_Settings.pixelsPerMetre;
    const float hw = box.w * 0.5f / ppm, hh = box.h * 0.5f / ppm;
    const b2Vec2 corners[4] = { { -hw, -hh }, { hw, -hh }, { hw, hh }, { -hw, hh } };
    const b2Vec2 centre = { (box.x + box.w * 0.5f) / ppm, (box.y + box.h * 0.5f) / ppm };
    b2ShapeProxy proxy = b2MakeOffsetProxy(corners, 4, 0.f, centre, b2MakeRot(angleDeg * kDegToRad));
    OverlapContext ctx{ &filter, out, capacity, 0 };
    b2World_OverlapShape(UnpackWorld(m_WorldId), b2Pos_zero, &proxy, ToB2(filter),
                         &OverlapCallback, &ctx);
    return ctx.count;
}

// ── Debug draw ───────────────────────────────────────────────────────────────────────────────

void PhysicsWorld2D::DebugDraw(Renderer2D& renderer) const {
    if (!IsInitialized()) return;
    DrawContext ctx{ &renderer, m_Settings.pixelsPerMetre };
    b2DebugDraw dd = b2DefaultDebugDraw();
    dd.DrawPolygonFcn      = &DrawPolygonFcn;
    dd.DrawSolidPolygonFcn = &DrawSolidPolygonFcn;
    dd.DrawCircleFcn       = &DrawCircleFcn;
    dd.DrawSolidCircleFcn  = &DrawSolidCircleFcn;
    dd.DrawSolidCapsuleFcn = &DrawSolidCapsuleFcn;
    dd.DrawLineFcn         = &DrawLineFcn;
    dd.DrawPointFcn        = &DrawPointFcn;
    dd.drawShapes          = true;
    dd.context             = &ctx;
    b2World_Draw(UnpackWorld(m_WorldId), &dd);
}

} // namespace Zhenzhu
