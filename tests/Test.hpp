#pragma once
// Minimal self-contained test harness for build/EngineTests (no external framework).
//
//   TEST(SceneSwitchFromUpdate) {
//       CHECK(sm.Size() == 1);
//       CHECK_EQ(sm.Size(), 1u);
//   }
//
// Every TEST registers itself at static-init time; TestMain.cpp runs them all, prints one
// PASS/FAIL line per test (plus the failing CHECKs), and exits with the number of failed checks.
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace ZhenzhuTest {

using TestFn = void (*)();

struct TestCase {
    const char* name;
    TestFn      fn;
};

inline std::vector<TestCase>& Registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& CurrentFailures() {   // failed CHECKs in the running test
    static int failures = 0;
    return failures;
}

struct Registrar {
    Registrar(const char* name, TestFn fn) { Registry().push_back({ name, fn }); }
};

inline void ReportFailure(const char* file, int line, const std::string& what) {
    ++CurrentFailures();
    std::cout << "    " << file << ":" << line << ": CHECK failed: " << what << "\n";
}

template<typename T>
std::string Show(const T& v) {
    std::ostringstream os;
    if constexpr (requires { os << v; }) os << v;
    else                                 os << "<value>";
    return os.str();
}

} // namespace ZhenzhuTest

#define ZZ_TEST_CONCAT2(a, b) a##b
#define ZZ_TEST_CONCAT(a, b)  ZZ_TEST_CONCAT2(a, b)

#define TEST(name)                                                                        \
    static void ZZ_TEST_CONCAT(TestFn_, name)();                                          \
    static const ZhenzhuTest::Registrar ZZ_TEST_CONCAT(TestReg_, name){                   \
        #name, &ZZ_TEST_CONCAT(TestFn_, name) };                                          \
    static void ZZ_TEST_CONCAT(TestFn_, name)()

#define CHECK(expr)                                                                       \
    do {                                                                                  \
        if (!(expr)) ZhenzhuTest::ReportFailure(__FILE__, __LINE__, #expr);               \
    } while (0)

#define CHECK_EQ(a, b)                                                                    \
    do {                                                                                  \
        const auto& zzA = (a);                                                            \
        const auto& zzB = (b);                                                            \
        if (!(zzA == zzB))                                                                \
            ZhenzhuTest::ReportFailure(__FILE__, __LINE__,                                \
                std::string(#a " == " #b "  (") + ZhenzhuTest::Show(zzA) + " vs "         \
                + ZhenzhuTest::Show(zzB) + ")");                                          \
    } while (0)
