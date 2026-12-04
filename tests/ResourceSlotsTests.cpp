// ResourceSlots / Handle: the generational store behind TextureHandle. Headless: the slot logic is
// independent of what it stores, so these use ints; the GPU side reuses the same code.
#include "Test.hpp"
#include "resources/ResourceSlots.hpp"
#include "resources/ResourceManager.hpp"
#include "renderer/RenderQueue.hpp"
#include <type_traits>

using namespace Zhenzhu;

namespace {
struct IntTag;
using Slots     = ResourceSlots<int, IntTag>;
using IntHandle = Slots::HandleType;
}

TEST(HandleNullIsInvalid) {
    IntHandle h;
    CHECK(!h.IsValid());
    CHECK_EQ(h.index, 0u);
    CHECK_EQ(h.generation, 0u);
    Slots s;
    CHECK(s.Resolve(h) == nullptr);
    CHECK(!s.Remove(h));
    CHECK(h == IntHandle{});
    CHECK(h != (IntHandle{ 1, 1 }));
    CHECK(std::is_trivially_copyable_v<TextureHandle>);
    CHECK_EQ(sizeof(TextureHandle), 8u);
}

TEST(SlotsAddResolve) {
    Slots s;
    IntHandle a = s.Add(10);
    IntHandle b = s.Add(20);
    CHECK(a.IsValid());
    CHECK(b.IsValid());
    CHECK(a != b);
    CHECK(s.Resolve(a) && *s.Resolve(a) == 10);
    CHECK(s.Resolve(b) && *s.Resolve(b) == 20);
    CHECK_EQ(s.AliveCount(), 2u);
    // Out-of-range index never resolves.
    CHECK(s.Resolve(IntHandle{ 99, 1 }) == nullptr);
}

TEST(SlotsUnloadMakesOldHandlesStale) {
    Slots s;
    IntHandle a    = s.Add(10);
    IntHandle copy = a;                // e.g. held by a Sprite
    int out = 0;
    CHECK(s.Remove(a, &out));
    CHECK_EQ(out, 10);
    CHECK(s.Resolve(a) == nullptr);
    CHECK(s.Resolve(copy) == nullptr);
    CHECK(!s.Remove(copy));            // double unload is a no-op
    CHECK_EQ(s.AliveCount(), 0u);
}

TEST(SlotsReusedSlotGetsNewGeneration) {
    Slots s;
    IntHandle old = s.Add(10);
    s.Remove(old);
    IntHandle fresh = s.Add(20);       // the freed slot is recycled...
    CHECK_EQ(fresh.index, old.index);
    CHECK(fresh.generation != old.generation);   // ...with a new generation
    CHECK(s.Resolve(old) == nullptr);            // old handle never sees the new value
    CHECK(s.Resolve(fresh) && *s.Resolve(fresh) == 20);
    CHECK_EQ(s.SlotCount(), 1u);
}

TEST(SlotsReplaceKeepsHandleValid) {
    Slots s;
    IntHandle h = s.Add(1);
    int old = 0;
    CHECK(s.Replace(h, 2, &old));      // hot reload
    CHECK_EQ(old, 1);
    CHECK(s.Resolve(h) && *s.Resolve(h) == 2);
    s.Remove(h);
    CHECK(!s.Replace(h, 3));           // can't reload into a stale handle
}

TEST(SlotsResolveAfterClear) {
    Slots s;
    IntHandle a = s.Add(1), b = s.Add(2), c = s.Add(3);
    s.Remove(b);
    int sum = 0, calls = 0;
    s.Clear([&](int v) { sum += v; ++calls; });
    CHECK_EQ(calls, 2);                // only live values are released
    CHECK_EQ(sum, 4);
    CHECK(s.Resolve(a) == nullptr);
    CHECK(s.Resolve(b) == nullptr);
    CHECK(s.Resolve(c) == nullptr);
    CHECK_EQ(s.AliveCount(), 0u);
    IntHandle d = s.Add(4);            // store still usable, slots reused
    CHECK(d != a && d != b && d != c);
    CHECK(s.Resolve(d) && *s.Resolve(d) == 4);
    CHECK_EQ(s.SlotCount(), 3u);
}

TEST(SlotsLoadUnloadCyclesDontGrow) {
    Slots s;
    IntHandle keep = s.Add(-1);        // a long-lived resource alongside the churn
    IntHandle first = s.Add(0);
    s.Remove(first);
    for (int i = 1; i <= 10000; ++i) {
        IntHandle h = s.Add(i);
        if (s.Resolve(h) == nullptr || *s.Resolve(h) != i) { CHECK(false); break; }
        s.Remove(h);
    }
    CHECK_EQ(s.SlotCount(), 2u);
    CHECK_EQ(s.AliveCount(), 1u);
    CHECK(s.Resolve(first) == nullptr);
    CHECK(s.Resolve(keep) && *s.Resolve(keep) == -1);
}

TEST(SlotsForEachVisitsLiveOnly) {
    Slots s;
    IntHandle a = s.Add(1);
    s.Add(2);
    s.Remove(a);
    int n = 0;
    s.ForEach([&](IntHandle h, int v) { ++n; CHECK(s.Resolve(h) && *s.Resolve(h) == v); });
    CHECK_EQ(n, 1);
}

// ResourceManager's handle bookkeeping without a GPU: the fallback handle is permanent and alive;
// null and forged handles are not.
TEST(ResourceManagerFallbackHandle) {
    ResourceManager rm;
    TextureHandle fb = rm.FallbackTexture();
    CHECK(fb.IsValid());
    CHECK(rm.IsAlive(fb));
    CHECK(!rm.IsAlive(TextureHandle{}));
    CHECK(!rm.IsAlive(TextureHandle{ fb.index, fb.generation + 1 }));
    CHECK(!rm.IsAlive(TextureHandle{ fb.index + 1, 1 }));
    CHECK_EQ(rm.TextureSlotCount(), 1u);
}

// Draw order groups equal textures by handle slot (keeps raylib batching).
TEST(RenderQueueSortsByTextureSlot) {
    RenderQueue q;
    q.Begin();
    SpriteDraw d{};
    d.src = { 0.f, 0.f, 8.f, 8.f };
    d.scale = 1.f;
    d.texture = TextureHandle{ 5, 1 };
    q.SubmitSprite(d, 0, 0.f, 1);
    d.texture = TextureHandle{ 2, 1 };
    q.SubmitSprite(d, 0, 0.f, 2);
    q.Sort();
    CHECK_EQ(q.Order().size(), 2u);
    CHECK_EQ(q.Commands()[q.Order()[0].index].payload.sprite.texture.index, 2u);
}
