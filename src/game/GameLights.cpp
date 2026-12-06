#include <algorithm>
#include <cmath>

#include "core/Parallel.h"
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
constexpr double kFloodReach = 900;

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
            const bool flood = (wallTint[i] & 1) != 0;
            lights.push_back({walls[i].x + walls[i].width / 2.0, walls[i].y + walls[i].height / 2.0,
                              flood ? kFloodReach : kStreetReach, true, static_cast<int>(i), false, flood});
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
    emitSound(l.x, l.y, 80, sound::Category::Impact, -1, 0.6);
    if (std::hypot(l.x - player.x, l.y - player.y) < 1800) {
        glassSound(l.x, l.y);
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

// ============================================================
// SHADING: sun shadows, corner darkening and room light pools
// ============================================================
//
// Baked once per map into a grid of 16-unit squares and read bilinearly by the floor shader:
//  - Sun (or moon) shadows: out of doors a wall or prop throws a shadow away from the light, as long as
//    its height and the sun's elevation say (low evening sun: long shadows). Edges are softened by
//    averaging three slightly different sun directions. Overcast weather weakens them.
//  - Corner darkening: floor next to a wall or crate is a little darker, as it is in life.
//  - Light pools: indoors the floor is brightest under each ceiling light and falls off between them.

namespace {

constexpr int kShadeCell = 16;
constexpr double kWallWorldHeight = cfg::WALL_WORLD_HEIGHT;

} // namespace

// How much of the flashlight beam falls at an angle off the view axis: full in the core, fading to nothing at
// about 29 degrees.
double Game::flashlightCone(double relAngle) {
    static const double edge = std::cos(0.5), core = std::cos(0.16);
    const double c = std::cos(relAngle);
    if (c <= edge) {
        return 0.0;
    }
    const double t = std::min(1.0, (c - edge) / (core - edge));
    return t * t * (3 - 2 * t);
}

void Game::buildShading() {
    shadeW = std::max(1, mapW / kShadeCell);
    shadeH = std::max(1, mapH / kShadeCell);
    shadeGrid.assign(static_cast<size_t>(shadeW) * shadeH, 255);
    if (gridStart.empty()) {
        return;
    }
    // Height (fraction of a full wall) of the tallest thing standing at a point, 0 when open floor.
    auto heightAt = [&](double x, double y) {
        const int cx = cellX(x), cy = cellY(y);
        if (cx < 0 || cy < 0 || cx >= gridW || cy >= gridH) {
            return 0.0;
        }
        const size_t k = static_cast<size_t>(cy) * gridW + cx;
        double h = 0;
        for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
            const int wi = gridItems[j];
            const uint8_t tint = wallTint[static_cast<size_t>(wi)];
            if (tint & (kTintStep | kTintVoid)) {
                continue;   // stair treads are walked over, not built on; the air round an upper floor casts nothing
            }
            if (walls[static_cast<size_t>(wi)].contains(x, y)) {
                // A two-storey facade is twice as tall as it is drawn in plan, so its shadow reaches twice
                // as far across the street.
                const double storeys = (tint & kTintStorey) ? 2.0 : 1.0;
                h = std::max<double>(h, wallHeight[static_cast<size_t>(wi)] * storeys);
            }
        }
        return h;
    };
    const double strength = envLook.sunStrength;
    const double tanE = std::tan(std::max(0.08, envLook.sunElev));
    const double maxLen = std::min(1500.0, 2.0 * kWallWorldHeight / tanE);
    const double az[3] = {envLook.sunAz - 0.05, envLook.sunAz, envLook.sunAz + 0.05};

    parallelFor(0, shadeH, [&](int first, int last) {
        for (int cy = first; cy < last; cy++) {
            for (int cx = 0; cx < shadeW; cx++) {
                const double x = cx * kShadeCell + kShadeCell / 2.0, y = cy * kShadeCell + kShadeCell / 2.0;
                if (heightAt(x, y) > 0) {
                    continue;   // inside something solid
                }
                double k = 1.0;
                // Corner darkening: how much is built up within a short reach, in 8 directions.
                double near = 0, far = 0;
                for (int d = 0; d < 8; d++) {
                    const double a = d * kPi / 4;
                    const double ca = std::cos(a), sa = std::sin(a);
                    near += heightAt(x + ca * 20, y + sa * 20) > 0.25 ? 1.0 : 0.0;
                    far += heightAt(x + ca * 44, y + sa * 44) > 0.25 ? 1.0 : 0.0;
                }
                k *= 1.0 - 0.34 * near / 8.0 - 0.16 * far / 8.0;
                const ZoneType z = zoneAt(x, y);
                if (outdoor(z) && strength > 0.01) {
                    int shadowed = 0;
                    for (double a : az) {
                        const double dx = std::cos(a), dy = std::sin(a);
                        for (double s = 10; s < maxLen; s += 12) {
                            const double h = heightAt(x + dx * s, y + dy * s);
                            if (h > 0 && h * kWallWorldHeight > s * tanE) {
                                shadowed++;
                                break;
                            }
                        }
                    }
                    k *= 1.0 - 0.5 * strength * shadowed / 3.0;
                } else if (!outdoor(z) && !lightNominal.empty()) {
                    // Pool of light: the cell's nominal cover, blended between neighbours for smoothness.
                    const double gx = x / GRID_CELL - 0.5, gy = y / GRID_CELL - 0.5;
                    const int x0 = static_cast<int>(std::floor(gx)), y0 = static_cast<int>(std::floor(gy));
                    const double fx = gx - x0, fy = gy - y0;
                    auto cover = [&](int ix, int iy) {
                        ix = std::max(0, std::min(gridW - 1, ix));
                        iy = std::max(0, std::min(gridH - 1, iy));
                        return lightNominal[static_cast<size_t>(iy) * gridW + ix] / 255.0;
                    };
                    const double pool = (cover(x0, y0) * (1 - fx) + cover(x0 + 1, y0) * fx) * (1 - fy)
                            + (cover(x0, y0 + 1) * (1 - fx) + cover(x0 + 1, y0 + 1) * fx) * fy;
                    k *= 0.82 + 0.18 * std::min(1.0, pool);
                }
                shadeGrid[static_cast<size_t>(cy) * shadeW + cx] = static_cast<uint8_t>(std::max(0.0, std::min(1.0, k)) * 255);
            }
        }
    });
}

