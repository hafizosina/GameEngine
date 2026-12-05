// Test 17: Rig Lab — a skeleton from JSON (rig.stickman), played by the engine's skeleton systems
// and drawn through a RenderQueue as textured meshes: stretching forearm, squash on landing,
// attachment swap, slot colour, draw-order change, events. One copy is mirrored (scale.x = -1).
#include "LabTest.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonDebugDraw.hpp"
#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "anim/SkeletonSystems.hpp"
#include "core/ServiceLocator.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/RenderQueue.hpp"
#include "ui/UIContext.hpp"
#include "world/World.hpp"
#include <cmath>

namespace Zhenzhu {

namespace {

constexpr const char* kRigId     = "rig.stickman";
constexpr const char* kAnimName  = "reach_land";
constexpr const char* kHandBone  = "hand";
constexpr const char* kLandEvent = "land";
constexpr float       kStepDt    = 1.f / 60.f;
constexpr float       kSampleT   = 0.5f;      // hand position checked at this time
constexpr float       kRigHeight = 230.f;     // skeleton units shown in the view's height
constexpr float       kSpacing   = 90.f;      // x of each copy from the view centre
constexpr float       kGroundAt  = 0.82f;     // ground line, fraction of the view height
const Color4 kViewBg  = {  32,  36,  48, 255 };
const Color4 kGround  = {  90, 100, 120, 255 };

// The stage: draws the scene's skeletons inside its rect (UI pass), scaled to fit.
class RigView : public UINode {
public:
    Registry* reg       = nullptr;
    bool*     showBones = nullptr;
    int       meshesDrawn = 0;

    void Render(const UIContext& ctx) override {
        Renderer2D* r = ctx.renderer;
        const Rect rc = ScreenRect();
        if (!r || !reg || rc.w <= 0.f || rc.h <= 0.f) return;
        r->DrawRect(rc, kViewBg);
        r->PushClip(rc);
        const float k = rc.h / kRigHeight;
        const Vec2 origin = { rc.x + rc.w * 0.5f, rc.y + rc.h * kGroundAt };
        r->DrawLine({ rc.x, origin.y }, { rc.x + rc.w, origin.y }, 2.f, kGround);
        r->PushTransform(origin, k, { 0.f, 0.f });   // skeleton space → view

        const int before = r->Stats().meshesDrawn;
        m_Queue.Begin();
        m_Render.Submit(*reg, m_Queue, 1.f);
        m_Queue.Flush(*r);
        meshesDrawn = r->Stats().meshesDrawn - before;

        if (showBones && *showBones)
            for (auto [e, t, sk] : reg->View<Transform2D, Skeleton2D>().each())
                SkeletonDebugDraw::DrawSkeleton(*r, sk, Skeletons::RootMatrix(t, nullptr, 1.f), 1.f / k);

        r->PopTransform();
        r->PopClip();
        UINode::Render(ctx);
    }

private:
    RenderQueue          m_Queue;
    SkeletonRenderSystem m_Render;
};

class RigLabTest : public LabTest {
public:
    std::string Name() const override { return "Rig Lab"; }
    std::string Instructions() const override {
        return "Watch the two figures (the right one is mirrored). Press Pause, then Step a few "
               "times. Toggle Bones. If you have a keyboard, F4 shows the engine bone overlay in "
               "game screens (not here: this stage is drawn in the UI pass).";
    }
    std::string Expected() const override {
        return "Both jump; on landing the body squashes wide and flat while the head keeps its "
               "round shape; the torso flashes pink. The forearm stretches as the arm reaches and "
               "the hand closes to a fist. Late in the loop the arm goes behind the body. No "
               "gaps or missing parts on the mirrored figure. Step advances one 1/60 s frame.";
    }

    void Build(UINode& area, LabEnv&) override {
        if (!m_Ready) Setup();

        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);
        auto* row = AddRow(*col, 10.f, Align::Center);
        m_PlayBtn = AddButton(*row, m_Playing ? "Pause" : "Play", { 140.f, 56.f }, [this] {
            m_Playing = !m_Playing;
            m_PlayBtn->label = m_Playing ? "Pause" : "Play";
        });
        m_PlayBtn->name = "rig_play";
        AddButton(*row, "Step", { 120.f, 56.f }, [this] { m_StepRequested = true; })->name = "rig_step";
        AddButton(*row, "Bones", { 120.f, 56.f }, [this] { m_ShowBones = !m_ShowBones; })->name = "rig_bones";

        m_View = col->Add<RigView>();
        m_View->grow      = 1.f;
        m_View->reg       = &m_World.registry;
        m_View->showBones = &m_ShowBones;
    }

