#pragma once

#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace test {

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

inline int g_failures = 0;
inline int g_checks = 0;

struct Register {
    Register(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

#define TEST(name)                                   \
    static void name();                              \
    static ::test::Register reg_##name(#name, name);         \
    static void name()

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ::test::g_checks++;                                                                 \
        if (!(cond)) {                                                              \
            ::test::g_failures++;                                                           \
            std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                           \
    } while (0)

#define CHECK_MSG(cond, ...)                                                        \
    do {                                                                            \
        ::test::g_checks++;                                                                 \
        if (!(cond)) {                                                              \
            ::test::g_failures++;                                                           \
            std::printf("    FAIL %s:%d: %s -- ", __FILE__, __LINE__, #cond);       \
            std::printf(__VA_ARGS__);                                               \
            std::printf("\n");                                                      \
        }                                                                           \
    } while (0)

inline int runTests(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const TestCase& tc : registry()) {
        if (filter && std::string(tc.name).find(filter) == std::string::npos) {
            continue;
        }
        int before = g_failures;
        std::printf("[ RUN  ] %s\n", tc.name);
        tc.fn();
        std::printf("[ %s ] %s\n", g_failures == before ? " OK " : "FAIL", tc.name);
        run++;
    }
    std::printf("\n%d tests, %d checks, %d failures\n", run, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

} // namespace test
