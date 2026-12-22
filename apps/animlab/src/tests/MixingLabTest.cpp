// Anim Lab screen 5: Mixing — animation stage 2. Two fighters (rig.fighter) get the same speed;
// only the right one attacks and flinches. The left one is the live reference: during an attack the
// legs of both must be identical (bone mask), and after a flinch the whole pose must be again
// (additive). Mixing off makes every transition cut, to compare by eye.
#include "AnimLabTests.hpp"
#include "StageView.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonSystems.hpp"
#include "core/ServiceLocator.hpp"
#include "ui/widgets/UISlider.hpp"
#include "world/World.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

namespace {

constexpr const char* kRigId      = "rig.fighter";
constexpr const char* kController = "fighter";
constexpr float kViewHeight = 135.f;    // skeleton units shown in the view's height
constexpr float kGroundAt   = 0.86f;
constexpr float kFigureX    = 45.f;     // the figures stand at ± this
constexpr float kWalkSpeed  = 58.f;     // units / s: the walk's own pace, and the run's
constexpr float kRunSpeed   = 190.f;
constexpr float kMaxMix     = 0.6f;     // slider, s
constexpr float kStartMix   = 0.2f;

class MixingLabTest : public LabTest {
public:
    std::string Name() const override { return "Mixing"; }
    std::string Instructions() const override {
        return "Press Walk, Run and Idle in any order. While running press Attack, then Flinch, then "
               "both together. Turn Mixing off and repeat, then on again. Drag the mix time and "
               "switch between Run and Idle.";
    }
    std::string Expected() const override {
        return "With mixing on every change flows, also when you press quickly. With mixing off it "
               "snaps. The right figure attacks with its upper body while its legs keep running, in "
               "step with the left figure, which never attacks. A flinch jolts whatever is playing "
               "and flashes red. A longer mix time makes changes softer.";
    }

    void Build(UINode& area, LabEnv&) override {
        if (!m_Ready) Setup();
        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);
        auto* row = AddRow(*col, 10.f, Align::Center);
        const Vec2 kBtn = { 96.f, 56.f };
        AddButton(*row, "Idle",   kBtn, [this] { m_Speed = 0.f; })->name = "mix_idle";
        AddButton(*row, "Walk",   kBtn, [this] { m_Speed = kWalkSpeed; })->name = "mix_walk";
        AddButton(*row, "Run",    kBtn, [this] { m_Speed = kRunSpeed; })->name = "mix_run";
        AddButton(*row, "Attack", kBtn, [this] { Trigger(m_PAttack); })->name = "mix_attack";
        AddButton(*row, "Flinch", kBtn, [this] { Trigger(m_PHurt); })->name = "mix_flinch";
        AddButton(*row, "Bones",  kBtn, [this] { m_ShowBones = !m_ShowBones; })->name = "mix_bones";

        auto* row2 = AddRow(*col, 14.f, Align::Center);
        m_MixButton = AddButton(*row2, MixLabel(), { 150.f, 56.f }, [this] { SetMixing(!m_Mixing); });
        m_MixButton->name = "mix_toggle";
        m_TimeLabel = AddLabel(*row2, TimeLabel());
        auto* s = row2->Add<UISlider>(0.f, kMaxMix);
        s->name  = "mix_time";
        s->size  = { 260.f, 48.f };
        s->step  = 0.05f;
        s->value = m_MixTime;
        s->onChange = [this](float v) { SetMixTime(v); };

        auto* view = col->Add<StageView>();
        view->name       = "mix_view";
        view->grow       = 1.f;
        view->reg        = &m_World.registry;
        view->showBones  = &m_ShowBones;
        view->viewHeight = kViewHeight;
        view->groundAt   = kGroundAt;
        m_View = view;
    }

    void Update(float dt, LabEnv&) override {
        if (!m_Bound) return;
        Registry& reg = m_World.registry;
        for (Entity e : { m_Left, m_Right })
            AnimControllers::SetFloat(reg.Get<AnimController>(e), m_PSpeed, m_Speed);

        const Skeleton2D& sk = reg.Get<Skeleton2D>(m_Right);
        for (size_t i = 0; i < m_Before.size(); ++i) m_Before[i] = sk.pose.local[i].rotation;
        m_World.Update(dt);

        const AnimController& c = reg.Get<AnimController>(m_Right);
        if (c.changed) {   // how far any joint moved in the frame the state changed
            m_Jump = 0.f;
            for (size_t i = 0; i < m_Before.size(); ++i)
                m_Jump = std::max(m_Jump, std::fabs(std::remainder(sk.pose.local[i].rotation - m_Before[i], 360.f)));
        }
        const AnimEvents& ev = reg.Get<AnimEvents>(m_Right);
        for (int i = 0; i < ev.count; ++i) {
            if ((int)ev.events[i].event == m_EHit)      ++m_Hits;
            if ((int)ev.events[i].event == m_EFootstep) ++m_Footsteps;
        }
        m_View->groundScroll += m_Speed * dt;
        Measure();
    }

