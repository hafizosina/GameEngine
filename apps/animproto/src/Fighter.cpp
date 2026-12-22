#include "Fighter.hpp"
#include "anim/SkeletonData.hpp"
#include "data/GameConfigDB.hpp"
#include "utils/Logger.hpp"

namespace Zhenzhu {

bool LoadFighterTuning(FighterTuning& t, const GameConfigDB& cfg, const SkeletonData* rig) {
    auto f = [&cfg](const char* key, float& v) { v = cfg.GetFloat(key, v); };
    f("fighter.scale", t.scale);             f("fighter.bodyRadius", t.bodyRadius);
    f("fighter.runSpeed", t.runSpeed);       f("fighter.walkBelow", t.walkBelow);
    f("fighter.walkSpeed", t.walkSpeed);     f("fighter.acceleration", t.acceleration);
    f("fighter.hitReach", t.hitReach);       f("fighter.hitRadius", t.hitRadius);
    f("fighter.knockBack", t.knockBack);     f("fighter.damping", t.damping);
    f("fighter.stunTime", t.stunTime);       f("fighter.downTime", t.downTime);
    f("crowd.thinkMin", t.thinkMin);         f("crowd.thinkMax", t.thinkMax);
    t.hitsToFall = cfg.GetInt("fighter.hitsToFall", t.hitsToFall);

    const int ci = rig ? rig->FindController("fighter") : -1;
    if (ci < 0) { LOG_ERROR("animproto: no fighter rig or controller"); return false; }
    const AnimControllerData& c = rig->controllers[(size_t)ci];
    t.controller  = &c;
    t.paramSpeed  = c.FindParam("speed");
    t.paramAttack = c.FindParam("attack");
    t.paramHurt   = c.FindParam("hurt");
    t.paramDown   = c.FindParam("down");
    t.stateFall   = c.FindState("fall");
    t.stateDown   = c.FindState("down");
    t.stateGetUp  = c.FindState("getup");
    t.layerAction = c.FindLayer("action");
    t.eventHit    = rig->FindEvent("hit");
    if (t.layerAction > 0) t.stateNoAction = c.Layer(t.layerAction).FindState("none");
    const bool ok = t.paramSpeed >= 0 && t.paramAttack >= 0 && t.paramHurt >= 0 && t.paramDown >= 0
                 && t.stateNoAction >= 0 && t.eventHit >= 0;
    if (!ok) LOG_ERROR("animproto: the fighter controller misses a parameter, layer or event");
    return ok;
}

} // namespace Zhenzhu
