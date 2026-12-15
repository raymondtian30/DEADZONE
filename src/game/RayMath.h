#pragma once

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <limits>

#include "core/Config.h"
#include "world/Geometry.h"

// Ray and segment tests against axis-aligned boxes, and the wall-grid walk, shared by the world queries
// (GameWorld.cpp), the cross-floor lines (GameFloors.cpp) and the glass checks (GameView.cpp, GameActorRender.cpp).
namespace raymath {

// A cell of a row-major grid gridW wide, computed in size_t so a very large grid cannot overflow int (#523).
inline size_t gridIndex(int cx, int cy, int gridW) {
    return static_cast<size_t>(cy) * static_cast<size_t>(gridW) + static_cast<size_t>(cx);
}

// Narrows [tmin, tmax] along the ray from (x, y) in direction (ca, sa) to the part inside the half-open box r (the
// slab test). False when the ray runs parallel to a side and outside it.
inline bool clipToBox(double x, double y, double ca, double sa, const IRect& r, double& tmin, double& tmax) {
    if (std::fabs(ca) < 1e-12) {
        if (x < r.x || x >= r.x + r.width) {
            return false;
        }
    } else {
        double t1 = (r.x - x) / ca;
        double t2 = (r.x + r.width - x) / ca;
        tmin = std::max(tmin, std::min(t1, t2));
        tmax = std::min(tmax, std::max(t1, t2));
    }
    if (std::fabs(sa) < 1e-12) {
        if (y < r.y || y >= r.y + r.height) {
            return false;
        }
    } else {
        double t1 = (r.y - y) / sa;
        double t2 = (r.y + r.height - y) / sa;
        tmin = std::max(tmin, std::min(t1, t2));
        tmax = std::min(tmax, std::max(t1, t2));
    }
    return true;
}

// Entry distance of a ray into a half-open box, or -1 when it misses.
// The Java ray marcher took its first sample at d = 4, so nothing closer
// than that counts as a hit.
inline double rayBoxEntry(double x, double y, double ca, double sa, const IRect& r) {
    const double inf = std::numeric_limits<double>::infinity();
    double tmin = -inf;
    double tmax = inf;
    if (!clipToBox(x, y, ca, sa, r, tmin, tmax)) {
        return -1;
    }
    double t = std::max(tmin, 4.0);
    return t <= tmax ? t : -1;
}

// Exit distance of a ray from a box (call only after a hit).
inline double rayBoxExit(double x, double y, double ca, double sa, const IRect& r) {
    const double inf = std::numeric_limits<double>::infinity();
    double tmax = inf;
    if (std::fabs(ca) >= 1e-12) {
        tmax = std::min(tmax, std::max((r.x - x) / ca, (r.x + r.width - x) / ca));
    }
    if (std::fabs(sa) >= 1e-12) {
        tmax = std::min(tmax, std::max((r.y - y) / sa, (r.y + r.height - y) / sa));
    }
    return tmax;
}

// Does the segment [0, len] along (ca, sa) from (x, y) pass through r?
inline bool segmentHitsBox(double x, double y, double ca, double sa, double len, const IRect& r) {
    double tmin = 0;
    double tmax = len;
    if (!clipToBox(x, y, ca, sa, r, tmin, tmax)) {
        return false;
    }
    return tmin < tmax;
}

// Visits the wall-grid cells a ray crosses, in order, as (cell, tEnter,
// tExit) until visit returns true or maxT is reached (Amanatides-Woo DDA).
template <class Visit>
void traverseGrid(double x, double y, double ca, double sa, double maxT, int gridW, int gridH, Visit&& visit) {
    const double cell = cfg::GRID_CELL;
    int cx = std::max(0, std::min(gridW - 1, static_cast<int>(std::floor(x / cell))));
    int cy = std::max(0, std::min(gridH - 1, static_cast<int>(std::floor(y / cell))));
    const int stepX = ca > 0 ? 1 : -1;
    const int stepY = sa > 0 ? 1 : -1;
    const double inf = std::numeric_limits<double>::infinity();
    double tMaxX = std::fabs(ca) < 1e-12 ? inf : ((cx + (stepX > 0 ? 1 : 0)) * cell - x) / ca;
    double tMaxY = std::fabs(sa) < 1e-12 ? inf : ((cy + (stepY > 0 ? 1 : 0)) * cell - y) / sa;
    const double tDeltaX = std::fabs(ca) < 1e-12 ? inf : cell / std::fabs(ca);
    const double tDeltaY = std::fabs(sa) < 1e-12 ? inf : cell / std::fabs(sa);
    double tEnter = 0;
    while (tEnter <= maxT) {
        double tExit = std::min(tMaxX, tMaxY);
        if (visit(cy * gridW + cx, tEnter, std::min(tExit, maxT))) {
            return;
        }
        tEnter = tExit;
        if (tMaxX < tMaxY) {
            cx += stepX;
            tMaxX += tDeltaX;
            if (cx < 0 || cx >= gridW) {
                return;
            }
        } else {
            cy += stepY;
            tMaxY += tDeltaY;
            if (cy < 0 || cy >= gridH) {
                return;
            }
        }
    }
}

// Where a ray from (x, y) along (ca, sa) enters and leaves a box, as distances; false when it misses.
// Unlike rayBoxEntry: the box is closed, there is no near cut at 4, and t0 is negative when (x, y) is inside.
inline bool rayBoxSpan(double x, double y, double ca, double sa, const IRect& r, double& t0, double& t1) {
    t0 = -1e18;
    t1 = 1e18;
    const double lo[2] = {static_cast<double>(r.x), static_cast<double>(r.y)};
    const double hi[2] = {static_cast<double>(r.x + r.width), static_cast<double>(r.y + r.height)};
    const double o[2] = {x, y}, d[2] = {ca, sa};
    for (int k = 0; k < 2; k++) {
        if (std::fabs(d[k]) < 1e-12) {
            if (o[k] < lo[k] || o[k] > hi[k]) {
                return false;
            }
            continue;
        }
        const double a = (lo[k] - o[k]) / d[k], b = (hi[k] - o[k]) / d[k];
        t0 = std::max(t0, std::min(a, b));
        t1 = std::min(t1, std::max(a, b));
    }
    return t1 >= std::max(0.0, t0);
}

} // namespace raymath