    StatList Stats() const override {
        if (!m_Bound)
            return { { "skeleton", "NOT LOADED (" + std::string(kRigId) + " / controller " + kController + ")" } };
        const AnimController& c = m_World.registry.Get<AnimController>(m_Right);
        const AnimTracks& tr = m_World.registry.Get<AnimTracks>(m_Right);
        auto state = [&](int layer) {
            const int s = c.Layer(layer).state;
            return s >= 0 ? m_Ctrl.Layer(layer).states[(size_t)s].name : std::string("-");
        };
        return {
            { "skeleton", std::to_string(m_Data->bones.size()) + " bones, "
                          + std::to_string(m_Data->animations.size()) + " animations, "
                          + std::to_string(m_Data->masks.size()) + " mask, "
                          + std::to_string(m_Ctrl.LayerCount()) + " layers" },
            { "body state", state(0) },
            { "action state", state(1) },
            { "react state", state(2) },
            { "mixing", m_Mixing ? "on" : "off" },
            { "mix time (s)", Fmt(m_MixTime, 2) },
            { "body mix running", tr.track[0].IsMixing() ? "yes" : "no" },
            { "largest joint jump at last change (deg)", Fmt(m_Jump, 1) },
            { "legs vs left figure (units)", Fmt(m_LegDiff, 3) },
            { "sword arm vs left figure (units)", Fmt(m_ArmDiff, 3) },
            { "hit events", std::to_string(m_Hits) },
            { "footsteps", std::to_string(m_Footsteps) },
            { "bones overlay", m_ShowBones ? "on" : "off" },
        };
    }

private:
    std::string MixLabel()  const { return m_Mixing ? "Mixing: on" : "Mixing: off"; }
    std::string TimeLabel() const { return "Mix " + Fmt(m_MixTime, 2) + " s"; }

    void Setup() {
        m_Ready = true;
        auto* lib = ServiceLocator::Get<SkeletonLibrary>();
        m_Data = lib ? lib->Get(kRigId) : nullptr;
        const int ci = m_Data ? m_Data->FindController(kController) : -1;
        if (ci < 0) return;
        m_Ctrl = m_Data->controllers[(size_t)ci];   // own copy: the slider edits its mix times
        m_PSpeed    = m_Ctrl.FindParam("speed");
        m_PAttack   = m_Ctrl.FindParam("attack");
        m_PHurt     = m_Ctrl.FindParam("hurt");
        m_EHit      = m_Data->FindEvent("hit");
        m_EFootstep = m_Data->FindEvent("footstep");
        const char* legs[] = { "n_thigh", "n_shin", "n_foot", "f_thigh", "f_shin", "f_foot" };
        for (int i = 0; i < kLegBones; ++i) m_Legs[i] = m_Data->FindBone(legs[i]);
        m_Arm = m_Data->FindBone("n_lower_arm");
        m_Before.resize(m_Data->bones.size());
        SetMixTime(kStartMix);

        m_World.Add<AnimControllerSystem>(Phase::FrameAnimation);
        m_World.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
        m_World.Add<SkeletonWorldSystem>(Phase::FrameAnimation);
        m_Left  = Spawn(-kFigureX);
        m_Right = Spawn(kFigureX);
        m_World.registry.Emplace<AnimEvents>(m_Right);
        m_Bound = true;
        m_World.Update(0.f);
        Measure();
    }

    Entity Spawn(float x) {
        Registry& reg = m_World.registry;
        const Entity e = reg.CreateEntity();
        reg.Emplace<Transform2D>(e).position = { x, 0.f };
        Skeletons::Init(reg.Emplace<Skeleton2D>(e), m_Data);
        auto& tracks = reg.Emplace<AnimTracks>(e);
        AnimControllers::Init(reg.Emplace<AnimController>(e), &m_Ctrl, tracks);
        return e;
    }

    void Trigger(int param) {
        if (m_Bound) AnimControllers::SetTrigger(m_World.registry.Get<AnimController>(m_Right), param);
    }

    void SetMixing(bool on) {
        if (!m_Bound) return;
        m_Mixing = on;
        for (Entity e : { m_Left, m_Right }) m_World.registry.Get<AnimController>(e).mixing = on;
        m_MixButton->label = MixLabel();
    }

    void SetMixTime(float s) {
        m_MixTime = s;
        for (auto& t : m_Ctrl.transitions) t.mix = s;
        if (m_TimeLabel) m_TimeLabel->text = TimeLabel();
    }

    void Measure() {
        const Registry& reg = m_World.registry;
        const auto& a = reg.Get<Skeleton2D>(m_Left).pose.world;
        const auto& b = reg.Get<Skeleton2D>(m_Right).pose.world;
        // Origin and X axis of each bone: a turned bone counts even if its joint did not move.
        auto diff = [&](int bone) {
            if (bone < 0) return -1.f;
            const Vec2 p = a[(size_t)bone].Apply({ 10.f, 0.f }), q = b[(size_t)bone].Apply({ 10.f, 0.f });
            return std::hypot(p.x - q.x, p.y - q.y);
        };
        m_LegDiff = 0.f;
        for (int bone : m_Legs) m_LegDiff = std::max(m_LegDiff, diff(bone));
        m_ArmDiff = diff(m_Arm);
    }

    static constexpr int kLegBones = 6;

    World               m_World;
    const SkeletonData* m_Data = nullptr;
    AnimControllerData  m_Ctrl;
    std::vector<float>  m_Before;
    StageView*          m_View = nullptr;
    UIButton*           m_MixButton = nullptr;
    UILabel*            m_TimeLabel = nullptr;
    Entity m_Left{}, m_Right{};
    bool   m_Ready = false, m_Bound = false, m_ShowBones = false, m_Mixing = true;
    int    m_PSpeed = -1, m_PAttack = -1, m_PHurt = -1, m_EHit = -1, m_EFootstep = -1;
    int    m_Legs[kLegBones] = {}, m_Arm = -1;
    int    m_Hits = 0, m_Footsteps = 0;
    float  m_Speed = 0.f, m_MixTime = kStartMix, m_Jump = 0.f, m_LegDiff = 0.f, m_ArmDiff = 0.f;
};

} // namespace

std::unique_ptr<LabTest> MakeMixingLabTest() { return std::make_unique<MixingLabTest>(); }

} // namespace Zhenzhu
