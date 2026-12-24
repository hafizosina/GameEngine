#include "ProtoScene.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonDebugDraw.hpp"
#include "anim/SkeletonLibrary.hpp"
#include "anim/SkeletonSystems.hpp"
#include "assets/AssetIDs.hpp"
#include "core/ServiceLocator.hpp"
#include "core/Timer.hpp"
#include "data/DataManager.hpp"
#include "ecs/components/Collider2D.hpp"
#include "ecs/components/RigidBody2D.hpp"
#include "ecs/systems/PhysicsStepSystem.hpp"
#include "input/InputManager.hpp"
#include "renderer/Renderer2D.hpp"
#include "ui/UISystem.hpp"
#include "ui/widgets/UIButton.hpp"
#include "ui/widgets/UIJoystick.hpp"
#include "ui/widgets/UILabel.hpp"
#include "utils/Logger.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace Zhenzhu {

namespace {

constexpr Color4 kFloor  = { 74, 86, 96, 255 };
constexpr Color4 kWall   = { 40, 46, 58, 255 };
constexpr Color4 kSeam   = { 84, 97, 108, 255 };
constexpr Color4 kShadow = { 0, 0, 0, 70 };
constexpr float  kStatusEvery = 0.25f;   // s between status text updates
constexpr float  kLogEvery    = 5.f;     // s between frame-rate lines in the log
constexpr float  kSmooth      = 0.05f;

// Skin sets: the player is blue, the others red; "soft" = bending meshes instead of rigid parts.
constexpr const char* kSoftSets[] = { "soft_red", "soft" };   // [is player]
constexpr const char* kOtherSkin  = "red";

} // namespace

// ── Setup ────────────────────────────────────────────────────────────────────

void ProtoScene::OnEnter() {
    const GameConfigDB& cfg = ServiceLocator::Get<DataManager>()->gameConfig;
    m_Rig = ServiceLocator::Get<SkeletonLibrary>()->Get(Assets::RIG_FIGHTER);
    const bool ok = LoadFighterTuning(m_Tuning, cfg, m_Rig);

    PhysicsSettings ps;
    for (const auto& name : cfg.GetStringList("physics.layers")) ps.layers.Add(name);
    m_World.physics.Init(ps);

    m_World.Add<WanderSystem>(Phase::FixedControl, &m_Tuning);
    m_World.Add<FighterMoveSystem>(Phase::FixedControl, &m_Tuning);
    m_World.Add<PhysicsStepSystem>(Phase::FixedPhysics);
    m_Sword = &m_World.Add<SwordHitSystem>(Phase::FixedContacts, &m_Tuning);
    m_World.Add<FighterParamSystem>(Phase::FrameInput, &m_Tuning);
    m_World.Add<AnimControllerSystem>(Phase::FrameAnimation);
    m_World.Add<SkeletonAnimSystem>(Phase::FrameAnimation);
    m_World.Add<HitEventSystem>(Phase::FrameAnimation, &m_Tuning);
    m_World.Add<SkeletonWorldSystem>(Phase::FrameAnimation);

    const float l = cfg.GetFloat("arena.left", 40.f), r = cfg.GetFloat("arena.right", 1240.f);
    const float t = cfg.GetFloat("arena.top", 250.f), b = cfg.GetFloat("arena.bottom", 660.f);
    const float w = cfg.GetFloat("arena.wall", 40.f);
    m_Arena = { l, t, r - l, b - t };
    AddWall({ l - w, t - w, w, b - t + 2.f * w });
    AddWall({ r, t - w, w, b - t + 2.f * w });
    AddWall({ l, t - w, r - l, w });
    AddWall({ l, b, r - l, w });

    m_Dummies = cfg.GetInt("crowd.dummies", 3);
    m_CrowdSizes = { cfg.GetInt("crowd.small", 1), cfg.GetInt("crowd.medium", 10), cfg.GetInt("crowd.large", 30) };

    BuildHud();
    if (ok) {
        m_Player = SpawnFighter({ m_Arena.x + m_Arena.w * 0.4f, m_Arena.y + m_Arena.h * 0.5f }, true);
        SetCrowd(m_CrowdSizes[0]);
    }
    if (m_SelfTest) BuildSelfTest();
    LOG_INFO("animproto ready");
}

