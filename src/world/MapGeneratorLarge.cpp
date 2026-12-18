#include <algorithm>
#include <cmath>
#include <vector>

#include "core/Config.h"
#include "world/MapGenerator.h"

// ============================================================
// THE LARGE MAPS
// ============================================================
//
// Four bigger maps, each with its own look and its own way of being played:
//
//   HARBOR     7200 x 4800   container yard, two warehouses and a dock office on a quay
//                            with piers, a ship and the water
//   ESTATE     7200 x 5400   walled grounds: a gatehouse, gardens with a hedge maze and
//                            guest houses, and the manor (two floors and a basement)
//   REFINERY   7200 x 4800   a tank farm, pipe racks and a dense process area full of
//                            explosive drums, and a control building with a bunker
//   BORDER     9600 x 3600   a long crossing: checkpoint, village street, fortified compound
//
// Each is laid out in three sections along its length with a wall and a gate between them.

using cfg::kPi;

namespace {

constexpr int kBorder = 30;
constexpr int kDividerT = 40;
enum Side { kTop = 1, kBottom = 2, kLeft = 4, kRight = 8 };

} // namespace

// A wall across the map with a gate in it: (x0, y0)-(x1, y1) is vertical or horizontal; gatePos is the
// coordinate of the gate along it.
int MapGenerator::divider(int x0, int y0, int x1, int y1, int gatePos, WallMat m) {
    // #774: runX / runY drop a gap that does not fit inside the run, silently. The gate is kept inside the wall (with
    // a short stub of wall each side), and the index returned is the door this call added, or -1 if none was: the
    // last door in the list used to be returned regardless, so a gate near an end sealed some other door as the
    // stage gate while this wall stayed solid.
    constexpr int kGate = 120, kStub = 20;
    const int a = x0 == x1 ? std::min(y0, y1) : std::min(x0, x1), b = x0 == x1 ? std::max(y0, y1) : std::max(x0, x1);
    if (b - a >= kGate + 2 * kStub) {
        gatePos = std::clamp(gatePos, a + kGate / 2 + kStub, b - kGate / 2 - kStub);
    }
    const size_t before = L.doors.size();
    if (x0 == x1) {
        runY(y0, y1, x0 - kDividerT / 2, kDividerT, m, {{gatePos, kGate, true}});
    } else {
        runX(x0, x1, y0 - kDividerT / 2, kDividerT, m, {{gatePos, kGate, true}});
    }
    return L.doors.size() > before ? static_cast<int>(L.doors.size()) - 1 : -1;
}

