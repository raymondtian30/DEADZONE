#pragma once

#include <algorithm>
#include <cmath>

// Landing dip: the eye drops when a jump or a fall ends, scaled by the speed of the impact, and eases back up. A
// critically damped spring, exact for any dt (frame-rate independent). Platform independent and tested.
namespace landdip {

struct Dip {
    double d = 0;   // how far the eye is down right now, in wall heights (0 = standing normally)
    double v = 0;   // its speed (positive = still sinking)

    // Size of the dip (wall heights) for a landing at `impact` (wall heights per second).
    static double depth(double impact, double perSpeed, double cap) {
        return std::min(cap, std::max(0.0, impact) * perSpeed);
    }

    // The feet hit at `amount` deep: the eye drops at once; a harder landing never makes it shallower.
    void kick(double amount) {
        d = std::max(d, amount);
        v = 0;
    }

    void step(double dt, double rate) {
        if (dt <= 0 || (d == 0 && v == 0)) {
            return;
        }
        const double e = std::exp(-rate * dt);
        const double b = v + rate * d;
        d = (d + b * dt) * e;
        v = (v - rate * b * dt) * e;
        if (std::fabs(d) < 1e-4 && std::fabs(v) < 1e-3) {
            d = v = 0;
        }
    }

    bool active() const { return d != 0 || v != 0; }
};

} // namespace landdip
