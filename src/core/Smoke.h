#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/Balance.h"

// A smoke grenade's cloud on the floor: it swells for SMOKE_GROW seconds, hangs, and thins out over the last
// SMOKE_FADE of SMOKE_DURATION. Sight through it is cut by how much smoke the line passes through.
struct SmokeCloud {
    double x = 0, y = 0;
    double age = 0;
    int level = 0;    // the floor it is on (Game::curLevel when it went off)
    unsigned seed = 0;   // the puffs' layout when drawn

    double radius() const {
        const double g = std::min(1.0, age / bal::SMOKE_GROW);
        return bal::SMOKE_RADIUS * (0.35 + 0.65 * std::sqrt(g));
    }
    // 0..1: thick once it has spread, thinning to nothing at the end.
    double density() const {
        const double in = std::min(1.0, 0.25 + age / bal::SMOKE_GROW);
        const double out = std::max(0.0, std::min(1.0, (bal::SMOKE_DURATION - age) / bal::SMOKE_FADE));
        return in * out;
    }
    bool done() const { return age >= bal::SMOKE_DURATION; }
};

namespace smoke {

// Length of the segment (x1,y1)-(x2,y2) inside a circle (cx, cy, r).
inline double chordInside(double x1, double y1, double x2, double y2, double cx, double cy, double r) {
    const double dx = x2 - x1, dy = y2 - y1;
    const double len = std::hypot(dx, dy);
    if (len < 1e-9) {
        return 0;
    }
    const double ux = dx / len, uy = dy / len;
    const double t = (cx - x1) * ux + (cy - y1) * uy;          // along the segment to the point nearest the centre
    const double px = x1 + ux * t - cx, py = y1 + uy * t - cy;
    const double h2 = r * r - (px * px + py * py);
    if (h2 <= 0) {
        return 0;
    }
    const double h = std::sqrt(h2);
    const double a = std::max(0.0, t - h), b = std::min(len, t + h);
    return std::max(0.0, b - a);
}

// How much the smoke hides along a line: 0 clear .. 1 nothing gets through. The core of a cloud is thicker than its
// edge (the inner 60% of its radius counts double), so a line grazing the rim still sees through.
inline double opacity(const std::vector<SmokeCloud>& clouds, double x1, double y1, double x2, double y2, int level = 0) {
    double depth = 0;
    for (const SmokeCloud& c : clouds) {
        if (c.level != level) {
            continue;
        }
        const double d = c.density();
        if (d <= 0) {
            continue;
        }
        const double r = c.radius();
        depth += d * (chordInside(x1, y1, x2, y2, c.x, c.y, r) + chordInside(x1, y1, x2, y2, c.x, c.y, r * 0.6));
    }
    return 1.0 - std::exp(-depth * bal::SMOKE_DENSITY * 0.5);
}

inline bool blocks(const std::vector<SmokeCloud>& clouds, double x1, double y1, double x2, double y2, int level = 0) {
    return !clouds.empty() && opacity(clouds, x1, y1, x2, y2, level) >= bal::SMOKE_OPAQUE;
}

} // namespace smoke
