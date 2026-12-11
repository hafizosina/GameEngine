// Anim Lab screen 3: Controller & Skins — animation stage 5. A figure (rig.knight) driven only by
// its controller's parameters (speed, attack, hurt, facing): the lab never names an animation.
// Facing skins (side / front / back, left = side mirrored), outfit skins combined (red body + hat
// via the "knight" skin set), and a sword sprite that follows the hand's "grip" socket.
#include "AnimLabTests.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonDebugDraw.hpp"
#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "anim/SkeletonSystems.hpp"
#include "core/ServiceLocator.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/systems/RenderSystem2D.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/RenderQueue.hpp"
#include "resources/ResourceManager.hpp"
#include "ui/UIContext.hpp"
#include "world/World.hpp"
#include <cmath>

namespace Zhenzhu {

namespace {

constexpr const char* kRigId      = "rig.knight";
constexpr const char* kTexId      = "tex.knight.parts";
constexpr const char* kController = "knight";
constexpr const char* kSocket     = "grip";
constexpr const char* kSkinSet    = "knight";
constexpr const char* kRedSkin    = "red";
constexpr float       kViewHeight = 120.f;   // skeleton units shown in the view's height
constexpr float       kGroundAt   = 0.8f;    // ground line, fraction of the view height
constexpr float       kWalkSpeed  = 1.f;     // speed param while walking
const Rect   kSwordSrc    = { 90.f, 44.f, 36.f, 10.f };
const Vec2   kSwordOrigin = { 4.f, 5.f };    // the hilt, texture pixels inside kSwordSrc
const Color4 kViewBg = {  32,  36,  48, 255 };
const Color4 kGround = {  90, 100, 120, 255 };

// The four facings the Facing button cycles: data facing + mirrored root.
struct FacingStep { const char* facing; bool mirrored; const char* label; };
constexpr FacingStep kFacings[] = {
    { "side", false, "side" }, { "front", false, "front" }, { "back", false, "back" }, { "side", true, "left" },
};
constexpr const char* kOutfits[] = { "plain", "red", "knight" };

// Draws the lab's registry (skeletons + sprites) inside its rect, scaled to fit.
class StageView : public UINode {
public:
    Registry* reg       = nullptr;
    bool*     showBones = nullptr;

    void Render(const UIContext& ctx) override {
        Renderer2D* r = ctx.renderer;
        const Rect rc = ScreenRect();
        if (!r || !reg || rc.w <= 0.f || rc.h <= 0.f) return;
        const float k = rc.h / kViewHeight;
        const Vec2  origin = { rc.x + rc.w * 0.5f, rc.y + rc.h * kGroundAt };
        r->DrawRect(rc, kViewBg);
        r->PushClip(rc);
        r->DrawLine({ rc.x, origin.y }, { rc.x + rc.w, origin.y }, 2.f, kGround);
        r->PushTransform(origin, k, { 0.f, 0.f });
        m_Queue.Begin();
        m_Skeletons.Submit(*reg, m_Queue, 1.f);
        m_Sprites.Submit(*reg, m_Queue, 1.f);
        m_Queue.Flush(*r);
        if (showBones && *showBones)
            for (auto [e, t, sk] : reg->View<Transform2D, Skeleton2D>().each())
                SkeletonDebugDraw::DrawSkeleton(*r, sk, Skeletons::RootMatrix(t, nullptr, 1.f), 1.f / k);
        r->PopTransform();
        r->PopClip();
        UINode::Render(ctx);
    }

private:
    RenderQueue          m_Queue;
    SkeletonRenderSystem m_Skeletons;
    RenderSystem2D       m_Sprites;
};

class ControllerLabTest : public LabTest {
public:
    std::string Name() const override { return "Controller & Skins"; }
    std::string Instructions() const override {
        return "Press Walk, then Walk again to stop. Press Attack; while it swings press Walk (it "
               "must finish the swing first), then stop walking. Press Attack and then Hurt quickly. "
               "Press Facing four times and Outfit three times. Toggle Bones.";
    }
    std::string Expected() const override {
        return "Walk: the body bobs, the arm swings, footsteps count up twice per cycle. Attack: the "
               "arm winds up and slashes, the hit window opens and closes once, then back to idle. "
               "Walk pressed mid-swing does not cut the swing; walking starts after it. Hurt cuts any "
               "state: the figure squashes and flashes red. Facing: side, front (two eyes), back "
               "(hair), left (mirrored side). Outfit: blue, red, red with a hat. The sword stays in "
               "the hand in every pose and facing.";
    }

