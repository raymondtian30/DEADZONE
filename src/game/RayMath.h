#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/Config.h"
#include "world/Geometry.h"

// Ray and segment tests against axis-aligned boxes, and the wall-grid walk, shared by the world queries
// (GameWorld.cpp) and the cross-floor lines (GameFloors.cpp).
namespace raymath {

// Entry distance of a ray into a half-open box, or -1 when it misses.
// The Java ray marcher took its first sample at d = 4, so nothing closer
// than that counts as a hit.
inline double rayBoxEntry(double x, double y, double ca, double sa, const IRect& r) {
    const double inf = std::numeric_limits<double>::infinity();
    double tmin = -inf;
    double tmax = inf;
    if (std::fabs(ca) < 1e-12) {
        if (x < r.x || x >= r.x + r.width) {
            return -1;
        }
    } else {
        double t1 = (r.x - x) / ca;
        double t2 = (r.x + r.width - x) / ca;
        tmin = std::max(tmin, std::min(t1, t2));
        tmax = std::min(tmax, std::max(t1, t2));
    }
    if (std::fabs(sa) < 1e-12) {
        if (y < r.y || y >= r.y + r.height) {
            return -1;
        }
    } else {
        double t1 = (r.y - y) / sa;
        double t2 = (r.y + r.height - y) / sa;
        tmin = std::max(tmin, std::min(t1, t2));
        tmax = std::min(tmax, std::max(t1, t2));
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


} // namespace raymath
