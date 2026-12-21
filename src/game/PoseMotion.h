#pragma once
#include "core/Config.h"
#include <algorithm>
#include <cmath>

namespace motion {
// Exact critical damping for a target held constant over the simulation step.
struct Spring {
    double x = 0, v = 0;
    void follow(double target, double omega, double dt) {
        const double d = x - target, j = v + omega * d, decay = std::exp(-omega * dt);
        x = target + (d + j * dt) * decay;
        v = (v - omega * j * dt) * decay;
    }
};
inline double ease(double t) { return t * t * (3 - 2 * t); }
inline double weight(double speed) { return std::clamp(speed / 82.0, 0.0, 1.0); }
inline double reach(double run) { return .155 + .09 * run; }

struct Step { double travel, lift; };
inline Step step(double phase, double weight, double run) {
    // Phase zero is mid-swing. During stance the foot cancels root travel
    // exactly. Hermite swing joins both contacts at the same velocity.
    const double t = std::remainder(phase, 2 * cfg::kPi) / cfg::kPi;
    const double r = reach(run) * weight;
    if (std::abs(t) >= .5) return {2 * r * (std::copysign(1., t) - t), 0};
    const double u = t + .5, arc = 4 * u * (1 - u);
    return {r * (4 * ease(u) - 2 * u - 1), weight * (.065 + .075 * run) * arc * arc};
}
}
