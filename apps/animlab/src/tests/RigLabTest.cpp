// Anim Lab screen 1: Rig Lab — a skeleton from JSON (rig.stickman), played by the engine's skeleton systems
// and drawn through a RenderQueue as textured meshes: stretching forearm, squash on landing,
// attachment swap, slot colour, draw-order change, events. One copy is mirrored (scale.x = -1).
// Stage 4: a 2-bone IK on the arm reaching for a target dragged with the pointer (stretching when
// out of reach), and a procedural volume-preserving squash on the root driven by a spring.
#include "AnimLabTests.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonDebugDraw.hpp"
#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "anim/SkeletonSystems.hpp"
#include "anim/Spring.hpp"
#include "core/ServiceLocator.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/RenderQueue.hpp"
#include "ui/UIContext.hpp"
#include "world/World.hpp"
#include <cmath>
#include <functional>

namespace Zhenzhu {

namespace {

constexpr const char* kRigId     = "rig.stickman";
constexpr const char* kAnimName  = "reach_land";
constexpr const char* kHandBone  = "hand";
constexpr const char* kLandEvent = "land";
constexpr const char* kIkName    = "reach";
constexpr const char* kRootBone  = "root";
constexpr const char* kShoulder  = "upperArm";
constexpr const char* kElbow     = "forearm";
constexpr float       kStepDt    = 1.f / 60.f;
constexpr float       kSampleT   = 0.5f;      // hand position checked at this time
constexpr float       kRigHeight = 230.f;     // skeleton units shown in the view's height
constexpr float       kSpacing   = 90.f;      // x of each copy from the view centre
constexpr float       kGroundAt  = 0.82f;     // ground line, fraction of the view height
constexpr Vec2        kTargetStart = { 30.f, -105.f };   // main figure's skeleton space: reachable
constexpr float       kSquashKick  = 0.35f;   // squash amount the Squash button starts from
constexpr float       kSpringK     = 220.f;   // squash recovery spring stiffness
constexpr float       kSpringRatio = 0.3f;    // damping ratio < 1: overshoots into a short stretch
constexpr float       kTargetR     = 6.f;     // target marker radius, UI units
const Color4 kViewBg  = {  32,  36,  48, 255 };
const Color4 kGround  = {  90, 100, 120, 255 };
const Color4 kTargetC = {  80, 220, 255, 255 };

// The stage: draws the scene's skeletons inside its rect (UI pass), scaled to fit.
// Scene space (where the entities stand) ↔ UI: ui = origin + scene · k. Pointer drags move the
// IK target (scene space).
class RigView : public UINode {
public:
    Registry* reg       = nullptr;
    bool*     showBones = nullptr;
    bool*     ikOn      = nullptr;
    Vec2*     target    = nullptr;
    std::function<void()> onDragStart;
    int       meshesDrawn = 0;

    RigView() { interactable = true; }

    float Scale() const { return ScreenRect().h / kRigHeight; }
    Vec2  Origin() const {
        const Rect& rc = ScreenRect();
        return { rc.x + rc.w * 0.5f, rc.y + rc.h * kGroundAt };
    }
    Vec2 SceneToUi(Vec2 p) const {
        const float k = Scale();
        const Vec2  o = Origin();
        return { o.x + p.x * k, o.y + p.y * k };
    }
    Vec2 UiToScene(Vec2 p) const {
        const float k = Scale();
        if (k <= 0.f) return {};
        const Vec2 o = Origin();
        return { (p.x - o.x) / k, (p.y - o.y) / k };
    }

    bool OnPointerDown(const PointerEvent& e, const UIContext&) override {
        if (m_Pointer >= 0 || !target) return false;
        m_Pointer = e.id;
        if (onDragStart) onDragStart();
        *target = UiToScene(e.pos);
        return true;
    }
    void OnPointerMove(const PointerEvent& e, const UIContext&) override {
        if (e.id == m_Pointer && target) *target = UiToScene(e.pos);
    }
    void OnPointerUp(const PointerEvent& e, const UIContext&) override {
        if (e.id != m_Pointer) return;
        if (target) *target = UiToScene(e.pos);
        m_Pointer = -1;
    }
    void OnPointerCancel(const PointerEvent& e, const UIContext&) override {
        if (e.id == m_Pointer) m_Pointer = -1;
    }
    bool LocksPointer() const override { return m_Pointer >= 0; }

