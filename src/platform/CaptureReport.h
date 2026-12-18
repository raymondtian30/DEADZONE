#pragma once

#include "core/PerfStats.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace platform {
inline void reportCapture(bool ok, const char* path, int frame, double cpuMs, int warmup,
                          const std::vector<double>& wallSamples, const std::vector<int>& scaleSamples,
                          const std::string& error = {}) {
    if (!ok && !error.empty()) std::fprintf(stderr, "Screenshot '%s' failed: %s\n", path, error.c_str());
    std::printf("%s %s | %d frames | avg CPU update+render %.2f ms\n",
                ok ? "saved" : "FAILED to save", path, frame, cpuMs / frame);
    if (perf::enabled()) {
        perf::report(static_cast<int>(wallSamples.size()));
        for (size_t i = 0; i < wallSamples.size(); ++i) {
            std::printf("wall_sample %zu %.6f ms\n", i + warmup + 1, wallSamples[i]);
        }
        const auto at2 = std::count(scaleSamples.begin(), scaleSamples.end(), 2);
        std::printf("world_scale frames_at_2 %td frames_at_1 %td\n", at2,
                    static_cast<std::ptrdiff_t>(scaleSamples.size()) - at2);
        for (size_t i = 0; i < scaleSamples.size(); ++i) {
            std::printf("scale_sample %zu %d\n", i + warmup + 1, scaleSamples[i]);
        }
    }
}
} // namespace platform
