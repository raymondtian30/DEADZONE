#include "world/MapGenerator.h"

#include <algorithm>
#include <cmath>

#include "core/Config.h"

using cfg::MAP_H;
using cfg::MAP_W;

namespace {

constexpr int kBorder = 30;
constexpr int kOuterT = 30;
constexpr int kInnerT = 22;
constexpr int kDoorW = 110;
constexpr int kOpenW = 140;
constexpr int kTintCount = 5;

const char* const kLayoutNames[MapGenerator::kLayoutCount] = {"COMPOUND", "WAREHOUSE", "OFFICE", "TOWN"};

enum Side { kTop = 1, kBottom = 2, kLeft = 4, kRight = 8 };

} // namespace

MapLayout MapGenerator::generate(Rng& rand, int layout) {
    MapGenerator gen(rand);
    if (layout < 0 || layout >= kLayoutCount) {
        layout = rand.nextInt(kLayoutCount);
    }
    gen.L.name = kLayoutNames[layout];
    gen.border();
    switch (layout) {
        case 0: gen.buildCompound(); break;
        case 1: gen.buildWarehouse(); break;
        case 2: gen.buildOffice(); break;
        default: gen.buildTown(); break;
    }
    return gen.L;
}

void MapGenerator::border() {
    wall({0, 0, MAP_W, kBorder}, WallMat::Concrete);
    wall({0, 0, kBorder, MAP_H}, WallMat::Concrete);
    wall({0, MAP_H - kBorder, MAP_W, kBorder}, WallMat::Concrete);
    wall({MAP_W - kBorder, 0, kBorder, MAP_H}, WallMat::Concrete);
}

// ============================================================
// LAYOUTS
// ============================================================

// Walled base: 3x3 lots on a ring road. The middle lot is an open parade
// ground (long sightlines, scattered cover); the rest are a shuffled mix of
// buildings and outdoor yards. Streets between lots are the main routes;
// gaps between buildings and lot edges form alleys for flanking.
void MapGenerator::buildCompound() {
    L.baseZone = ZoneType::Street;
    const int xs[4] = {250, 1500 + range(-60, 60), 3040 + range(-60, 60), 4550};
    const int ys[4] = {250, 1100 + range(-50, 50), 2240 + range(-50, 50), 3350};
    const int street = 260;
    const Vec2 corners[4] = {{140, 140}, {MAP_W - 140.0, 140}, {140, MAP_H - 140.0}, {MAP_W - 140.0, MAP_H - 140.0}};
    L.spawn = corners[rand_.nextInt(4)];

    // 0 office, 1 barracks, 2 warehouse, 3 motor pool, 4 yard with hut
    std::vector<int> types = {0, 0, 1, 2, 3, 3, 4, 0};
    for (size_t i = types.size(); i > 1; i--) {
        std::swap(types[i - 1], types[rand_.nextInt(static_cast<int>(i))]);
    }

    int t = 0;
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            int x0 = xs[col] + (col > 0 ? street / 2 : 0);
            int x1 = xs[col + 1] - (col < 2 ? street / 2 : 0);
            int y0 = ys[row] + (row > 0 ? street / 2 : 0);
            int y1 = ys[row + 1] - (row < 2 ? street / 2 : 0);
            IRect lot{x0, y0, x1 - x0, y1 - y0};
            compoundLot(lot, row == 1 && col == 1 ? 5 : types[t++]);
        }
    }

    // Road blocks on the streets break up the longest sightlines.
    scatter({kBorder, kBorder, MAP_W - 2 * kBorder, MAP_H - 2 * kBorder}, 8, kBarrier | kContainer, 70);
}

