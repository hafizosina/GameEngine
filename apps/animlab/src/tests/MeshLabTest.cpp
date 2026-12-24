// Anim Lab screen 6: Meshes — animation stage 3. The same fighter twice with the same controller and
// input: left with rigid parts, right with the "soft" skins (one-piece limbs and torso skinned to
// two bones each, a face that blinks and winces through deform timelines).
#include "AnimLabTests.hpp"
#include "StageView.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonSystems.hpp"
#include "core/ServiceLocator.hpp"
#include "world/World.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

namespace {

constexpr const char* kRigId      = "rig.fighter";
constexpr const char* kController = "fighter";
constexpr float kViewHeight = 110.f;    // skeleton units shown in the view's height
constexpr float kGroundAt   = 0.88f;
constexpr float kFigureX    = 42.f;     // the figures stand at ± this
constexpr float kWalkSpeed  = 58.f;     // units / s: the walk's own pace, and the run's
constexpr float kRunSpeed   = 190.f;
constexpr float kSlow       = 0.2f;

// StageView with the mesh wireframe on top.
class MeshStageView : public StageView {
public:
    bool* showMesh = nullptr;
    void Render(const UIContext& ctx) override {
        StageView::Render(ctx);
        Renderer2D* r = ctx.renderer;
        if (!r || !reg || !showMesh || !*showMesh) return;
        const Rect rc = ScreenRect();
        r->PushClip(rc);
        r->PushTransform({ rc.x + rc.w * 0.5f, rc.y + rc.h * groundAt }, Scale(), { 0.f, 0.f });
        for (auto [e, t, sk] : reg->View<Transform2D, Skeleton2D>().each())
            SkeletonDebugDraw::DrawMeshes(*r, sk, Skeletons::RootMatrix(t, nullptr, 1.f), 1.f / Scale());
        r->PopTransform();
        r->PopClip();
    }
};

class MeshLabTest : public LabTest {
public:
    std::string Name() const override { return "Meshes"; }
    std::string Instructions() const override {
        return "Press Run, then Slow, and compare the knees and elbows. Press Attack, Flinch and Fall. "
               "Turn Mesh on to see the triangles; the colours show which bone pulls each point. "
               "Outfit swaps both figures to red.";
    }
    std::string Expected() const override {
        return "Left: limbs of separate blocks. Right: arms, legs and waist are one piece and bend "
               "smoothly, without gaps or spikes. The right face blinks when idle, winces on a flinch "
               "and keeps its eye shut on the ground. Both move in step.";
    }

    void Build(UINode& area, LabEnv&) override {
        if (!m_Ready) Setup();
        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);
        const Vec2 kBtn = { 96.f, 56.f };
        auto* row = AddRow(*col, 10.f, Align::Center);
        AddButton(*row, "Idle",   kBtn, [this] { m_Speed = 0.f; })->name = "mesh_idle";
        AddButton(*row, "Walk",   kBtn, [this] { m_Speed = kWalkSpeed; })->name = "mesh_walk";
        AddButton(*row, "Run",    kBtn, [this] { m_Speed = kRunSpeed; })->name = "mesh_run";
        AddButton(*row, "Attack", kBtn, [this] { Trigger(m_PAttack); })->name = "mesh_attack";
        AddButton(*row, "Flinch", kBtn, [this] { Trigger(m_PHurt); })->name = "mesh_flinch";
        AddButton(*row, "Fall",   kBtn, [this] { m_Down = !m_Down; })->name = "mesh_fall";
        auto* row2 = AddRow(*col, 10.f, Align::Center);
        AddButton(*row2, "Mesh",   kBtn, [this] { m_ShowMesh = !m_ShowMesh; })->name = "mesh_wire";
        AddButton(*row2, "Bones",  kBtn, [this] { m_ShowBones = !m_ShowBones; })->name = "mesh_bones";
        AddButton(*row2, "Outfit", kBtn, [this] { SetRed(!m_Red); })->name = "mesh_outfit";
        AddButton(*row2, "Slow",   kBtn, [this] { m_Slow = !m_Slow; })->name = "mesh_slow";

