// Anim Lab screen 2: Effects Lab — the shared tween core and the gameplay effect components (stage 6a), drawn
// through the same RenderSystem2D + RenderQueue path as the game: tap a coin to hit-flash it, fade
// the coins out / in, blink one, pop them, shake the stage (CameraShake as a render offset). Below,
// one plot per easing curve with a dot running along it (a PingPong Tween).
#include "AnimLabTests.hpp"
#include "core/ServiceLocator.hpp"
#include "ecs/components/Sprite.hpp"
#include "ecs/components/Transform2D.hpp"
#include "ecs/systems/EffectsSystem.hpp"
#include "ecs/systems/RenderSystem2D.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/RenderQueue.hpp"
#include "resources/ResourceManager.hpp"
#include "tween/Easing.hpp"
#include "tween/Tween.hpp"
#include "ui/UIContext.hpp"
#include "world/World.hpp"
#include <cmath>

namespace Zhenzhu {

namespace {

constexpr const char* kCoinTex   = "tex.icon.coin";
constexpr int         kCoins     = 3;
constexpr float       kSpacing   = 150.f;    // UI units between coins (the selftest taps these)
constexpr float       kCoinScale = 1.5f;
constexpr float       kStageH    = 210.f;
constexpr float       kPlotW     = 118.f;
constexpr float       kPlotH     = 58.f;
constexpr int         kPlotsPerRow = 6;
constexpr int         kPlotSteps = 40;       // line segments per curve
const Color4 kStageBg  = {  32,  36,  48, 255 };
const Color4 kPlotBg   = {  40,  44,  58, 255 };
const Color4 kPlotAxis = {  80,  88, 108, 255 };
const Color4 kCurve    = { 120, 200, 255, 255 };
const Color4 kOvershoot= { 255, 170,  90, 255 };
const Color4 kDot      = { 255, 255, 255, 255 };
const Color4 kFlash    = { 255, 255, 255, 255 };
const Color4 kTints[kCoins] = { {255, 255, 255, 255}, {255, 190, 120, 255}, {130, 200, 255, 255} };

// Shake check values (deterministic replay, own CameraShake instances).
constexpr uint32_t kShakeSeed = 7;
constexpr int      kShakeReplayFrames = 120;

// The stage: the coins' World drawn in its rect (UI pass), origin at the centre plus the shake.
class FxStage : public UINode {
public:
    World*  world = nullptr;
    Entity  camera = NullEntity;
    int     spritesDrawn = 0;
    int     flashesDrawn = 0;   // coins submitted with a visible flash this frame
    std::function<void(int)> onTapCoin;

    FxStage() { interactable = true; }

    bool OnPointerDown(const PointerEvent& e, const UIContext&) override {
        const Rect rc = ScreenRect();
        const Vec2 local = { e.pos.x - (rc.x + rc.w * 0.5f), e.pos.y - (rc.y + rc.h * 0.5f) };
        const float r = 32.f * kCoinScale;
        for (int i = 0; i < kCoins; ++i) {
            const float dx = local.x - (float)(i - 1) * kSpacing, dy = local.y;
            if (dx * dx + dy * dy <= r * r) { if (onTapCoin) onTapCoin(i); return true; }
        }
        return true;   // the stage swallows taps that miss
    }

    void Render(const UIContext& ctx) override {
        Renderer2D* r = ctx.renderer;
        const Rect rc = ScreenRect();
        if (!r || !world || rc.w <= 0.f || rc.h <= 0.f) return;
        r->DrawRect(rc, kStageBg);
        r->PushClip(rc);
        const Vec2 shake = Effects::ShakeOffset(world->registry, camera);
        r->PushTransform({ rc.x + rc.w * 0.5f + shake.x, rc.y + rc.h * 0.5f + shake.y }, 1.f, { 0.f, 0.f });
        const int before = r->Stats().spritesDrawn;
        m_Queue.Begin();
        m_Render.Submit(world->registry, m_Queue, 1.f);
        flashesDrawn = 0;
        for (const DrawCommand& c : m_Queue.Commands())
            if (c.kind == DrawKind::Sprite && c.payload.sprite.flash.a > 0) ++flashesDrawn;
        m_Queue.Flush(*r);
        spritesDrawn = r->Stats().spritesDrawn - before;
        r->PopTransform();
        r->PopClip();
        UINode::Render(ctx);
    }

private:
    RenderQueue    m_Queue;
    RenderSystem2D m_Render;
};

// One easing curve: 0..1 box, the curve (orange where it leaves 0..1), a dot at the shared phase.
class EasePlot : public UINode {
public:
    Ease         ease  = Ease::Linear;
    const float* phase = nullptr;   // 0..1, linear time of the dot

