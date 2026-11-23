#pragma once

#include "gfx/World3D.h"
#include <cmath>

namespace w3d {
inline bool project(const View& v, double x, double y, double z, double& px, double& py) {
    const double ca = std::cos(v.yaw), sa = std::sin(v.yaw), cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    const double dx = x - v.ex, dy = y - v.ey, dz = z - v.ez;
    const double f = dx * ca * cp + dy * sa * cp + dz * sp;
    if (f <= 0) return false;
    const double r = -dx * sa + dy * ca, u = -dx * ca * sp - dy * sa * sp + dz * cp;
    const double c = std::cos(v.roll), s = std::sin(v.roll), scale = v.focal * v.rollZoom / f;
    px = v.cx + scale * (c * r + s * u);
    py = v.cy - scale * (c * u - s * r);
    return true;
}
}