void MapGenerator::compoundLot(const IRect& lot, int type) {
    const int inX0 = range(40, 110);
    const int inX1 = range(40, 110);
    const int inY0 = range(40, 100);
    const int inY1 = range(40, 100);
    IRect b{lot.x + inX0, lot.y + inY0, lot.width - inX0 - inX1, lot.height - inY0 - inY1};

    switch (type) {
        case 0:  // office block
            building(b, WallMat::Concrete, WallMat::Plaster, ZoneType::Interior, range(280, 340),
                     kTop | kBottom | kLeft | kRight, 3);
            break;
        case 1:  // barracks: smaller rooms
            building(b, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, range(240, 280),
                     kTop | kBottom | kLeft | kRight, 3);
            break;
        case 2: {  // warehouse
            building(b, WallMat::Brick, WallMat::Plaster, ZoneType::Warehouse, 0,
                     kTop | kBottom | kLeft | kRight, 4, false);
            warehouseRacks({b.x + kOuterT, b.y + kOuterT, b.width - 2 * kOuterT, b.height - 2 * kOuterT});
            break;
        }
        case 3: {  // motor pool: fenced yard full of containers and crates
            L.zones.push_back({lot, ZoneType::Yard});
            // Partial fence along one long edge.
            int fy = rand_.nextBoolean() ? lot.y + 20 : lot.y + lot.height - 50;
            runX(lot.x + 60, lot.x + lot.width - 60, fy, kOuterT, WallMat::Concrete,
                 {randomGap(lot.x + 60, lot.x + lot.width - 60, 220)});
            scatter(lot, range(5, 7), kContainer | kCrates, 95);
            break;
        }
        case 4: {  // yard with a guard hut
            L.zones.push_back({lot, ZoneType::Yard});
            int hw = range(360, 440);
            int hh = range(300, 360);
            IRect hut{lot.x + range(80, std::max(81, lot.width - hw - 80)),
                      lot.y + range(80, std::max(81, lot.height - hh - 80)), hw, hh};
            building(hut, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, 0,
                     kTop | kBottom | kLeft | kRight, 2, false);
            scatter(lot, range(4, 6), kCrates | kBarrier | kContainer, 95);
            break;
        }
        default: {  // parade ground
            L.zones.push_back({lot, ZoneType::Courtyard});
            // Flagpole plinth in the middle.
            int cx = lot.x + lot.width / 2;
            int cy = lot.y + lot.height / 2;
            placeCover(kPillar, cx - 28, cy - 28, 60);
            scatter(lot, range(7, 9), kContainer | kCrates | kPillar | kBarrier, 100);
            break;
        }
    }
}