    void Render(const UIContext& ctx) override {
        Renderer2D* r = ctx.renderer;
        const Rect rc = ScreenRect();
        if (!r || !reg || rc.w <= 0.f || rc.h <= 0.f) return;
        r->DrawRect(rc, kViewBg);
        r->PushClip(rc);
        const float k = Scale();
        const Vec2 origin = Origin();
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
        if (ikOn && *ikOn && target) {
            const Vec2  c = *target;
            const float u = 1.f / k, arm = 2.f * kTargetR * u;
            r->DrawCircleLines(c, kTargetR * u, 2.f * u, kTargetC);
            r->DrawLine({ c.x - arm, c.y }, { c.x + arm, c.y }, 1.5f * u, kTargetC);
            r->DrawLine({ c.x, c.y - arm }, { c.x, c.y + arm }, 1.5f * u, kTargetC);
        }

        r->PopTransform();
        r->PopClip();
        UINode::Render(ctx);
    }

private:
    RenderQueue          m_Queue;
    SkeletonRenderSystem m_Render;
    int                  m_Pointer = -1;
};

class RigLabTest : public LabTest {
public:
    std::string Name() const override { return "Rig Lab"; }
    std::string Instructions() const override {
        return "Watch the two figures (the right one is mirrored). Press Pause, then Step a few "
               "times. Toggle Bones. Drag on the stage: IK turns on and both arms reach for the "
               "target; drag it far away. Press Bend, then IK to turn it off. Press Squash. If you "
               "have a keyboard, F4 shows the engine bone overlay in game screens (not here: this "
               "stage is drawn in the UI pass).";
    }
    std::string Expected() const override {
        return "Both jump; on landing the body squashes wide and flat while the head keeps its "
               "round shape; the torso flashes pink. The forearm stretches as the arm reaches and "
               "the hand closes to a fist. Late in the loop the arm goes behind the body. No "
               "gaps or missing parts on the mirrored figure. Step advances one 1/60 s frame. With "
               "IK the hand sits on the target while the body keeps animating; out of reach the "
               "arm points straight at it and stretches (up to 2x). Bend flips the elbow. Squash "
               "flattens both bodies (same area: wider as they get flatter) and springs back with "
               "a small wobble.";
    }

    void Build(UINode& area, LabEnv&) override {
        if (!m_Ready) Setup();

        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);
        auto* row = AddRow(*col, 10.f, Align::Center);
        const Vec2 kBtn = { 104.f, 56.f };
        m_PlayBtn = AddButton(*row, m_Playing ? "Pause" : "Play", kBtn, [this] {
            m_Playing = !m_Playing;
            m_PlayBtn->label = m_Playing ? "Pause" : "Play";
        });
        m_PlayBtn->name = "rig_play";
        AddButton(*row, "Step", kBtn, [this] { m_StepRequested = true; })->name = "rig_step";
        AddButton(*row, "Bones", kBtn, [this] { m_ShowBones = !m_ShowBones; })->name = "rig_bones";
        AddButton(*row, "IK", kBtn, [this] { m_IkOn = !m_IkOn; })->name = "rig_ik";
        AddButton(*row, "Bend", kBtn, [this] { m_BendPositive = !m_BendPositive; })->name = "rig_bend";
        AddButton(*row, "Squash", kBtn, [this] {
            m_Squash = { kSquashKick, 0.f };
            ++m_Squashes;
        })->name = "rig_squash";

        m_View = col->Add<RigView>();
        m_View->name        = "rig_view";
        m_View->grow        = 1.f;
        m_View->reg         = &m_World.registry;
        m_View->showBones   = &m_ShowBones;
        m_View->ikOn        = &m_IkOn;
        m_View->target      = &m_Target;
        m_View->onDragStart = [this] { m_IkOn = true; };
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

