#pragma once
#include "anim/AnimControllerData.hpp"
#include "ecs/Entity.hpp"
#include "physics/HitOnce.hpp"
#include "utils/Math2D.hpp"
#include <cstdint>

namespace Zhenzhu {

class GameConfigDB;
struct SkeletonData;

// One fighter: the player, a dummy, or one of the crowd. Pure data; FighterSystems.hpp moves it.
// It never names an animation: the rig's controller picks those from four parameters.
struct Fighter {
    Vec2       want       = {};       // wished velocity, px/s (joystick, keys or the wanderer)
    bool       attack     = false;    // asked for this frame; consumed by FighterParamSystem
    bool       hurt       = false;
    float      faceDir    = 1.f;      // +1 right, -1 left
    float      windowLeft = 0.f;      // s the sword still hits; opened by the "hit" animation event
    HitOnce<8> hitOnce;               // each target once per swing
    float      stunLeft   = 0.f;      // s without control after a hit (the knock-back slides)
    float      downLeft   = 0.f;      // s left on the ground
    int        hitsTaken  = 0;        // since the last fall
};

// Walks around on its own: a new direction (or a pause, or a swing) every few tenths of a second.
struct Wanderer {
    float    thinkLeft = 0.f;
    uint32_t seed      = 1;
};

// Numbers from game_config.json, and the controller's parameters as indices (resolved once).
struct FighterTuning {
    float scale = 1.f, bodyRadius = 20.f, runSpeed = 240.f, walkBelow = 0.6f, walkSpeed = 75.f;
    float acceleration = 1400.f, hitReach = 58.f, hitRadius = 34.f, knockBack = 260.f, damping = 6.f;
    float stunTime = 0.25f, downTime = 1.6f, thinkMin = 0.6f, thinkMax = 2.4f;
    int   hitsToFall = 3;

    const AnimControllerData* controller = nullptr;
    int paramSpeed = -1, paramAttack = -1, paramHurt = -1, paramDown = -1;
    int stateFall = -1, stateDown = -1, stateGetUp = -1;   // body layer: no control in these
    int layerAction = -1, stateNoAction = -1;
    int eventHit = -1;

    bool OnGround(int bodyState) const {
        return bodyState == stateFall || bodyState == stateDown || bodyState == stateGetUp;
    }
};

// False when the rig, its controller or a parameter is missing (logged).
bool LoadFighterTuning(FighterTuning& out, const GameConfigDB& cfg, const SkeletonData* rig);

} // namespace Zhenzhu
