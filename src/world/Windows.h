#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Windows on exterior walls (WallMat bricks / concrete tagged kTintWindows).
// They are not separate objects: whole windows two panes wide, 260 units
// apart and centred on each wall, at a fixed height band. The renderer and the
// bullet code both derive them from the same numbers, so what you see is
// what you can shoot.
namespace windows {

inline constexpr double kPitch = 260;    // distance between window centres
inline constexpr double kWidth = 120;    // frame to frame
inline constexpr double kFrame = 7;      // frame thickness each side
inline constexpr double kTop = 0.24;     // glass top, as a fraction of wall height measured from the top
inline constexpr double kBottom = 0.62;  // glass bottom (the sill starts here)
inline constexpr double kSill = 0.66;
// Heights above the floor as a fraction of wall height (what Bullet::height01 uses).
inline constexpr double kLow = 1.0 - kBottom;
inline constexpr double kHigh = 1.0 - kTop;

// Windows are laid out per wall: as many whole windows as fit between the
// wall's ends (with a margin, so a corner never cuts one), at kPitch, centred
// on the wall. `blocked` has bit k set for a window that a partition meets
// from inside (it is left out). Index k counts from the start of the row.
inline constexpr double kMargin = 36;    // bare wall kept at each end (more than an outer wall's thickness)
inline constexpr int kMaxPerWall = 31;   // pane keys are wall * 64 + k * 2 + pane

struct Row {
    double start = 0;      // along-wall position of window 0's left frame edge
    int count = 0;
    uint32_t blocked = 0;
    bool has(int k) const { return k >= 0 && k < count && !(blocked >> k & 1u); }
    double windowStart(int k) const { return start + k * kPitch; }
};

// The windows of a wall running from a0 to a1 along its long axis.
inline Row rowFor(double a0, double a1) {
    Row r;
    const double room = (a1 - a0) - 2 * kMargin;
    if (room < kWidth) {
        return r;
    }
    r.count = std::min(kMaxPerWall, static_cast<int>((room + (kPitch - kWidth)) / kPitch));
    const double span = r.count * kPitch - (kPitch - kWidth);
    r.start = a0 + ((a1 - a0) - span) / 2;
    return r;
}

// Window index and position inside it (0..kWidth) at `along`, or false on bare wall.
inline bool windowAt(const Row& row, double along, int& k, double& u) {
    const double a = along - row.start;
    if (a < 0) {
        return false;
    }
    k = static_cast<int>(a / kPitch);
    u = a - k * kPitch;
    return u < kWidth && row.has(k);
}

// Which pane of which window a point `along` the wall falls in, or -1 for the
// frame, the bar between the panes, or bare wall. The result is k * 2 + pane.
inline int paneAt(const Row& row, double along) {
    int k;
    double u;
    if (!windowAt(row, along, k, u) || u < kFrame || u > kWidth - kFrame || std::fabs(u - kWidth / 2) < 3) {
        return -1;
    }
    return k * 2 + (u < kWidth / 2 ? 0 : 1);
}

// Centre of a pane as a distance along the wall (inverse of paneAt).
inline double paneCentre(const Row& row, int pane) {
    return row.windowStart(pane / 2) + (pane % 2 == 0 ? kWidth * 0.25 : kWidth * 0.75);
}

} // namespace windows
