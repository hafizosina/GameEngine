#pragma once
// Headless copy of GameplayScene's simulation for tests: the real game_config.json, the Box2D world
// with its layers, AddGameplaySystems, the bullet pool. No window, no textures, no input.
#include "world/World.hpp"
#include "physics/Physics.hpp"
#include "data/GameConfigDB.hpp"
#include "physics/PhysicsConfig.hpp"
#include "systems/GameplaySystems.hpp"
#include "entities/PlayerEntity.hpp"
#include "entities/EnemyEntity.hpp"
#include "entities/BulletEntity.hpp"
#include "entities/WallEntity.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <sstream>
#include <vector>

namespace DemoTest {

using namespace Zhenzhu;

constexpr float kStep = 1.f / 60.f;

inline const GameConfigDB& GameConfig() {
    static GameConfigDB cfg = [] {
        std::ifstream in("game/config/game_config.json");   // tests run from the repo root
        std::stringstream ss;
        ss << in.rdbuf();
        GameConfigDB c;
        c.Init(Json::parse(ss.str()));
        return c;
    }();
    return cfg;
}

struct Demo {
    World               w;
    const GameConfigDB& cfg = GameConfig();
    ObjectPool<Bullet>* pool = nullptr;

    Demo() {
        w.physics.Init(LoadPhysicsSettings(cfg));
        w.pools.Register<Bullet>("bullets", 8);
        pool = w.pools.Get<Bullet>("bullets");
        AddGameplaySystems(w, LoadCombatFeedback(cfg));
    }
    ~Demo() { w.Clear(); }

    Vec2 Pos(Entity e) { return w.registry.Get<Transform2D>(e).position; }
    void Steps(int n) { for (int i = 0; i < n; ++i) w.FixedUpdate(kStep); }

    // Like Application::Run: dt clamped to 0.1 s, at most 5 fixed steps per frame. `after` runs
    // after every fixed step.
    void RunFrames(const std::vector<float>& frames, const std::function<void()>& after) {
        float acc = 0.f;
        for (float dt : frames) {
            acc += std::min(dt, 0.1f);
            int n = 0;
            while (acc >= kStep && n < 5) { w.FixedUpdate(kStep); acc -= kStep; ++n; after(); }
            if (n == 5) acc = 0.f;
        }
    }
};

} // namespace DemoTest
