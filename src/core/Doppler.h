#pragma once

#include <algorithm>
#include <cmath>

// Doppler shift for a moving sound source heard from a listener (a car passing by, GameTraffic.cpp): the pitch heard
// is the emitted pitch times c / (c - v_radial), where v_radial is the source's speed toward the listener. Higher as
// it comes near, lower as it recedes. World units are 43 to the metre and sound travels at 343 m/s. Platform
// independent; tested.
namespace doppler {

inline constexpr double kSpeedOfSound = 343.0 * 43.0;   // units per second
inline constexpr double kMinFactor = 0.8;
inline constexpr double kMaxFactor = 1.25;

// Pitch factor for a source at (sx, sy) moving at (vx, vy) units/s, heard at (lx, ly). 1 when the source is still,
// moves across the line of hearing, or sits on the listener.
inline double factor(double sx, double sy, double vx, double vy, double lx, double ly) {
    const double dx = lx - sx, dy = ly - sy;
    const double dist = std::hypot(dx, dy);
    if (dist < 1e-6) {
        return 1.0;
    }
    const double vRadial = (vx * dx + vy * dy) / dist;   // toward the listener
    if (vRadial >= kSpeedOfSound) {
        return kMaxFactor;
    }
    return std::clamp(kSpeedOfSound / (kSpeedOfSound - vRadial), kMinFactor, kMaxFactor);
}

} // namespace doppler