    void Render(const UIContext& ctx) override {
        Renderer2D* r = ctx.renderer;
        const Rect rc = ScreenRect();
        if (!r || rc.w <= 0.f) return;
        r->DrawRect(rc, kPlotBg);
        // Value 0 and 1 lines sit inside the box with room for overshoot above and below.
        const float pad = rc.h * 0.2f;
        auto P = [&](float t, float v) { return Vec2{ rc.x + t * rc.w, rc.y + rc.h - pad - v * (rc.h - 2.f * pad) }; };
        r->DrawLine(P(0.f, 0.f), P(1.f, 0.f), 1.f, kPlotAxis);
        r->DrawLine(P(0.f, 1.f), P(1.f, 1.f), 1.f, kPlotAxis);
        Vec2 prev = P(0.f, ApplyEase(ease, 0.f));
        for (int i = 1; i <= kPlotSteps; ++i) {
            const float t = (float)i / (float)kPlotSteps;
            const float v = ApplyEase(ease, t);
            const Vec2  p = P(t, v);
            r->DrawLine(prev, p, 2.f, (v < -1e-3f || v > 1.001f) ? kOvershoot : kCurve);
            prev = p;
        }
        if (phase) r->DrawCircle(P(*phase, ApplyEase(ease, *phase)), 4.f, kDot);
        UINode::Render(ctx);
    }
};

class EffectsLabTest : public LabTest {
public:
    std::string Name() const override { return "Effects Lab"; }
    std::string Instructions() const override {
        return "Tap each coin. Press Fade out, then Fade in. Press Blink, Pop and Shake (a few times "
               "quickly too). Watch the curve plots below.";
    }
    std::string Expected() const override {
        return "A tapped coin turns solid white for an instant and fades back to its own colour "
               "(the orange and green coins too). Fade out/in is smooth; Blink flickers the right coin "
               "for 1 s and leaves it visible. Pop springs the coins up from half size. Shake jolts "
               "the stage, more with repeated presses, settling back exactly to rest. Every plot "
               "starts bottom-left and ends top-right; Back and Elastic leave the 0..1 band (orange), "
               "Bounce dips back inside it. The dot runs along every curve.";
    }

    void Build(UINode& area, LabEnv&) override {
        if (!m_Ready) Setup();

        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);

        auto* row = AddRow(*col, 10.f, Align::Center);
        AddButton(*row, "Fade out", { 130.f, 56.f }, [this] { FadeOut(); })->name = "fx_fade_out";
        AddButton(*row, "Fade in",  { 120.f, 56.f }, [this] { FadeIn();  })->name = "fx_fade_in";
        AddButton(*row, "Blink",    { 100.f, 56.f }, [this] { BlinkCoin(); })->name = "fx_blink";
        AddButton(*row, "Pop",      { 90.f, 56.f },  [this] { PopCoins(); })->name = "fx_pop";
        AddButton(*row, "Shake",    { 110.f, 56.f }, [this] { ShakeStage(); })->name = "fx_shake";

        m_Stage = col->Add<FxStage>();
        m_Stage->name     = "fx_stage";
        m_Stage->size     = { 0.f, kStageH };
        m_Stage->world    = &m_World;
        m_Stage->camera   = m_Camera;
        m_Stage->onTapCoin = [this](int i) { TapCoin(i); };

        UINode* plotRow = nullptr;
        for (int i = 0; i < kEaseCount; ++i) {
            if (i % kPlotsPerRow == 0) plotRow = AddRow(*col, 8.f, Align::Start);
            auto* cell = AddColumn(*plotRow, 2.f, Align::Center);
            auto* plot = cell->Add<EasePlot>();
            plot->size  = { kPlotW, kPlotH };
            plot->ease  = static_cast<Ease>(i);
            plot->phase = &m_Phase;
            plot->name  = std::string("plot_") + EaseName(plot->ease);
            AddLabel(*cell, EaseName(plot->ease), 14, kThemeText);
        }
    }