// A hedge maze: a perfect maze (one way between any two cells) of tall hedges, with an entrance on the
// west side and one on the east.
void MapGenerator::hedgeMaze(const IRect& a) {
    const int cell = 190, t = 36;
    const int cols = std::max(2, a.width / cell), rows = std::max(2, a.height / cell);
    std::vector<uint8_t> seen(static_cast<size_t>(cols) * rows, 0);
    // east[i] / south[i]: is there a hedge on that side of cell i?
    std::vector<uint8_t> east(seen.size(), 1), south(seen.size(), 1);
    std::vector<int> stack;
    auto at = [&](int c, int r) { return static_cast<size_t>(r) * cols + c; };
    int c0 = 0, r0 = rand_.nextInt(rows);
    seen[at(c0, r0)] = 1;
    stack.push_back(static_cast<int>(at(c0, r0)));
    while (!stack.empty()) {
        const int cur = stack.back();
        const int c = cur % cols, r = cur / cols;
        int options[4][2];
        int n = 0;
        const int dc[4] = {1, -1, 0, 0}, dr[4] = {0, 0, 1, -1};
        for (int d = 0; d < 4; d++) {
            const int nc = c + dc[d], nr = r + dr[d];
            if (nc >= 0 && nc < cols && nr >= 0 && nr < rows && !seen[at(nc, nr)]) {
                options[n][0] = nc;
                options[n][1] = nr;
                n++;
            }
        }
        if (n == 0) {
            stack.pop_back();
            continue;
        }
        const int pick = rand_.nextInt(n);
        const int nc = options[pick][0], nr = options[pick][1];
        if (nc == c + 1) east[at(c, r)] = 0;
        else if (nc == c - 1) east[at(nc, nr)] = 0;
        else if (nr == r + 1) south[at(c, r)] = 0;
        else south[at(nc, nr)] = 0;
        seen[at(nc, nr)] = 1;
        stack.push_back(static_cast<int>(at(nc, nr)));
    }
    const int ox = a.x + (a.width - cols * cell) / 2, oy = a.y + (a.height - rows * cell) / 2;
    const int enterRow = rand_.nextInt(rows), exitRow = rand_.nextInt(rows);
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            const int x = ox + c * cell, y = oy + r * cell;
            if (east[at(c, r)] && !(c == cols - 1 && r == exitRow)) {
                wall({x + cell - t / 2, y, t, cell + t / 2}, WallMat::Hedge, 0, 1.0f);
            }
            if (south[at(c, r)]) {
                wall({x, y + cell - t / 2, cell, t}, WallMat::Hedge, 0, 1.0f);
            }
        }
    }
    // The outer ring (north and west sides), open at the entrances.
    wall({ox, oy - t / 2, cols * cell, t}, WallMat::Hedge, 0, 1.0f);
    for (int r = 0; r < rows; r++) {
        if (r != enterRow) {
            wall({ox - t / 2, oy + r * cell, t, cell}, WallMat::Hedge, 0, 1.0f);
        }
    }
    L.zones.push_back({{ox, oy, cols * cell, rows * cell}, ZoneType::Courtyard});
    reserved_.push_back({ox - 100, oy - 100, cols * cell + 200, rows * cell + 200});
}

// ------------------------------------------------------------
// HARBOR
// ------------------------------------------------------------

