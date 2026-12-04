#pragma once
#include "resources/Handle.hpp"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace Zhenzhu {

// ── ResourceSlots<T, Tag> ─────────────────────────────────────────────────────────────────────
// Generational slot store behind Handle<Tag>. Owns values of T (a raylib Texture2D, or anything
// else: tests use int). No GPU code here; whoever removes a value frees what it points at.
//
//   Add(v)        → handle to a new or recycled slot
//   Resolve(h)    → pointer to the value, nullptr if h is null or stale
//   Remove(h)     → frees the slot, bumps its generation: h and every copy of it go stale
//   Replace(h, v) → swaps the value in place (hot reload): h stays valid
//
// Freed slots are reused (free list), so the store never grows beyond the peak number of live
// values. A reused slot always carries a new generation, so old handles never alias the new value.
template<typename T, typename Tag = T>
class ResourceSlots {
public:
    using HandleType = Handle<Tag>;

    ResourceSlots() { m_Slots.emplace_back(); }   // slot 0 = null, never handed out

    HandleType Add(T value) {
        uint32_t index;
        if (!m_Free.empty()) {
            index = m_Free.back();
            m_Free.pop_back();
        } else {
            index = (uint32_t)m_Slots.size();
            m_Slots.emplace_back();
        }
        Slot& s = m_Slots[index];
        s.value = std::move(value);
        s.alive = true;
        ++m_Alive;
        return { index, s.generation };
    }

    const T* Resolve(HandleType h) const {
        if (h.index == 0 || h.index >= m_Slots.size()) return nullptr;
        const Slot& s = m_Slots[h.index];
        return (s.alive && s.generation == h.generation) ? &s.value : nullptr;
    }
    T* Resolve(HandleType h) {
        return const_cast<T*>(static_cast<const ResourceSlots&>(*this).Resolve(h));
    }
    bool IsAlive(HandleType h) const { return Resolve(h) != nullptr; }

    // Frees the slot; `out` receives the value so the caller can release what it owns.
    // False (and `out` untouched) if h is null or already stale.
    bool Remove(HandleType h, T* out = nullptr) {
        if (!IsAlive(h)) return false;
        Slot& s = m_Slots[h.index];
        if (out) *out = std::move(s.value);
        s.value = T{};
        s.alive = false;
        if (++s.generation == 0) s.generation = 1;   // wrapped: 0 is what a null handle carries
        m_Free.push_back(h.index);
        --m_Alive;
        return true;
    }

    // Hot reload: new value, same slot, same generation. `old` receives the previous value.
    bool Replace(HandleType h, T value, T* old = nullptr) {
        T* cur = Resolve(h);
        if (!cur) return false;
        if (old) *old = std::move(*cur);
        *cur = std::move(value);
        return true;
    }

    // Calls fn(handle, value) for every live value.
    template<typename Fn>
    void ForEach(Fn&& fn) const {
        for (uint32_t i = 1; i < (uint32_t)m_Slots.size(); ++i)
            if (m_Slots[i].alive) fn(HandleType{ i, m_Slots[i].generation }, m_Slots[i].value);
    }

    // Removes everything; every handle issued so far goes stale. onRemove(value) per live value.
    template<typename Fn>
    void Clear(Fn&& onRemove) {
        for (uint32_t i = 1; i < (uint32_t)m_Slots.size(); ++i) {
            if (!m_Slots[i].alive) continue;
            T value{};
            Remove(HandleType{ i, m_Slots[i].generation }, &value);
            onRemove(value);
        }
    }
    void Clear() { Clear([](const T&) {}); }

    size_t AliveCount() const { return m_Alive; }
    size_t SlotCount()  const { return m_Slots.size() - 1; }   // allocated slots, live or free

private:
    struct Slot {
        T        value{};
        uint32_t generation = 1;   // starts at 1: a handle with generation 0 never resolves
        bool     alive      = false;
    };
    std::vector<Slot>     m_Slots;
    std::vector<uint32_t> m_Free;
    size_t                m_Alive = 0;
};

} // namespace Zhenzhu