    void Update(float dt, LabEnv&) override {
        if (!m_Ready) return;
        Tweens::Advance(m_PlotDot, dt);
        m_Phase = Tweens::Sample(m_PlotDot);

        // Flash ends: count HitFlash components the system removed this frame.
        bool had[kCoins];
        for (int i = 0; i < kCoins; ++i) had[i] = m_World.registry.Has<HitFlash>(m_Coins[i]);
        const bool blinking = m_World.registry.Has<Blink>(m_Coins[2]);
        m_World.Update(dt);
        for (int i = 0; i < kCoins; ++i)
            if (had[i] && !m_World.registry.Has<HitFlash>(m_Coins[i])) ++m_FlashesEnded;
        if (blinking && !m_World.registry.Has<Blink>(m_Coins[2]))
            m_BlinkEndedVisible = Effects::Resolve(m_World.registry.Raw(), m_Coins[2]).alpha == 1.f;

        const CameraShake& s = m_World.registry.Get<CameraShake>(m_Camera);
        m_MaxShake = std::max({ m_MaxShake, std::fabs(s.offset.x), std::fabs(s.offset.y) });
    }

    StatList Stats() const override {
        if (!m_Ready) return {};
        const Registry& reg = m_World.registry;
        const CameraShake& s = reg.Get<CameraShake>(m_Camera);
        int flashing = 0;
        for (Entity e : m_Coins) if (reg.Has<HitFlash>(e)) ++flashing;
        return {
            { "coin texture", m_TexInfo },
            { "coin taps", std::to_string(m_Taps) },
            { "flashing now", std::to_string(flashing) },
            { "flashes ended", std::to_string(m_FlashesEnded) },
            { "flashes drawn", std::to_string(m_Stage ? m_Stage->flashesDrawn : 0) },
            { "alpha (middle coin)", Fmt(Effects::Resolve(reg.Raw(), m_Coins[1]).alpha) },
            { "blinking", reg.Has<Blink>(m_Coins[2]) ? "yes" : "no" },
            { "blink ended visible", m_BlinkEndedVisible ? "yes" : "-" },
            { "popping", reg.Has<TweenTransform>(m_Coins[0]) ? "yes" : "no" },
            { "shake trauma", Fmt(s.trauma) },
            { "shake offset", Fmt(s.offset.x, 1) + ", " + Fmt(s.offset.y, 1) },
            { "max |shake| (px)", Fmt(m_MaxShake, 1) + " / " + Fmt(s.maxOffset, 1) },
            { "shake within limit", m_MaxShake <= s.maxOffset ? "yes" : "no" },
            { "shake replay", m_ShakeReplay },
            { "ease endpoints exact", m_EaseEndpoints },
            { "ease monotonic", m_EaseMonotonic },
            { "sprites drawn", std::to_string(m_Stage ? m_Stage->spritesDrawn : 0) },
        };
    }

private:
    void Setup() {
        m_Ready = true;
        m_World.Add<EffectsSystem>(Phase::FrameEffects);
        Registry& reg = m_World.registry;

        auto* rm = ServiceLocator::Get<ResourceManager>();
        TextureHandle tex = rm ? rm->LoadTexture(kCoinTex) : TextureHandle{};
        if (rm) {
            TextureInfo info = rm->GetTextureInfo(tex);
            m_TexInfo = std::to_string(info.width) + "x" + std::to_string(info.height);
        }
        for (int i = 0; i < kCoins; ++i) {
            Entity e = reg.CreateEntity();
            reg.Emplace<Transform2D>(e, Vec2{ (float)(i - 1) * kSpacing, 0.f });
            Sprite& spr = reg.Emplace<Sprite>(e, tex);
            spr.src    = { 0.f, 0.f, 64.f, 64.f };
            spr.origin = { 32.f * kCoinScale, 32.f * kCoinScale };
            spr.scale  = kCoinScale;
            spr.tint   = kTints[i];
            m_Coins[i] = e;
        }
        m_Camera = reg.CreateEntity();
        CameraShake shake;
        shake.seed = kShakeSeed;
        shake.maxOffset = 30.f;
        shake.decay = 1.2f;
        reg.Emplace<CameraShake>(m_Camera, shake);

        m_PlotDot = Tweens::Make(0.f, 1.f, 1.5f, Ease::Linear, TweenMode::PingPong);

        // Deterministic checks, independent of frame timing.
        int exact = 0, monoWant = 0, monoOk = 0;
        for (int i = 0; i < kEaseCount; ++i) {
            const Ease e = static_cast<Ease>(i);
            if (ApplyEase(e, 0.f) == 0.f && ApplyEase(e, 1.f) == 1.f) ++exact;
            if (!EaseIsMonotonic(e)) continue;
            ++monoWant;
            bool ok = true;
            float prev = 0.f;
            for (int k = 1; k <= 200; ++k) {
                const float v = ApplyEase(e, (float)k / 200.f);
                if (v < prev - 1e-6f) ok = false;
                prev = v;
            }
            if (ok) ++monoOk;
        }
        m_EaseEndpoints = std::to_string(exact) + "/" + std::to_string(kEaseCount);
        m_EaseMonotonic = std::to_string(monoOk) + "/" + std::to_string(monoWant);

        auto replay = [](uint32_t seed, std::vector<Vec2>& out) {
            CameraShake s;
            s.seed = seed; s.trauma = 1.f;
            for (int i = 0; i < kShakeReplayFrames; ++i) { Effects::Advance(s, 1.f / 60.f); out.push_back(s.offset); }
            return s.trauma == 0.f && s.offset.x == 0.f && s.offset.y == 0.f;
        };
        std::vector<Vec2> a, b, c;
        const bool rests = replay(kShakeSeed, a);
        replay(kShakeSeed, b);
        replay(kShakeSeed + 1, c);
        bool same = true, differs = false;
        for (size_t i = 0; i < a.size(); ++i) {
            same    &= a[i].x == b[i].x && a[i].y == b[i].y;
            differs |= a[i].x != c[i].x || a[i].y != c[i].y;
        }
        m_ShakeReplay = std::string(same ? "same" : "DIFFERENT") + ", other seed "
                      + (differs ? "differs" : "SAME") + ", " + (rests ? "rests at 0" : "DOES NOT REST");
    }

