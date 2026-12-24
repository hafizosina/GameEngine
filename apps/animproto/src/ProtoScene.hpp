#pragma once
#include "Fighter.hpp"
#include "FighterSystems.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "renderer/RenderQueue.hpp"
#include "scene/Scene.hpp"
#include "ui/core/UICanvas.hpp"
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace Zhenzhu {

class UIButton;
class UILabel;
class UIJoystick;

// The animation prototype: one arena, one controllable fighter, dummies to hit and a crowd to
// measure. It exists to try engine/anim in a playable setting (mixing, layers, additive, events).
class ProtoScene : public Scene {
public:
    explicit ProtoScene(bool selfTest) : m_SelfTest(selfTest) {}

    void OnEnter() override;
    void OnExit() override;
    void OnPause() override;
    void Update(float dt) override;
    void Render() override;
    void RenderUI() override;

    static int SelfTestFailures() { return s_Failures; }

private:
    void   BuildHud();
    void   AddWall(Rect r);
    Entity SpawnFighter(Vec2 pos, bool player);
    void   SetCrowd(int count);
    void   SetMixing(bool on);
    void   SetSoft(bool on);
    void   Dress(Entity e);
    void   ReadInput();
    void   RefreshStatus(float dt);

    // --selftest: one step per frame, real touches on the real buttons.
    void BuildSelfTest();
    void Touch(int id, int phase, Vec2 uiPos);
    Vec2 CenterOf(const std::string& node);
    void Check(const std::string& what, bool ok, const std::string& detail);
    const Fighter&        Player() { return m_Registry.Get<Fighter>(m_Player); }
    const AnimController& PlayerCtrl() { return m_Registry.Get<AnimController>(m_Player); }
    std::string BodyState(Entity e);

    FighterTuning        m_Tuning;
    const SkeletonData*  m_Rig = nullptr;
    SwordHitSystem*      m_Sword = nullptr;
    Rect                 m_Arena{};
    std::vector<int>     m_CrowdSizes;
    int                  m_CrowdStep = 0, m_Dummies = 0;
    Entity               m_Player = NullEntity;
    std::vector<Entity>  m_Others;
    bool                 m_Mixing = true, m_ShowBones = false, m_Soft = true;

    RenderQueue          m_Queue;
    SkeletonRenderSystem m_Skeletons;

    UICanvas    m_Canvas;
    UIJoystick* m_Stick = nullptr;
    UIButton*   m_MixButton = nullptr;
    UIButton*   m_BonesButton = nullptr;
    UIButton*   m_SoftButton = nullptr;
    UIButton*   m_CrowdButton = nullptr;
    UILabel*    m_Status = nullptr;
    float       m_WorldMs = 0.f, m_SubmitMs = 0.f, m_FrameMs = 0.f, m_StatusLeft = 0.f, m_LogLeft = 0.f;

    bool                              m_SelfTest = false;
    std::deque<std::function<void()>> m_Steps;
    int                               m_Checks = 0;
    static int                        s_Failures;
};

} // namespace Zhenzhu