// Warehouse district: a big racked hall (long aisles + cross aisles), an
// office annex sharing a wall with it, a container yard to the south and a
// guard hut by the west gate.
void MapGenerator::buildWarehouse() {
    L.baseZone = ZoneType::Yard;
    L.spawn = {140, MAP_H - 140.0};

    const int hx0 = range(560, 680);
    const int hy0 = range(380, 460);
    const int hx1 = range(3300, 3420);
    const int hy1 = range(2300, 2420);
    IRect hall{hx0, hy0, hx1 - hx0, hy1 - hy0};

    // Hall shell: two wide loading bays south, doors north / west, an open
    // passage east into the office annex.
    runX(hall.x, hall.x + hall.width, hall.y, 34, WallMat::Brick,
         {{hall.x + hall.width / 4 + range(-120, 120), kDoorW, true},
          {hall.x + hall.width * 3 / 4 + range(-120, 120), kDoorW, true}});
    runX(hall.x, hall.x + hall.width, hall.y + hall.height - 34, 34, WallMat::Brick,
         {{hall.x + hall.width / 3, 240, false}, {hall.x + hall.width * 2 / 3 + range(-80, 80), 240, false}});
    runY(hall.y + 34, hall.y + hall.height - 34, hall.x, 34, WallMat::Brick,
         {randomGap(hall.y + 34, hall.y + hall.height - 34, kDoorW)});
    int annexY1 = hall.y + range(1150, 1300);
    runY(hall.y + 34, hall.y + hall.height - 34, hall.x + hall.width - 34, 34, WallMat::Brick,
         {{hall.y + 34 + 200 + rand_.nextInt(std::max(1, annexY1 - hall.y - 500)), 150, false},
          randomGap(annexY1 + 40, hall.y + hall.height - 34, kDoorW)});
    L.zones.push_back({hall, ZoneType::Warehouse});
    warehouseRacks({hall.x + 34, hall.y + 34, hall.width - 68, hall.height - 68});

    // Office annex east of the hall (shares the hall's east wall).
    IRect annex{hall.x + hall.width - 34, hall.y, range(1000, 1150), annexY1 - hall.y};
    annex.width = std::min(annex.width, MAP_W - 260 - annex.x);
    building(annex, WallMat::Concrete, WallMat::Plaster, ZoneType::Interior, range(280, 330),
             kTop | kBottom | kRight, 3, true, kLeft);

    // Container yard south of the hall: rows of containers form lanes.
    IRect yard{kBorder + 200, hall.y + hall.height + 120, MAP_W - 2 * kBorder - 400,
               MAP_H - kBorder - (hall.y + hall.height + 120) - 120};
    L.zones.push_back({yard, ZoneType::Yard});
    for (int row = 0; row < 2; row++) {
        int y = yard.y + 150 + row * (yard.height - 300) / 2 + range(-30, 30);
        for (int x = yard.x + range(120, 260); x + 260 < yard.x + yard.width; x += range(420, 620)) {
            placeCover(kContainer, x, y, 90);
        }
    }
    scatter(yard, range(5, 7), kCrates | kBarrier, 95);

    // West gate yard with a guard hut, north service road with barriers.
    IRect west{kBorder, kBorder, hall.x - kBorder, MAP_H - 2 * kBorder};
    IRect hut{kBorder + range(90, 130), hall.y + range(200, 600), range(340, 400), range(280, 340)};
    hut.width = std::min(hut.width, hall.x - hut.x - 120);
    building(hut, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, 0, kTop | kBottom | kRight, 2, false);
    scatter(west, range(3, 4), kCrates | kBarrier, 90);
    scatter({hall.x, kBorder, MAP_W - hall.x - kBorder, hall.y - kBorder}, range(3, 4), kBarrier | kContainer, 70);
    scatter({annex.x, annex.y + annex.height, MAP_W - annex.x - kBorder, hall.y + hall.height - annex.y - annex.height},
            range(3, 5), kCrates | kContainer | kBarrier, 95);

}

// Office floor: corridors split the map into a 3x3 grid of blocks. The
// centre block is an open-air atrium; the rest are offices (rooms off the
// corridors) or open-plan floors with cubicles and pillars.
void MapGenerator::buildOffice() {
    L.baseZone = ZoneType::Interior;
    const int half = 100;
    const int cx[2] = {1550 + range(-120, 120), 3250 + range(-120, 120)};
    const int cy[2] = {1150 + range(-100, 100), 2450 + range(-100, 100)};
    const int bx[4] = {kBorder, cx[0], cx[1], MAP_W - kBorder};
    const int by[4] = {kBorder, cy[0], cy[1], MAP_H - kBorder};
    L.spawn = {static_cast<double>(cx[rand_.nextInt(2)]), 110};

    std::vector<int> types = {0, 0, 0, 1, 1, 2, 0, 1};  // 0 offices, 1 open plan, 2 server rooms
    for (size_t i = types.size(); i > 1; i--) {
        std::swap(types[i - 1], types[rand_.nextInt(static_cast<int>(i))]);
    }

    int t = 0;
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            int x0 = bx[col] + (col > 0 ? half : 0);
            int x1 = bx[col + 1] - (col < 2 ? half : 0);
            int y0 = by[row] + (row > 0 ? half : 0);
            int y1 = by[row + 1] - (row < 2 ? half : 0);
            IRect block{x0, y0, x1 - x0, y1 - y0};
            // Openings only onto corridors, never onto the outer wall.
            int sides = (row > 0 ? kTop : 0) | (row < 2 ? kBottom : 0) | (col > 0 ? kLeft : 0) | (col < 2 ? kRight : 0);

            if (row == 1 && col == 1) {
                // Atrium: open to the sky, one wide opening per side.
                runX(block.x, block.x + block.width, block.y, kInnerT, WallMat::Plaster,
                     {randomGap(block.x, block.x + block.width, 180)});
                runX(block.x, block.x + block.width, block.y + block.height - kInnerT, kInnerT, WallMat::Plaster,
                     {randomGap(block.x, block.x + block.width, 180)});
                runY(block.y + kInnerT, block.y + block.height - kInnerT, block.x, kInnerT, WallMat::Plaster,
                     {randomGap(block.y + kInnerT, block.y + block.height - kInnerT, 180)});
                runY(block.y + kInnerT, block.y + block.height - kInnerT, block.x + block.width - kInnerT, kInnerT,
                     WallMat::Plaster, {randomGap(block.y + kInnerT, block.y + block.height - kInnerT, 180)});
                L.zones.push_back({block, ZoneType::Courtyard});
                scatter(block, range(6, 8), kPillar | kCrates | kBarrier, 95);
                continue;
            }
            int type = types[t++];
            if (type == 1) {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior, 0, sides, 3, false);
                cubicles({block.x + kOuterT, block.y + kOuterT, block.width - 2 * kOuterT, block.height - 2 * kOuterT});
            } else {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior,
                         type == 2 ? range(360, 420) : range(280, 330), sides, 3);
            }
        }
    }

}

