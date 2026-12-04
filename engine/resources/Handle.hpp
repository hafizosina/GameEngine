#pragma once
#include <cstdint>

namespace Zhenzhu {

// ── Handle<Tag> ───────────────────────────────────────────────────────────────────────────────
// A reference to a resource owned by a ResourceSlots store: slot index + the generation that slot
// had when the handle was issued. Unloading bumps the slot's generation, so every handle issued
// before stops resolving (Resolve → nullptr) instead of pointing at whatever reuses the slot or
// the GPU id later. Plain 8-byte value: copy it into components and draw commands freely.
//
// index 0 is never a real slot: a default-constructed handle is null / invalid.
// `Tag` only makes handle kinds distinct types (a TextureHandle can't be passed where another
// kind is expected); it is never instantiated, so an incomplete struct is fine.
template<typename Tag>
struct Handle {
    uint32_t index      = 0;
    uint32_t generation = 0;

    // Non-null. A non-null handle can still be stale; only the store can tell (Resolve).
    bool IsValid() const { return index != 0; }

    friend bool operator==(const Handle& a, const Handle& b) {
        return a.index == b.index && a.generation == b.generation;
    }
    friend bool operator!=(const Handle& a, const Handle& b) { return !(a == b); }
};

struct TextureTag;
using TextureHandle = Handle<TextureTag>;

} // namespace Zhenzhu
