#include "FighterSystems.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton2D.hpp"
#include "ecs/components/Transform2D.hpp"
#include "physics/Physics.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

namespace {

constexpr float kStandStill = 1.f;    // px/s: slower than this counts as standing

// Small xorshift, so a crowd behaves the same on every run (self-test, frame-rate comparisons).
float Random01(uint32_t& s) {
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (float)(s & 0xFFFFFFu) / (float)0x1000000u;
}

} // namespace

void WanderSystem::Update(Registry& reg, float step) {
    for (auto [e, w, f] : reg.View<Wanderer, Fighter>().each()) {
        w.thinkLeft -= step;
        if (w.thinkLeft > 0.f) continue;
        w.thinkLeft = Math2D::Lerp(m_T->thinkMin, m_T->thinkMax, Random01(w.seed));
        const float what  = Random01(w.seed);
        const float angle = Random01(w.seed) * 2.f * 3.14159265f;
        const float speed = what < 0.25f ? 0.f : what < 0.6f ? m_T->walkSpeed : m_T->runSpeed;
        f.want = { std::cos(angle) * speed, std::sin(angle) * speed };
        if (Random01(w.seed) < 0.5f) f.attack = true;
    }
}

void FighterMoveSystem::Update(World& world, float step) {
    for (auto [e, f, ctrl] : world.registry.View<Fighter, AnimController>().each()) {
        f.stunLeft = std::max(0.f, f.stunLeft - step);
        if (f.downLeft > 0.f) {
            f.downLeft = std::max(0.f, f.downLeft - step);
            if (f.downLeft <= 0.f) f.hitsTaken = 0;
        }
        if (f.stunLeft > 0.f) continue;              // the knock-back slides out on damping
        const bool ground = f.downLeft > 0.f || m_T->OnGround(ctrl.state);
        const Vec2 goal = ground ? Vec2{} : f.want;
        Vec2 v = Physics::GetVelocity(world, e);
        const Vec2 d = { goal.x - v.x, goal.y - v.y };
        const float len = std::hypot(d.x, d.y), most = m_T->acceleration * step;
        v = len <= most ? goal : Vec2{ v.x + d.x / len * most, v.y + d.y / len * most };
        Physics::DriveVelocity(world, e, v, step);
        if (!ground && std::fabs(f.want.x) > kStandStill) f.faceDir = f.want.x > 0.f ? 1.f : -1.f;
    }
}

void SwordHitSystem::Update(World& world, float step) {
    Registry& reg = world.registry;
    const CollisionFilter filter = world.physics.Layers().Only({ "fighter" });
    for (auto [e, f, t] : reg.View<Fighter, Transform2D>().each()) {
        if (f.windowLeft <= 0.f) continue;
        f.windowLeft -= step;
        if (f.downLeft > 0.f) { f.windowLeft = 0.f; continue; }
        Entity found[8];
        CollisionFilter mine = filter;
        mine.ignore = e;
        const int n = world.physics.OverlapCircle({ t.position.x + f.faceDir * m_T->hitReach, t.position.y },
                                                  m_T->hitRadius, mine, found, 8);
        for (int i = 0; i < n; ++i) {
            auto* o = reg.Raw().try_get<Fighter>(found[i]);
            if (!o || o->downLeft > 0.f || m_T->OnGround(reg.Get<AnimController>(found[i]).state)) continue;
            if (!f.hitOnce.TryAdd(found[i])) continue;
            ++m_Hits;
            o->stunLeft = m_T->stunTime;
            Physics::SetVelocity(world, found[i], { f.faceDir * m_T->knockBack, 0.f });
            if (++o->hitsTaken >= m_T->hitsToFall) o->downLeft = m_T->downTime;
            else                                   o->hurt = true;
        }
    }
}

void FighterParamSystem::Update(World& world, float) {
    for (auto [e, f, ctrl, t] : world.registry.View<Fighter, AnimController, Transform2D>().each()) {
        const Vec2 v = Physics::GetVelocity(world, e);
        const float speed = f.stunLeft > 0.f ? 0.f : std::hypot(v.x, v.y) / m_T->scale;   // rig units / s
        AnimControllers::SetFloat(ctrl, m_T->paramSpeed, speed);
        AnimControllers::SetBool(ctrl, m_T->paramDown, f.downLeft > 0.f);
        const bool up = f.downLeft <= 0.f && !m_T->OnGround(ctrl.state);
        // A press during a swing is dropped, not saved up: a trigger stays set until it is used.
        if (f.attack && up && ctrl.Layer(m_T->layerAction).state == m_T->stateNoAction)
            AnimControllers::SetTrigger(ctrl, m_T->paramAttack);
        if (f.hurt && up) AnimControllers::SetTrigger(ctrl, m_T->paramHurt);
        f.attack = f.hurt = false;
        t.scale = { f.faceDir * m_T->scale, m_T->scale };
    }
}

void HitEventSystem::Update(Registry& reg, float) {
    for (auto [e, f, ev] : reg.View<Fighter, AnimEvents>().each())
        for (int i = 0; i < ev.count; ++i)
            if ((int)ev.events[i].event == m_T->eventHit) {
                f.windowLeft = ev.events[i].floatValue;
                f.hitOnce.Clear();
            }
}

} // namespace Zhenzhu
