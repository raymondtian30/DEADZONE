#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

// ============================================================
// LIGHT FIXTURES
// ============================================================
//
// Every room has ceiling lights and every street lamp is a light. Each one
// lights a pool around it (walls block the light). Shooting a fixture puts
// it out; the cells it used to light get darker, which dims the scene
// there and makes you a little harder to spot. The map as generated is the
// reference: with every light working nothing is changed.

namespace {

constexpr int kInteriorSpacing = 380;    // a new ceiling light where none reaches this far
constexpr int kWarehouseSpacing = 620;
constexpr double kInteriorReach = 430;
constexpr double kWarehouseReach = 720;
constexpr double kStreetReach = 520;

// Full strength inside a bit over half the reach, fading to nothing at the edge.
double falloff(double d, double reach) {
    return d >= reach ? 0.0 : std::min(1.0, 1.4 * (1.0 - d / reach));
}

} // namespace

void Game::buildLights() {
    lights.clear();
    const size_t cells = static_cast<size_t>(gridW) * gridH;
    lightCell.assign(cells, -1);
    lightNominal.assign(cells, 0);
    darkGrid.assign(cells, 0);
    wallLight.assign(walls.size(), -1);

    // Street lamps: the lamp wall's head.
    for (size_t i = 0; i < walls.size(); i++) {
        if (wallMat[i] == WallMat::Lamp) {
            wallLight[i] = static_cast<int>(lights.size());
            lights.push_back({walls[i].x + walls[i].width / 2.0, walls[i].y + walls[i].height / 2.0, kStreetReach, true,
                              static_cast<int>(i), false});
        }
    }

    // Ceiling lights, greedily wherever the rooms are not yet lit.
    for (int cy = 1; cy < gridH - 1; cy++) {
        for (int cx = 1; cx < gridW - 1; cx++) {
            const double x = cx * GRID_CELL + GRID_CELL / 2.0;
            const double y = cy * GRID_CELL + GRID_CELL / 2.0;
            const ZoneType z = zoneAt(x, y);
            if (z != ZoneType::Interior && z != ZoneType::Warehouse && z != ZoneType::Basement) {
                continue;
            }
            const bool big = z == ZoneType::Warehouse;
            const double spacing = big ? kWarehouseSpacing : kInteriorSpacing;
            if (!isFree(x, y, 30)) {
                continue;
            }
            bool covered = false;
            for (const LightFixture& l : lights) {
                if (l.street || std::hypot(l.x - x, l.y - y) >= spacing) {
                    continue;
                }
                if (los(l.x, l.y, x, y, 0.7)) {
                    covered = true;
                    break;
                }
            }
            if (!covered) {
                lightCell[static_cast<size_t>(cy) * gridW + cx] = static_cast<int>(lights.size());
                lights.push_back({x, y, big ? kWarehouseReach : kInteriorReach, false, -1, false});
            }
        }
    }

    // What the map looks like with everything on.
    for (int cy = 0; cy < gridH; cy++) {
        for (int cx = 0; cx < gridW; cx++) {
            const size_t k = static_cast<size_t>(cy) * gridW + cx;
            lightNominal[k] = static_cast<uint8_t>(255 * lightCoverAt(cx, cy, true));
        }
    }
}

// Combined light on a wall-grid cell, 0..1.
double Game::lightCoverAt(int cx, int cy, bool includeBroken) const {
    const double x = cx * GRID_CELL + GRID_CELL / 2.0;
    const double y = cy * GRID_CELL + GRID_CELL / 2.0;
    double sum = 0;
    for (const LightFixture& l : lights) {
        if (l.broken && !includeBroken) {
            continue;
        }
        const double d = std::hypot(l.x - x, l.y - y);
        if (d >= l.radius) {
            continue;
        }
        if (d > GRID_CELL && !los(l.x, l.y, x, y, 0.7)) {
            continue;
        }
        sum += falloff(d, l.radius);
        if (sum >= 1.0) {
            return 1.0;
        }
    }
    return sum;
}

// Refreshes the darkness of every cell a (just broken) light used to reach.
void Game::recomputeDarkness(double x, double y, double radius) {
    const int x0 = std::max(0, cellX(x - radius));
    const int x1 = std::min(gridW - 1, cellX(x + radius));
    const int y0 = std::max(0, cellY(y - radius));
    const int y1 = std::min(gridH - 1, cellY(y + radius));
    for (int cy = y0; cy <= y1; cy++) {
        for (int cx = x0; cx <= x1; cx++) {
            const size_t k = static_cast<size_t>(cy) * gridW + cx;
            const int now = static_cast<int>(255 * lightCoverAt(cx, cy, false));
            darkGrid[k] = static_cast<uint8_t>(std::max(0, static_cast<int>(lightNominal[k]) - now));
        }
    }
}

// How much darker than it should be it is here, 0..1. Out in the open that only
// counts after dark, when the street lamps are what light the place.
double Game::darkness(double x, double y) const {
    if (darkGrid.empty()) {
        return 0;
    }
    const double d = darkGrid[static_cast<size_t>(cellY(y)) * gridW + cellX(x)] / 255.0;
    return outdoor(zoneAt(x, y)) && !envLook.lampsOn ? 0.0 : d;
}

void Game::breakLight(int index) {
    LightFixture& l = lights[static_cast<size_t>(index)];
    if (l.broken) {
        return;
    }
    l.broken = true;
    recomputeDarkness(l.x, l.y, l.radius);

    // Sparks and glass.
    for (int k = 0; k < 18; k++) {
        const double a = rand.nextDouble() * kPi * 2;
        const double sp = 30 + rand.nextDouble() * 150;
        const bool spark = k < 8;
        Particle p(l.x, l.y, std::cos(a) * sp, std::sin(a) * sp, 0.3 + rand.nextDouble() * 0.5,
                   spark ? RGBA(255, 220 + rand.nextInt(35), 120) : RGBA(220, 232, 240, 200), 2 + rand.nextInt(3));
        p.vz = spark ? 0.1 + rand.nextDouble() * 0.6 : -0.6 - rand.nextDouble() * 0.5;
        p.height01 = l.street ? 0.95 : 0.98;
        particles.push_back(p);
    }
    emitSound(l.x, l.y, 58, sound::Category::Impact, -1, 0.6);
    if (std::hypot(l.x - player.x, l.y - player.y) < 1800) {
        audio.playTone(2600 + rand.nextDouble() * 400, 70, 0.15);
        audio.playTone(160, 120, 0.12, 20);
    }
}

void Game::breakLightsNear(double x, double y, double radius) {
    for (size_t i = 0; i < lights.size(); i++) {
        const LightFixture& l = lights[i];
        if (l.broken || std::hypot(l.x - x, l.y - y) >= radius) {
            continue;
        }
        if (los(x, y, l.x, l.y, 0.7)) {
            breakLight(static_cast<int>(i));
        }
    }
}