// Town: a 4x3 street grid. Blocks are one or two brick buildings (with an
// alley between), a plaza, or a car park.
void MapGenerator::buildTown() {
    L.baseZone = ZoneType::Street;
    const int street = 240;
    const int cols = 4;
    const int rows = 3;
    const int bw = (MAP_W - 2 * kBorder - (cols + 1) * street) / cols;
    const int bh = (MAP_H - 2 * kBorder - (rows + 1) * street) / rows;
    L.spawn = {kBorder + street / 2.0, kBorder + street / 2.0};

    std::vector<int> types(cols * rows);
    for (int& v : types) {
        double r = rand_.nextDouble();
        v = r < 0.5 ? 0 : r < 0.7 ? 1 : r < 0.85 ? 2 : 3;  // 0 two buildings, 1 one, 2 plaza, 3 car park
    }
    types[rand_.nextInt(cols * rows)] = 2;
    int park = rand_.nextInt(cols * rows);
    if (types[park] == 2) {
        park = (park + 1) % (cols * rows);
    }
    types[park] = 3;

    for (int row = 0; row < rows; row++) {
        for (int col = 0; col < cols; col++) {
            IRect block{kBorder + street + col * (bw + street), kBorder + street + row * (bh + street), bw, bh};
            int type = types[row * cols + col];
            if (type == 2) {
                L.zones.push_back({block, ZoneType::Courtyard});
                int cxp = block.x + block.width / 2;
                int cyp = block.y + block.height / 2;
                // Fountain: four pillars round a basin.
                placeCover(kBarrier, cxp - 75, cyp - 20, 40);
                for (int k = 0; k < 4; k++) {
                    placeCover(kPillar, cxp + (k % 2 ? 140 : -196), cyp + (k / 2 ? 120 : -176), 40);
                }
                scatter(block, range(4, 6), kCrates | kBarrier, 95);
            } else if (type == 3) {
                L.zones.push_back({block, ZoneType::Yard});
                scatter(block, range(6, 8), kContainer | kCrates, 90);
            } else if (type == 1) {
                IRect b{block.x + 40, block.y + 40, block.width - 80, block.height - 80};
                building(b, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, range(270, 320),
                         kTop | kBottom | kLeft | kRight, 3);
            } else {
                const int alley = 140;
                if (block.width >= block.height) {
                    int split = block.x + block.width / 2 + range(-120, 120);
                    building({block.x, block.y, split - alley / 2 - block.x, block.height}, WallMat::Brick,
                             WallMat::Plaster, ZoneType::Interior, range(260, 310), kTop | kBottom | kLeft | kRight, 3);
                    building({split + alley / 2, block.y, block.x + block.width - split - alley / 2, block.height},
                             WallMat::Brick, WallMat::Plaster, ZoneType::Interior, range(260, 310),
                             kTop | kBottom | kLeft | kRight, 3);
                } else {
                    int split = block.y + block.height / 2 + range(-100, 100);
                    building({block.x, block.y, block.width, split - alley / 2 - block.y}, WallMat::Brick,
                             WallMat::Plaster, ZoneType::Interior, range(260, 310), kTop | kBottom | kLeft | kRight, 3);
                    building({block.x, split + alley / 2, block.width, block.y + block.height - split - alley / 2},
                             WallMat::Brick, WallMat::Plaster, ZoneType::Interior, range(260, 310),
                             kTop | kBottom | kLeft | kRight, 3);
                }
            }
        }
    }

    // Parked vans on the streets.
    scatter({kBorder, kBorder, MAP_W - 2 * kBorder, MAP_H - 2 * kBorder}, 10, kContainer | kBarrier, 70);

}