    void Build(UINode& area, LabEnv&) override {
        if (!m_Ready) Setup();

        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);
        auto* row = AddRow(*col, 10.f, Align::Center);
        const Vec2 kBtn = { 100.f, 56.f };
        AddButton(*row, "Walk",   kBtn, [this] { m_Walking = !m_Walking; })->name = "ctl_walk";
        AddButton(*row, "Attack", kBtn, [this] { Trigger(m_PAttack); })->name = "ctl_attack";
        AddButton(*row, "Hurt",   kBtn, [this] { Trigger(m_PHurt); })->name = "ctl_hurt";
        AddButton(*row, "Facing", kBtn, [this] { SetFacing((m_FacingStep + 1) % 4); })->name = "ctl_facing";
        AddButton(*row, "Outfit", kBtn, [this] { SetOutfit((m_Outfit + 1) % 3); })->name = "ctl_outfit";
        AddButton(*row, "Bones",  kBtn, [this] { m_ShowBones = !m_ShowBones; })->name = "ctl_bones";

        auto* view = col->Add<StageView>();
        view->name      = "ctl_view";
        view->grow      = 1.f;
        view->reg       = &m_World.registry;
        view->showBones = &m_ShowBones;
    }

    void Update(float dt, LabEnv&) override {
        if (!m_Data || !m_Ctrl) return;
        Registry& reg = m_World.registry;
        AnimController& c = reg.Get<AnimController>(m_Figure);
        AnimControllers::SetFloat(c, m_PSpeed, m_Walking ? kWalkSpeed : 0.f);

        m_World.Update(dt);

        if (c.changed && c.state == m_SAttack) ++m_Attacks;
        if (c.changed && c.state == m_SHurt)   ++m_Hurts;
        const AnimEvents& ev = reg.Get<AnimEvents>(m_Figure);
        for (int i = 0; i < ev.count; ++i) {
            const int id = (int)ev.events[i].event;
            if (id == m_EFootstep) ++m_Footsteps;
            if (id == m_EHit)    { ++m_HitOpens; m_HitOpen = true; }
            if (id == m_EHitOff) { ++m_HitCloses; m_HitOpen = false; }
        }
        Measure();
    }

