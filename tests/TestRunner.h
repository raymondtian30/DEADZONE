#pragma once

#include <cstdio>
#include <cstdlib>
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

// TEST_SHARD=i/N in the environment runs only every N-th test, starting at the i-th (0-based), so CI can split the
// suite over N parallel jobs; together the N shards run every test exactly once. A name filter (argv[1]) still applies.
inline bool parseShard(const char* spec, int& index, int& count) {
    index = 0;
    count = 1;
    if (!spec || !*spec) {
        return true;
    }
    int i = -1, n = -1;
    if (std::sscanf(spec, "%d/%d", &i, &n) != 2 || n < 1 || i < 0 || i >= n) {
        return false;
    }
    index = i;
    count = n;
    return true;
}

inline int runTests(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int shard = 0, shards = 1;
    if (!parseShard(std::getenv("TEST_SHARD"), shard, shards)) {
        std::printf("TEST_SHARD must be i/N with 0 <= i < N (got \"%s\")\n", std::getenv("TEST_SHARD"));
        return 2;
    }
    int run = 0;
    int k = -1;
    for (const TestCase& tc : registry()) {
        if (filter && std::string(tc.name).find(filter) == std::string::npos) {
            continue;
        }
        if (++k % shards != shard) {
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
