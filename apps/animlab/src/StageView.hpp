#pragma once
#include "LabTest.hpp"
#include "anim/Skeleton.hpp"
#include "anim/SkeletonDebugDraw.hpp"
#include "anim/SkeletonRenderSystem.hpp"
#include "ecs/systems/RenderSystem2D.hpp"
#include "renderer/Renderer2D.hpp"
#include "renderer/RenderQueue.hpp"
#include "ui/UIContext.hpp"
#include <cmath>

namespace Zhenzhu {

// An Anim Lab stage: draws a registry's skeletons and sprites inside the node's rect (UI pass),
// scene units scaled so `viewHeight` units fill the height; scene (0, 0) sits on the ground line.
// `groundScroll` (scene units) slides the ground marks, so a figure walking in place reads as moving.
class StageView : public UINode {
public:
    Registry* reg          = nullptr;
    bool*     showBones    = nullptr;
    float     viewHeight   = 120.f;
    float     groundAt     = 0.8f;     // ground line, fraction of the height
    float     groundScroll = 0.f;
    float     markSpacing  = 40.f;     // scene units between ground marks

    float Scale() const { return ScreenRect().h / viewHeight; }

    void Render(const UIContext& ctx) override {
        Renderer2D* r = ctx.renderer;
        const Rect rc = ScreenRect();
        if (!r || !reg || rc.w <= 0.f || rc.h <= 0.f) return;
        const float k = Scale();
        const Vec2  origin = { rc.x + rc.w * 0.5f, rc.y + rc.h * groundAt };
        r->DrawRect(rc, { 32, 36, 48, 255 });
        r->PushClip(rc);
        const Color4 ground = { 90, 100, 120, 255 };
        r->DrawLine({ rc.x, origin.y }, { rc.x + rc.w, origin.y }, 2.f, ground);
        const float step = markSpacing * k;
        float x0 = std::fmod(-groundScroll * k, step);
        if (x0 > 0.f) x0 -= step;
        for (float x = rc.x + rc.w * 0.5f + x0 - std::ceil(rc.w / step) * step; x < rc.x + rc.w; x += step)
            r->DrawLine({ x, origin.y + 4.f }, { x - 10.f, origin.y + 14.f }, 2.f, ground);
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

} // namespace Zhenzhu