// ============================================================
// BUILDINGS
// ============================================================

// Rectangular building with openings on the allowed sides (at least
// minOpenings, at most two per side), optionally split into rooms.
void MapGenerator::building(const IRect& r, WallMat outer, WallMat inner, ZoneType zone, int minRoom,
                            int sidesMask, int minOpenings, bool rooms, int noWallMask) {
    std::vector<Gap> gaps[4];
    const int sides[4] = {kTop, kBottom, kLeft, kRight};
    std::vector<int> allowed;
    for (int s = 0; s < 4; s++) {
        if (sidesMask & sides[s]) {
            allowed.push_back(s);
        }
    }
    auto spanOf = [&](int s, int& a, int& b) {
        if (s < 2) {
            a = r.x;
            b = r.x + r.width;
        } else {
            a = r.y + kOuterT;
            b = r.y + r.height - kOuterT;
        }
    };
    auto addOn = [&](int s) {
        int a, b;
        spanOf(s, a, b);
        if (b - a < 360 || gaps[s].size() >= 2) {
            return false;
        }
        int width = rand_.nextDouble() < 0.55 ? kDoorW : kOpenW;
        for (int tries = 0; tries < 8; tries++) {
            Gap g = randomGap(a, b, width);
            bool clash = std::any_of(gaps[s].begin(), gaps[s].end(),
                                     [&](const Gap& o) { return std::abs(o.pos - g.pos) < 280; });
            if (!clash) {
                gaps[s].push_back(g);
                return true;
            }
        }
        return false;
    };
    int total = 0;
    for (int s : allowed) {
        if (rand_.nextDouble() < 0.75 && addOn(s)) {
            total++;
        }
    }
    for (int guard = 0; total < minOpenings && guard < 20 && !allowed.empty(); guard++) {
        if (addOn(allowed[rand_.nextInt(static_cast<int>(allowed.size()))])) {
            total++;
        }
    }

    if (!(noWallMask & kTop)) {
        runX(r.x, r.x + r.width, r.y, kOuterT, outer, gaps[0]);
    }
    if (!(noWallMask & kBottom)) {
        runX(r.x, r.x + r.width, r.y + r.height - kOuterT, kOuterT, outer, gaps[1]);
    }
    if (!(noWallMask & kLeft)) {
        runY(r.y + kOuterT, r.y + r.height - kOuterT, r.x, kOuterT, outer, gaps[2]);
    }
    if (!(noWallMask & kRight)) {
        runY(r.y + kOuterT, r.y + r.height - kOuterT, r.x + r.width - kOuterT, kOuterT, outer, gaps[3]);
    }
    L.zones.push_back({r, zone});

    if (rooms && minRoom > 0) {
        subdivide({r.x + kOuterT, r.y + kOuterT, r.width - 2 * kOuterT, r.height - 2 * kOuterT}, inner, minRoom, 0);
    }
}

