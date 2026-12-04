#include "ui/animation/UITween.hpp"
#include <algorithm>
#include <cmath>

namespace Zhenzhu {

float ApplyEase(Ease e, float t) {
    t = std::clamp(t, 0.f, 1.f);
    switch (e) {
        case Ease::Linear:    return t;
        case Ease::InCubic:   return t * t * t;
        case Ease::OutCubic:  { float u = 1.f - t; return 1.f - u * u * u; }
        case Ease::InOutQuad: return t < 0.5f ? 2.f * t * t : 1.f - std::pow(-2.f * t + 2.f, 2.f) * 0.5f;
        case Ease::OutBack:   {
            const float c1 = 1.70158f, c3 = c1 + 1.f;
            float u = t - 1.f;
            return 1.f + c3 * u * u * u + c1 * u * u;
        }
    }
    return t;
}

UITweenRef& UITweenRef::From(Vec2 v) {
    if (m_Items.size() >= 2) {
        m_Items[0]->from = v.x; m_Items[0]->hasFrom = true;
        m_Items[1]->from = v.y; m_Items[1]->hasFrom = true;
    }
    return *this;
}

UITweenRef UITweener::Tween(UINode* owner, float* target, float to, float duration) {
    if (!target) return {};
    Stop(target);
    auto item      = std::make_unique<UITweenItem>();
    item->owner    = owner;
    item->target   = target;
    item->to       = to;
    item->duration = std::max(0.f, duration);
    UITweenItem* raw = item.get();
    m_Items.push_back(std::move(item));
    return UITweenRef({ raw });
}

UITweenRef UITweener::Tween(UINode* owner, Vec2* target, Vec2 to, float duration) {
    if (!target) return {};
    UITweenRef x = Tween(owner, &target->x, to.x, duration);
    UITweenItem* ix = m_Items.back().get();
    Tween(owner, &target->y, to.y, duration);
    UITweenItem* iy = m_Items.back().get();
    (void)x;
    return UITweenRef({ ix, iy });
}

void UITweener::Stop(UINode* owner) {
    m_Items.erase(std::remove_if(m_Items.begin(), m_Items.end(),
                                 [owner](const auto& i) { return i->owner == owner; }),
                  m_Items.end());
}

void UITweener::Stop(const float* target) {
    m_Items.erase(std::remove_if(m_Items.begin(), m_Items.end(),
                                 [target](const auto& i) { return i->target == target; }),
                  m_Items.end());
}

bool UITweener::IsAnimating(const UINode* owner) const {
    return std::any_of(m_Items.begin(), m_Items.end(), [owner](const auto& i) { return i->owner == owner; });
}

void UITweener::Update(float dt, const std::function<bool(const UINode*)>& isLive,
                       const std::function<void(std::function<void()>)>& post) {
    // Work on a moved-out list: a callback can't add while we iterate (they are posted anyway).
    std::vector<std::unique_ptr<UITweenItem>> items;
    items.swap(m_Items);
    for (auto& it : items) {
        if (it->owner && !isLive(it->owner)) continue;            // node gone: drop silently
        if (it->delay > 0.f) { it->delay -= dt; m_Items.push_back(std::move(it)); continue; }
        if (!it->started) {
            if (!it->hasFrom) it->from = *it->target;
            it->started = true;
        }
        it->time += dt;
        float t = it->duration > 0.f ? it->time / it->duration : 1.f;
        *it->target = it->from + (it->to - it->from) * ApplyEase(it->ease, t);
        if (t >= 1.f) {
            *it->target = it->to;
            if (it->onDone) post(std::move(it->onDone));
        } else {
            m_Items.push_back(std::move(it));
        }
    }
}

} // namespace Zhenzhu
