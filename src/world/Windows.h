#pragma once

#include <cmath>

// Windows on exterior walls (WallMat bricks / concrete tagged kTintWindows).
// They are not separate objects: every 260 units along such a wall there is
// a window two panes wide, at a fixed height band. The renderer and the
// bullet code both derive them from the same numbers, so what you see is
// what you can shoot.
namespace windows {

inline constexpr double kPitch = 260;    // distance between window centres
inline constexpr double kWidth = 120;    // frame to frame
inline constexpr double kOffset = 60;    // window starts this far into each pitch (matches the texture)
inline constexpr double kFrame = 7;      // frame thickness each side
inline constexpr double kTop = 0.24;     // glass top, as a fraction of wall height measured from the top
inline constexpr double kBottom = 0.62;  // glass bottom (the sill starts here)
inline constexpr double kSill = 0.66;
// Heights above the floor as a fraction of wall height (what Bullet::height01 uses).
inline constexpr double kLow = 1.0 - kBottom;
inline constexpr double kHigh = 1.0 - kTop;

// Which pane of which window a point `along` the wall falls in, or -1 for the
// frame, the bar between the panes, or bare wall. The result is k * 2 + pane.
inline int paneAt(double along) {
    const double a = std::fabs(along) + kOffset;
    const double u = std::fmod(a, kPitch);
    if (u >= kWidth || u < kFrame || u > kWidth - kFrame || std::fabs(u - kWidth / 2) < 3) {
        return -1;
    }
    const int k = static_cast<int>(a / kPitch);
    return k * 2 + (u < kWidth / 2 ? 0 : 1);
}

// Centre of a pane as a distance along the wall (inverse of paneAt).
inline double paneCentre(int pane) {
    const int k = pane / 2;
    return k * kPitch - kOffset + (pane % 2 == 0 ? kWidth * 0.25 : kWidth * 0.75);
}

} // namespace windows