// BSP rooms. Every split wall gets one doorway, so the rooms form a
// connected tree; splits avoid landing on an existing doorway.
void MapGenerator::subdivide(const IRect& a, WallMat m, int minRoom, int depth) {
    const bool canV = a.width >= 2 * minRoom + kInnerT;
    const bool canH = a.height >= 2 * minRoom + kInnerT;
    if ((!canV && !canH) || depth > 5) {
        return;
    }
    // Keep some larger rooms.
    if (depth >= 2 && rand_.nextDouble() < 0.22) {
        return;
    }
    bool vertical = canV && (!canH || (a.width >= a.height ? rand_.nextDouble() < 0.8 : rand_.nextDouble() < 0.2));
    int width = rand_.nextDouble() < 0.45 ? kDoorW : 120;

    for (int tries = 0; tries < 14; tries++) {
        if (vertical) {
            int sx = a.x + minRoom + rand_.nextInt(std::max(1, a.width - 2 * minRoom - kInnerT + 1));
            if (splitConflicts(sx + kInnerT / 2.0, a.y, a.y + a.height, false, kInnerT)) {
                continue;
            }
            runY(a.y, a.y + a.height, sx, kInnerT, m, {randomGap(a.y, a.y + a.height, width)});
            subdivide({a.x, a.y, sx - a.x, a.height}, m, minRoom, depth + 1);
            subdivide({sx + kInnerT, a.y, a.x + a.width - sx - kInnerT, a.height}, m, minRoom, depth + 1);
            return;
        }
        int sy = a.y + minRoom + rand_.nextInt(std::max(1, a.height - 2 * minRoom - kInnerT + 1));
        if (splitConflicts(sy + kInnerT / 2.0, a.x, a.x + a.width, true, kInnerT)) {
            continue;
        }
        runX(a.x, a.x + a.width, sy, kInnerT, m, {randomGap(a.x, a.x + a.width, width)});
        subdivide({a.x, a.y, a.width, sy - a.y}, m, minRoom, depth + 1);
        subdivide({a.x, sy + kInnerT, a.width, a.y + a.height - sy - kInnerT}, m, minRoom, depth + 1);
        return;
    }
}

// Would a new wall (centre line `along`, from end0 to end1) butt into an
// existing doorway at either end?
bool MapGenerator::splitConflicts(double along, double end0, double end1, bool wallAlongX, int t) const {
    for (const Opening& o : openings_) {
        if (o.alongX == wallAlongX) {
            continue;  // parallel walls never meet end-on
        }
        double oAlong = wallAlongX ? o.y : o.x;
        double oAcross = wallAlongX ? o.x : o.y;
        bool atEnd = std::fabs(oAcross - end0) < 45 || std::fabs(oAcross - end1) < 45;
        if (atEnd && std::fabs(oAlong - along) < o.half + t / 2.0 + 35) {
            return true;
        }
    }
    return false;
}

void MapGenerator::warehouseRacks(const IRect& in) {
    // Long racks along X with two cross aisles; aisles are 230 apart.
    const int rackT = 36;
    int aisle1 = in.x + in.width / 3 + range(-120, 120);
    int aisle2 = in.x + in.width * 2 / 3 + range(-120, 120);
    for (int y = in.y + 200; y + rackT < in.y + in.height - 200; y += range(220, 260)) {
        int segs[3][2] = {{in.x + 160, aisle1 - 90}, {aisle1 + 90, aisle2 - 90}, {aisle2 + 90, in.x + in.width - 160}};
        for (auto& s : segs) {
            if (s[1] - s[0] < 120) {
                continue;
            }
            IRect rack{s[0], y, s[1] - s[0], rackT};
            if (!canPlace(rack, 0)) {
                continue;
            }
            // Some bays are crate stacks instead of racking.
            if (rand_.nextDouble() < 0.2) {
                for (int x = rack.x; x + 80 <= rack.x + rack.width; x += 84) {
                    wall({x, y - 22, 80, 80}, WallMat::Crate);
                }
            } else {
                wall(rack, WallMat::Rack);
            }
        }
    }
    // Pillars down the cross aisles.
    for (int y = in.y + 330; y < in.y + in.height - 200; y += range(500, 640)) {
        IRect p{aisle1 - 22, y, 44, 44};
        if (canPlace(p, 70)) {
            wall(p, WallMat::Concrete);
        }
    }
}