void MapGenerator::buildHarbor() {
    L.baseZone = ZoneType::Yard;
    L.spawn = {260, 900};
    const int quayY = mapH_ - 1000;

    // Quay paving and the water, with three piers jutting out.
    L.zones.push_back({{kBorder, quayY - 80, mapW_ - 2 * kBorder, mapH_ - kBorder - quayY + 80}, ZoneType::Courtyard});
    const int pierW = 420;
    const int pierX[3] = {1300 + range(-150, 150), 3600 + range(-200, 200), 5800 + range(-200, 200)};
    int cur = kBorder;
    for (int i = 0; i <= 3; i++) {
        const int end = i < 3 ? pierX[i] : mapW_ - kBorder;
        if (end > cur) {
            wall({cur, quayY + 90, end - cur, mapH_ - kBorder - quayY - 90}, WallMat::Water, 0, 0.05f);
        }
        if (i < 3) {
            cur = pierX[i] + pierW;
            // Bollards and a hazard-striped end on each pier.
            paintRect({pierX[i], mapH_ - kBorder - 70, pierW, 60}, kPaintHazard);
            placeCover(kBarrel, pierX[i] + 30, quayY + 400, 40);
            placeCover(kContainer, pierX[i] + 60, quayY + 700 + range(0, 400), 40);
        }
    }
    paintRect({kBorder + 60, quayY + 20, mapW_ - 2 * kBorder - 120, 28}, kPaintYellow);
    // Ships tied up between the piers: big hulls of steel, solid cover over the water.
    for (int i = 0; i < 2; i++) {
        const int x0 = pierX[i] + pierW + 80;
        const int x1 = pierX[i + 1] - 80;
        if (x1 - x0 > 600) {
            wall({x0, quayY + 260, x1 - x0, 440}, WallMat::Container, static_cast<uint8_t>(range(0, 4)), 1.0f);
            wall({x0 + 120, quayY + 140, std::min(500, x1 - x0 - 240), 120}, WallMat::Container, 0, 0.72f);   // the bridge
        }
    }
    // Cranes: pairs of legs along the quay.
    for (int x = 700; x < mapW_ - 700; x += range(1000, 1300)) {
        wall({x, quayY - 260, 80, 80}, WallMat::Concrete, 0, 1.0f);
        wall({x + 360, quayY - 260, 80, 80}, WallMat::Concrete, 0, 1.0f);
    }

    // West: the container yard, in rows with lanes between.
    const IRect yard{kBorder + 160, 260, 2500, quayY - 600};
    L.zones.push_back({yard, ZoneType::Yard});
    for (int row = 0; row < 4; row++) {
        const int y = yard.y + 160 + row * (yard.height - 360) / 3;
        for (int x = yard.x + range(60, 200); x + 280 < yard.x + yard.width; x += range(380, 520)) {
            placeCover(kContainer, x, y + range(-30, 30), 80);
        }
    }
    scatter(yard, 8, kCrates | kBoxes | kBarrel, 90);
    paintRect({yard.x, yard.y + yard.height / 2, yard.width, 16}, kPaintYellow);

    // Centre: two warehouses with racks.
    const int wx = 3050 + range(-60, 60);
    for (int k = 0; k < 2; k++) {
        const IRect hall{wx, 420 + k * 1450, 1700 + range(-100, 100), 1100};
        building(hall, WallMat::Brick, WallMat::Plaster, ZoneType::Warehouse, 0, kLeft | kRight | kTop | kBottom, 3, false);
        warehouseRacks({hall.x + 34, hall.y + 34, hall.width - 68, hall.height - 68});
    }
    scatter({wx, quayY - 900, 1800, 700}, 6, kCrates | kBoxes | kCar, 90);

    // East: the dock office (rooms, a second floor, a basement) and a customs shed.
    const IRect office{5500, 420, 1500, 1300};
    building(office, WallMat::Concrete, WallMat::Plaster, ZoneType::Interior, 300, kLeft | kBottom | kTop, 3);
    featured_ = office;
    const IRect shed{5500, 2050, 1500, 800};
    building(shed, WallMat::Brick, WallMat::Plaster, ZoneType::Warehouse, 0, kLeft | kTop | kBottom, 2, false);
    scatter({shed.x + 60, shed.y + 60, shed.width - 120, shed.height - 120}, 6, kCrates | kBoxes, 60);

    // Along the quay and between: vehicles, drums, lamps.
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, quayY - kBorder}, 14, kCar | kBarrier | kSandbags, 90);
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, quayY}, 14, kLamp, 60);
    scatter({kBorder, quayY - 500, mapW_ - 2 * kBorder, 500}, 10, kBarrel | kDumpster | kBoxes, 80);
    stains({kBorder, kBorder, mapW_ - 2 * kBorder, quayY}, 40);

    // Gates between the three sections: west yard | warehouses | office.
    const int g1 = divider(2850, kBorder, 2850, mapH_ - kBorder, 700 + range(-100, 300));
    const int g2 = divider(5300, kBorder, 5300, mapH_ - kBorder, 2200 + range(-300, 300));
    addStage({kBorder, kBorder, 2850 - kBorder, mapH_ - 2 * kBorder}, "SECURE THE CONTAINER YARD", g1);
    addStage({2870, kBorder, 5280 - 2870, mapH_ - 2 * kBorder}, "CLEAR THE WAREHOUSES", g2);
    addStage({5320, kBorder, mapW_ - 5320 - kBorder, mapH_ - 2 * kBorder}, "TAKE THE DOCK OFFICE", -1);
    L.extraction = {pierX[2] + pierW / 2.0, mapH_ - 260.0};
}

// ------------------------------------------------------------
// ESTATE
// ------------------------------------------------------------