    StatList Stats() const override {
        if (!m_Data || !m_Ctrl)
            return { { "skeleton", "NOT LOADED (" + std::string(kRigId) + " / controller " + kController + ")" } };
        const AnimController& c = m_World.registry.Get<AnimController>(m_Figure);
        auto stateName = [this](int s) { return s >= 0 ? m_Ctrl->states[(size_t)s].name : std::string("-"); };
        return {
            { "skeleton", std::to_string(m_Data->bones.size()) + " bones, "
                          + std::to_string(m_Data->slots.size()) + " slots, "
                          + std::to_string(m_Data->animations.size()) + " animations, "
                          + std::to_string(m_Data->controllers.size()) + " controller, "
                          + std::to_string(m_Data->facings.size()) + " facings, "
                          + std::to_string(m_Data->sockets.size()) + " socket" },
            { "state", stateName(c.state) },
            { "previous", stateName(c.previous) },
            { "transitions", std::to_string(c.changes) },
            { "last mix (s)", Fmt(c.pendingMix, 2) },
            { "walking", m_Walking ? "yes" : "no" },
            { "attacks", std::to_string(m_Attacks) },
            { "hurts", std::to_string(m_Hurts) },
            { "footsteps", std::to_string(m_Footsteps) },
            { "hit windows opened", std::to_string(m_HitOpens) },
            { "hit windows closed", std::to_string(m_HitCloses) },
            { "hit window", m_HitOpen ? "open" : "closed" },
            { "facing", kFacings[m_FacingStep].label },
            { "mirrored", m_Mirrored ? "yes" : "no" },
            { "head draws", m_HeadDraws },
            { "outfit", kOutfits[m_Outfit] },
            { "body draws", m_BodyDraws },
            { "hat drawn", m_HatDraws == "-" ? "no" : "yes" },
            { "sword on grip (units)", Fmt(m_SwordError, 3) },
            { "sword flipped", m_SwordFlipped ? "yes" : "no" },
            { "bones overlay", m_ShowBones ? "on" : "off" },
        };
    }

private:
    void Setup() {
        m_Ready = true;
        auto* lib = ServiceLocator::Get<SkeletonLibrary>();
        m_Data = lib ? lib->Get(kRigId) : nullptr;
        if (!m_Data) return;
        const int ci = m_Data->FindController(kController);
        if (ci < 0) return;
        m_Ctrl = &m_Data->controllers[(size_t)ci];
        m_PSpeed  = m_Ctrl->FindParam("speed");
        m_PAttack = m_Ctrl->FindParam("attack");
        m_PHurt   = m_Ctrl->FindParam("hurt");
        m_PFacing = m_Ctrl->FindParam("facing");
        m_SAttack = m_Ctrl->FindState("attack");
        m_SHurt   = m_Ctrl->FindState("hurt");
        m_EFootstep = m_Data->FindEvent("footstep");
        m_EHit      = m_Data->FindEvent("hit");
        m_EHitOff   = m_Data->FindEvent("hit_off");
        m_Socket    = m_Data->FindSocket(kSocket);
        m_SlotHead  = m_Data->FindSlot("head");
        m_SlotBody  = m_Data->FindSlot("body");
        m_SlotHat   = m_Data->FindSlot("hat");

        // The order a game uses (AddAnimationSystems): controller → sample → world → sockets.
        m_World.Add<AnimControllerSystem>(Phase::FrameAnimation);
        m_World.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
        m_World.Add<SkeletonWorldSystem>(Phase::FrameAnimation);
        m_World.Add<SocketFollowSystem>(Phase::FrameAnimation);

        Registry& reg = m_World.registry;
        m_Figure = reg.CreateEntity();
        reg.Emplace<Transform2D>(m_Figure);
        Skeletons::Init(reg.Emplace<Skeleton2D>(m_Figure), m_Data);
        auto& tracks = reg.Emplace<AnimTracks>(m_Figure);
        reg.Emplace<AnimEvents>(m_Figure);
        AnimControllers::Init(reg.Emplace<AnimController>(m_Figure), m_Ctrl, tracks);

        m_Sword = reg.CreateEntity();
        reg.Emplace<Transform2D>(m_Sword);
        auto& sp  = reg.Emplace<Sprite>(m_Sword);
        auto* rm  = ServiceLocator::Get<ResourceManager>();
        if (rm) sp.texture = rm->LoadTexture(kTexId);
        sp.src    = kSwordSrc;
        sp.origin = kSwordOrigin;
        sp.layer  = 1;   // in front of the figure
        auto& f   = reg.Emplace<SocketFollow>(m_Sword);
        f.target  = m_Figure;
        f.socket  = (int16_t)m_Socket;

        m_World.Update(0.f);
        Measure();
    }

    void Trigger(int param) {
        if (m_Ctrl) AnimControllers::SetTrigger(m_World.registry.Get<AnimController>(m_Figure), param);
    }

