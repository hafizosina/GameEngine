#pragma once
#include "world/World.hpp"
#include "entities/EnemyEntity.hpp"
#include "resources/ResourceManager.hpp"
#include <cmath>
#include <numbers>
#include <random>

namespace Zhenzhu {

// Spawn waves: one enemy on a ring around the world centre every `interval` seconds of game time,
// while fewer than `maxEnemies` are alive. Runs in a fixed phase, so the rate doesn't depend on fps.
class EnemySpawnerSystem {
public:
    EnemySpawnerSystem(ResourceManager* rm, float interval, int maxEnemies, float ringRadius)
        : m_Rm(rm), m_Interval(interval), m_MaxEnemies(maxEnemies), m_RingRadius(ringRadius),
          m_Gen(std::random_device{}()) {}

    void Update(World& world, float step) {
        m_Timer += step;
        if (m_Timer > m_Interval && (int)world.registry.View<EnemyAI>().size() < m_MaxEnemies) {
            std::uniform_real_distribution<float> angleDist(0.f, 2.f * std::numbers::pi_v<float>);
            float angle = angleDist(m_Gen);
            CreateEnemy(world.registry, m_Rm,
                        {std::cos(angle) * m_RingRadius, std::sin(angle) * m_RingRadius});
            m_Timer = 0.f;
        }
    }

private:
    ResourceManager* m_Rm;
    float            m_Interval;
    int              m_MaxEnemies;
    float            m_RingRadius;
    float            m_Timer = 0.f;
    std::mt19937     m_Gen;
};

} // namespace Zhenzhu
