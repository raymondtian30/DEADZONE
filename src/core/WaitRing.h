#pragma once

#include <cstddef>

// Cars giving way at crossings can wait on each other in a ring: A for B, B for C, C for A (#32: three cars round two
// crossings). Each would wait for ever. The way out: the car with the lowest index in the ring goes first (for two cars
// that is the old rule, "the one listed first goes"). Pure and platform independent; tested.
namespace waitring {

// waitFor(k): the car car k gave way to last frame, or -1. True when car i is in a ring of waiting cars and has the
// lowest index in it. n bounds the walk (a chain that does not come back to i is not a ring through i).
template <class WaitFor>
bool firstInRing(size_t i, size_t n, WaitFor waitFor) {
    int k = waitFor(i);
    size_t lowest = i;
    for (size_t steps = 0; steps < n; steps++) {
        if (k < 0) {
            return false;
        }
        const size_t u = static_cast<size_t>(k);
        if (u == i) {
            return lowest == i;
        }
        if (u < lowest) {
            lowest = u;
        }
        k = waitFor(u);
    }
    return false;
}

} // namespace waitring
