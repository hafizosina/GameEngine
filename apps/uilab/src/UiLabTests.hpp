#pragma once
#include "LabApp.hpp"
#include "LabTest.hpp"

namespace Zhenzhu {

// UI Lab: the touch / UI framework screens (engine/ui, engine/input pointers, engine/text). Never
// animation screens: those are the Anim Lab's (apps/animlab), so each framework is tested alone.
LabApp MakeUiLabApp();
std::vector<std::unique_ptr<LabTest>> MakeUiLabTests();
void BuildUiLabSelfTest(LabScript& L);

// One factory per test (tests/*.cpp).
std::unique_ptr<LabTest> MakeDeviceTest();
std::unique_ptr<LabTest> MakeButtonTest();
std::unique_ptr<LabTest> MakeMultiTouchTest();
std::unique_ptr<LabTest> MakeJoystickTest();
std::unique_ptr<LabTest> MakeRadialTest();
std::unique_ptr<LabTest> MakeScrollSliderTest();
std::unique_ptr<LabTest> MakeLayoutTest();
std::unique_ptr<LabTest> MakeTextTest();
std::unique_ptr<LabTest> MakeSliceTest();
std::unique_ptr<LabTest> MakeDragDropTest();
std::unique_ptr<LabTest> MakeScreensTest();
std::unique_ptr<LabTest> MakeTogglesBarsTest();
std::unique_ptr<LabTest> MakeTabsCarouselTest();
std::unique_ptr<LabTest> MakeBigListTest();
std::unique_ptr<LabTest> MakeHudTest();
std::unique_ptr<LabTest> MakeTranslationsTest();

} // namespace Zhenzhu
