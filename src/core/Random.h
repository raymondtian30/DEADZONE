#pragma once

#include <cstdint>
#include <random>

// java.util.Random-shaped wrapper around a 64-bit Mersenne Twister.
class Rng {
public:
    Rng() : engine_(std::random_device{}()) {}
    explicit Rng(uint64_t seed) : engine_(seed) {}

    void seed(uint64_t s) { engine_.seed(s); }

    // The engine (mt19937_64) is fully specified by the standard, but the std:: distributions are not: libc++ (macOS)
    // and libstdc++ (Linux) turn the same stream into different numbers, so a seed built a different map on each
    // (#412). These two reproduce libc++'s results exactly (checked draw for draw against it over 5 million
    // draws, bounds 1..2^31 and the edge cases), so the maps seen on macOS are unchanged and Linux now matches.

    // Uniform in [0, 1): one draw scaled by 2^64 (libc++ generate_canonical<double, 53> on a 64-bit engine).
    double nextDouble() {
        return static_cast<double>(engine_()) / 18446744073709551616.0;
    }

    // Uniform in [0, bound). bound must be > 0. libc++'s uniform_int_distribution: the low w bits of each draw (w
    // just enough to hold bound - 1), redrawn until below bound; a bound of 1 draws nothing.
    int nextInt(int bound) {
        const uint32_t range = static_cast<uint32_t>(bound);
        if (range == 0) {
            return static_cast<int>(static_cast<uint32_t>(engine_()));   // (libc++ on an empty range: all 32 bits)
        }
        if (range == 1) {
            return 0;
        }
        int w = 32 - countLeadingZeros(range) - 1;
        if ((range & (0xFFFFFFFFu >> (32 - w))) != 0) {
            ++w;
        }
        const uint32_t mask = w >= 32 ? 0xFFFFFFFFu : (0xFFFFFFFFu >> (32 - w));
        uint32_t u;
        do {
            u = static_cast<uint32_t>(engine_()) & mask;
        } while (u >= range);
        return static_cast<int>(u);
    }

    bool nextBoolean() { return (engine_() & 1u) != 0; }

private:
    static int countLeadingZeros(uint32_t v) {   // v > 0
        int n = 0;
        while ((v & 0x80000000u) == 0) {
            v <<= 1;
            ++n;
        }
        return n;
    }
    std::mt19937_64 engine_;
};