    void Update(float dt, LabEnv&) override {
        if (!m_Data) return;
        float step = 0.f;
        if (m_StepRequested) {
            m_StepRequested = false;
            m_Playing = false;
            if (m_PlayBtn) m_PlayBtn->label = "Play";
            step = kStepDt;
        } else if (m_Playing) {
            step = dt;
        }
        const AnimTrack& tr = m_World.registry.Get<AnimTracks>(m_Main).track[0];
        const float before = tr.time;
        const uint32_t loopsBefore = tr.loops;
        m_World.Update(step);
        if (step > 0.f && !m_Playing) {   // a Step: record how far the animation moved
            const float D = m_Data->animations[(size_t)tr.animation].duration;
            m_LastStep = tr.time - before + (float)(tr.loops - loopsBefore) * D;
        }
        const AnimEvents& ev = m_World.registry.Get<AnimEvents>(m_Main);
        for (int i = 0; i < ev.count; ++i)
            if ((int)ev.events[i].event == m_LandEvent) ++m_Lands;
    }

    StatList Stats() const override {
        if (!m_Data) return { { "skeleton", "NOT LOADED (" + std::string(kRigId) + ")" } };
        const AnimTrack& tr = m_World.registry.Get<AnimTracks>(m_Main).track[0];
        // Land passes so far: one per completed loop, plus this pass once past the key.
        const int expected = (int)tr.loops + (tr.time > m_LandTime ? 1 : 0);
        return {
            { "skeleton", std::to_string(m_Data->bones.size()) + " bones, "
                          + std::to_string(m_Data->slots.size()) + " slots, "
                          + std::to_string(m_Data->animations.size()) + " animations" },
            { "hand @ 0.5 s", m_HandAtSample },
            { "animation time", Fmt(tr.time, 3) + " s, loop " + std::to_string(tr.loops) },
            { "playing", m_Playing ? "yes" : "no" },
            { "last step (s)", Fmt(m_LastStep, 4) },
            { "bones overlay", m_ShowBones ? "on" : "off" },
            { "land events", std::to_string(m_Lands) },
            { "land expected", std::to_string(expected) },
            { "meshes drawn", std::to_string(m_View ? m_View->meshesDrawn : 0) },
        };
    }

private:
    void Setup() {
        m_Ready = true;
        auto* lib = ServiceLocator::Get<SkeletonLibrary>();
        m_Data = lib ? lib->Get(kRigId) : nullptr;
        if (!m_Data) return;
        const int anim = m_Data->FindAnimation(kAnimName);
        m_LandEvent    = m_Data->FindEvent(kLandEvent);
        for (const EventKey& k : m_Data->animations[(size_t)std::max(anim, 0)].events)
            if ((int)k.event == m_LandEvent) m_LandTime = k.time;

        m_World.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
        m_World.Add<SkeletonWorldSystem>(Phase::FrameAnimation);
        for (int i = 0; i < 2; ++i) {
            Registry& reg = m_World.registry;
            Entity e = reg.CreateEntity();
            auto& t = reg.Emplace<Transform2D>(e);
            t.position = { i == 0 ? -kSpacing : kSpacing, 0.f };
            t.scale    = { i == 0 ? 1.f : -1.f, 1.f };   // the second faces left (mirrored)
            Skeletons::Init(reg.Emplace<Skeleton2D>(e), m_Data);
            Skeletons::Play(reg.Emplace<AnimTracks>(e), anim, AnimPlayMode::Loop);
            reg.Emplace<AnimEvents>(e);
            if (i == 0) m_Main = e;
        }

        // Deterministic check value: the hand bone's skeleton-space position at kSampleT.
        Skeleton2D probe;
        Skeletons::Init(probe, m_Data);
        if (anim >= 0) Skeletons::ApplyAnimation(*m_Data, m_Data->animations[(size_t)anim], kSampleT, probe.pose);
        Skeletons::UpdateWorld(*m_Data, probe.pose);
        const int hand = m_Data->FindBone(kHandBone);
        if (hand >= 0) {
            const Affine2& w = probe.pose.world[(size_t)hand];
            m_HandAtSample = Fmt(w.x, 1) + ", " + Fmt(w.y, 1);
        }
    }

    World               m_World;
    const SkeletonData* m_Data  = nullptr;
    Entity              m_Main{};
    RigView*            m_View    = nullptr;
    UIButton*           m_PlayBtn = nullptr;
    bool                m_Ready   = false;
    bool                m_Playing = true;
    bool                m_ShowBones     = true;
    bool                m_StepRequested = false;
    float               m_LastStep = 0.f;
    int                 m_LandEvent = -1;
    float               m_LandTime  = 0.f;
    int                 m_Lands     = 0;
    std::string         m_HandAtSample = "-";
};

} // namespace

std::unique_ptr<LabTest> MakeRigLabTest() { return std::make_unique<RigLabTest>(); }

} // namespace Zhenzhu
