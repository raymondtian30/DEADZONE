#pragma once

#include <algorithm>
#include <cmath>

// The mouse wheel as presses (#114): a notched wheel sends whole steps, a trackpad or a smooth-scrolling mouse small
// fractions over many frames (and keeps going with inertia). This turns either into at most one step per notch's
// worth of movement, and no more than one every kCooldown seconds, so one swipe does not cycle through every weapon.
struct WheelSteps {
    static constexpr double kCooldown = 0.12;
    double acc = 0;
    double cooldown = 0;

    // +1 up, -1 down, 0 none, for this frame's wheel movement.
    int step(double wheel, double dt) {
        cooldown = std::max(0.0, cooldown - dt);
        if (wheel == 0.0) {
            acc = 0;   // a pause ends the gesture: leftovers do not add up across separate flicks
            return 0;
        }
        if ((acc > 0) != (wheel > 0)) {
            acc = 0;   // turned the other way
        }
        acc += wheel;
        if (cooldown > 0 || std::fabs(acc) < 1.0) {
            return 0;
        }
        const int s = acc > 0 ? 1 : -1;
        acc = 0;
        cooldown = kCooldown;
        return s;
    }
};