        auto* view = col->Add<MeshStageView>();
        view->name       = "mesh_view";
        view->grow       = 1.f;
        view->reg        = &m_World.registry;
        view->showBones  = &m_ShowBones;
        view->showMesh   = &m_ShowMesh;
        view->viewHeight = kViewHeight;
        view->groundAt   = kGroundAt;
        m_View = view;
    }

    void Update(float dt, LabEnv&) override {
        if (!m_Bound) return;
        if (m_Slow) dt *= kSlow;
        for (Entity e : { m_Left, m_Right }) {
            auto& c = m_World.registry.Get<AnimController>(e);
            AnimControllers::SetFloat(c, m_PSpeed, m_Speed);
            AnimControllers::SetBool(c, m_PDown, m_Down);
        }
        m_World.Update(dt);
        m_View->groundScroll += m_Down ? 0.f : m_Speed * dt;
        Measure();
    }

    StatList Stats() const override {
        if (!m_Bound) return { { "skeleton", "NOT LOADED (" + std::string(kRigId) + ")" } };
        const AnimController& c = m_World.registry.Get<AnimController>(m_Right);
        return {
            { "skeleton", std::to_string(m_Data->meshes.size()) + " meshes, "
                          + std::to_string(m_Data->deforms.size()) + " deformable" },
            { "body state", c.state >= 0 ? m_Ctrl->states[(size_t)c.state].name : std::string("-") },
            { "parts drawn (left, right)", std::to_string(m_LeftParts) + ", " + std::to_string(m_RightParts) },
            { "mesh vertices", std::to_string(m_Vertices) },
            { "limb ends off their joints, worst (units)", Fmt(m_WorstEnd, 3) },
            { "leg line turns beyond the knee bend, worst (deg)", Fmt(m_WorstExtra, 1) },
            { "knee bend, most (deg)", Fmt(m_MostBend, 1) },
            { "face offset now (units)", Fmt(m_Face, 2) },
            { "blinked", m_Blinked ? "yes" : "no" },
            { "outfit", m_Red ? "red" : "blue" },
            { "mesh overlay", m_ShowMesh ? "on" : "off" },
        };
    }

private:
    void Setup() {
        m_Ready = true;
        auto* lib = ServiceLocator::Get<SkeletonLibrary>();
        m_Data = lib ? lib->Get(kRigId) : nullptr;
        const int ci = m_Data ? m_Data->FindController(kController) : -1;
        if (ci < 0 || m_Data->FindSkinSet("soft") < 0) return;
        m_Ctrl    = &m_Data->controllers[(size_t)ci];
        m_PSpeed  = m_Ctrl->FindParam("speed");
        m_PAttack = m_Ctrl->FindParam("attack");
        m_PHurt   = m_Ctrl->FindParam("hurt");
        m_PDown   = m_Ctrl->FindParam("down");
        m_ThighSlot = m_Data->FindSlot("n_thigh");
        m_Thigh = m_Data->FindBone("n_thigh");
        m_Shin  = m_Data->FindBone("n_shin");
        m_Foot  = m_Data->FindBone("n_foot");

        m_World.Add<AnimControllerSystem>(Phase::FrameAnimation);
        m_World.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
        m_World.Add<SkeletonWorldSystem>(Phase::FrameAnimation);
        m_Left  = Spawn(-kFigureX);
        m_Right = Spawn(kFigureX);
        SetRed(false);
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
        AnimControllers::Init(reg.Emplace<AnimController>(e), m_Ctrl, tracks);
        return e;
    }

    void Trigger(int param) {
        if (!m_Bound) return;
        for (Entity e : { m_Left, m_Right }) AnimControllers::SetTrigger(m_World.registry.Get<AnimController>(e), param);
    }

    void SetRed(bool red) {
        if (!m_Data) return;
        m_Red = red;
        Skeletons::SetSkin(m_World.registry.Get<Skeleton2D>(m_Left), red ? m_Data->FindSkin("red") : 0);
        Skeletons::SetSkinSet(m_World.registry.Get<Skeleton2D>(m_Right), m_Data->FindSkinSet(red ? "soft_red" : "soft"));
    }