void MapGenerator::buildEstate() {
    L.baseZone = ZoneType::Courtyard;
    L.spawn = {mapW_ / 2.0 + 300, mapH_ - 330.0};
    const int in = 170;
    const IRect estate{in, in, mapW_ - 2 * in, mapH_ - 2 * in};

    // The estate wall, with the front gate in the south side.
    runX(estate.x, estate.x + estate.width, estate.y, 40, WallMat::Concrete, {});
    runX(estate.x, estate.x + estate.width, estate.y + estate.height - 40, 40, WallMat::Concrete,
         {{mapW_ / 2, 260, false}});
    runY(estate.y + 40, estate.y + estate.height - 40, estate.x, 40, WallMat::Concrete, {});
    runY(estate.y + 40, estate.y + estate.height - 40, estate.x + estate.width - 40, 40, WallMat::Concrete, {});

    // The drive from the gate to the manor.
    L.zones.push_back({{mapW_ / 2 - 150, 1900, 300, mapH_ - 1900 - in}, ZoneType::Street});
    dashedLine(mapW_ / 2, 1950, mapW_ / 2, mapH_ - in - 60, 70, 90, kPaintYellow);
    reserved_.push_back({mapW_ / 2 - 190, 1850, 380, mapH_ - 1850 - in});

    // The manor.
    const IRect manor{mapW_ / 2 - 1300, 420, 2600, 1400};
    building(manor, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, 330, kBottom | kLeft | kRight, 4);
    featured_ = manor;
    // The fountain court in front: four pillars round a basin.
    const int fx = mapW_ / 2 - 250, fy = 2040;
    placeCover(kBarrier, fx + 120, fy + 20, 20);
    for (int k = 0; k < 4; k++) {
        placeCover(kPillar, fx + (k % 2 ? 330 : 60), fy + (k / 2 ? 190 : -90), 20);
    }

    // Guest houses either side of the manor, a garage block, the gatehouse.
    for (int side = 0; side < 2; side++) {
        const IRect gh{side ? mapW_ - 1700 : 750, 1050, 880, 700};
        building(gh, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, 260, kBottom | kLeft | kRight | kTop, 2);
    }
    const IRect garage{500, 2750, 1700, 560};
    building(garage, WallMat::Concrete, WallMat::Plaster, ZoneType::Warehouse, 0, kTop | kRight, 2, false);
    sheds_.back().cars = true;   // (its cars are parked in it on purpose)
    placeCover(kCar, garage.x + 120, garage.y + 100, 20);
    placeCover(kCar, garage.x + 560, garage.y + 100, 20);
    placeCover(kCar, garage.x + 1000, garage.y + 100, 20);
    // (Its top wall is kept 140 clear of the divider at y 4400: built flush under it, its doorways opened onto the
    // divider's concrete.)
    const IRect gate{mapW_ / 2 - 1100, mapH_ - 840, 760, 520};
    building(gate, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, 0, kTop | kRight, 2, false);

    // The hedge maze in the east garden; lawns and planters elsewhere.
    hedgeMaze({4350, 2550, 2300, 1700});
    scatter({estate.x + 100, 2400, 3500, 1900}, 10, kPlanter | kHedge | kBoxes, 90);
    scatter({estate.x + 100, 1900, estate.width - 200, mapH_ - 2200}, 12, kLamp, 60);
    scatter({estate.x + 100, estate.y + 100, estate.width - 200, 300}, 6, kHedge, 80);

    // Sections: gate and drive (south) | gardens | the manor (north), with a wall and gate between them.
    const int g1 = divider(estate.x + 40, 4400, estate.x + estate.width - 40, 4400, mapW_ / 2);
    const int g2 = divider(estate.x + 40, 2330, estate.x + estate.width - 40, 2330, mapW_ / 2);
    addStage({estate.x, 4420, estate.width, mapH_ - 4420 - 40}, "SECURE THE GATE", g1);
    addStage({estate.x, 2350, estate.width, 4380 - 2350}, "CLEAR THE GARDENS", g2);
    addStage({estate.x, kBorder, estate.width, 2310 - kBorder}, "TAKE THE MANOR", -1);
    L.extraction = {mapW_ / 2.0, manor.y + manor.height / 2.0};
}

