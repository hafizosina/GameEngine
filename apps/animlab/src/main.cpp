// Zhenzhu Anim Lab: a standalone app to test the engine's animation framework (skeletons, IK,
// procedural layer, tweens, effects) on a real device. The UI / touch framework has its own app
// (apps/uilab); the shared lab harness is apps/labkit.
//   desktop:  ./build/AnimLab              (mouse)
//             ./build/AnimLab --selftest   (synthetic touches, writes animlab-selftest.txt)
//   Android:  scons platform=android app=animlab && cd android && ./gradlew assembleAnimlabDebug
#include "AnimLabTests.hpp"
#include "LabScene.hpp"
#include "core/Application.hpp"
#include "core/ServiceLocator.hpp"
#include "scene/SceneManager.hpp"
#include <cstring>

int main(int argc, char** argv) {
    bool selfTest = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--selftest") == 0) selfTest = true;

    Zhenzhu::Application app;
    app.Init("apps/animlab");
    Zhenzhu::ServiceLocator::Get<Zhenzhu::SceneManager>()
        ->Switch(std::make_unique<Zhenzhu::LabScene>(Zhenzhu::MakeAnimLabApp(), selfTest));
    app.Run();
    app.Shutdown();
    return selfTest ? Zhenzhu::LabScene::SelfTestFailures() : 0;
}
