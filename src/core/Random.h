#pragma once

#include <cstdint>
#include <random>

// java.util.Random-shaped wrapper around a 64-bit Mersenne Twister.
class Rng {
public:
    Rng() : engine_(std::random_device{}()) {}
    explicit Rng(uint64_t seed) : engine_(seed) {}

    void seed(uint64_t s) { engine_.seed(s); }

    // Uniform in [0, 1).
    double nextDouble() {
        return std::uniform_real_distribution<double>(0.0, 1.0)(engine_);
    }

    // Uniform in [0, bound). bound must be > 0.
    int nextInt(int bound) {
        return std::uniform_int_distribution<int>(0, bound - 1)(engine_);
    }

    bool nextBoolean() { return (engine_() & 1u) != 0; }

private:
    std::mt19937_64 engine_;
};
