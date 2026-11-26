#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/Balance.h"
#include "core/Config.h"

// A smoke grenade's cloud on the floor: it swells for SMOKE_GROW seconds, hangs, and thins out over the last
// SMOKE_FADE of SMOKE_DURATION. Sight through it is cut by how much smoke the line passes through.
struct SmokeCloud {
    double x = 0, y = 0;
    double age = 0;
    int level = 0;    // the floor it is on (Game::curLevel when it went off)
    unsigned seed = 0;   // the puffs' layout when drawn
    bool blast = false;   // a thin cloud left by an explosion: shorter, darker, see-through
    double size = 1.0;    // blast clouds only: scales the radius
    bool burning = false; // blast clouds only: a wreck that keeps smoking, thinner, until the level changes

    double radius() const {
        if (blast) {
            const double g = std::min(1.0, age / bal::BLAST_SMOKE_GROW);
            return bal::BLAST_SMOKE_RADIUS * size * (0.35 + 0.65 * std::sqrt(g));
        }
        const double g = std::min(1.0, age / bal::SMOKE_GROW);
        return bal::SMOKE_RADIUS * (0.35 + 0.65 * std::sqrt(g));
    }
    // 0..1: thick once it has spread, thinning to nothing at the end.
    double density() const {
        if (blast) {
            const double in = std::min(1.0, 0.25 + age / bal::BLAST_SMOKE_GROW);
            if (burning) {   // the blast's cloud thins to a steady plume over the wreck
                const double k = std::max(0.0, std::min(1.0, (age - bal::BLAST_SMOKE_GROW) / bal::BLAST_SMOKE_FADE));
                return 0.35 * in * (1.0 - 0.45 * k);
            }
            const double out = std::max(0.0, std::min(1.0, (bal::BLAST_SMOKE_DURATION - age) / bal::BLAST_SMOKE_FADE));
            return 0.35 * in * out;
        }
        const double in = std::min(1.0, 0.25 + age / bal::SMOKE_GROW);
        const double out = std::max(0.0, std::min(1.0, (bal::SMOKE_DURATION - age) / bal::SMOKE_FADE));
        return in * out;
    }
    template<class Emit> void forEachPuff(Emit emit) const {
        const double R = radius(), dens = density();
        unsigned s = seed * 2654435761u + 12345u;
        auto rnd = [&]() {
            s = s * 1664525u + 1013904223u;
            return static_cast<double>((s >> 8) & 0xffffff) / 16777216.0;
        };
        const int kPuffs = blast ? 12 : 26;
        for (int k = 0; k < kPuffs; k++) {
            // Spread over the disc (more toward the middle), turning slowly and rising a little as it ages.
            const double ang = rnd() * 2 * cfg::kPi + age * (0.05 + 0.04 * rnd());
            const double rad = R * 0.82 * std::sqrt(rnd());
            const double px = x + std::cos(ang) * rad, py = y + std::sin(ang) * rad;
            double h = 0.12 + 0.62 * rnd() + 0.04 * std::sin(age * 0.4 + k);
            const double pr = R * (0.32 + 0.22 * rnd());
            const double alpha = dens * (0.55 + 0.25 * rnd());
            int shade = static_cast<int>(rnd() * 22);
            if (blast) {
                h *= 0.8;                     // hangs a bit lower
                shade = -95 + shade;          // renderers add this to a grey of 150: grey-black
            }
            emit(px, py, h, pr, alpha, shade);
        }
    }

    bool done() const { return !burning && age >= (blast ? bal::BLAST_SMOKE_DURATION : bal::SMOKE_DURATION); }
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
        if (c.level != level || c.blast) {   // explosion smoke is see-through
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

// The thin smoke an explosion leaves where it went off (size scales its radius); it does not block sight.
inline SmokeCloud blastSmoke(double x, double y, int level, double size) {
    SmokeCloud c;
    c.x = x;
    c.y = y;
    c.level = level;
    c.blast = true;
    c.size = size;
    c.seed = static_cast<unsigned>(static_cast<long long>(x * 131.0)) * 73856093u ^ static_cast<unsigned>(static_cast<long long>(y * 131.0)) * 19349663u;
    return c;
}

} // namespace smoke