void ProtoScene::OnExit() {
    m_Others.clear();
    m_Sword = nullptr;
    m_World.Clear();
}

void ProtoScene::OnPause() {
    auto* ui = ServiceLocator::Get<UISystem>();
    m_Canvas.CancelPointers(ui->MakeContext(ServiceLocator::Get<Renderer2D>(), ServiceLocator::Get<InputManager>()));
}

void ProtoScene::AddWall(Rect r) {
    const Entity e = m_Registry.CreateEntity();
    m_Registry.Emplace<Transform2D>(e).position = { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
    m_Registry.Emplace<RigidBody2D>(e).type = BodyType::Static;
    auto& c = m_Registry.Emplace<Collider2D>(e);
    c.size = { r.w, r.h };
    m_World.physics.Layers().Apply(c, "wall");
}

Entity ProtoScene::SpawnFighter(Vec2 pos, bool player) {
    const Entity e = m_Registry.CreateEntity();
    auto& t = m_Registry.Emplace<Transform2D>(e);
    t.position = pos;
    t.scale    = { m_Tuning.scale, m_Tuning.scale };
    m_Registry.Emplace<RigidBody2D>(e).linearDamping = m_Tuning.damping;
    auto& c = m_Registry.Emplace<Collider2D>(e);
    c.shape = ColliderShape::Circle;
    c.size  = { m_Tuning.bodyRadius, m_Tuning.bodyRadius };
    m_World.physics.Layers().Apply(c, "fighter");

    m_Registry.Emplace<Fighter>(e);
    auto& sk = m_Registry.Emplace<Skeleton2D>(e);
    Skeletons::Init(sk, m_Rig);
    if (player) m_Player = e;
    Dress(e);
    auto& tracks = m_Registry.Emplace<AnimTracks>(e);
    m_Registry.Emplace<AnimEvents>(e);
    auto& ctrl = m_Registry.Emplace<AnimController>(e);
    AnimControllers::Init(ctrl, m_Tuning.controller, tracks);
    ctrl.mixing = m_Mixing;
    return e;
}

// `count` others: the first few stand still to be hit, the rest wander and swing.
void ProtoScene::SetCrowd(int count) {
    for (Entity e : m_Others) m_Registry.Destroy(e);
    m_Others.clear();
    constexpr int kColumns = 6;
    for (int i = 0; i < count; ++i) {
        // First one right of the middle, the others on a loose grid over the arena.
        const int cell = i - 1;
        const Vec2 pos = i == 0
            ? Vec2{ m_Arena.x + m_Arena.w * 0.6f, m_Arena.y + m_Arena.h * 0.5f }
            : Vec2{ m_Arena.x + m_Arena.w * (0.5f + (float)(cell % kColumns)) / (float)kColumns,
                    m_Arena.y + m_Arena.h * (0.5f + (float)(cell / kColumns)) / 5.f };
        const Entity e = SpawnFighter(pos, false);
        m_Registry.Get<Fighter>(e).faceDir = -1.f;
        if (i >= m_Dummies) m_Registry.Emplace<Wanderer>(e).seed = 7919u * (uint32_t)(i + 1);
        m_Others.push_back(e);
    }
    if (m_CrowdButton) m_CrowdButton->label = "Crowd: " + std::to_string(count);
}

void ProtoScene::SetMixing(bool on) {
    m_Mixing = on;
    for (auto [e, c] : m_Registry.View<AnimController>().each()) c.mixing = on;
    m_MixButton->label = on ? "Mixing: on" : "Mixing: off";
}

void ProtoScene::Dress(Entity e) {
    auto& sk = m_Registry.Get<Skeleton2D>(e);
    const bool player = e == m_Player;
    if (m_Soft) Skeletons::SetSkinSet(sk, m_Rig->FindSkinSet(kSoftSets[player]));
    else        Skeletons::SetSkin(sk, player ? 0 : m_Rig->FindSkin(kOtherSkin));
}

void ProtoScene::SetSoft(bool on) {
    m_Soft = on;
    for (auto [e, f] : m_Registry.View<Fighter>().each()) Dress(e);
    m_SoftButton->label = on ? "Soft: on" : "Soft: off";
}

void ProtoScene::BuildHud() {
    m_Stick = m_Canvas.Add<UIJoystick>();
    m_Stick->name = "stick";
    m_Stick->SetAnchors({ 0.f, 0.2f }, { 0.5f, 1.f }, { 0.f, 0.f });

    auto button = [this](const char* name, const char* label, Anchor anchor, Vec2 pos, Vec2 size, std::function<void()> fn) {
        auto* b = m_Canvas.Add<UIButton>(label);
        b->name = name; b->anchor = anchor; b->position = pos; b->size = size;
        b->onClick = std::move(fn);
        return b;
    };
    auto ask = [this](bool Fighter::* flag) {
        if (m_Registry.IsValid(m_Player)) m_Registry.Get<Fighter>(m_Player).*flag = true;
    };
    button("attack", "Attack", Anchor::BottomRight, { -20.f, -20.f }, { 170.f, 110.f }, [ask] { ask(&Fighter::attack); });
    button("hurt", "Hit me", Anchor::BottomRight, { -205.f, -20.f }, { 140.f, 80.f }, [ask] { ask(&Fighter::hurt); });
    button("knock_down", "Fall", Anchor::BottomRight, { -20.f, -145.f }, { 140.f, 80.f }, [this] {
        if (m_Registry.IsValid(m_Player)) m_Registry.Get<Fighter>(m_Player).downLeft = m_Tuning.downTime;
    });
    const Vec2 kSwitch = { 190.f, 60.f };
    m_MixButton   = button("mixing", "Mixing: on", Anchor::TopRight, { -20.f, 16.f }, kSwitch, [this] { SetMixing(!m_Mixing); });
    m_CrowdButton = button("crowd", "Crowd", Anchor::TopRight, { -220.f, 16.f }, kSwitch, [this] {
        if (!m_Registry.IsValid(m_Player)) return;
        m_CrowdStep = (m_CrowdStep + 1) % (int)m_CrowdSizes.size();
        SetCrowd(m_CrowdSizes[(size_t)m_CrowdStep]);
    });
    m_BonesButton = button("bones", "Bones: off", Anchor::TopRight, { -420.f, 16.f }, kSwitch, [this] {
        m_ShowBones = !m_ShowBones;
        m_BonesButton->label = m_ShowBones ? "Bones: on" : "Bones: off";
    });
    m_SoftButton = button("soft", "Soft: on", Anchor::TopRight, { -620.f, 16.f }, kSwitch, [this] { SetSoft(!m_Soft); });
    m_Status = m_Canvas.Add<UILabel>("");
    m_Status->position = { 20.f, 20.f };
    m_Status->size     = { 520.f, 60.f };
}

// ── Frame ────────────────────────────────────────────────────────────────────

void ProtoScene::ReadInput() {
    if (!m_Registry.IsValid(m_Player)) return;
    auto* in = ServiceLocator::Get<InputManager>();
    Fighter& f = m_Registry.Get<Fighter>(m_Player);
    auto held    = [in](const char* a) { const auto* x = in->GetAction(a); return x && x->IsDown(); };
    auto pressed = [in](const char* a) { const auto* x = in->GetAction(a); return x && x->IsPressed(); };

    Vec2 axis = m_Stick->GetAxis();
    axis.x += (held("move_right") ? 1.f : 0.f) - (held("move_left") ? 1.f : 0.f);
    axis.y += (held("move_down") ? 1.f : 0.f) - (held("move_up") ? 1.f : 0.f);
    const float len = std::hypot(axis.x, axis.y);
    // Two gaits, not a sliding speed: a light push walks, a full one runs.
    const float speed = len < 1e-3f ? 0.f : len < m_Tuning.walkBelow ? m_Tuning.walkSpeed : m_Tuning.runSpeed;
    f.want = len < 1e-3f ? Vec2{} : Vec2{ axis.x / len * speed, axis.y / len * speed };

    if (pressed("attack")) f.attack = true;
    if (pressed("hurt"))   f.hurt = true;
    if (pressed("knock_down")) f.downLeft = m_Tuning.downTime;
}

void ProtoScene::Update(float dt) {
    auto* ui = ServiceLocator::Get<UISystem>();
    m_Canvas.Update(ui->MakeContext(ServiceLocator::Get<Renderer2D>(), ServiceLocator::Get<InputManager>()), dt);
    ReadInput();

    const auto t0 = std::chrono::steady_clock::now();
    m_World.Update(dt);
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    m_WorldMs += (ms - m_WorldMs) * kSmooth;
    m_FrameMs += (dt * 1000.f - m_FrameMs) * kSmooth;
    RefreshStatus(dt);

    if (m_SelfTest && !m_Steps.empty()) {
        auto step = std::move(m_Steps.front());
        m_Steps.pop_front();
        step();
    }
}

void ProtoScene::RefreshStatus(float dt) {
    char buf[160];
    std::snprintf(buf, sizeof buf, "%d fps   animation %.2f + skinning %.2f ms   hits %d", ServiceLocator::Get<Timer>()->GetFPS(),
                  (double)m_WorldMs, (double)m_SubmitMs, m_Sword ? m_Sword->Hits() : 0);
    m_StatusLeft -= dt;
    if (m_StatusLeft <= 0.f) { m_StatusLeft = kStatusEvery; m_Status->text = buf; }
    m_LogLeft -= dt;
    if (m_LogLeft <= 0.f) {
        m_LogLeft = kLogEvery;
        LOG_INFO("animproto: crowd " + std::to_string(m_Others.size()) + ", " + buf);
    }
}

void ProtoScene::Render() {
    auto* r = ServiceLocator::Get<Renderer2D>();
    r->DrawRect({ 0.f, 0.f, (float)r->GetGameWidth(), (float)r->GetGameHeight() }, kWall);
    r->DrawRect(m_Arena, kFloor);
    constexpr int kSeams = 12;
    for (int i = 1; i < kSeams; ++i) {
        const float x = m_Arena.x + m_Arena.w * (float)i / (float)kSeams;
        r->DrawLine({ x, m_Arena.y }, { x, m_Arena.y + m_Arena.h }, 2.f, kSeam);
    }
    const float alpha = m_World.Alpha();
    const float sw = 44.f * m_Tuning.scale, sh = 11.f * m_Tuning.scale;
    for (auto [e, f, t, in] : m_Registry.View<Fighter, Transform2D, Interpolation>().each()) {
        const Vec2 p = Math2D::LerpV(in.prevPos, t.position, alpha);
        r->DrawRectRounded({ p.x - sw * 0.5f, p.y - sh * 0.5f, sw, sh }, sh * 0.5f, kShadow);
    }
    m_Queue.Begin();
    const auto t0 = std::chrono::steady_clock::now();
    m_Skeletons.Submit(m_Registry, m_Queue, alpha);   // meshes are skinned here
    m_SubmitMs += (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() - m_SubmitMs) * kSmooth;
    m_Queue.Flush(*r);
    if (m_ShowBones) SkeletonDebugDraw::DrawAll(*r, m_Registry, alpha);
}

void ProtoScene::RenderUI() {
    auto* ui = ServiceLocator::Get<UISystem>();
    m_Canvas.Render(ui->MakeContext(ServiceLocator::Get<Renderer2D>(), ServiceLocator::Get<InputManager>()));
}

} // namespace Zhenzhu
