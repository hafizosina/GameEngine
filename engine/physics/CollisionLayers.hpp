#pragma once
#include "ecs/Entity.hpp"
#include "utils/Logger.hpp"
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace Zhenzhu {

// Filter for physics queries. `category` is what the query "is" (shapes whose collidesWith
// excludes it are skipped), `mask` is what it accepts. Defaults: everything.
struct CollisionFilter {
    uint32_t category       = 0xFFFFFFFFu;
    uint32_t mask           = 0xFFFFFFFFu;
    bool     includeSensors = true;           // false: ray / overlap ignore sensor shapes
    Entity   ignore         = NullEntity;     // skip this entity (e.g. the caster itself)
};

// Collision layer names → category bits, built once from game data (game_config.json "physics":
// "layers" and "collides"), so the engine never hard-codes teams. Up to 32 layers; the first one
// gets bit 0 (= Collider2D's default layer, so make it the world / static layer).
//
// Rules: a pair of shapes collides only if EACH accepts the other's layer
// ((a.layer & b.collidesWith) && (b.layer & a.collidesWith)), Box2D's rule. A layer with no
// "collides" entry accepts every layer; the other side can still refuse it.
//
// Resolve names once at spawn (Bit / Mask / Apply), never per frame: lookups are a linear scan.
class CollisionLayers {
public:
    static constexpr int      kMax = 32;
    static constexpr uint32_t kAll = 0xFFFFFFFFu;

    // Adds a layer (or returns the existing one's index). -1 when all 32 are taken.
    int Add(std::string_view name) {
        if (int i = Index(name); i >= 0) return i;
        if ((int)m_Names.size() >= kMax) {
            LOG_WARN("CollisionLayers: more than 32 layers, ignoring '" + std::string(name) + "'");
            return -1;
        }
        m_Names.emplace_back(name);
        m_Masks.push_back(kAll);
        return (int)m_Names.size() - 1;
    }

    // `name` accepts exactly these layers (unknown names are warned about and skipped).
    template<typename Names>
    void SetCollides(std::string_view name, const Names& others) {
        int i = Index(name);
        if (i < 0) { Warn(name); return; }
        uint32_t mask = 0;
        for (const auto& o : others) mask |= Bit(o);
        m_Masks[i] = mask;
    }
    void SetCollides(std::string_view name, std::initializer_list<std::string_view> others) {
        SetCollides<std::initializer_list<std::string_view>>(name, others);
    }

    int Index(std::string_view name) const {
        for (std::size_t i = 0; i < m_Names.size(); ++i)
            if (m_Names[i] == name) return (int)i;
        return -1;
    }
    // Category bit of a layer; 0 (collides with nothing) + a warning if unknown.
    uint32_t Bit(std::string_view name) const {
        int i = Index(name);
        if (i < 0) { Warn(name); return 0; }
        return 1u << i;
    }
    // Layers `name` collides with; kAll if it has no "collides" entry, 0 if unknown.
    uint32_t Mask(std::string_view name) const {
        int i = Index(name);
        if (i < 0) { Warn(name); return 0; }
        return m_Masks[i];
    }
    // Query filter that behaves like a shape on layer `name`.
    CollisionFilter Filter(std::string_view name) const {
        CollisionFilter f;
        f.category = Bit(name);
        f.mask     = Mask(name);
        return f;
    }
    // Query filter that accepts only these layers (and is accepted by everything).
    CollisionFilter Only(std::initializer_list<std::string_view> names) const {
        CollisionFilter f;
        f.mask = 0;
        for (auto n : names) f.mask |= Bit(n);
        return f;
    }
    // Sets collider.layer / collidesWith from a layer name.
    template<typename C>
    void Apply(C& collider, std::string_view name) const {
        collider.layer        = Bit(name);
        collider.collidesWith = Mask(name);
    }

    int                Count() const          { return (int)m_Names.size(); }
    const std::string& Name(int index) const  { return m_Names[index]; }
    void               Clear()                { m_Names.clear(); m_Masks.clear(); }

private:
    static void Warn(std::string_view name) {
        LOG_WARN("CollisionLayers: unknown layer '" + std::string(name) + "'");
    }

    std::vector<std::string> m_Names;
    std::vector<uint32_t>    m_Masks;
};

} // namespace Zhenzhu