// ------------------------------------------------------------
// REFINERY
// ------------------------------------------------------------

void MapGenerator::buildRefinery() {
    L.baseZone = ZoneType::Yard;
    L.spawn = {260, mapH_ / 2.0};

    // West: the tank farm. Big round tanks (square here), each ringed by a low bund wall.
    const IRect farm{kBorder + 180, 300, 2000, mapH_ - 600};
    L.zones.push_back({farm, ZoneType::Yard});
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 2; c++) {
            const int tx = farm.x + 150 + c * 950, ty = farm.y + 150 + r * 1250;
            wall({tx + 150, ty + 150, 480, 480}, WallMat::Concrete, 0, 1.0f);   // the tank
            const int bx = tx, by = ty, bs = 780;
            // The bund: low walls round it, open on two sides to walk through.
            wall({bx, by, bs, 36}, WallMat::Barrier, 0, 0.3f);
            wall({bx, by + bs - 36, bs / 2 - 70, 36}, WallMat::Barrier, 0, 0.3f);
            wall({bx + bs / 2 + 70, by + bs - 36, bs / 2 - 70, 36}, WallMat::Barrier, 0, 0.3f);
            wall({bx, by + 36, 36, bs / 2 - 100}, WallMat::Barrier, 0, 0.3f);
            wall({bx + bs - 36, by + 36, 36, bs - 72}, WallMat::Barrier, 0, 0.3f);
            paintRect({bx + 40, by + 40, bs - 80, bs - 80}, kPaintStain);
        }
    }
    scatter(farm, 10, kBarrel | kBoxes | kLamp, 80);

    // Centre: pipe racks, reactors and drums in dense clusters.
    const IRect plant{2650, 300, 2800, mapH_ - 600};
    L.zones.push_back({plant, ZoneType::Warehouse});   // gantries overhead: a dark roof of pipework
    for (int k = 0; k < 4; k++) {
        const int y = plant.y + 220 + k * 1000;
        for (int seg = 0; seg < 3; seg++) {
            const int x0 = plant.x + 100 + seg * 900;
            wall({x0, y, 700, 30}, WallMat::Rack, 0, 0.55f);                          // a run of pipes
        }
    }
    for (int i = 0; i < 9; i++) {
        placeCover(kPillar, plant.x + 200 + (i % 3) * 880 + range(-80, 80), plant.y + 450 + (i / 3) * 1000 + range(-80, 80), 120);
    }
    for (int i = 0; i < 14; i++) {
        // Clusters of three drums; the red ones go up.
        const int x = plant.x + 150 + rand_.nextInt(plant.width - 400);
        const int y = plant.y + 150 + rand_.nextInt(plant.height - 400);
        for (int d = 0; d < 3; d++) {
            const IRect r{x + d * 54, y + (d == 1 ? 40 : 0), 48, 48};
            if (canPlace(r, 60)) {
                wall(r, WallMat::Barrel, static_cast<uint8_t>(rand_.nextDouble() < 0.5 ? 0 : range(1, 4)), 0.3f);
            }
        }
    }
    for (int k = 0; k < 3; k++) {
        const IRect pump{plant.x + 300 + k * 900, plant.y + plant.height / 2 - 150 + range(-80, 80), 460, 360};
        if (canPlace(pump, 60)) {
            building(pump, WallMat::Brick, WallMat::Plaster, ZoneType::Warehouse, 0, kTop | kBottom | kLeft | kRight, 2, false);
        }
    }
    scatter(plant, 8, kContainer | kCrates | kDumpster, 90);

    // East: the control building with its bunker.
    const IRect control{5800, 1300, 1150, 1500};
    building(control, WallMat::Concrete, WallMat::Plaster, ZoneType::Interior, 300, kLeft | kTop | kBottom, 3);
    featured_ = control;
    scatter({5650, 300, 1250, 900}, 6, kBarrier | kSandbags | kCar, 80);
    scatter({5650, 3000, 1250, 1300}, 6, kBarrier | kSandbags | kDumpster, 80);
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 14, kLamp, 60);
    stains({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 60);

    // Sections: tank farm | process plant | control building.
    const int g1 = divider(2480, kBorder, 2480, mapH_ - kBorder, mapH_ / 2 + range(-500, 500));
    const int g2 = divider(5560, kBorder, 5560, mapH_ - kBorder, mapH_ / 2 + range(-500, 500));
    addStage({kBorder, kBorder, 2460 - kBorder, mapH_ - 2 * kBorder}, "CLEAR THE TANK FARM", g1);
    addStage({2500, kBorder, 5540 - 2500, mapH_ - 2 * kBorder}, "SECURE THE PROCESS PLANT", g2);
    addStage({5580, kBorder, mapW_ - 5580 - kBorder, mapH_ - 2 * kBorder}, "TAKE THE CONTROL BUILDING", -1);
    L.extraction = {control.x + control.width / 2.0, control.y + control.height / 2.0};
}

