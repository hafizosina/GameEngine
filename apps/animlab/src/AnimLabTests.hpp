#pragma once
#include "LabApp.hpp"
#include "LabTest.hpp"

namespace Zhenzhu {

// Anim Lab: the animation framework screens (engine/anim skeletons, IK, procedural layer;
// engine/tween + effect components). Never UI-framework screens: those are the UI Lab's
// (apps/uilab), so each framework is tested alone. The lab frame itself (card, verdicts, report)
// is the shared harness in apps/labkit.
LabApp MakeAnimLabApp();
std::vector<std::unique_ptr<LabTest>> MakeAnimLabTests();
void BuildAnimLabSelfTest(LabScript& L);

// One factory per test (tests/*.cpp).
std::unique_ptr<LabTest> MakeRigLabTest();
std::unique_ptr<LabTest> MakeEffectsLabTest();
std::unique_ptr<LabTest> MakeControllerLabTest();
std::unique_ptr<LabTest> MakeHorseLabTest();
std::unique_ptr<LabTest> MakeMixingLabTest();
std::unique_ptr<LabTest> MakeMeshLabTest();

} // namespace Zhenzhu
