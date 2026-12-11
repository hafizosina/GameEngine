#include "LabScript.hpp"
#include "LabScene.hpp"
#include "input/InputManager.hpp"
#include "ui/UISystem.hpp"
#include "utils/Logger.hpp"
#include <raylib.h>
#include <cstdlib>
#include <utility>

namespace Zhenzhu {

// ── building ─────────────────────────────────────────────────────────────────

void LabScript::Wait(int frames) {
    for (int i = 0; i < frames; ++i) m_Steps.push_back([] {});
}

void LabScript::At(std::function<void()> step) { m_Steps.push_back(std::move(step)); }

void LabScript::Go(int screen) {
    At([this, screen] { m_Scene.Show(screen); });
    Wait(3);
}

void LabScript::Down(int id, const std::string& node, Vec2 off) {
    At([this, id, node, off] { Touch(id, kDown, CenterOf(node) + off); });
}

void LabScript::Move(int id, const std::string& node, Vec2 off) {
    At([this, id, node, off] { Touch(id, kMove, CenterOf(node) + off); });
}

void LabScript::Up(int id, const std::string& node, Vec2 off) {
    At([this, id, node, off] { Touch(id, kUp, CenterOf(node) + off); });
}

void LabScript::Drag(int id, const std::string& from, const std::string& to) {
    Down(id, from); Wait(2); Move(id, from, { 30.f, 0.f }); Wait(2);
    At([this, id, to] { Touch(id, kMove, CenterOf(to)); }); Wait(2);
    At([this, id, to] { Touch(id, kUp, CenterOf(to)); }); Wait(4);
}

void LabScript::Shot(const std::string& file) {
    At([this, file] {
        if (std::getenv((m_Scene.m_App.envPrefix + "_SHOTS").c_str()))
            TakeScreenshot(("shot_" + file + ".png").c_str());
    });
}

// ── checking ─────────────────────────────────────────────────────────────────

UINode* LabScript::Find(const std::string& node) { return m_Scene.m_Canvas.FindByName(node); }

Vec2 LabScript::CenterOf(const std::string& node) {
    UINode* n = Find(node);
    if (!n) { ExpectTrue("find node '" + node + "'", false, "not found"); return {}; }
    Rect r = n->ScreenRect();
    return { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
}

std::string LabScript::StatOf(const std::string& key) const {
    for (const auto& [k, v] : m_Scene.CurrentTest().Stats())
        if (k == key) return v;
    return "<no stat " + key + ">";
}

void LabScript::Touch(int id, int phase, Vec2 p) {
    float s = m_Scene.m_Env.ui->GetScale();
    PointerPhase ph = phase == kDown ? PointerPhase::Down : phase == kMove ? PointerPhase::Move : PointerPhase::Up;
    m_Scene.m_Env.input->Pointers().PushRaw({ id, ph, p.x * s, p.y * s });
}

void LabScript::ExpectTrue(const std::string& what, bool ok, const std::string& detail) {
    if (!ok) { ++m_Failures; ++LabScene::s_Failures; }
    std::string line = std::string(ok ? "PASS  " : "FAIL  ") + m_Scene.CurrentTest().Name()
                     + ": " + what + (detail.empty() ? "" : "  (" + detail + ")");
    m_Results.push_back(line);
    if (ok) LOG_INFO("selftest " + line); else LOG_ERROR("selftest " + line);
}

void LabScript::Expect(const std::string& what, const std::string& key, const std::string& want) {
    std::string got = StatOf(key);
    ExpectTrue(what, got == want, key + " = " + got + (got == want ? "" : ", want " + want));
}

LabEnv& LabScript::Env()           { return m_Scene.m_Env; }
UINode* LabScript::Area()          { return m_Scene.m_Area; }
int     LabScript::Current() const { return m_Scene.m_Current; }
void    LabScript::Back()          { m_Scene.HandleBack(); }

// ── runner ───────────────────────────────────────────────────────────────────

void LabScript::RunStep() {
    if (m_Steps.empty()) return;
    auto step = std::move(m_Steps.front());
    m_Steps.pop_front();
    step();
}

} // namespace Zhenzhu