    // The near leg is a grid of 3 rows; its middle row is the centre line, hip to ankle. Its point
    // at the ankle must sit on the foot joint whatever the pose. The line's turns must add up to
    // about the knee's bend: linear blending overshoots a little either side of a sharp bend, while
    // a spike or a loop (bad weights) would add half a circle or more.
    void Measure() {
        const Registry& reg = m_World.registry;
        const Skeleton2D& sk = reg.Get<Skeleton2D>(m_Right);
        m_Queue.Begin();
        m_LeftParts  = Skeletons::SubmitSkeleton(reg.Get<Skeleton2D>(m_Left), {}, m_Queue, 0.f, 0);
        m_Queue.Begin();
        m_RightParts = Skeletons::SubmitSkeleton(sk, {}, m_Queue, 0.f, 0);
        m_Vertices   = (int)m_Queue.MeshVertices().size();

        const int att = Skeletons::SlotAttachment(sk, m_ThighSlot);
        if (att >= 0 && m_Data->attachments[(size_t)att].mesh >= 0) {
            const MeshData& mesh = m_Data->meshes[(size_t)m_Data->attachments[(size_t)att].mesh];
            m_Points.resize(mesh.vertices.size());
            Skeletons::SkinMesh(mesh, sk.pose, {}, [&](size_t i, Vec2 p) { m_Points[i] = p; });
            const auto&  w = sk.pose.world;
            const Vec2   ankle = { w[(size_t)m_Foot].x, w[(size_t)m_Foot].y };
            const size_t cols = mesh.vertices.size() / 3;
            // The ankle lies between two columns that both belong to the shin alone: interpolate.
            const float ax = m_Data->bones[(size_t)m_Thigh].length + m_Data->bones[(size_t)m_Shin].length;
            float turns = 0.f;
            for (size_t c = 0; c + 1 < cols; ++c) {
                const float x0 = mesh.vertices[cols + c].x, x1 = mesh.vertices[cols + c + 1].x;
                const Vec2 a = m_Points[cols + c], b = m_Points[cols + c + 1];
                if (ax >= x0 && ax <= x1) {
                    const float k = (ax - x0) / (x1 - x0);
                    m_WorstEnd = std::max(m_WorstEnd, std::hypot(a.x + (b.x - a.x) * k - ankle.x, a.y + (b.y - a.y) * k - ankle.y));
                }
                if (c + 2 < cols) {
                    const Vec2 d = m_Points[cols + c + 2];
                    const Vec2 p = { b.x - a.x, b.y - a.y }, q = { d.x - b.x, d.y - b.y };
                    turns += std::fabs(std::atan2(p.x * q.y - p.y * q.x, p.x * q.x + p.y * q.y)) * 57.29578f;
                }
            }
            const float bend = std::fabs(std::remainder(sk.pose.applied[(size_t)m_Shin].rotation, 360.f));
            m_WorstExtra = std::max(m_WorstExtra, turns - bend);
            m_MostBend   = std::max(m_MostBend, bend);
        }
        m_Face = 0.f;
        for (const Vec2& o : sk.pose.deform) m_Face = std::max(m_Face, std::hypot(o.x, o.y));
        if (m_Face > 1.f && m_Speed == 0.f && !m_Down) m_Blinked = true;
    }

    World                     m_World;
    const SkeletonData*       m_Data = nullptr;
    const AnimControllerData* m_Ctrl = nullptr;
    StageView*                m_View = nullptr;
    RenderQueue               m_Queue;      // counting only, never flushed
    std::vector<Vec2>         m_Points;
    Entity m_Left{}, m_Right{};
    bool   m_Ready = false, m_Bound = false, m_ShowBones = false, m_ShowMesh = false;
    bool   m_Red = false, m_Slow = false, m_Down = false, m_Blinked = false;
    int    m_PSpeed = -1, m_PAttack = -1, m_PHurt = -1, m_PDown = -1;
    int    m_ThighSlot = -1, m_Thigh = -1, m_Shin = -1, m_Foot = -1;
    int    m_LeftParts = 0, m_RightParts = 0, m_Vertices = 0;
    float  m_Speed = 0.f, m_WorstEnd = 0.f, m_WorstExtra = 0.f, m_MostBend = 0.f, m_Face = 0.f;
};

} // namespace

std::unique_ptr<LabTest> MakeMeshLabTest() { return std::make_unique<MeshLabTest>(); }

} // namespace Zhenzhu
