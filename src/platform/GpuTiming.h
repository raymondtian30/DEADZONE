#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

// #1149: a capture's GPU samples, told apart by the frame that submitted them.
namespace gputiming {
struct Sample {
    std::size_t frame;   // submission number, from 0
    double ms;           // the command buffer's span (GPUEndTime - GPUStartTime)
};
struct Report {
    std::size_t warmup = 0, missing = 0;   // missing: ordinary frames with no completion record
    std::vector<double> ordinary;          // sorted
    double exported = -1;                  // the screenshot frame (-1: no record)
};

// Frames 0..warmup-1 warm up, the last of `frames` is the screenshot export, the rest are ordinary.
inline Report classify(const std::vector<Sample>& samples, std::size_t warmup, std::size_t frames) {
    Report r;
    for (const Sample& s : samples) {
        if (s.frame + 1 == frames) r.exported = s.ms;
        else if (s.frame < warmup) ++r.warmup;
        else if (s.frame < frames) r.ordinary.push_back(s.ms);
    }
    std::sort(r.ordinary.begin(), r.ordinary.end());
    const std::size_t expected = frames > warmup + 1 ? frames - warmup - 1 : 0;
    r.missing = expected - std::min(expected, r.ordinary.size());
    return r;
}
} // namespace gputiming