// ------------------------------------------------------------
// BORDER
// ------------------------------------------------------------

void MapGenerator::buildBorder() {
    L.baseZone = ZoneType::Street;
    L.spawn = {260, mapH_ / 2.0};
    everyBuildingHasUpper_ = true;
    const int midY = mapH_ / 2;

    // The road, end to end.
    dashedLine(kBorder + 60, midY, mapW_ - kBorder - 60, midY, 90, 110, kPaintWhite);
    stains({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 60);

    // ---- section 1: the checkpoint ----
    const IRect post{kBorder + 100, kBorder + 100, 2500, mapH_ - 2 * kBorder - 200};
    L.zones.push_back({post, ZoneType::Street});
    for (int k = 0; k < 5; k++) {   // chicanes of concrete barriers across the road
        const int x = 520 + k * 420;
        const bool low = k % 2 == 0;
        wall({x, kBorder + 100, 46, low ? 1150 : 1000}, WallMat::Barrier, 0, 0.3f);
        wall({x + 210, mapH_ - kBorder - 100 - (low ? 1000 : 1150), 46, low ? 1000 : 1150}, WallMat::Barrier, 0, 0.3f);
    }
    // Sandbag nests and tall concrete blocks to fight from, spread through the whole checkpoint.
    for (int k = 0; k < 8; k++) {
        const int x = 450 + k * 270 + range(-40, 40);
        const int y = midY + (k % 2 ? 1 : -1) * range(160, 520);
        placeCover(kSandbags, x, y, 40);
        placeCover(rand_.nextBoolean() ? kCrates : kBarrier, x + range(-120, 120), y + (k % 2 ? 160 : -160), 40);
    }
    for (int k = 0; k < 6; k++) {
        placeCover(kContainer, 500 + k * 400 + range(-60, 60), (k % 2 ? midY + 620 : midY - 760) + range(-60, 60), 50);
    }
    for (int s = 0; s < 3; s++) {   // guard booths
        const IRect booth{1100 + s * 600, midY - 120 + (s % 2 ? 380 : -540), 300, 260};
        building(booth, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, 0, kLeft | kRight | kTop | kBottom, 1, false);
    }
    scatter(post, 22, kCar | kSandbags | kBarrier | kCrates, 60);
    scatter(post, 6, kLamp, 60);
    scatter(post, 12, kBarrel | kBoxes | kCrates | kDumpster, 50);

    // ---- section 2: the village ----
    const int vx0 = 2950, vx1 = 6100;
    L.zones.push_back({{vx0, kBorder, vx1 - vx0, mapH_ - 2 * kBorder}, ZoneType::Street});
    for (int row = 0; row < 2; row++) {
        int x = vx0 + 100;
        while (x + 520 < vx1 - 60) {
            const int w = std::min(vx1 - 60 - x, range(560, 900));
            const int h = range(820, 1000);
            const IRect b{x, row == 0 ? 260 : mapH_ - 260 - h, w, h};
            shapedBuilding(b, WallMat::Brick, WallMat::Plaster, range(250, 300),
                     row == 0 ? (kBottom | kLeft | kRight) : (kTop | kLeft | kRight), 3);
            x += w + range(110, 200);
        }
    }
    // The square in the middle of the village.
    const int sqx = (vx0 + vx1) / 2;
    L.zones.push_back({{sqx - 480, midY - 400, 960, 800}, ZoneType::Courtyard});
    placeCover(kBarrier, sqx - 75, midY - 20, 20);
    for (int k = 0; k < 4; k++) {
        placeCover(kPillar, sqx + (k % 2 ? 140 : -196), midY + (k / 2 ? 120 : -176), 20);
    }
    scatter({vx0, midY - 400, vx1 - vx0, 800}, 12, kCar | kCrates | kBoxes | kPlanter, 90);
    scatter({vx0, kBorder, vx1 - vx0, mapH_ - 2 * kBorder}, 8, kLamp, 60);

    // ---- section 3: the compound ----
    const IRect comp{6350, 260, mapW_ - 6350 - 260, mapH_ - 520};
    L.zones.push_back({comp, ZoneType::Yard});
    runY(comp.y, comp.y + comp.height, comp.x, 40, WallMat::Concrete, {{midY + range(-200, 200), 240, false}});   // the gate
    runY(comp.y, comp.y + comp.height, comp.x + comp.width - 40, 40, WallMat::Concrete, {});
    runX(comp.x, comp.x + comp.width, comp.y, 40, WallMat::Concrete, {});
    runX(comp.x, comp.x + comp.width, comp.y + comp.height - 40, 40, WallMat::Concrete, {});
    const IRect bunker{comp.x + comp.width - 1500, midY - 520, 1250, 1040};
    building(bunker, WallMat::Concrete, WallMat::Concrete, ZoneType::Interior, 300, kLeft | kTop | kBottom, 3);
    featured_ = bunker;
    for (int k = 0; k < 2; k++) {
        const IRect barracks{comp.x + 250, k == 0 ? comp.y + 220 : comp.y + comp.height - 100 - 640, 1400, 640};   // both clear of the bunker
        building(barracks, WallMat::Concrete, WallMat::Plaster, ZoneType::Interior, 260, kBottom | kTop | kRight | kLeft, 3);
    }
    scatter(comp, 12, kSandbags | kBarrier | kCrates, 90);
    scatter(comp, 6, kBarrel | kDumpster | kBoxes, 80);
    for (int k = 0; k < 4; k++) {   // watchtowers
        wall({comp.x + 80 + (k % 2) * (comp.width - 220), comp.y + 80 + (k / 2) * (comp.height - 220), 90, 90}, WallMat::Concrete, 0, 1.0f);
    }

    // Sections: checkpoint | village | compound.
    const int g1 = divider(2800, kBorder, 2800, mapH_ - kBorder, midY + range(-300, 300));
    const int g2 = divider(6200, kBorder, 6200, mapH_ - kBorder, midY + range(-300, 300));
    addStage({kBorder, kBorder, 2780 - kBorder, mapH_ - 2 * kBorder}, "BREAK THE CHECKPOINT", g1);
    addStage({2820, kBorder, 6180 - 2820, mapH_ - 2 * kBorder}, "CLEAR THE VILLAGE", g2);
    addStage({6220, kBorder, mapW_ - 6220 - kBorder, mapH_ - 2 * kBorder}, "STORM THE COMPOUND", -1);
    L.extraction = {bunker.x + bunker.width / 2.0, bunker.y + bunker.height / 2.0};
}
