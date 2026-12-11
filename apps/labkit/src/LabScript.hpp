#pragma once
#include "utils/Math2D.hpp"
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace Zhenzhu {

class LabScene;
class UINode;
struct LabEnv;

// The --selftest script: steps run one per frame. Synthetic fingers go through
// PointerTracker::PushRaw, the same entry the Android input hook uses, so dispatch, capture and
// the widgets run for real. Node positions are resolved when a step runs (after layout).
//
// Queue builders (call while building the script):  Wait, At, Go, Down, Move, Up, Drag, Shot.
// Checks (call inside At):                          Expect, ExpectTrue, StatOf, CenterOf, Touch.
class LabScript {
public:
    enum Phase { kDown = 0, kMove = 1, kUp = 2 };

    explicit LabScript(LabScene& scene) : m_Scene(scene) {}

    // ── building ──
    void Wait(int frames);
    void At(std::function<void()> step);
    void Go(int screen);                                              // show screen (0-based) + settle
    void Down(int id, const std::string& node, Vec2 offset = {});    // finger on a named node's centre
    void Move(int id, const std::string& node, Vec2 offset);
    void Up(int id, const std::string& node, Vec2 offset = {});
    void Drag(int id, const std::string& from, const std::string& to);   // pick up, cross slop, release
    void Shot(const std::string& file);                               // <PREFIX>_SHOTS=1: shot_<file>.png

    // ── checking ──
    Vec2        CenterOf(const std::string& node);                    // UI units
    std::string StatOf(const std::string& key) const;                 // current screen's stat
    void        Touch(int id, int phase, Vec2 uiPos);
    void        Expect(const std::string& what, const std::string& key, const std::string& want);
    void        ExpectTrue(const std::string& what, bool ok, const std::string& detail);
    LabEnv&     Env();                                                // input, ui scale, canvas, log
    UINode*     Find(const std::string& node);                        // nullptr if absent
    UINode*     Area();                                               // the current test's area
    int         Current() const;                                      // current screen (0-based)
    void        Back();                                               // Android Back / Escape

    // ── runner (LabScene) ──
    void RunStep();
    bool Empty() const { return m_Steps.empty(); }
    int  Failures() const { return m_Failures; }
    const std::vector<std::string>& Results() const { return m_Results; }

private:
    LabScene&                         m_Scene;
    std::deque<std::function<void()>> m_Steps;
    std::vector<std::string>          m_Results;
    int                               m_Failures = 0;
};

} // namespace Zhenzhu