    void SetFacing(int step) {
        if (!m_Ctrl) return;
        m_FacingStep = step;
        Registry& reg = m_World.registry;
        AnimControllers::SetInt(reg.Get<AnimController>(m_Figure), m_PFacing,
                                std::max(0, m_Data->FindFacing(kFacings[step].facing)));
        m_Mirrored = kFacings[step].mirrored;
        reg.Get<Transform2D>(m_Figure).scale.x = m_Mirrored ? -1.f : 1.f;
    }

    void SetOutfit(int outfit) {
        if (!m_Data) return;
        m_Outfit = outfit;
        Skeleton2D& sk = m_World.registry.Get<Skeleton2D>(m_Figure);
        if (outfit == 0)      Skeletons::SetSkins(sk, nullptr, 0);
        else if (outfit == 1) Skeletons::SetSkin(sk, m_Data->FindSkin(kRedSkin));
        else                  Skeletons::SetSkinSet(sk, m_Data->FindSkinSet(kSkinSet));
    }

    // Which attachment a slot draws, named by its texture region (the skins key by slot name).
    std::string Draws(const Skeleton2D& sk, int slot) const {
        static const struct { float x, y; const char* name; } kRegions[] = {
            { 0.f, 0.f, "body_blue" }, { 26.f, 0.f, "body_red" }, { 52.f, 0.f, "head_side" },
            { 82.f, 0.f, "head_front" }, { 0.f, 44.f, "head_back" }, { 30.f, 44.f, "hat" },
        };
        const int a = slot >= 0 ? Skeletons::SlotAttachment(sk, slot) : -1;
        if (a < 0) return "-";
        const Rect& s = m_Data->attachments[(size_t)a].src;
        for (const auto& r : kRegions)
            if (s.x == r.x && s.y == r.y) return r.name;
        return m_Data->attachments[(size_t)a].name;
    }

    void Measure() {
        const Registry& reg = m_World.registry;
        const Skeleton2D& sk = reg.Get<Skeleton2D>(m_Figure);
        m_HeadDraws = Draws(sk, m_SlotHead);
        m_BodyDraws = Draws(sk, m_SlotBody);
        m_HatDraws  = Draws(sk, m_SlotHat);
        const Skeletons::SocketPose s = Skeletons::SocketWorld(
            sk, m_Socket, Skeletons::RootMatrix(reg.Get<Transform2D>(m_Figure), nullptr, 1.f));
        const Vec2 p = reg.Get<Transform2D>(m_Sword).position;
        m_SwordError   = s.valid ? std::hypot(p.x - s.position.x, p.y - s.position.y) : -1.f;
        m_SwordFlipped = reg.Get<Sprite>(m_Sword).flipY;
    }

    World                     m_World;
    const SkeletonData*       m_Data = nullptr;
    const AnimControllerData* m_Ctrl = nullptr;
    Entity m_Figure{}, m_Sword{};
    bool   m_Ready = false, m_Walking = false, m_ShowBones = false, m_Mirrored = false;
    bool   m_HitOpen = false, m_SwordFlipped = false;
    int    m_PSpeed = -1, m_PAttack = -1, m_PHurt = -1, m_PFacing = -1;
    int    m_SAttack = -1, m_SHurt = -1;
    int    m_EFootstep = -1, m_EHit = -1, m_EHitOff = -1;
    int    m_Socket = -1, m_SlotHead = -1, m_SlotBody = -1, m_SlotHat = -1;
    int    m_FacingStep = 0, m_Outfit = 0;
    int    m_Attacks = 0, m_Hurts = 0, m_Footsteps = 0, m_HitOpens = 0, m_HitCloses = 0;
    float  m_SwordError = 0.f;
    std::string m_HeadDraws = "-", m_BodyDraws = "-", m_HatDraws = "-";
};

} // namespace

std::unique_ptr<LabTest> MakeControllerLabTest() { return std::make_unique<ControllerLabTest>(); }

} // namespace Zhenzhu
