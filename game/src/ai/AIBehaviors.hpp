#pragma once
#include <cmath>
#include <random>
#include "ecs/Entity.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ai/Awareness.hpp"
#include "movement/CharacterControl.hpp"
#include "utils/Math2D.hpp"

// NOTE — Future: EntityMemory component
// If entities need to remember what they saw after the target leaves awareness range
// (e.g. last known player position, remembered food location), add an EntityMemory
// component that stores {position, tag, timestamp}. AIBehaviors can then fall back
// to memory when nothing is seen. Keep it separate from Awareness so the cost
// is only paid by entities that actually need it.

namespace Zhenzhu {

// Per-entity wander state — attach alongside other AI components.
struct WanderBehavior {
    Vec2  direction   = {1.f, 0.f};
    float timer       = 0.f;
    float changeEvery = 2.0f; // seconds between direction changes
};

// Game-specific steering behaviors. Add new ones here as the game grows.
// Each method is a self-contained action or condition — plug directly into
// FSM onEnter/onUpdate/onExit or call from a Script component.
//
// Steering only writes CharacterControl (desiredDir, maxSpeed); ControlSystem turns that into the
// body's velocity and Box2D keeps bodies apart (no separation steering needed). Sensing reads
// Awareness, filled by AwarenessSystem from a physics overlap query.
class AIBehaviors {
public:

    // ── SeekFirst<Tag> ────────────────────────────────────────────────
    // Moves toward the first seen entity that carries Tag at speed px/s.
    // Stops within arrivalRadius of the target, or when nothing with Tag is seen.
    template<typename Tag>
    static void SeekFirst(entt::registry& reg, Entity self, float /*dt*/, float speed,
                          float arrivalRadius = 5.f) {
        if (!reg.all_of<Transform2D, CharacterControl, Awareness>(self)) return;

        auto& trans = reg.get<Transform2D>(self);
        auto& ctrl  = reg.get<CharacterControl>(self);
        auto& aware = reg.get<Awareness>(self);
        ctrl.maxSpeed = speed;

        for (int i = 0; i < aware.seenCount; ++i) {
            entt::entity h = aware.seen[i];
            if (!reg.valid(h) || !reg.all_of<Tag, Transform2D>(h)) continue;

            Vec2  toTarget = reg.get<Transform2D>(h).position - trans.position;
            float dist     = toTarget.Length();
            ctrl.desiredDir = (dist > arrivalRadius) ? toTarget.Normalize() : Vec2{0, 0};
            return;
        }

        ctrl.desiredDir = {0, 0};
    }

    // ── Wander ───────────────────────────────────────────────────────
    // Moves in a random direction, picks a new one every WanderBehavior.changeEvery seconds.
    static void Wander(entt::registry& reg, Entity self, float dt, float speed) {
        if (!reg.all_of<CharacterControl, WanderBehavior>(self)) return;
        auto& wb   = reg.get<WanderBehavior>(self);
        auto& ctrl = reg.get<CharacterControl>(self);

        wb.timer += dt;
        if (wb.timer >= wb.changeEvery) {
            wb.timer = 0.f;
            static std::mt19937 rng(std::random_device{}());
            std::uniform_real_distribution<float> angleDist(0.f, 6.2831853f);
            float angle  = angleDist(rng);
            wb.direction = {std::cos(angle), std::sin(angle)};
        }

        ctrl.desiredDir = wb.direction;
        ctrl.maxSpeed   = speed;
    }

    // ── TagSeen<Tag> ──────────────────────────────────────────────────
    // FSM condition: true when any seen entity carries the given tag.
    template<typename Tag>
    static bool TagSeen(entt::registry& reg, Entity self, float /*dt*/) {
        if (!reg.all_of<Awareness>(self)) return false;
        auto& aware = reg.get<Awareness>(self);
        for (int i = 0; i < aware.seenCount; ++i) {
            entt::entity h = aware.seen[i];
            if (reg.valid(h) && reg.all_of<Tag>(h)) return true;
        }
        return false;
    }
};

} // namespace Zhenzhu