    void TapCoin(int i) {
        ++m_Taps;
        Effects::Flash(m_World.registry, m_Coins[i], kFlash, 0.15f, 0.05f);
    }
    void FadeOut() {
        for (Entity e : m_Coins) Effects::FadeAlphaTo(m_World.registry, e, 1.f, 0.f, 0.3f, Ease::InQuad, true);
    }
    void FadeIn() {
        for (Entity e : m_Coins) Effects::FadeAlphaTo(m_World.registry, e, 0.f, 1.f, 0.3f, Ease::OutQuad, false);
    }
    void BlinkCoin() { Effects::BlinkFor(m_World.registry, m_Coins[2], 1.f, 0.12f, 0.15f); }
    void PopCoins()  { for (Entity e : m_Coins) Effects::Pop(m_World.registry, e, 0.5f, 0.35f); }
    void ShakeStage() { Effects::Shake(m_World.registry, 0.6f); }

    World     m_World;
    Entity    m_Coins[kCoins] = { NullEntity, NullEntity, NullEntity };
    Entity    m_Camera  = NullEntity;
    FxStage*  m_Stage   = nullptr;
    bool      m_Ready   = false;
    Tween     m_PlotDot;
    float     m_Phase   = 0.f;
    int       m_Taps    = 0;
    int       m_FlashesEnded = 0;
    bool      m_BlinkEndedVisible = false;
    float     m_MaxShake = 0.f;
    std::string m_TexInfo = "-";
    std::string m_EaseEndpoints, m_EaseMonotonic, m_ShakeReplay;
};

} // namespace

std::unique_ptr<LabTest> MakeEffectsLabTest() { return std::make_unique<EffectsLabTest>(); }

} // namespace Zhenzhu
