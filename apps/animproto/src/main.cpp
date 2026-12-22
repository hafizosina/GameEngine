// Zhenzhu Anim Proto: a small playable test case for engine/anim (crossfades, an upper-body attack
// layer, an additive flinch, animation events that open a hit window, a crowd to measure). Engine
// only: nothing here comes from game/.
//   desktop:  ./build/AnimProto              (WASD, J attack, H hit me, K fall; or the mouse)
//             ./build/AnimProto --selftest
//   Android:  ./scripts/build-android.sh release animproto
#include "ProtoScene.hpp"
#include "core/Application.hpp"
#include "core/ServiceLocator.hpp"
#include "scene/SceneManager.hpp"
#include <cstring>
#include <memory>

int main(int argc, char** argv) {
    bool selfTest = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--selftest") == 0) selfTest = true;

    Zhenzhu::Application app;
    app.Init("apps/animproto");
    Zhenzhu::ServiceLocator::Get<Zhenzhu::SceneManager>()->Switch(std::make_unique<Zhenzhu::ProtoScene>(selfTest));
    app.Run();
    app.Shutdown();
    return selfTest ? Zhenzhu::ProtoScene::SelfTestFailures() : 0;
}
