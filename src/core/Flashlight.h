#pragma once

#include <algorithm>
#include <cmath>

namespace flashlight {
inline const double edge = std::cos(0.5), core = std::cos(0.16);
inline constexpr double reach = 1200, exponent = 1.5, intensity = 1.5;

inline double cone(double cosine) {
    const double t = std::clamp((cosine - edge) / (core - edge), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

inline double fall(double distance) {
    return distance >= reach ? 0 : std::pow(1 - distance / reach, exponent);
}

// Incident light, before material shading. The world shader takes these same parameters.
inline double beam(double cosine, double distance) {
    return cosine <= edge ? 0 : intensity * cone(cosine) * fall(distance);
}
} // namespace flashlight
