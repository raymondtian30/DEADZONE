#pragma once

// The melee weapon in hand through a swing (progress t 0..1): ready, windup, the cut across and down, back to ready.
// Plain C++ so Game::drawMelee, the OGRE fixture (C08b) and the headless suite share one pose.

#include "gfx/Model3D.h"

#include <algorithm>

namespace gunmodel {

inline m3::Xform meleePose(double t) {
    using namespace m3;
    struct Key {
        double t;
        V3 pos;
        double pitch, yaw, roll;
    };
    static const Key keys[] = {
        {0.00, {0.10, -0.12, 0.36}, 0.30, -0.10, 0.20},    // ready, blade up and forward
        {0.32, {0.20, -0.02, 0.32}, 0.85, 0.00, 0.50},     // windup: back and high
        {0.60, {-0.05, -0.11, 0.46}, -0.30, 0.35, -0.40},  // the cut: across and down
        {1.00, {0.10, -0.12, 0.36}, 0.30, -0.10, 0.20},
    };
    int k = 0;
    while (k < 2 && t > keys[k + 1].t) {
        k++;
    }
    double f = (t - keys[k].t) / (keys[k + 1].t - keys[k].t);
    f = std::max(0.0, std::min(1.0, f));
    f = f * f * (3 - 2 * f);
    auto mix = [&](double a, double b) { return a + (b - a) * f; };
    Xform xf;
    xf.r = Mat3::rotZ(mix(keys[k].roll, keys[k + 1].roll)) * Mat3::rotY(mix(keys[k].yaw, keys[k + 1].yaw))
            * Mat3::rotX(mix(keys[k].pitch, keys[k + 1].pitch));
    xf.t = {mix(keys[k].pos.x, keys[k + 1].pos.x), mix(keys[k].pos.y, keys[k + 1].pos.y),
            mix(keys[k].pos.z, keys[k + 1].pos.z)};
    return xf;
}

} // namespace gunmodel
