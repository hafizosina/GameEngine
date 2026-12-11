// Zhenzhu UI Lab: a standalone app to test the engine UI / touch framework on a real device.
// Animation has its own app (apps/animlab); the shared lab harness is apps/labkit.
//   desktop:  ./build/UILab              (mouse)
//             ./build/UILab --selftest   (synthetic multi-touch, writes uilab-selftest.txt)
//   Android:  scons platform=android app=uilab && cd android && ./gradlew assembleUilabDebug
#include "LabScene.hpp"
#include "UiLabTests.hpp"
#include "core/Application.hpp"
#include "core/ServiceLocator.hpp"
#include "scene/SceneManager.hpp"
#include <cstring>

int main(int argc, char** argv) {
    bool selfTest = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--selftest") == 0) selfTest = true;

    Zhenzhu::Application app;
    app.Init("apps/uilab");
    Zhenzhu::ServiceLocator::Get<Zhenzhu::SceneManager>()
        ->Switch(std::make_unique<Zhenzhu::LabScene>(Zhenzhu::MakeUiLabApp(), selfTest));
    app.Run();
    app.Shutdown();
    return selfTest ? Zhenzhu::LabScene::SelfTestFailures() : 0;
}