        // Procedural layer and IK targets are written before the world pass (SkeletonWorldSystem).
        // The spring runs on real time, so Squash also works while paused.
        Springs::Step(m_Squash, 0.f, kSpringK, Springs::DampingForRatio(kSpringK, kSpringRatio), dt);
        Registry& reg = m_World.registry;
        for (auto [e, t, o, tg] : reg.View<Transform2D, BoneOverrides, SkeletonTargets>().each()) {
            o.SetSquash(m_RootBone, m_Squash.value);
            if (m_IkOn && m_Ik >= 0) {
                tg.Set(m_Ik, Skeletons::WorldToSkeleton(Skeletons::RootMatrix(t, nullptr, 1.f), m_Target));
                tg.SetBend(m_Ik, m_BendPositive);
            } else {
                tg.Remove(m_Ik);
            }
        }

        const AnimTrack& tr = reg.Get<AnimTracks>(m_Main).track[0];
        const float before = tr.time;
        const uint32_t loopsBefore = tr.loops;
        m_World.Update(step);
        Measure();
        if (step > 0.f && !m_Playing) {   // a Step: record how far the animation moved
            const float D = m_Data->animations[(size_t)tr.animation].duration;
            m_LastStep = tr.time - before + (float)(tr.loops - loopsBefore) * D;
        }
        const AnimEvents& ev = reg.Get<AnimEvents>(m_Main);
        for (int i = 0; i < ev.count; ++i)
            if ((int)ev.events[i].event == m_LandEvent) ++m_Lands;
    }

    StatList Stats() const override {
        if (!m_Data) return { { "skeleton", "NOT LOADED (" + std::string(kRigId) + ")" } };
        const AnimTrack& tr = m_World.registry.Get<AnimTracks>(m_Main).track[0];
        // Land passes so far: one per completed loop, plus this pass once past the key.
        const int expected = (int)tr.loops + (tr.time > m_LandTime ? 1 : 0);
        const Vec2 originUi = m_View ? m_View->SceneToUi(MainRoot()) : Vec2{};
        return {
            { "skeleton", std::to_string(m_Data->bones.size()) + " bones, "
                          + std::to_string(m_Data->slots.size()) + " slots, "
                          + std::to_string(m_Data->animations.size()) + " animations, "
                          + std::to_string(m_Data->ik.size()) + " ik" },
            { "hand @ 0.5 s", m_HandAtSample },
            { "animation time", Fmt(tr.time, 3) + " s, loop " + std::to_string(tr.loops) },
            { "playing", m_Playing ? "yes" : "no" },
            { "last step (s)", Fmt(m_LastStep, 4) },
            { "bones overlay", m_ShowBones ? "on" : "off" },
            { "land events", std::to_string(m_Lands) },
            { "land expected", std::to_string(expected) },
            { "meshes drawn", std::to_string(m_View ? m_View->meshesDrawn : 0) },
            { "ik", m_IkOn ? "on" : "off" },
            { "ik target (skeleton)", Fmt(m_TargetSkel.x, 1) + ", " + Fmt(m_TargetSkel.y, 1) },
            { "hand error (units)", Fmt(m_HandError, 3) },
            { "arm stretch", Fmt(m_ArmStretch, 3) },
            { "bend", m_BendPositive ? "positive" : "negative" },
            { "elbow side", m_ElbowSide },
            { "squash", Fmt(m_Squash.value, 3) },
            { "squash area", Fmt(m_SquashArea, 4) },
            { "squashes", std::to_string(m_Squashes) },
            // For the self test: the main figure's skeleton origin on screen, and the view scale.
            { "figure origin (ui)", Fmt(originUi.x, 2) + ", " + Fmt(originUi.y, 2) },
            { "ui per unit", m_View ? Fmt(m_View->Scale(), 5) : "-" },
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
            reg.Emplace<BoneOverrides>(e);
            reg.Emplace<SkeletonTargets>(e);
            if (i == 0) m_Main = e;
        }
        m_Ik           = m_Data->FindIk(kIkName);
        m_RootBone     = m_Data->FindBone(kRootBone);
        m_ShoulderBone = m_Data->FindBone(kShoulder);
        m_ElbowBone    = m_Data->FindBone(kElbow);
        m_HandBone     = m_Data->FindBone(kHandBone);
        if (m_Ik >= 0) m_BendPositive = m_Data->ik[(size_t)m_Ik].bendPositive;
        m_Target = { MainRoot().x + kTargetStart.x, MainRoot().y + kTargetStart.y };

        // Deterministic check value: the hand bone's skeleton-space position at kSampleT.
        Skeleton2D probe;
        Skeletons::Init(probe, m_Data);
        if (anim >= 0) Skeletons::ApplyAnimation(*m_Data, m_Data->animations[(size_t)anim], kSampleT, probe.pose);
        Skeletons::UpdateWorld(*m_Data, probe.pose);
        if (m_HandBone >= 0) {
            const Affine2& w = probe.pose.world[(size_t)m_HandBone];
            m_HandAtSample = Fmt(w.x, 1) + ", " + Fmt(w.y, 1);
        }
    }

