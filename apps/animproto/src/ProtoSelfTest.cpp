// ./build/AnimProto --selftest: plays the prototype with real touches (PointerTracker::PushRaw, the
// path the Android input hook uses). ANIMPROTO_SHOTS=1 also saves screenshots.
#include "ProtoScene.hpp"
#include "anim/AnimController.hpp"
#include "anim/Skeleton.hpp"
#include "core/Application.hpp"
#include "core/ServiceLocator.hpp"
#include "ecs/components/Transform2D.hpp"
#include "input/InputManager.hpp"
#include "ui/widgets/UIJoystick.hpp"
#include "ui/UISystem.hpp"
#include "utils/Logger.hpp"
#include <raylib.h>
#include <cmath>
#include <cstdlib>
#include <memory>

namespace Zhenzhu {

int ProtoScene::s_Failures = 0;

void ProtoScene::Touch(int id, int phase, Vec2 p) {
    const float s = ServiceLocator::Get<UISystem>()->GetScale();
    const PointerPhase ph = phase == 0 ? PointerPhase::Down : phase == 1 ? PointerPhase::Move : PointerPhase::Up;
    ServiceLocator::Get<InputManager>()->Pointers().PushRaw({ id, ph, p.x * s, p.y * s });
}

Vec2 ProtoScene::CenterOf(const std::string& node) {
    UINode* n = m_Canvas.FindByName(node);
    if (!n) { Check("find '" + node + "'", false, "not found"); return {}; }
    const Rect r = n->ScreenRect();
    return { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
}

void ProtoScene::Check(const std::string& what, bool ok, const std::string& detail) {
    ++m_Checks;
    if (!ok) ++s_Failures;
    const std::string line = std::string(ok ? "PASS  " : "FAIL  ") + what + "  (" + detail + ")";
    if (ok) LOG_INFO("selftest " + line); else LOG_ERROR("selftest " + line);
}

std::string ProtoScene::BodyState(Entity e) {
    const int s = m_Registry.Get<AnimController>(e).state;
    return s >= 0 ? m_Tuning.controller->states[(size_t)s].name : "-";
}

void ProtoScene::BuildSelfTest() {
    auto at   = [this](std::function<void()> fn) { m_Steps.push_back(std::move(fn)); };
    auto wait = [this](int n) { for (int i = 0; i < n; ++i) m_Steps.push_back([] {}); };
    auto shot = [at](const char* name) {
        at([name] { if (std::getenv("ANIMPROTO_SHOTS")) TakeScreenshot((std::string("shot_proto_") + name + ".png").c_str()); });
    };
    auto press = [this, at, wait](const char* node) {
        at([this, node] { Touch(1, 0, CenterOf(node)); }); wait(1);
        at([this, node] { Touch(1, 2, CenterOf(node)); }); wait(3);
    };
    // Finger 0 on the stick, pushed `d` UI units from where it landed.
    auto stick = [this, at, wait](Vec2 d) {
        at([this] { Touch(0, 0, CenterOf("stick")); }); wait(1);
        at([this, d] { const Vec2 c = CenterOf("stick"); Touch(0, 1, { c.x + d.x, c.y + d.y }); }); wait(1);
    };
    auto letGo = [this, at, wait] { at([this] { Touch(0, 2, CenterOf("stick")); }); wait(2); };
    auto body = [this, at](const char* what, const char* want) {
        at([this, what, want] { Check(what, BodyState(m_Player) == want, "state " + BodyState(m_Player)); });
    };
    auto action = [this] { return PlayerCtrl().Layer(m_Tuning.layerAction).state; };

    wait(20);
    at([this] { Check("the fighter spawned", m_Registry.IsValid(m_Player), "player entity"); });
    if (!m_Registry.IsValid(m_Player)) { at([] { Application::Quit(); }); return; }
    body("starts idle", "idle");

    auto from = std::make_shared<Vec2>();
    at([this, from] { *from = m_Registry.Get<Transform2D>(m_Player).position; });
    stick({ -40.f, 0.f }); wait(25);
    body("a light push walks", "walk");
    at([this, from] { const float x = m_Registry.Get<Transform2D>(m_Player).position.x;
                      Check("...to the left", x < from->x - 5.f && Player().faceDir < 0.f, std::to_string(x - from->x) + " px"); });
    letGo(); wait(20);
    body("letting go stops", "idle");

    stick({ -88.f, 0.f }); wait(20);
    body("a full push runs", "run");
    press("attack"); wait(3);
    at([this, action] { Check("attacks while running", action() != m_Tuning.stateNoAction, "action layer"); });
    body("...and the legs keep running", "run");
    shot("run_attack");
    letGo(); wait(45);

    // Run right until the dummy is in reach, then hit it until it falls.
    stick({ 88.f, 0.f });
    for (int i = 0; i < 150; ++i)
        at([this] {
            const float gap = m_Registry.Get<Transform2D>(m_Others[0]).position.x - m_Registry.Get<Transform2D>(m_Player).position.x;
            if (gap < m_Tuning.hitReach && m_Stick->IsActive()) Touch(0, 2, CenterOf("stick"));
        });
    wait(20);
    at([this] { Check("facing the dummy", Player().faceDir > 0.f, "faceDir"); });
    press("attack"); wait(12);
    at([this] { Check("the hit event lands one hit", m_Sword->Hits() == 1, std::to_string(m_Sword->Hits()) + " hits"); });
    at([this] { Check("the dummy flinches or slides", m_Registry.Get<Fighter>(m_Others[0]).hitsTaken == 1, "hits taken"); });
    shot("hit");
    wait(40);
    for (int k = 1; k < m_Tuning.hitsToFall; ++k) {
        // Close the gap the knock-back opened.
        stick({ 88.f, 0.f });
        for (int i = 0; i < 40; ++i)
            at([this] {
                const float gap = m_Registry.Get<Transform2D>(m_Others[0]).position.x - m_Registry.Get<Transform2D>(m_Player).position.x;
                if (gap < m_Tuning.hitReach && m_Stick->IsActive()) Touch(0, 2, CenterOf("stick"));
            });
        wait(5);
        press("attack"); wait(45);
    }
    at([this] { const std::string s = BodyState(m_Others[0]);
                Check("enough hits knock it down", s == "fall" || s == "down", "state " + s + ", hits " + std::to_string(m_Sword->Hits())); });
    shot("dummy_down");
    wait(170);
    at([this] { Check("it gets up again", BodyState(m_Others[0]) == "idle", "state " + BodyState(m_Others[0])); });

    press("hurt"); wait(2);
    at([this] { Check("Hit me: flinch on the additive layer", m_Registry.Get<AnimTracks>(m_Player).track[2].animation >= 0, "track 2"); });
    body("...while the body stays idle", "idle");
    wait(30);
    press("knock_down"); wait(4);
    body("Fall", "fall");
    at([this, action] { Check("...drops any attack", action() == m_Tuning.stateNoAction, "action layer"); });
    wait(60);
    body("lies down", "down");
    shot("down");
    wait(110);
    body("and gets up", "idle");

    press("mixing");
    at([this] { Check("Mixing switches off", !PlayerCtrl().mixing, "controller"); });
    stick({ 88.f, 0.f }); wait(2);
    at([this] { Check("mixing off: no crossfade", !m_Registry.Get<AnimTracks>(m_Player).track[0].IsMixing(), "track 0"); });
    letGo();
    press("mixing");
    press("bones"); shot("bones"); press("bones");
    auto thighMesh = [this] {
        const auto& sk = m_Registry.Get<Skeleton2D>(m_Player);
        const int a = Skeletons::SlotAttachment(sk, m_Rig->FindSlot("n_thigh"));
        return a >= 0 && m_Rig->attachments[(size_t)a].mesh >= 0;
    };
    at([this, thighMesh] { Check("the fighter is drawn with meshes", thighMesh(), "thigh slot"); });
    press("soft");
    at([this, thighMesh] { Check("Soft off: rigid parts", !thighMesh(), "thigh slot"); });
    shot("rigid");
    press("soft");
    at([this, thighMesh] { Check("Soft on again", thighMesh(), "thigh slot"); });

    press("crowd"); press("crowd"); wait(180);
    at([this] { Check("a crowd of 30", m_Others.size() == 30, std::to_string(m_Others.size())); });
    at([this] {
        int out = 0, idle = 0;
        for (Entity e : m_Others) {
            const Vec2 p = m_Registry.Get<Transform2D>(e).position;
            if (p.x < m_Arena.x || p.x > m_Arena.x + m_Arena.w || p.y < m_Arena.y || p.y > m_Arena.y + m_Arena.h) ++out;
            if (BodyState(e) == "idle") ++idle;
        }
        Check("nobody leaves the arena", out == 0, std::to_string(out) + " outside");
        Check("the crowd is moving", idle < 25, std::to_string(idle) + " idle");
    });
    shot("crowd");
    auto soft = std::make_shared<float>();
    at([this, soft] { *soft = m_SubmitMs; });
    press("soft"); wait(90);   // the same crowd in rigid parts, for the cost line below
    at([this, soft] {
        LOG_INFO("selftest finished: " + std::to_string(s_Failures) + " failure(s), " + std::to_string(m_Checks)
                 + " checks; crowd 30: animation " + std::to_string(m_WorldMs) + " ms, skinning + submit " + std::to_string(*soft) + " ms (rigid parts " + std::to_string(m_SubmitMs) + " ms), frame " + std::to_string(m_FrameMs) + " ms");
        Application::Quit();
    });
}

} // namespace Zhenzhu