double Game::shadeAt(double x, double y) const {
    if (shadeGrid.empty()) {
        return 1.0;
    }
    const double gx = x / kShadeCell - 0.5, gy = y / kShadeCell - 0.5;
    const int x0 = static_cast<int>(std::floor(gx)), y0 = static_cast<int>(std::floor(gy));
    const double fx = gx - x0, fy = gy - y0;
    auto at = [&](int ix, int iy) {
        ix = std::max(0, std::min(shadeW - 1, ix));
        iy = std::max(0, std::min(shadeH - 1, iy));
        return static_cast<double>(shadeGrid[static_cast<size_t>(iy) * shadeW + ix]);
    };
    const double v = (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy)
            + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
    return v / 255.0;
}

// ============================================================
// MIST
// ============================================================
//
// A few low banks of ground mist lie in the open country round the compound. They are only out at dusk, at night
// and in bad weather (a clear day burns them off). A soldier looking through one is slower to pick you out.

void Game::buildMist() {
    mist.clear();
    if (compound.width <= 0) {
        return;   // no open country
    }
    // Their own dice (from the map's shape), so the game's dice and everything built from them stay as they were.
    Rng r(0x6d697374ULL ^ (static_cast<uint64_t>(compound.x) * 73856093ULL) ^ (static_cast<uint64_t>(compound.y) * 19349663ULL)
          ^ (static_cast<uint64_t>(mapW) << 20));
    const int want = 6 + r.nextInt(4);
    for (int tries = 0; tries < 600 && static_cast<int>(mist.size()) < want; tries++) {
        const double rad = 220 + r.nextDouble() * 200;
        const double x = 150 + rad + r.nextDouble() * std::max(1.0, mapW - 300 - 2 * rad);
        const double y = 150 + rad + r.nextDouble() * std::max(1.0, mapH - 300 - 2 * rad);
        // Out in the open: clear of the compound (and its wall) by a margin.
        const double cx = std::clamp(x, static_cast<double>(compound.x), static_cast<double>(compound.x + compound.width));
        const double cy = std::clamp(y, static_cast<double>(compound.y), static_cast<double>(compound.y + compound.height));
        if (std::hypot(x - cx, y - cy) < rad + 120) {
            continue;
        }
        // On open ground: not across a hill, a mountain or anything else standing above the mist.
        bool open = true;
        for (size_t i = 0; i < walls.size() && open; i++) {
            const IRect& w = walls[i];
            if (wallHeight[i] <= bal::MIST_TOP * 0.9 || std::min(w.width, w.height) < 90) {
                continue;   // low, or slim (a tree, a post, a fence): the mist lies round it
            }
            const double nx = std::clamp(x, static_cast<double>(w.x), static_cast<double>(w.x + w.width));
            const double ny = std::clamp(y, static_cast<double>(w.y), static_cast<double>(w.y + w.height));
            open = std::hypot(x - nx, y - ny) >= rad * 0.85;
        }
        if (!open) {
            continue;
        }
        bool apart = true;
        for (const MistBank& m : mist) {
            apart = apart && std::hypot(m.x - x, m.y - y) > (m.r + rad) * 0.8;
        }
        if (apart) {
            mist.push_back({x, y, rad});
        }
    }
}

bool Game::mistShows() const {
    return levelKind == 0 && !mist.empty()
        && (envResolved.time != env::DAY || envResolved.weather != env::CLEAR);
}

double Game::mistCover(double ax, double ay, double bx, double by) const {
    if (!mistShows()) {
        return 0;
    }
    const double dx = bx - ax, dy = by - ay;
    const double len2 = dx * dx + dy * dy;
    double clear = 1.0;
    for (const MistBank& m : mist) {
        // The length of the sight line inside the bank (a chord), as a share of the bank's width.
        const double t = len2 > 0 ? ((m.x - ax) * dx + (m.y - ay) * dy) / len2 : 0.0;   // nearest point on the line
        const double off = std::hypot(ax + dx * t - m.x, ay + dy * t - m.y);
        if (off >= m.r) {
            continue;
        }
        const double half = std::sqrt(m.r * m.r - off * off);
        // Only the part of the chord between the two ends counts (one end may stand inside the bank).
        const double along = std::sqrt(len2);
        const double tc = t * along;
        const double inside = std::max(0.0, std::min(along, tc + half) - std::max(0.0, tc - half));
        clear *= 1.0 - bal::MIST_DENSITY * std::min(1.0, inside / (2 * m.r));
    }
    return std::min(bal::MIST_MAX, 1.0 - clear);
}