    Vec2 MainRoot() const { return { -kSpacing, 0.f }; }

    // After the world pass: how the main figure's arm and body came out.
    void Measure() {
        const Registry& reg = m_World.registry;
        const Skeleton2D& sk = reg.Get<Skeleton2D>(m_Main);
        const Affine2 root = Skeletons::RootMatrix(reg.Get<Transform2D>(m_Main), nullptr, 1.f);
        m_TargetSkel = Skeletons::WorldToSkeleton(root, m_Target);
        if (m_HandBone < 0 || m_ShoulderBone < 0 || m_ElbowBone < 0 || m_RootBone < 0) return;
        const Affine2& hand = sk.pose.world[(size_t)m_HandBone];
        const Affine2& sh   = sk.pose.world[(size_t)m_ShoulderBone];
        const Affine2& el   = sk.pose.world[(size_t)m_ElbowBone];
        const float dx = hand.x - m_TargetSkel.x, dy = hand.y - m_TargetSkel.y;
        m_HandError = std::sqrt(dx * dx + dy * dy);
        const BoneTransform& la = sk.pose.local[(size_t)m_ShoulderBone];
        m_ArmStretch = la.scaleX != 0.f ? sk.pose.applied[(size_t)m_ShoulderBone].scaleX / la.scaleX : 0.f;
        // Which side of the shoulder → hand line the elbow is on, as seen on screen (y down).
        const float cross = (hand.x - sh.x) * (el.y - sh.y) - (hand.y - sh.y) * (el.x - sh.x);
        m_ElbowSide = cross > 0.f ? "right" : cross < 0.f ? "left" : "straight";
        const BoneTransform& ra = sk.pose.applied[(size_t)m_RootBone];
        const BoneTransform& rl = sk.pose.local[(size_t)m_RootBone];
        const float animArea = rl.scaleX * rl.scaleY;
        m_SquashArea = animArea != 0.f ? (ra.scaleX * ra.scaleY) / animArea : 0.f;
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
    // Stage 4: IK target and procedural squash
    int                 m_Ik = -1, m_RootBone = -1, m_ShoulderBone = -1, m_ElbowBone = -1, m_HandBone = -1;
    bool                m_IkOn         = false;
    bool                m_BendPositive = false;
    Vec2                m_Target       = {};   // scene space
    Vec2                m_TargetSkel   = {};   // the main figure's skeleton space
    SpringFloat         m_Squash;
    int                 m_Squashes   = 0;
    float               m_HandError  = 0.f;
    float               m_ArmStretch = 1.f;
    float               m_SquashArea = 1.f;
    std::string         m_ElbowSide  = "-";
};

} // namespace

std::unique_ptr<LabTest> MakeRigLabTest() { return std::make_unique<RigLabTest>(); }

} // namespace Zhenzhu