void MapGenerator::cubicles(const IRect& in) {
    for (int y = in.y + 170; y + 20 < in.y + in.height - 150; y += range(230, 270)) {
        for (int x = in.x + 160; x + 170 < in.x + in.width - 150; x += range(260, 320)) {
            if (rand_.nextDouble() < 0.25) {
                continue;
            }
            IRect part = rand_.nextDouble() < 0.7 ? IRect{x, y, 170, 18} : IRect{x, y - 60, 18, 150};
            if (canPlace(part, 80)) {
                wall(part, WallMat::Plaster);
            }
        }
    }
    scatter(in, range(3, 5), kPillar, 110);
}

// ============================================================
// WALL RUNS
// ============================================================

void MapGenerator::wall(const IRect& r, WallMat m, uint8_t tint) {
    if (r.width <= 0 || r.height <= 0) {
        return;
    }
    L.walls.push_back(r);
    L.wallMat.push_back(m);
    L.wallTint.push_back(tint);
}

MapGenerator::Gap MapGenerator::randomGap(int a, int b, int width) {
    if (width < 0) {
        width = rand_.nextDouble() < 0.5 ? kDoorW : kOpenW;
    }
    int margin = width / 2 + 90;
    int lo = a + margin;
    int hi = b - margin;
    int pos = hi > lo ? lo + rand_.nextInt(hi - lo) : (a + b) / 2;
    return {pos, width, width == kDoorW};
}

void MapGenerator::runX(int x0, int x1, int y, int t, WallMat m, std::vector<Gap> gaps) {
    std::sort(gaps.begin(), gaps.end(), [](const Gap& a, const Gap& b) { return a.pos < b.pos; });
    int cur = x0;
    for (const Gap& g : gaps) {
        int gs = g.pos - g.width / 2;
        int ge = gs + g.width;
        if (gs < cur || ge > x1) {
            continue;
        }
        if (gs - cur >= 12) {
            wall({cur, y, gs - cur, t}, m);
        }
        addOpening(g, g.pos, y + t / 2.0, true, t);
        if (g.door) {
            L.doors.emplace_back(gs, y - 6, g.width, t + 12, 120, 0);
        }
        cur = ge;
    }
    if (x1 - cur >= 12) {
        wall({cur, y, x1 - cur, t}, m);
    }
}

void MapGenerator::runY(int y0, int y1, int x, int t, WallMat m, std::vector<Gap> gaps) {
    std::sort(gaps.begin(), gaps.end(), [](const Gap& a, const Gap& b) { return a.pos < b.pos; });
    int cur = y0;
    for (const Gap& g : gaps) {
        int gs = g.pos - g.width / 2;
        int ge = gs + g.width;
        if (gs < cur || ge > y1) {
            continue;
        }
        if (gs - cur >= 12) {
            wall({x, cur, t, gs - cur}, m);
        }
        addOpening(g, x + t / 2.0, g.pos, false, t);
        if (g.door) {
            L.doors.emplace_back(x - 6, gs, t + 12, g.width, 0, 120);
        }
        cur = ge;
    }
    if (y1 - cur >= 12) {
        wall({x, cur, t, y1 - cur}, m);
    }
}

