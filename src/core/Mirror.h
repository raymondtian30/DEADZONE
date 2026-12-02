#pragma once

#include <cmath>

// Under-door mirror: crouched at a closed door, a mirror slid under it shows a cone of floor on the far side.
namespace mirror {

// Whether a point lies in the cone that opens from the door centre along (fx, fy) (a unit vector, away from the player).
// `cosHalf` is the cosine of the half angle; `range` is how far the cone reaches.
inline bool inCone(double doorX, double doorY, double fx, double fy, double px, double py, double range, double cosHalf) {
    const double dx = px - doorX, dy = py - doorY;
    const double d = std::hypot(dx, dy);
    if (d > range) {
        return false;
    }
    if (d < 1e-6) {
        return true;
    }
    return (dx * fx + dy * fy) / d >= cosHalf && dx * fx + dy * fy > 0;
}

}  // namespace mirror
