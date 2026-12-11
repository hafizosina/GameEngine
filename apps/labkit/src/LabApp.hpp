#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Zhenzhu {

class LabTest;
class LabScript;

// What makes one lab app (UI Lab, Anim Lab) different from another. The harness (LabScene: card,
// verdicts, report, summary screen, self-test runner) is shared; each app brings its screens and
// its self-test script. The labs never include each other: apps/labkit is the only shared code.
struct LabApp {
    std::string title;       // "Zhenzhu UI Lab": report heading, window log, share subject
    std::string slug;        // "uilab": <slug>-selftest.txt, zhenzhu-<slug>-<time>.md
    std::string logcatTag;   // "ZhenzhuUILab": adb logcat -s <tag>
    std::string envPrefix;   // "UILAB": <prefix>_SCREEN=n jumps to screen n, <prefix>_SHOTS=1 saves shots

    // The app's screens in order. The harness appends the summary screen.
    std::function<std::vector<std::unique_ptr<LabTest>>()> makeTests;
    // Queues the --selftest steps (see LabScript). The harness adds the start-up wait and the
    // final step that writes the result file and quits.
    std::function<void(LabScript&)> selfTest;
};

} // namespace Zhenzhu