void MapGenerator::addOpening(const Gap& g, double cx, double cy, bool alongX, int t) {
    openings_.push_back({cx, cy, alongX, g.width / 2});
    L.chokepoints.push_back({cx, cy});
    // Keep both approaches clear of cover.
    const int reach = 170;
    if (alongX) {
        reserved_.push_back({static_cast<int>(cx) - g.width / 2 - 30, static_cast<int>(cy) - t / 2 - reach,
                             g.width + 60, t + 2 * reach});
    } else {
        reserved_.push_back({static_cast<int>(cx) - t / 2 - reach, static_cast<int>(cy) - g.width / 2 - 30,
                             t + 2 * reach, g.width + 60});
    }
}

// ============================================================
// COVER
// ============================================================

bool MapGenerator::canPlace(const IRect& r, int clearance) const {
    IRect e{r.x - clearance, r.y - clearance, r.width + 2 * clearance, r.height + 2 * clearance};
    if (e.x < kBorder || e.y < kBorder || e.x + e.width > MAP_W - kBorder || e.y + e.height > MAP_H - kBorder) {
        return false;
    }
    for (const IRect& w : L.walls) {
        if (w.intersects(e)) {
            return false;
        }
    }
    for (const Door& d : L.doors) {
        if (d.rect().intersects(e)) {
            return false;
        }
    }
    for (const IRect& res : reserved_) {
        if (res.intersects(r)) {
            return false;
        }
    }
    // Never block the player's insertion point.
    IRect spawnClear{static_cast<int>(L.spawn.x) - 150, static_cast<int>(L.spawn.y) - 150, 300, 300};
    return !(L.spawn.x > 0 && spawnClear.intersects(r));
}

bool MapGenerator::placeCover(int kind, int x, int y, int clearance) {
    switch (kind) {
        case kCrates: {
            int s = range(72, 96);
            int pattern = rand_.nextInt(4);  // single, pair, L, 2x2
            int cw = pattern == 0 ? s : 2 * s;
            int ch = pattern >= 2 ? 2 * s : s;
            if (!canPlace({x, y, cw, ch}, clearance)) {
                return false;
            }
            wall({x, y, s, s}, WallMat::Crate);
            if (pattern >= 1) {
                wall({x + s, y, s, s}, WallMat::Crate);
            }
            if (pattern >= 2) {
                wall({x, y + s, s, s}, WallMat::Crate);
            }
            if (pattern == 3) {
                wall({x + s, y + s, s, s}, WallMat::Crate);
            }
            return true;
        }
        case kContainer: {
            bool horiz = rand_.nextBoolean();
            int len = range(220, 280);
            IRect r = horiz ? IRect{x, y, len, 92} : IRect{x, y, 92, len};
            if (!canPlace(r, clearance)) {
                return false;
            }
            wall(r, WallMat::Container, static_cast<uint8_t>(rand_.nextInt(kTintCount)));
            return true;
        }
        case kPillar: {
            IRect r{x, y, 56, 56};
            if (!canPlace(r, clearance)) {
                return false;
            }
            wall(r, WallMat::Concrete);
            return true;
        }
        default: {
            bool horiz = rand_.nextBoolean();
            IRect r = horiz ? IRect{x, y, 150, 40} : IRect{x, y, 40, 150};
            if (!canPlace(r, clearance)) {
                return false;
            }
            wall(r, WallMat::Concrete);
            return true;
        }
    }
}

int MapGenerator::scatter(const IRect& area, int count, int kinds, int clearance) {
    std::vector<int> pool;
    for (int k : {kCrates, kContainer, kPillar, kBarrier}) {
        if (kinds & k) {
            pool.push_back(k);
        }
    }
    int placed = 0;
    for (int attempt = 0; attempt < count * 30 && placed < count && !pool.empty(); attempt++) {
        int kind = pool[rand_.nextInt(static_cast<int>(pool.size()))];
        int x = area.x + rand_.nextInt(std::max(1, area.width - 120));
        int y = area.y + rand_.nextInt(std::max(1, area.height - 120));
        if (placeCover(kind, x, y, clearance)) {
            placed++;
        }
    }
    return placed;
}
