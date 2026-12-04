// build/EngineTests: headless engine tests. Never opens a window.
//   scons app=tests && ./build/EngineTests            run every test
//   ./build/EngineTests Scene                         only tests whose name contains "Scene"
// Exit code = number of failed CHECKs (0 = all passed).
#include "Test.hpp"
#include <cstring>

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;

    int totalFailures = 0, passed = 0, failed = 0;
    for (const auto& t : ZhenzhuTest::Registry()) {
        if (filter && !std::strstr(t.name, filter)) continue;
        ZhenzhuTest::CurrentFailures() = 0;
        t.fn();
        int f = ZhenzhuTest::CurrentFailures();
        totalFailures += f;
        if (f == 0) { ++passed; std::cout << "PASS " << t.name << "\n"; }
        else        { ++failed; std::cout << "FAIL " << t.name << "  (" << f << " check(s))\n"; }
    }

    std::cout << "\n" << passed << " passed, " << failed << " failed, "
              << totalFailures << " failure(s)\n";
    return totalFailures;
}
