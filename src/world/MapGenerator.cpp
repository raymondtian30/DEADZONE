#include "world/MapGenerator.h"

#include <algorithm>
#include <optional>
#include <cmath>

#include "core/Config.h"

using cfg::MAP_H;
using cfg::MAP_W;

namespace {

// Takes out every wall i (with its material, tint and height) for which drop(i) holds, keeping the others in order.
template <class Drop> void eraseWallsIf(MapLayout& L, Drop drop) {
    size_t out = 0;
    for (size_t i = 0; i < L.walls.size(); i++) {
        if (drop(i)) {
            continue;
        }
        L.walls[out] = L.walls[i];
        L.wallMat[out] = L.wallMat[i];
        L.wallTint[out] = L.wallTint[i];
        L.wallHeight[out] = L.wallHeight[i];
        out++;
    }
    L.walls.resize(out);
    L.wallMat.resize(out);
    L.wallTint.resize(out);
    L.wallHeight.resize(out);
}

// Whether box e overlaps any wall or door of the layout.
bool touchesWallOrDoor(const MapLayout& L, const IRect& e) {
    for (const IRect& w : L.walls) {
        if (w.intersects(e)) {
            return true;
        }
    }
    for (const Door& d : L.doors) {
        if (d.rect().intersects(e)) {
            return true;
        }
    }
    return false;
}

constexpr int kBorder = 30;
// The seed of a thing's own random stream, from where it stands (see the rule above furnishRooms).
static uint64_t ownSeed(const IRect& r) {
    return static_cast<uint64_t>(r.x) * 73856093ull ^ static_cast<uint64_t>(r.y) * 19349663ull
            ^ static_cast<uint64_t>(r.width) * 83492791ull ^ static_cast<uint64_t>(r.height) * 2971215073ull;
}
constexpr int kOuterT = 30;
constexpr int kInnerT = 22;
constexpr int kDoorReserve = 135;
constexpr int kOpenW = 170;
constexpr int kTintCount = 5;

const char* const kLayoutNames[MapGenerator::kLayoutCount] = {
        "COMPOUND", "WAREHOUSE", "OFFICE", "TOWN", "HARBOR", "ESTATE", "REFINERY", "BORDER", "COMPLEX"};

enum Side { kTop = 1, kBottom = 2, kLeft = 4, kRight = 8 };

} // namespace

int MapGenerator::snapGapPos(int pos, int width) {
    const int cell = 40;   // NavGrid::CELL (the world library does not depend on ai/)
    const int pad = (width % cell) / 2;   // margin each side of the whole cells
    const int start = pos - width / 2 + pad;   // where the first whole cell should begin
    const int down = ((start % cell) + cell) % cell;
    return down <= cell / 2 ? pos - down : pos + (cell - down);
}

// Reserve a wide approach while drawing the plan, then extend the jambs to fit the actual door.
// Doing this after the outdoor offset preserves the seeded layout and aligns to the final nav grid.
static void fitDoors(MapLayout& m) {
    for (Door& d : m.doors) {
        const bool horizontal = d.w > d.h;
        const int start = horizontal ? d.x : d.y;
        const int span = horizontal ? d.w : d.h;
        if (span != kDoorReserve) continue;  // stage gates
        const int across = horizontal ? d.y : d.x;
        const int depth = horizontal ? d.h : d.w;
        const int width = depth == kInnerT ? MapGenerator::kDoorW : MapGenerator::kDoubleDoorW;
        const int mid = width >= 80 ? start + span / 2 : MapGenerator::snapGapPos(start + span / 2, width);
        const int left = std::max(start, std::min(start + span - width, mid - width / 2));
        const int right = left + width;
        auto jamb = [&](int a, int b) {
            if (b <= a) return;
            for (IRect& wall : m.walls) {
                if ((horizontal ? wall.y : wall.x) != across || (horizontal ? wall.height : wall.width) != depth) continue;
                int& pos = horizontal ? wall.x : wall.y;
                int& len = horizontal ? wall.width : wall.height;
                if (pos + len == a) { len += b - a; return; }
                if (pos == b) { pos = a; len += b - a; return; }
            }
            m.walls.push_back(horizontal ? IRect{a, across, b - a, depth} : IRect{across, a, depth, b - a});
            m.wallMat.push_back(WallMat::Concrete);
            m.wallTint.push_back(0);
            m.wallHeight.push_back(1.0f);
        };
        jamb(start, left);
        jamb(right, start + span);
        (horizontal ? d.x : d.y) = left;
        (horizontal ? d.w : d.h) = width;
        (horizontal ? d.slideX : d.slideY) = width;
    }
}

MapLayout MapGenerator::generate(Rng& rand, int layout) {
    MapGenerator gen(rand);
    if (layout < 0 || layout >= kLayoutCount) {
        layout = rand.nextInt(kLayoutCount);
    }
    gen.layout_ = layout;
    {
        Rng peek = rand;   // (a copy: the map's salt is read without moving the real stream)
        gen.salt_ = static_cast<uint64_t>(peek.nextInt(1 << 30)) << 30 ^ static_cast<uint64_t>(peek.nextInt(1 << 30));
    }
    gen.L.name = kLayoutNames[layout];
    gen.L.layout = layout;
    // The large maps are bigger than the standard 4800 x 3600.
    static const int kSizes[MapGenerator::kLayoutCount][2] = {
        {cfg::MAP_W, cfg::MAP_H}, {cfg::MAP_W, cfg::MAP_H}, {cfg::MAP_W, cfg::MAP_H}, {cfg::MAP_W, cfg::MAP_H},
        {7200, 4800}, {7200, 5400}, {7200, 4800}, {9600, 3600}, {cfg::MAP_W, cfg::MAP_H}};
    gen.mapW_ = kSizes[layout][0];
    gen.mapH_ = kSizes[layout][1];
    gen.L.paint.assign(static_cast<size_t>(gen.mapW_ / PAINT_CELL) * (gen.mapH_ / PAINT_CELL), kPaintNone);
    gen.border();
    switch (layout) {
        case 0: gen.buildCompound(); break;
        case 1: gen.buildWarehouse(); break;
        case 2: gen.buildOffice(); break;
        case 3: gen.buildTown(); break;
        case 4: gen.buildHarbor(); break;
        case 5: gen.buildEstate(); break;
        case 6: gen.buildRefinery(); break;
        case 7: gen.buildBorder(); break;
        default: gen.buildComplex(); break;
    }
    gen.tallCover();
    gen.furnishRooms();
    for (Door& d : gen.L.doors) {
        d.locked = rand.nextDouble() < 0.4;
    }
    gen.addOutside();
    gen.addFloors();
    gen.addGroundDetail();
    gen.L.width = gen.mapW_;
    gen.L.height = gen.mapH_;
    // The map's objective (the dock office, the manor, the control building, the bunker) is what its stage says.
    for (BuildingInfo& b : gen.buildings_) {
        if (gen.featured_.width > 0 && b.r.x == gen.featured_.x && b.r.y == gen.featured_.y) {
            b.kind = layout == 5 ? BuildingKind::House : BuildingKind::Office;
        }
    }
    gen.dropStreetPropsIndoors();
    if (refitUses) {
        gen.refitInteriors();
    }
    // Barricades: a share of the interior doors, picked by a hash of the door's place and the map's number (no draw
    // from the stream, so nothing else moves). Never near the start; doors break, so no route is ever cut.
    for (Door& d : gen.L.doors) {
        const double sx = d.centerX() - gen.L.spawn.x, sy = d.centerY() - gen.L.spawn.y;
        if (sx * sx + sy * sy < bal::BARRICADE_SPAWN_CLEAR * bal::BARRICADE_SPAWN_CLEAR) {
            continue;
        }
        uint64_t h = gen.salt_ ^ (static_cast<uint64_t>(static_cast<int>(d.x)) * 0x9E3779B97F4A7C15ull)
                ^ (static_cast<uint64_t>(static_cast<int>(d.y)) * 0xC2B2AE3D27D4EB4Full);
        h ^= h >> 29;
        h *= 0xBF58476D1CE4E5B9ull;
        h ^= h >> 32;
        d.barricaded = static_cast<double>(h % 10000) / 10000.0 < bal::BARRICADE_SHARE;
    }
    for (const BuildingInfo& b : gen.buildings_) {
        gen.L.buildings.push_back(b.r);
        gen.L.buildingLook.push_back(b.look);
        gen.L.buildingKind.push_back(static_cast<uint8_t>(b.kind));
        gen.L.buildingWing.push_back(b.wing ? 1 : 0);
    }
    fitDoors(gen.L);
    pruneDecor(gen.L);
    for (const std::shared_ptr<MapLayout>& f : gen.L.floors) {
        fitDoors(*f);
        pruneDecor(*f);
    }
    return gen.L;
}

// The street scatter covers the whole map, so a car, a lamp post or a dumpster could land in a building's hall.
// Take out every street prop that stands inside a building shell. Done last and without drawing a random number,
// so nothing else on the map moves.
void MapGenerator::dropStreetPropsIndoors() {
    eraseWallsIf(L, [&](size_t i) {
        const IRect& r = L.walls[i];
        const WallMat m = L.wallMat[i];
        bool indoors = false;
        if (m == WallMat::Lamp || m == WallMat::Car || m == WallMat::Dumpster || m == WallMat::Barrier
            || m == WallMat::Sandbag || m == WallMat::Hedge || m == WallMat::Container) {
            for (const BuildingInfo& b : buildings_) {
                indoors = indoors || b.r.contains(r.x + r.width / 2.0, r.y + r.height / 2.0);
            }
            for (const Shed& s : sheds_) {   // (a warehouse hall too: the scatter's cars and containers stay outside)
                indoors = indoors || (s.r.contains(r.x + r.width / 2.0, r.y + r.height / 2.0) && !(s.cars && m == WallMat::Car));
            }
        }
        return indoors;
    });
}

static std::vector<IRect> stairClearance(const IRect& r);   // (defined with the stairs below)

// The last step of a map: every building that is not an office gets its ground floor laid out again for its use.
// Its partitions, inner doors and openings, furniture and carpet are taken out (the shell with its entrances, and a
// staircase with its rails, stay), and new rooms are laid out round the stair hall, as big as the use wants, then
// furnished for it. All from the building's own stream: the main stream, and so the rest of the map, is untouched.
void MapGenerator::refitInteriors() {
    auto within = [](const IRect& q, const IRect& in) {
        return q.x >= in.x && q.y >= in.y && q.x + q.width <= in.x + in.width && q.y + q.height <= in.y + in.height;
    };
    const int pw = mapW_ / PAINT_CELL, ph = mapH_ / PAINT_CELL;
    for (const BuildingInfo& b : buildings_) {
        if (b.kind == BuildingKind::Office || b.minRoom <= 0) {
            continue;
        }
        const IRect in = b.in;
        // Out with the old rooms.
        eraseWallsIf(L, [&](size_t i) { return within(L.walls[i], in) && !(L.wallTint[i] & (kTintStep | kTintVoid)); });
        {
            // (A stage gate is never taken out, and the stages keep pointing at their gates.)
            std::vector<int> newIndex(L.doors.size(), -1);
            std::vector<Door> kept;
            for (size_t i = 0; i < L.doors.size(); i++) {
                bool gate = false;
                for (const Stage& st : L.stages) {
                    gate = gate || st.gate == static_cast<int>(i);
                }
                if (gate || !within(L.doors[i].rect(), in)) {
                    newIndex[i] = static_cast<int>(kept.size());
                    kept.push_back(L.doors[i]);
                }
            }
            for (Stage& st : L.stages) {
                if (st.gate >= 0) {
                    st.gate = newIndex[static_cast<size_t>(st.gate)];
                }
            }
            L.doors = std::move(kept);
        }
        L.arches.erase(std::remove_if(L.arches.begin(), L.arches.end(), [&](const IRect& a) { return within(a, in); }),
                       L.arches.end());
        L.decor.erase(std::remove_if(L.decor.begin(), L.decor.end(), [&](const Decor& d) { return within(d.r, in); }),
                      L.decor.end());
        L.chokepoints.erase(std::remove_if(L.chokepoints.begin(), L.chokepoints.end(),
                                           [&](const Vec2& c) { return in.contains(c.x, c.y); }),
                            L.chokepoints.end());
        openings_.erase(std::remove_if(openings_.begin(), openings_.end(),
                                       [&](const Opening& o) { return in.contains(o.x, o.y); }),
                        openings_.end());
        // The old rooms' doorway approaches go, and so does a keep-off round a whole area (the outside keeps off
        // the compound): inside, only the entrances' approaches and the stairs count. (All restored afterwards.)
        const std::vector<IRect> reservedAll = reserved_;
        reserved_.erase(std::remove_if(reserved_.begin(), reserved_.end(),
                                       [&](const IRect& q) {
                                           const bool covers = q.x <= b.r.x && q.y <= b.r.y && q.x + q.width >= b.r.x + b.r.width
                                                   && q.y + q.height >= b.r.y + b.r.height;
                                           return covers || in.contains(q.x + q.width / 2.0, q.y + q.height / 2.0);
                                       }),
                        reserved_.end());
        for (int cy = std::max(0, in.y / PAINT_CELL); cy < std::min(ph, (in.y + in.height) / PAINT_CELL + 1); cy++) {
            for (int cx = std::max(0, in.x / PAINT_CELL); cx < std::min(pw, (in.x + in.width) / PAINT_CELL + 1); cx++) {
                uint8_t& p = L.paint[static_cast<size_t>(cy) * pw + cx];
                if (p == kPaintCarpetBlue || p == kPaintCarpetSand || p == kPaintHazard) {
                    p = kPaintNone;
                }
            }
        }
        // The staircases stay, with their halls kept clear of new partitions and furniture.
        std::vector<const Stair*> flights;
        for (const Stair& st : L.stairs) {
            if (b.r.contains(st.rect.x + st.rect.width / 2.0, st.rect.y + st.rect.height / 2.0)) {
                flights.push_back(&st);
                const IRect& sr = st.rect;
                const bool alongX = sr.width > sr.height;
                halls_.push_back(alongX ? IRect{sr.x - 115, sr.y - 75, sr.width + 230, sr.height + 150}
                                        : IRect{sr.x - 75, sr.y - 115, sr.width + 150, sr.height + 230});
                reserved_.push_back({sr.x - 30, sr.y - 30, sr.width + 60, sr.height + 60});
                for (const IRect& c : stairClearance(sr)) {
                    reserved_.push_back(c);
                }
            }
        }
        // In with the new: big rooms for a shop, a bar, a workshop or a store; a house is cut finer. A layout that
        // puts a doorway in front of a flight, or leaves part of the floor out of reach of it, is tried again; after
        // many tries the floor is one open room.
        const Rng mainStream = rand_;
        const double shellReach = flights.empty() ? reachFromOutside(L, b.r) : 1.0;   // (0 for a shell with no way in)
        const double scale = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Bar ? 1.6
                : b.kind == BuildingKind::Workshop || b.kind == BuildingKind::Storehouse ? 1.4
                : b.kind == BuildingKind::House ? 0.85 : 1.0;
        runTint_ = 0;   // (partitions are plain inner walls, as building() makes them: no windows, no look)
        officeRooms_ = true;
        kind_ = b.kind;
        const MapLayout before = L;
        const std::vector<Opening> openingsBefore = openings_;
        const std::vector<IRect> reservedBefore = reserved_;
        const size_t roomsBefore = rooms_.size();
        constexpr int kTries = 24;
        for (int attempt = 0; attempt <= kTries; attempt++) {
            if (attempt > 0) {
                L.walls = before.walls;
                L.wallMat = before.wallMat;
                L.wallTint = before.wallTint;
                L.wallHeight = before.wallHeight;
                L.doors = before.doors;
                L.arches = before.arches;
                L.decor = before.decor;
                L.chokepoints = before.chokepoints;
                L.paint = before.paint;
                openings_ = openingsBefore;
                reserved_ = reservedBefore;
                rooms_.resize(roomsBefore);
            }
            rand_ = Rng(ownSeed(in) ^ salt_ ^ (static_cast<uint64_t>(attempt) * 0x9E3779B97F4A7C15ull));
            maxDepth_ = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Bar ? 1 : 5;
            const size_t doorsFrom = L.doors.size();
            if (attempt < kTries) {
                subdivide(in, b.inner, static_cast<int>(b.minRoom * scale), 0);
            } else {
                rooms_.push_back({in, true, b.kind});   // (one open room)
            }
            for (size_t i = doorsFrom; i < L.doors.size(); i++) {
                L.doors[i].locked = rand_.nextDouble() < 0.4;
            }
            for (size_t i = roomsBefore; i < rooms_.size(); i++) {
                furnishRoom(rooms_[i]);
            }
            for (const Stair* st : flights) {
                paintRect(st->rect, st->up ? kPaintStairUp : kPaintStairDown);
            }
            bool good = true;
            for (const Stair* st : flights) {
                good = good && openingsCrowdedByStair(L, st->rect) == 0 && reachShare(L, b.r, st->rect, st->up) >= 0.9;
            }
            // (With no flight, the floor must be reached from the street instead, as well as the bare shell is: no
            // room shut off by partitions or furniture.)
            good = good && (!flights.empty() || reachFromOutside(L, b.r) >= std::min(0.9, shellReach));
            if (good) {
                break;
            }
        }
        rand_ = mainStream;
        reserved_ = reservedAll;
        halls_.clear();
        maxDepth_ = 5;
        runTint_ = 0;
        officeRooms_ = false;
        kind_ = BuildingKind::Office;
    }
}

bool MapGenerator::inHall(const IRect& r) const {
    if (r.intersects(keepClear_)) {
        return true;
    }
    for (const IRect& h : halls_) {
        if (r.intersects(h)) {
            return true;
        }
    }
    return false;
}

void MapGenerator::border() {
    wall({0, 0, mapW_, kBorder}, WallMat::Concrete);
    wall({0, 0, kBorder, mapH_}, WallMat::Concrete);
    wall({0, mapH_ - kBorder, mapW_, kBorder}, WallMat::Concrete);
    wall({mapW_ - kBorder, 0, kBorder, mapH_}, WallMat::Concrete);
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
    const Vec2 corners[4] = {{140, 140}, {mapW_ - 140.0, 140}, {140, mapH_ - 140.0}, {mapW_ - 140.0, mapH_ - 140.0}};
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

    // Ring road and cross streets: dashed white centre lines.
    for (int row = 1; row < 3; row++) {
        L.roads.push_back({{kBorder + 0.0, static_cast<double>(ys[row])}, {mapW_ - kBorder + 0.0, static_cast<double>(ys[row])}, street / 2.0});
    }
    for (int col = 1; col < 3; col++) {
        L.roads.push_back({{static_cast<double>(xs[col]), kBorder + 0.0}, {static_cast<double>(xs[col]), mapH_ - kBorder + 0.0}, street / 2.0});
    }
    L.roads.push_back({{kBorder + 0.0, 140}, {mapW_ - kBorder + 0.0, 140}, 105});
    L.roads.push_back({{kBorder + 0.0, mapH_ - 140.0}, {mapW_ - kBorder + 0.0, mapH_ - 140.0}, 105});
    for (int row = 1; row < 3; row++) {
        dashedLine(kBorder + 60, ys[row], mapW_ - kBorder - 60, ys[row], 90, 110, kPaintWhite);
    }
    for (int col = 1; col < 3; col++) {
        dashedLine(xs[col], kBorder + 60, xs[col], mapH_ - kBorder - 60, 90, 110, kPaintWhite);
    }
    dashedLine(kBorder + 60, 140, mapW_ - kBorder - 60, 140, 90, 110, kPaintWhite);
    dashedLine(kBorder + 60, mapH_ - 140, mapW_ - kBorder - 60, mapH_ - 140, 90, 110, kPaintWhite);
    stains({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 40);

    // Road blocks on the streets break up the longest sightlines.
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 12, kBarrier | kSandbags | kCar, 70);
    // Street lamps along the roads, bins and drums by the buildings.
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 12, kLamp, 50);
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 8, kDumpster | kBarrel, 80);
}

void MapGenerator::compoundLot(const IRect& lot, int type) {
    const int inX0 = range(40, 110);
    const int inX1 = range(40, 110);
    const int inY0 = range(40, 100);
    const int inY1 = range(40, 100);
    IRect b{lot.x + inX0, lot.y + inY0, lot.width - inX0 - inX1, lot.height - inY0 - inY1};

    switch (type) {
        case 0:  // office block
            shapedBuilding(b, WallMat::Concrete, WallMat::Plaster, range(280, 340), kTop | kBottom | kLeft | kRight, 3);
            break;
        case 1:  // barracks: smaller rooms
            shapedBuilding(b, WallMat::Brick, WallMat::Plaster, range(240, 280), kTop | kBottom | kLeft | kRight, 3);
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
            parkingBays({lot.x + 80, fy < lot.y + lot.height / 2 ? fy + 60 : lot.y + 60, lot.width - 160, 200});
            scatter(lot, range(8, 10), kContainer | kCrates | kCar, 95);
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
            scatter(lot, range(5, 7), kCrates | kSandbags | kContainer | kBarrier, 95);
            break;
        }
        default: {  // parade ground
            L.zones.push_back({lot, ZoneType::Courtyard});
            // Flagpole plinth in the middle.
            int cx = lot.x + lot.width / 2;
            int cy = lot.y + lot.height / 2;
            placeCover(kPillar, cx - 28, cy - 28, 60);
            // Painted parade square.
            IRect sq{lot.x + 120, lot.y + 120, lot.width - 240, lot.height - 240};
            paintRect({sq.x, sq.y, sq.width, 16}, kPaintYellow);
            paintRect({sq.x, sq.y + sq.height - 16, sq.width, 16}, kPaintYellow);
            paintRect({sq.x, sq.y, 16, sq.height}, kPaintYellow);
            paintRect({sq.x + sq.width - 16, sq.y, 16, sq.height}, kPaintYellow);
            scatter(lot, range(10, 12), kContainer | kCrates | kSandbags | kBarrier, 100);
            scatter(lot, 4, kHedge, 100);
            for (int k = 0; k < 4; k++) {
                placeCover(kSandbags, k % 2 ? lot.x + lot.width - 260 : lot.x + 90,
                           k / 2 ? lot.y + lot.height - 140 : lot.y + 90, 60);
            }
            break;
        }
    }
}

// Warehouse district: a big racked hall (long aisles + cross aisles), an
// office annex sharing a wall with it, a container yard to the south and a
// guard hut by the west gate.
void MapGenerator::buildWarehouse() {
    L.baseZone = ZoneType::Yard;
    L.spawn = {140, mapH_ - 140.0};

    const int hx0 = range(560, 680);
    const int hy0 = range(380, 460);
    const int hx1 = range(3300, 3420);
    const int hy1 = range(2300, 2420);
    IRect hall{hx0, hy0, hx1 - hx0, hy1 - hy0};

    // Hall shell: two wide loading bays south, doors north / west, an open
    // passage east into the office annex.
    runX(hall.x, hall.x + hall.width, hall.y, 34, WallMat::Brick,
         {{hall.x + hall.width / 4 + range(-120, 120), kDoorReserve, true},
          {hall.x + hall.width * 3 / 4 + range(-120, 120), kDoorReserve, true}});
    const int bay1 = hall.x + hall.width / 3;
    const int bay2 = hall.x + hall.width * 2 / 3 + range(-80, 80);
    runTint_ = kTintWindows;
    runX(hall.x, hall.x + hall.width, hall.y + hall.height - 34, 34, WallMat::Brick,
         {{bay1, 240, false}, {bay2, 240, false}});
    runTint_ = 0;
    for (int bay : {bay1, bay2}) {
        paintRect({bay - 150, hall.y + hall.height - 34 - 200, 300, 32}, kPaintHazard);
        paintRect({bay - 150, hall.y + hall.height + 30, 300, 32}, kPaintHazard);
    }
    runY(hall.y + 34, hall.y + hall.height - 34, hall.x, 34, WallMat::Brick,
         {randomGap(hall.y + 34, hall.y + hall.height - 34, kDoorReserve)});
    int annexY1 = hall.y + range(1150, 1300);
    runY(hall.y + 34, hall.y + hall.height - 34, hall.x + hall.width - 34, 34, WallMat::Brick,
         {{hall.y + 34 + 200 + rand_.nextInt(std::max(1, annexY1 - hall.y - 500)), 150, false},
          randomGap(annexY1 + 40, hall.y + hall.height - 34, kDoorReserve)});
    L.zones.push_back({hall, ZoneType::Warehouse});
    sheds_.push_back({hall});
    warehouseRacks({hall.x + 34, hall.y + 34, hall.width - 68, hall.height - 68});
    // Staging area by the loading bays: pallets of goods waiting to ship.
    scatter({hall.x + 120, hall.y + hall.height - 300, hall.width - 240, 230}, range(5, 7), kCrates | kBoxes, 70);
    scatter({hall.x + 120, hall.y + 120, hall.width - 240, hall.height - 240}, range(3, 5), kBoxes, 90);

    // Office annex east of the hall (shares the hall's east wall).
    IRect annex{hall.x + hall.width - 34, hall.y, range(1000, 1150), annexY1 - hall.y};
    annex.width = std::min(annex.width, mapW_ - 260 - annex.x);
    building(annex, WallMat::Concrete, WallMat::Plaster, ZoneType::Interior, range(280, 330),
             kTop | kBottom | kRight, 3, true, kLeft);

    // Container yard south of the hall: rows of containers form lanes.
    IRect yard{kBorder + 200, hall.y + hall.height + 120, mapW_ - 2 * kBorder - 400,
               mapH_ - kBorder - (hall.y + hall.height + 120) - 120};
    L.zones.push_back({yard, ZoneType::Yard});
    for (int row = 0; row < 3; row++) {
        int y = yard.y + 150 + row * (yard.height - 300) / 2 + range(-30, 30);
        for (int x = yard.x + range(120, 260); x + 260 < yard.x + yard.width; x += range(420, 620)) {
            placeCover(kContainer, x, y, 90);
        }
    }
    parkingBays({yard.x + yard.width - 900, yard.y + yard.height / 2 - 100, 800, 200});
    scatter(yard, range(6, 8), kCrates | kBarrier | kCar | kBoxes, 95);
    scatter(yard, 5, kLamp, 50);
    scatter(yard, range(3, 5), kBarrel | kDumpster, 80);
    stains(yard, 25);

    // West gate yard with a guard hut, north service road with barriers.
    IRect west{kBorder, kBorder, hall.x - kBorder, mapH_ - 2 * kBorder};
    IRect hut{kBorder + range(90, 130), hall.y + range(200, 600), range(340, 400), range(280, 340)};
    hut.width = std::min(hut.width, hall.x - hut.x - 120);
    building(hut, WallMat::Brick, WallMat::Plaster, ZoneType::Interior, 0, kTop | kBottom | kRight, 2, false);
    scatter(west, range(5, 7), kCrates | kBarrier | kSandbags | kCar, 90);
    // Gate checkpoint on the north service road.
    for (int k = 0; k < 4; k++) {
        placeCover(kBarrier, hall.x + 300 + k * 260, kBorder + 110 + (k % 2) * 120, 60);
    }
    scatter({hall.x, kBorder, mapW_ - hall.x - kBorder, hall.y - kBorder}, range(5, 6), kBarrier | kCar | kSandbags, 70);
    scatter({annex.x, annex.y + annex.height, mapW_ - annex.x - kBorder, hall.y + hall.height - annex.y - annex.height},
            range(3, 5), kCrates | kContainer | kBarrier, 95);

}

// Office floor: corridors split the map into a 3x3 grid of blocks. The
// centre block is an open-air atrium; the rest are offices (rooms off the
// corridors) or open-plan floors with cubicles and pillars.
void MapGenerator::buildOffice() {
    L.baseZone = ZoneType::Interior;
    const int half = 125;
    const int cx[2] = {1550 + range(-120, 120), 3250 + range(-120, 120)};
    const int cy[2] = {1150 + range(-100, 100), 2450 + range(-100, 100)};
    const int bx[4] = {kBorder, cx[0], cx[1], mapW_ - kBorder};
    const int by[4] = {kBorder, cy[0], cy[1], mapH_ - kBorder};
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
                scatter(block, range(8, 11), kPlanter | kPillar | kPlanter, 95);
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

// One building, nothing else: a 4x3 of wings around a hallway grid. Each wing
// is a different kind of room (offices, cubicles, stores, a mess, barracks,
// a server room, a briefing hall, lockers), so a kill in one room is walls
// away from the next. Corridors run to the outer wall so the perimeter doors
// open onto hall, not into a room.
void MapGenerator::buildComplex() {
    L.baseZone = ZoneType::Interior;
    const int half = 120;   // 240-wide halls (a perimeter door needs 215 of clear floor behind it)
    const int cx[3] = {1200 + range(-80, 80), 2400 + range(-80, 80), 3600 + range(-80, 80)};
    const int cy[2] = {1200 + range(-70, 70), 2400 + range(-70, 70)};
    const int bx[5] = {kBorder, cx[0], cx[1], cx[2], mapW_ - kBorder};
    const int by[4] = {kBorder, cy[0], cy[1], mapH_ - kBorder};
    L.spawn = {static_cast<double>(cx[1]), static_cast<double>(cy[0])};
    // The halls run out to the border: that is where the building's outside doors go.
    for (int x : cx) {
        gapHints_[0].push_back(x);
        gapHints_[2].push_back(x);
    }
    for (int y : cy) {
        gapHints_[1].push_back(y);
        gapHints_[3].push_back(y);
    }

    // 0 offices, 1 cubicles, 2 storage, 3 mess, 4 server, 5 barracks, 6 briefing, 7 lockers
    std::vector<int> types = {0, 0, 1, 2, 2, 3, 4, 5, 5, 6, 7, 1};
    for (size_t i = types.size(); i > 1; i--) {
        std::swap(types[i - 1], types[rand_.nextInt(static_cast<int>(i))]);
    }

    int t = 0;
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 4; col++) {
            const int x0 = bx[col] + (col > 0 ? half : 0);
            const int x1 = bx[col + 1] - (col < 3 ? half : 0);
            const int y0 = by[row] + (row > 0 ? half : 0);
            const int y1 = by[row + 1] - (row < 2 ? half : 0);
            const IRect block{x0, y0, x1 - x0, y1 - y0};
            const int sides = (row > 0 ? kTop : 0) | (row < 2 ? kBottom : 0) | (col > 0 ? kLeft : 0) | (col < 3 ? kRight : 0);
            const int type = types[static_cast<size_t>(t++)];
            const IRect inner{block.x + kOuterT, block.y + kOuterT, block.width - 2 * kOuterT, block.height - 2 * kOuterT};
            if (type == 1) {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior, 0, sides, 3, false);
                cubicles(inner);
            } else if (type == 2) {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Warehouse, 0, sides, 3, false);
                warehouseRacks(inner);
                scatter(inner, range(4, 6), kCrates | kBoxes | kBarrel, 90);
            } else if (type == 3) {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior, 0, sides, 3, false);
                paintRect({inner.x + 20, inner.y + 20, inner.width - 40, inner.height - 40}, kPaintCarpetSand);
                scatter(inner, range(8, 11), kBoxes | kCooler | kPillar, 90);
            } else if (type == 4) {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior, range(300, 360), sides, 3);
                scatter(inner, range(4, 6), kCooler | kBoxes, 90);
            } else if (type == 6) {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior, 0, sides, 3, false);
                scatter(inner, range(4, 6), kPillar | kBoxes, 110);
            } else if (type == 7) {
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior, range(200, 240), sides, 3);
            } else {
                // Offices (0) and barracks (5): smaller rooms in the barracks.
                building(block, WallMat::Plaster, WallMat::Plaster, ZoneType::Interior,
                         type == 5 ? range(220, 270) : range(280, 330), sides, 3);
                if (featured_.width == 0) {
                    featured_ = block;
                }
            }
        }
    }

    // A crate or cooler in a hallway now and then: cover without blocking a door.
    for (int i = 0; i < 3; i++) {
        // (clear of the hall ends, where the outside doors open in)
        scatter({cx[i] - half, kBorder + 320, 2 * half, mapH_ - 2 * kBorder - 640}, 2, kBoxes | kCooler, 140);
    }
    for (int i = 0; i < 2; i++) {
        scatter({kBorder + 320, cy[i] - half, mapW_ - 2 * kBorder - 640, 2 * half}, 2, kBoxes | kCooler, 140);
    }
}

// Town: a 4x3 street grid. Blocks are one or two brick buildings (with an
// alley between), a plaza, or a car park.
void MapGenerator::buildTown() {
    everyBuildingHasUpper_ = true;
    L.baseZone = ZoneType::Street;
    const int street = 240;
    const int cols = 4;
    const int rows = 3;
    const int bw = (mapW_ - 2 * kBorder - (cols + 1) * street) / cols;
    const int bh = (mapH_ - 2 * kBorder - (rows + 1) * street) / rows;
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
                scatter(block, range(5, 7), kPlanter | kBarrier, 95);
                scatter(block, 3, kHedge, 95);
            } else if (type == 3) {
                L.zones.push_back({block, ZoneType::Yard});
                parkingBays({block.x + 60, block.y + 60, block.width - 120, 200});
                parkingBays({block.x + 60, block.y + block.height - 260, block.width - 120, 200});
                scatter(block, range(6, 8), kCar | kCrates, 90);
            } else if (type == 1) {
                IRect b{block.x + 40, block.y + 40, block.width - 80, block.height - 80};
                shapedBuilding(b, WallMat::Brick, WallMat::Plaster, range(270, 320), kTop | kBottom | kLeft | kRight, 3);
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

    // Street markings: dashed yellow centre lines, zebra crossings at the
    // junctions, then parked cars and road blocks.
    for (int row = 0; row <= rows; row++) {
        const double y = kBorder + row * (bh + street) + street / 2.0;
        L.roads.push_back({{kBorder + 0.0, y}, {mapW_ - kBorder + 0.0, y}, street / 2.0});
    }
    for (int col = 0; col <= cols; col++) {
        const double x = kBorder + col * (bw + street) + street / 2.0;
        L.roads.push_back({{x, kBorder + 0.0}, {x, mapH_ - kBorder + 0.0}, street / 2.0});
    }
    for (int row = 0; row <= rows; row++) {
        int y = kBorder + row * (bh + street) + street / 2;
        dashedLine(kBorder + 40, y, mapW_ - kBorder - 40, y, 80, 80, kPaintYellow);
    }
    for (int col = 0; col <= cols; col++) {
        int x = kBorder + col * (bw + street) + street / 2;
        dashedLine(x, kBorder + 40, x, mapH_ - kBorder - 40, 80, 80, kPaintYellow);
    }
    for (int row = 0; row <= rows; row++) {
        for (int col = 0; col <= cols; col++) {
            int jx = kBorder + col * (bw + street);
            int jy = kBorder + row * (bh + street);
            for (int k = 0; k < 6; k++) {
                paintRect({jx + 20 + k * 36, jy - 70, 18, 60}, kPaintWhite);
                paintRect({jx - 70, jy + 20 + k * 36, 60, 18}, kPaintWhite);
            }
        }
    }
    stains({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 50);
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 16, kCar | kBarrier, 70);
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 16, kLamp, 50);
    scatter({kBorder, kBorder, mapW_ - 2 * kBorder, mapH_ - 2 * kBorder}, 10, kDumpster | kBarrel, 80);

}

// ============================================================
// BUILDINGS
// ============================================================

// Rectangular building with openings on the allowed sides (at least
// minOpenings, at most two per side), optionally split into rooms.
void MapGenerator::building(const IRect& r, WallMat outer, WallMat inner, ZoneType zone, int minRoom,
                            int sidesMask, int minOpenings, bool rooms, int noWallMask, bool wing) {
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
        int width = rand_.nextDouble() < 0.55 ? kDoorReserve : kOpenW;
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

    // Each building its own: a look (one colour of its wall material for the whole shell) and a use (shop, bar,
    // house...). Both come from where it stands and the map's salt, never from the random stream, and are stepped on
    // when they would repeat the building before it. A floor above or below takes its building's look. The use only
    // shows once the map is done: refitInteriors() lays the ground floor out again for it from a stream of its own,
    // so the rest of the map is exactly what it would be without uses.
    uint8_t look = 0;
    BuildingKind use = BuildingKind::Office;
    if (forceLook_ > 0) {
        look = static_cast<uint8_t>(forceLook_);
        use = forceKind_;
    } else if (zone == ZoneType::Interior && !noWindows_) {
        uint32_t h = static_cast<uint32_t>(r.x) * 73856093u ^ static_cast<uint32_t>(r.y) * 19349663u
                ^ static_cast<uint32_t>(r.width) * 83492791u ^ static_cast<uint32_t>(r.height) * 2971215073u
                ^ static_cast<uint32_t>(salt_) ^ static_cast<uint32_t>(salt_ >> 32);
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        h *= 3266489917u;
        h ^= h >> 16;
        int lk = 1 + static_cast<int>(h % 7u);
        if (lk == lastLook_) {
            lk = lk % 7 + 1;
        }
        lastLook_ = lk;
        look = static_cast<uint8_t>(lk);
        // What a building may be used as depends on where it stands: a town (and the border village) has all seven;
        // indoor maps (offices, a military complex) offices, clinics and stores; the estate is houses; a base, a
        // depot, a harbour or a refinery (and the border's concrete barracks) offices, stores, a clinic, a workshop.
        static const BuildingKind kAll[] = {BuildingKind::Office, BuildingKind::House, BuildingKind::Shop, BuildingKind::Clinic,
                                            BuildingKind::Bar, BuildingKind::Workshop, BuildingKind::Storehouse};
        static const BuildingKind kIndoor[] = {BuildingKind::Office, BuildingKind::Clinic, BuildingKind::Storehouse};
        static const BuildingKind kHomes[] = {BuildingKind::House};
        static const BuildingKind kBase[] = {BuildingKind::Office, BuildingKind::Storehouse, BuildingKind::Clinic,
                                             BuildingKind::Workshop};
        const BuildingKind* uses = kBase;
        int n = 4;
        if (layout_ == 3 || (layout_ == 7 && outer != WallMat::Concrete)) {
            uses = kAll;
            n = 7;
        } else if (layout_ == 2 || layout_ == 8) {
            uses = kIndoor;
            n = 3;
        } else if (layout_ == 5) {
            uses = kHomes;
            n = 1;
        }
        int kd = static_cast<int>((h >> 8) % static_cast<uint32_t>(n));
        if (kd == lastKind_ && n > 1) {
            kd = (kd + 1) % n;
        }
        // An open-plan hall (cubicles, a mess, a briefing room, a guard hut) keeps what it was built with: an office.
        if (rooms && minRoom > 0) {
            lastKind_ = kd;
            use = uses[kd];
        }
    }
    runTint_ = static_cast<uint8_t>((!noWindows_ && (outer == WallMat::Brick || outer == WallMat::Concrete) ? kTintWindows : 0) | look);
    if (zone == ZoneType::Interior && !noWindows_) {
        BuildingInfo info{r, outer, look, use};
        info.in = {r.x + kOuterT, r.y + kOuterT, r.width - 2 * kOuterT, r.height - 2 * kOuterT};
        info.inner = inner;
        info.minRoom = minRoom;
        info.wing = wing;
        buildings_.push_back(info);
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
    runTint_ = 0;
    L.zones.push_back({r, zone});
    if (zone == ZoneType::Warehouse) {
        sheds_.push_back({r});
    }

    IRect in{r.x + kOuterT, r.y + kOuterT, r.width - 2 * kOuterT, r.height - 2 * kOuterT};
    officeRooms_ = zone == ZoneType::Interior;
    if (rooms && minRoom > 0) {
        subdivide(in, inner, minRoom, 0);
    } else if (zone == ZoneType::Interior) {
        rooms_.push_back({in, true});
    }
    officeRooms_ = false;
}

// A generated building with a footprint of its own: a plain rectangle, or an L, a T or a U. The shape is a main
// block with one or two wings on one long side, each wing a rectangle that shares the main block's wall and is
// joined to it by a wide opening. Every piece is an ordinary rectangular building to the rest of the game (rooms,
// roof, floors above, paths), so nothing else has to know about shapes; the wings wear the main block's look and
// use, and the space between or beside them is a yard open to the street.
void MapGenerator::shapedBuilding(const IRect& b, WallMat outer, WallMat inner, int minRoom, int sidesMask,
                                  int minOpenings) {
    uint32_t h = static_cast<uint32_t>(b.x) * 2654435761u ^ static_cast<uint32_t>(b.y) * 40503u
            ^ static_cast<uint32_t>(b.width) * 2246822519u ^ static_cast<uint32_t>(b.height) * 3266489917u;
    h ^= h >> 16;
    h *= 2246822519u;
    h ^= h >> 13;
    int shape = static_cast<int>(h % 4u);   // 0 rectangle, 1 L, 2 T, 3 U
    // Wings go on the top or the bottom side; a side that may have no doors backs onto something, so not there.
    bool below = (h >> 8) & 1u;
    if (!(sidesMask & (below ? kBottom : kTop))) {
        below = !below;
    }
    if (!(sidesMask & (below ? kBottom : kTop)) || b.height < 780 || b.width < 660) {
        shape = 0;
    }
    if (shape == 3 && b.width < 980) {
        shape = 1;
    }
    if (shape == 0) {
        building(b, outer, inner, ZoneType::Interior, minRoom, sidesMask, minOpenings);
        return;
    }
    // The main block keeps the larger share, deep enough for a flight of stairs with a landing at each end
    // (a block 420 deep often had no spot for one, so it lost the upper floor the whole building used to have).
    const int mainH = std::max(520, b.height * 60 / 100);
    const int wingH = b.height - mainH;
    const IRect main{b.x, below ? b.y : b.y + wingH, b.width, mainH};
    building(main, outer, inner, ZoneType::Interior, minRoom, sidesMask, minOpenings);
    const BuildingInfo mainInfo = buildings_.back();

    std::vector<std::pair<int, int>> spans;   // x and width of each wing
    if (shape == 1) {
        const int w = std::max(320, b.width * 46 / 100);
        spans.push_back({((h >> 9) & 1u) ? b.x : b.x + b.width - w, w});
    } else if (shape == 2) {
        const int w = std::max(320, b.width * 42 / 100);
        spans.push_back({b.x + (b.width - w) / 2, w});
    } else {
        const int w = std::max(300, b.width * 30 / 100);
        spans.push_back({b.x, w});
        spans.push_back({b.x + b.width - w, w});
    }
    const int sharedY = below ? main.y + main.height - kOuterT : main.y;   // the main block's wall the wings meet
    for (const auto& span : spans) {
        // The wing overlaps the shared wall, which stands in for the wall it leaves out on that side.
        const IRect wing{span.first, below ? sharedY : b.y, span.second, wingH + kOuterT};
        forceLook_ = mainInfo.look;
        forceKind_ = mainInfo.kind;
        building(wing, outer, inner, ZoneType::Interior, minRoom, sidesMask & ~(below ? kTop : kBottom), 1, true,
                 below ? kTop : kBottom);
        forceLook_ = 0;
        forceKind_ = BuildingKind::Office;
        buildings_.back().wing = true;
        // The way through: a wide doorless opening in the shared wall, where both sides are open floor.
        auto tryOpening = [&](int ox, int ow) {
            if (ox < wing.x + kOuterT || ox + ow > wing.x + wing.width - kOuterT) {
                return false;
            }
            const IRect hole{ox, sharedY, ow, kOuterT};
            const IRect approach{ox - 20, sharedY - 90, ow + 40, kOuterT + 180};
            bool clear = true;
            for (size_t i = 0; i < L.walls.size() && clear; i++) {
                const IRect& w = L.walls[i];
                const bool sharedWall = w.y == sharedY && w.height == kOuterT;
                clear = sharedWall ? true : !w.intersects(approach);
            }
            for (const Door& d : L.doors) {
                clear = clear && !d.rect().intersects(approach);
            }
            for (const IRect& a : L.arches) {
                clear = clear && !a.intersects(approach);
            }
            if (!clear) {
                return false;
            }
            carve(hole);
            L.arches.push_back(hole);
            addOpening({ox + ow / 2, ow, false}, ox + ow / 2.0, sharedY + kOuterT / 2.0, true, kOuterT);
            return true;
        };
        const int ow = 150;
        bool opened = false;
        for (int x = wing.x + wing.width / 2 - ow / 2, tries = 0; tries < 12 && !opened; tries++) {
            const int cx = wing.x + kOuterT + 40 + (tries * 97) % std::max(1, wing.width - 2 * kOuterT - 80 - ow);
            opened = tryOpening(tries == 0 ? x : cx, ow);
        }
        // Every one of those spots blocked (#412): look along the whole shared wall, then for a door-wide gap, so
        // the wing is never reached only through its own outside door. (No dice drawn: other maps stay the same.)
        for (const int w : {ow, 100}) {
            for (int ox = wing.x + kOuterT; !opened && ox + w <= wing.x + wing.width - kOuterT; ox += 10) {
                opened = tryOpening(ox, w);
            }
        }
    }
}

// BSP rooms. Every split wall gets one doorway, so the rooms form a
// connected tree; splits avoid landing on an existing doorway.
void MapGenerator::subdivide(const IRect& a, WallMat m, int minRoom, int depth) {
    const bool canV = a.width >= 2 * minRoom + kInnerT;
    const bool canH = a.height >= 2 * minRoom + kInnerT;
    if ((!canV && !canH) || depth > maxDepth_ || (depth >= 2 && rand_.nextDouble() < 0.22)) {
        rooms_.push_back({a, officeRooms_, kind_});
        return;
    }
    bool vertical = canV && (!canH || (a.width >= a.height ? rand_.nextDouble() < 0.8 : rand_.nextDouble() < 0.2));
    int width = rand_.nextDouble() < 0.45 ? kDoorReserve : 150;

    for (int tries = 0; tries < 14; tries++) {
        if (vertical) {
            int sx = a.x + minRoom + rand_.nextInt(std::max(1, a.width - 2 * minRoom - kInnerT + 1));
            if (splitConflicts(sx + kInnerT / 2.0, a.y, a.y + a.height, false, kInnerT)
                || inHall(IRect{sx, a.y, kInnerT, a.height})) {   // (never through the stair hall)
                continue;
            }
            runY(a.y, a.y + a.height, sx, kInnerT, m, {randomGap(a.y, a.y + a.height, width)});
            subdivide({a.x, a.y, sx - a.x, a.height}, m, minRoom, depth + 1);
            subdivide({sx + kInnerT, a.y, a.x + a.width - sx - kInnerT, a.height}, m, minRoom, depth + 1);
            return;
        }
        int sy = a.y + minRoom + rand_.nextInt(std::max(1, a.height - 2 * minRoom - kInnerT + 1));
        if (splitConflicts(sy + kInnerT / 2.0, a.x, a.x + a.width, true, kInnerT)
            || inHall(IRect{a.x, sy, a.width, kInnerT})) {
            continue;
        }
        runX(a.x, a.x + a.width, sy, kInnerT, m, {randomGap(a.x, a.x + a.width, width)});
        subdivide({a.x, a.y, a.width, sy - a.y}, m, minRoom, depth + 1);
        subdivide({a.x, sy + kInnerT, a.width, a.y + a.height - sy - kInnerT}, m, minRoom, depth + 1);
        return;
    }
    rooms_.push_back({a, officeRooms_, kind_});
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
                    wall({x, y - 22, 80, 80}, WallMat::Crate, 0, rand_.nextDouble() < 0.5 ? 0.3f : 0.80f);
                }
            } else {
                wall(rack, WallMat::Rack, 0, 0.82f);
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
            // Low cubicle partitions: you can see (and be seen) over them
            // standing, but not while crouched.
            IRect part = rand_.nextDouble() < 0.7 ? IRect{x, y, 170, 18} : IRect{x, y - 60, 18, 150};
            if (canPlace(part, 80)) {
                wall(part, WallMat::Plaster, 0, 0.4f);
                IRect desk = part.width > part.height ? IRect{part.x + 25, part.y + 18, 120, 50}
                                                      : IRect{part.x + 18, part.y + 25, 50, 100};
                if (rand_.nextDouble() < 0.7 && canPlace(desk, 45)) {
                    wall(desk, WallMat::Desk, kTintDeskPositive, 0.24f);
                    // Its chair, on the open side (facing the partition).
                    addDecor(desk.width > desk.height ? IRect{desk.x + 43, desk.y + desk.height + 5, 34, 34}
                                                      : IRect{desk.x + desk.width + 5, desk.y + 33, 34, 34},
                             DecorKind::Chair, desk.width > desk.height ? 0 : 3, false);
                }
            }
        }
    }
    scatter(in, range(3, 5), kPillar, 110);
    scatter(in, range(1, 3), kCooler, 100);
    scatter(in, range(1, 3), kBoxes, 100);
}

// ============================================================
// WALL RUNS
// ============================================================

void MapGenerator::wall(const IRect& r, WallMat m, uint8_t tint, float height) {
    if (r.width <= 0 || r.height <= 0) {
        return;
    }
    L.walls.push_back(r);
    L.wallMat.push_back(m);
    L.wallTint.push_back(tint);
    L.wallHeight.push_back(height);
}

void MapGenerator::paintRect(const IRect& r, uint8_t paint) {
    const int pw = mapW_ / PAINT_CELL;
    const int ph = mapH_ / PAINT_CELL;
    int x0 = std::max(0, r.x / PAINT_CELL);
    int y0 = std::max(0, r.y / PAINT_CELL);
    int x1 = std::min(pw - 1, (r.x + r.width - 1) / PAINT_CELL);
    int y1 = std::min(ph - 1, (r.y + r.height - 1) / PAINT_CELL);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            L.paint[static_cast<size_t>(y) * pw + x] = paint;
        }
    }
}

// Wear on the bare floor: it only goes where nothing is painted and no wall stands, so it never fights
// with road markings, carpets or stairs.
void MapGenerator::addGroundDetail() {
    const int pw = mapW_ / PAINT_CELL;
    const int ph = mapH_ / PAINT_CELL;
    auto zoneAtCell = [&](int cx, int cy) {
        const int x = cx * PAINT_CELL, y = cy * PAINT_CELL;
        for (size_t i = L.zones.size(); i-- > 0;) {
            if (L.zones[i].r.contains(x, y)) {
                return L.zones[i].type;
            }
        }
        return L.baseZone;
    };
    auto free = [&](int cx, int cy, int w, int h) {
        if (cx < 2 || cy < 2 || cx + w >= pw - 2 || cy + h >= ph - 2) {
            return false;
        }
        const IRect area{cx * PAINT_CELL - 8, cy * PAINT_CELL - 8, w * PAINT_CELL + 16, h * PAINT_CELL + 16};
        for (int y = cy; y < cy + h; y++) {
            for (int x = cx; x < cx + w; x++) {
                if (L.paint[static_cast<size_t>(y) * pw + x] != kPaintNone) {
                    return false;
                }
            }
        }
        for (const IRect& wl : L.walls) {
            if (wl.intersects(area)) {
                return false;
            }
        }
        return true;
    };
    auto put = [&](int cx, int cy, uint8_t p) { L.paint[static_cast<size_t>(cy) * pw + cx] = p; };
    // Only in the compound: the open country round it is grass and dirt, not worn paving.
    const bool walled = compound_.width > 0;
    const int bx = walled ? compound_.x / PAINT_CELL : 0, by = walled ? compound_.y / PAINT_CELL : 0;
    const int bw = walled ? compound_.width / PAINT_CELL : pw, bh = walled ? compound_.height / PAINT_CELL : ph;
    const int area = bw * bh;

    // Cracks: short wandering lines of cells.
    for (int n = 0; n < area / 900; n++) {
        int cx = bx + range(3, bw - 4), cy = by + range(3, bh - 4);
        int dx = rand_.nextInt(3) - 1, dy = rand_.nextInt(3) - 1;
        if (dx == 0 && dy == 0) {
            dx = 1;
        }
        const int len = range(5, 14);
        for (int k = 0; k < len; k++) {
            if (!free(cx, cy, 1, 1)) {
                break;
            }
            put(cx, cy, kPaintCrack);
            if (rand_.nextInt(4) == 0) {
                dx = std::max(-1, std::min(1, dx + rand_.nextInt(3) - 1));
            }
            if (rand_.nextInt(4) == 0) {
                dy = std::max(-1, std::min(1, dy + rand_.nextInt(3) - 1));
            }
            cx += dx;
            cy += dy;
        }
    }
    // Manhole covers and drains out of doors; tyre marks and stains under cover.
    for (int n = 0; n < area / 1500; n++) {
        const int cx = (bx / 3 + range(3, bw / 3 - 3)) * 3, cy = (by / 3 + range(3, bh / 3 - 3)) * 3;   // 3x3-aligned for the circle
        const ZoneType z = zoneAtCell(cx + 1, cy + 1);
        if (outdoor(z) && free(cx, cy, 3, 3)) {
            paintRect({cx * PAINT_CELL, cy * PAINT_CELL, 3 * PAINT_CELL, 3 * PAINT_CELL}, kPaintManhole);
        }
    }
    for (int n = 0; n < area / 1100; n++) {
        const int cx = bx + range(3, bw - 4), cy = by + range(3, bh - 4);
        const ZoneType z = zoneAtCell(cx, cy);
        if (outdoor(z) && free(cx, cy, 2, 1)) {
            put(cx, cy, kPaintDrain);
            put(cx + 1, cy, kPaintDrain);
        }
    }
    for (int n = 0; n < area / 700; n++) {
        const int cx = bx + range(3, bw - 10), cy = by + range(3, bh - 4);
        const int len = range(4, 9);
        const ZoneType z = zoneAtCell(cx, cy);
        const bool horiz = rand_.nextInt(2) == 0;
        if (z == ZoneType::Basement || !free(cx, cy, horiz ? len : 1, horiz ? 1 : len)) {
            continue;
        }
        for (int k = 0; k < len; k++) {
            put(horiz ? cx + k : cx, horiz ? cy : cy + k, rand_.nextInt(3) == 0 ? kPaintStain : kPaintScuff);
        }
    }
}

void MapGenerator::dashedLine(int x0, int y0, int x1, int y1, int dash, int gap, uint8_t paint) {
    if (y0 == y1) {
        for (int x = x0; x < x1; x += dash + gap) {
            paintRect({x, y0 - 8, std::min(dash, x1 - x), 16}, paint);
        }
    } else {
        for (int y = y0; y < y1; y += dash + gap) {
            paintRect({x0 - 8, y, 16, std::min(dash, y1 - y)}, paint);
        }
    }
}

// Row of white parking-bay lines (a lot strip of `lot.height` depth).
void MapGenerator::parkingBays(const IRect& lot) {
    for (int x = lot.x; x < lot.x + lot.width; x += 130) {
        paintRect({x, lot.y, 16, lot.height}, kPaintWhite);
    }
}

void MapGenerator::stains(const IRect& area, int count) {
    for (int i = 0; i < count; i++) {
        int s = range(32, 80);
        paintRect({area.x + rand_.nextInt(std::max(1, area.width - s)), area.y + rand_.nextInt(std::max(1, area.height - s)),
                   s, s * range(5, 9) / 10},
                  kPaintStain);
    }
}

// Carpet and a desk or two in office rooms; small rooms get a crate pile
// (storage) instead.
void MapGenerator::furnishRooms() {
    for (const Room& room : rooms_) {
        if (room.office) {
            furnishOffice(room);
        }
    }
}

// Room dressing that something placed later (a crate pile, a cooler, a stairwell's rail) now stands in is taken out.
void MapGenerator::pruneDecor(MapLayout& m) {
    m.decor.erase(std::remove_if(m.decor.begin(), m.decor.end(),
                                 [&](const Decor& d) {
                                     for (size_t i = 0; i < m.walls.size(); i++) {
                                         if (m.wallHeight[i] > 0 && m.walls[i].intersects(d.r)) {
                                             return true;
                                         }
                                     }
                                     for (const Door& door : m.doors) {
                                         if (door.rect().intersects(d.r)) {
                                             return true;
                                         }
                                     }
                                     for (const Stair& st : m.stairs) {
                                         if (st.rect.intersects(d.r)) {
                                             return true;
                                         }
                                     }
                                     return false;
                                 }),
                  m.decor.end());
}

// A piece standing against one wall of room a (side 0 north, 1 east, 2 south, 3 west): `along` from the room's
// start along that wall, `out` off it, `len` along the wall and `depth` into the room.
IRect MapGenerator::againstWall(const IRect& a, int side, int along, int out, int len, int depth) {
    switch (side & 3) {
        case 0: return {a.x + along, a.y + out, len, depth};
        case 1: return {a.x + a.width - out - depth, a.y + along, depth, len};
        case 2: return {a.x + along, a.y + a.height - out - depth, len, depth};
        default: return {a.x + out, a.y + along, depth, len};
    }
}

// A full-height wall with no window or opening covers the whole of `behind` (a thin strip just inside a wall).
bool MapGenerator::solidBehind(const IRect& behind) const {
    bool backed = false;
    for (size_t i = 0; i < L.walls.size(); i++) {
        const IRect& w = L.walls[i];
        if (!w.intersects(behind)) {
            continue;
        }
        const bool covers = w.x <= behind.x && w.y <= behind.y && w.x + w.width >= behind.x + behind.width
                && w.y + w.height >= behind.y + behind.height;
        if (!covers || L.wallHeight[i] <= 0.99f || (L.wallTint[i] & (kTintWindows | kTintStep | kTintVoid))) {
            return false;
        }
        backed = true;
    }
    for (const Door& d : L.doors) {
        if (d.rect().intersects(behind)) {
            return false;
        }
    }
    return backed;
}

// canPlace for a piece that backs onto the room wall on `side`: `front` clear in front of it, `sides` clear at its
// ends, and nothing behind it but the wall (it stands a few units off it).
bool MapGenerator::fitsAgainstWall(const IRect& r, int side, int front, int sides) const {
    IRect e;
    switch (side & 3) {
        case 0: e = {r.x - sides, r.y - 2, r.width + 2 * sides, r.height + 2 + front}; break;
        case 1: e = {r.x - front, r.y - sides, r.width + front + 2, r.height + 2 * sides}; break;
        case 2: e = {r.x - sides, r.y - front, r.width + 2 * sides, r.height + front + 2}; break;
        default: e = {r.x - 2, r.y - sides, r.width + 2 + front, r.height + 2 * sides}; break;
    }
    if (touchesWallOrDoor(L, e)) {
        return false;
    }
    for (const IRect& res : reserved_) {
        if (res.intersects(r)) {
            return false;
        }
    }
    const IRect spawnClear{static_cast<int>(L.spawn.x) - 150, static_cast<int>(L.spawn.y) - 150, 300, 300};
    return !(L.spawn.x > 0 && spawnClear.intersects(r));
}

// Room dressing on open floor: clear of walls, doors and other dressing. (A doorway's approach is fine for a chair
// at a desk; `keepOffDoors` keeps the rest out of it.)
bool MapGenerator::addDecor(const IRect& r, DecorKind kind, int facing, bool keepOffDoors) {
    if (touchesWallOrDoor(L, r)) {
        return false;
    }
    for (const Decor& d : L.decor) {
        if (d.r.intersects(r)) {
            return false;
        }
    }
    if (keepOffDoors) {
        for (const IRect& res : reserved_) {
            if (res.intersects(r)) {
                return false;
            }
        }
    }
    L.decor.push_back({r, kind, static_cast<uint8_t>(facing & 3)});
    return true;
}

// A desk against a wall of room a with its chair, and now and then a filing cabinet at one end and a bin at the
// other. False (and nothing placed) when the spot tried does not fit.
bool MapGenerator::workstation(const IRect& a) {
    const int side = rand_.nextInt(4);
    const int wallLen = (side & 1) ? a.height : a.width;
    constexpr int kLen = 130, kDepth = 60, kOff = 4, kEnds = 70;
    if (wallLen < kLen + 2 * kEnds + 4) {
        return false;
    }
    const int along = kEnds + 2 + rand_.nextInt(wallLen - kLen - 2 * kEnds - 3);
    const IRect desk = againstWall(a, side, along, kOff, kLen, kDepth);
    if (!solidBehind(againstWall(a, side, along, -6, kLen, 4)) || !fitsAgainstWall(desk, side, 70, kEnds)) {
        return false;
    }
    wall(desk, WallMat::Desk, (side == 0 || side == 3) ? kTintDeskPositive : 0, 0.24f);
    addDecor(againstWall(a, side, along + kLen / 2 - 17, kOff + kDepth + 5, 34, 34), DecorKind::Chair, side, false);
    const bool cabinetHigh = rand_.nextBoolean();   // which end the cabinet goes (the bin takes the other)
    if (rand_.nextDouble() < 0.5) {
        const IRect cab = againstWall(a, side, cabinetHigh ? along + kLen + 6 : along - 6 - 34, 3, 34, 30);
        if (fitsAgainstWall(cab, side, 55, 3)) {
            wall(cab, WallMat::Desk, kTintCabinet, 0.4f);
        }
    }
    if (rand_.nextDouble() < 0.6) {
        addDecor(againstWall(a, side, cabinetHigh ? along - 4 - 22 : along + kLen + 4, 6, 22, 22), DecorKind::Bin, side,
                 true);
    }
    return true;
}

// A plant or a printer in a corner of room a, and a whiteboard or a clock on a blank stretch of one of its walls.
void MapGenerator::dressOffice(const IRect& a) {
    for (int tries = 0; tries < 6; tries++) {
        const bool plant = rand_.nextDouble() < 0.65;
        const int s = plant ? 30 : 40, corner = rand_.nextInt(4);
        const int x = (corner & 1) ? a.x + a.width - 5 - s : a.x + 5;
        const int y = (corner & 2) ? a.y + a.height - 5 - s : a.y + 5;
        const int facing = (corner & 2) ? 0 : 2;   // (a printer faces into the room)
        if (addDecor({x, y, s, plant ? s : 32}, plant ? DecorKind::Plant : DecorKind::Printer, facing, true)) {
            break;
        }
    }
    // On the wall: only where solid partition or plain shell stands right behind it (no doorway, no window).
    for (int tries = 0; tries < 10; tries++) {
        const bool board = rand_.nextDouble() < 0.6;
        const int side = rand_.nextInt(4), len = board ? 110 : 22;
        const int wallLen = (side & 1) ? a.height : a.width;
        if (wallLen < len + 60) {
            continue;
        }
        const int along = 30 + rand_.nextInt(wallLen - len - 59);
        const IRect behind = againstWall(a, side, along, -6, len, 4);
        // (Nor over a filing cabinet or anything else tall standing at the wall: the board hangs from 68 up.)
        const IRect front = againstWall(a, side, along - 4, 0, len + 8, 40);
        bool tall = false;
        for (size_t i = 0; i < L.walls.size() && !tall; i++) {
            tall = L.wallHeight[i] > 0.38f && L.walls[i].intersects(front) && !L.walls[i].intersects(behind);
        }
        if (!tall && solidBehind(behind) && addDecor(againstWall(a, side, along, 0, len, 3),
                                        board ? DecorKind::Whiteboard : DecorKind::Clock, (side + 2) & 3, false)) {
            break;
        }
    }
}

// An office room: desks against the walls (each with a chair, some with a filing cabinet and a bin), a pair back to
// back in a big one, a plant or a printer and a whiteboard or a clock; or a store room of crates and boxes. A water
// cooler now and then. The room's dressing comes from a stream of its own (see ownSeed), so it stays put when
// something else on the map changes.
void MapGenerator::furnishOffice(const Room& room) {
    const IRect& a = room.r;
    const Rng mainStream = rand_;   // (nothing here draws from it: the rest of the map never moves with a room)
    rand_ = Rng(ownSeed(a) ^ salt_ ^ dressSalt_ ^ 0x0FF1CEull);
    const bool storage = a.width * a.height < 260 * 300 || rand_.nextDouble() < 0.18;
    if (storage) {
        for (int tries = 0; tries < 30; tries++) {
            const int x = a.x + 70 + rand_.nextInt(std::max(1, a.width - 260));
            const int y = a.y + 70 + rand_.nextInt(std::max(1, a.height - 200));
            if (placeCover(rand_.nextDouble() < 0.5 ? kCrates : kBoxes, x, y, 70)) {
                break;
            }
        }
        rand_ = mainStream;
        return;
    }
    paintRect({a.x + 16, a.y + 16, a.width - 32, a.height - 32}, rand_.nextBoolean() ? kPaintCarpetBlue : kPaintCarpetSand);
    const bool big = a.width * a.height > 500 * 400;
    int placed = 0;
    if (big && rand_.nextDouble() < 0.35) {
        // Two desks back to back in the middle of the floor, a chair on each side.
        for (int tries = 0; tries < 12; tries++) {
            const bool horiz = rand_.nextBoolean();
            const int x = a.x + 80 + rand_.nextInt(std::max(1, a.width - 300));
            const int y = a.y + 80 + rand_.nextInt(std::max(1, a.height - 300));
            const IRect block = horiz ? IRect{x, y, 130, 120} : IRect{x, y, 120, 130};
            if (!canPlace(block, 70)) {
                continue;
            }
            if (horiz) {
                wall({x, y, 130, 60}, WallMat::Desk, 0, 0.24f);
                wall({x, y + 60, 130, 60}, WallMat::Desk, kTintDeskPositive, 0.24f);
                addDecor({x + 48, y - 39, 34, 34}, DecorKind::Chair, 2, false);
                addDecor({x + 48, y + 125, 34, 34}, DecorKind::Chair, 0, false);
            } else {
                wall({x, y, 60, 130}, WallMat::Desk, 0, 0.24f);
                wall({x + 60, y, 60, 130}, WallMat::Desk, kTintDeskPositive, 0.24f);
                addDecor({x - 39, y + 48, 34, 34}, DecorKind::Chair, 1, false);
                addDecor({x + 125, y + 48, 34, 34}, DecorKind::Chair, 3, false);
            }
            placed = 2;
            break;
        }
    }
    const int want = big ? 2 : 1;   // (each desk near you is a scanned model: more would cost the frame)
    for (int tries = 0; tries < 30 && placed < want; tries++) {
        placed += workstation(a) ? 1 : 0;
    }
    // A room too cramped for a desk at a wall still gets one on the floor, with its chair.
    for (int tries = 0; tries < 30 && placed == 0; tries++) {
        const int x = a.x + 70 + rand_.nextInt(std::max(1, a.width - 260));
        const int y = a.y + 70 + rand_.nextInt(std::max(1, a.height - 200));
        const bool horiz = rand_.nextBoolean();
        const IRect desk = horiz ? IRect{x, y, 130, 60} : IRect{x, y, 60, 130};
        if (canPlace(desk, 70)) {
            wall(desk, WallMat::Desk, kTintDeskPositive, 0.24f);
            addDecor(horiz ? IRect{x + 48, y + 65, 34, 34} : IRect{x + 65, y + 48, 34, 34}, DecorKind::Chair,
                     horiz ? 0 : 3, false);
            placed++;
        }
    }
    // A water cooler or a few boxes in the corner of a proper office.
    if (rand_.nextDouble() < 0.55) {
        for (int tries = 0; tries < 12; tries++) {
            const int x = a.x + 60 + rand_.nextInt(std::max(1, a.width - 170));
            const int y = a.y + 60 + rand_.nextInt(std::max(1, a.height - 170));
            if (placeCover(rand_.nextDouble() < 0.6 ? kCooler : kBoxes, x, y, 70)) {
                break;
            }
        }
    }
    dressOffice(a);
    rand_ = mainStream;
}

// One piece of furniture (w by h, either way round) somewhere in a room, clear of walls, doors and what is there.
bool MapGenerator::placeFurniture(const IRect& a, int w, int h, WallMat m, float height, int clearance, uint8_t tint) {
    // (In a narrow room the last tries leave less room round it, still a body's width, and keep only 90 units off
    // a doorway instead of 170: see placeLoose.)
    for (int tries = 0; tries < 40; tries++) {
        const bool loose = tries >= 24;
        const bool turn = rand_.nextBoolean();
        const int pw = turn ? h : w, ph = turn ? w : h;
        if (a.width - 120 - pw <= 0 || a.height - 120 - ph <= 0) {
            continue;
        }
        const IRect r{a.x + 60 + rand_.nextInt(a.width - 120 - pw), a.y + 60 + rand_.nextInt(a.height - 120 - ph), pw, ph};
        if (loose ? canPlaceLoose(r, std::min(clearance, 45)) : canPlace(r, clearance)) {
            wall(r, m, tint, height);
            return true;
        }
    }
    // Last, for a room only about 250 wide or one mostly taken by a stair hall and its doorways' approaches: every
    // spot on a 10-unit grid as little as 30 off the walls with 20 round it, one of those that fit picked at random.
    // (A random try rarely lands in the one narrow strip left; the piece then stands near a wall.)
    std::vector<IRect> fits;
    for (int turn = 0; turn < 2; turn++) {
        const int pw = turn ? h : w, ph = turn ? w : h;
        for (int y = a.y + 30; y + ph <= a.y + a.height - 30; y += 10) {
            for (int x = a.x + 30; x + pw <= a.x + a.width - 30; x += 10) {
                const IRect r{x, y, pw, ph};
                if (canPlaceLoose(r, std::min(clearance, 20))) {
                    fits.push_back(r);
                }
            }
        }
    }
    if (fits.empty()) {
        return false;
    }
    wall(fits[static_cast<size_t>(rand_.nextInt(static_cast<int>(fits.size())))], m, tint, height);
    return true;
}

// A room of a building that is not an office: what stands in it says what the building is.
void MapGenerator::furnishRoom(const Room& room) {
    const IRect& a = room.r;
    const bool small = a.width * a.height < 260 * 300;
    const IRect rug{a.x + 16, a.y + 16, a.width - 32, a.height - 32};
    auto cover = [&](int kind) {
        for (int tries = 0; tries < 12; tries++) {
            const int x = a.x + 60 + rand_.nextInt(std::max(1, a.width - 170));
            const int y = a.y + 60 + rand_.nextInt(std::max(1, a.height - 170));
            if (placeCover(kind, x, y, 70)) {
                return true;
            }
        }
        return false;
    };
    switch (room.kind) {
        case BuildingKind::House:
            // Carpet in every room; a table, and a cupboard's worth of boxes in the bigger ones.
            paintRect(rug, kPaintCarpetSand);
            placeFurniture(a, 110, 70, WallMat::Desk, 0.24f, 70, static_cast<uint8_t>(Furniture::Table));
            if (!small) {
                cover(kBoxes);
            }
            break;
        case BuildingKind::Shop:
            // Rows of shelving and a counter; the small rooms at the back hold the stock.
            if (small) {
                cover(kBoxes);
                cover(kCrates);
                break;
            }
            for (int k = 0; k < 3; k++) {
                placeFurniture(a, 170, 32, WallMat::Rack, 0.5f, 75);
            }
            placeFurniture(a, 170, 48, WallMat::Desk, 0.3f, 75, static_cast<uint8_t>(Furniture::Counter));
            break;
        case BuildingKind::Clinic:
            // Blue floor, two beds to a ward, a water cooler.
            paintRect(rug, kPaintCarpetBlue);
            placeFurniture(a, 150, 62, WallMat::Desk, 0.2f, 70, static_cast<uint8_t>(Furniture::Bed));
            if (!small) {
                placeFurniture(a, 150, 62, WallMat::Desk, 0.2f, 70, static_cast<uint8_t>(Furniture::Bed));
                cover(kCooler);
            }
            break;
        case BuildingKind::Bar:
            // A long counter and a few small tables; kegs and boxes in the back rooms.
            if (small) {
                cover(kBoxes);
                break;
            }
            placeFurniture(a, 230, 46, WallMat::Desk, 0.34f, 80, static_cast<uint8_t>(Furniture::Counter));
            for (int k = 0; k < 3; k++) {
                placeFurniture(a, 64, 64, WallMat::Desk, 0.24f, 75, static_cast<uint8_t>(Furniture::Table));
            }
            break;
        case BuildingKind::Workshop:
            // A marked floor, a workbench, a rack of parts and crates.
            if (!small) {
                paintRect({a.x + 40, a.y + 40, a.width - 80, PAINT_CELL}, kPaintHazard);
                paintRect({a.x + 40, a.y + a.height - 40 - PAINT_CELL, a.width - 80, PAINT_CELL}, kPaintHazard);
                placeFurniture(a, 170, 34, WallMat::Rack, 0.82f, 75);
            }
            placeFurniture(a, 150, 56, WallMat::Desk, 0.3f, 70, static_cast<uint8_t>(Furniture::Bench));
            cover(kCrates);
            break;
        case BuildingKind::Storehouse:
        default:
            // Racking and stacked goods.
            if (!small) {
                placeFurniture(a, 190, 36, WallMat::Rack, 0.82f, 75);
                placeFurniture(a, 190, 36, WallMat::Rack, 0.82f, 75);
            }
            cover(kCrates);
            cover(kBoxes);
            break;
    }
}

MapGenerator::Gap MapGenerator::randomGap(int a, int b, int width) {
    if (width < 0) {
        width = rand_.nextDouble() < 0.5 ? kDoorReserve : kOpenW;
    }
    int margin = width / 2 + 90;
    int lo = a + margin;
    int hi = b - margin;
    int pos = hi > lo ? lo + rand_.nextInt(hi - lo) : (a + b) / 2;
    return {pos, width, width == kDoorReserve};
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
            wall({cur, y, gs - cur, t}, m, runTint_);
        }
        addOpening(g, g.pos, y + t / 2.0, true, t);
        if (!g.door) {
            L.arches.push_back({gs, y, g.width, t});
        }
        if (g.door) {
            // Exactly as thick as the wall: a sliding door must never
            // sweep past the wall face into someone standing against it.
            L.doors.emplace_back(gs, y, g.width, t, 120, 0);
        }
        cur = ge;
    }
    if (x1 - cur >= 12) {
        wall({cur, y, x1 - cur, t}, m, runTint_);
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
            wall({x, cur, t, gs - cur}, m, runTint_);
        }
        addOpening(g, x + t / 2.0, g.pos, false, t);
        if (!g.door) {
            L.arches.push_back({x, gs, t, g.width});
        }
        if (g.door) {
            L.doors.emplace_back(x, gs, t, g.width, 0, 120);
        }
        cur = ge;
    }
    if (y1 - cur >= 12) {
        wall({x, cur, t, y1 - cur}, m, runTint_);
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
    if (e.x < kBorder || e.y < kBorder || e.x + e.width > mapW_ - kBorder || e.y + e.height > mapH_ - kBorder) {
        return false;
    }
    if (touchesWallOrDoor(L, e)) {
        return false;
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

// canPlace for furniture in a cramped room: a doorway's approach (a strip 170 deep each side of the opening) is
// shortened to 90 deep each side; walls, doors and everything else reserved count as usual.
bool MapGenerator::canPlaceLoose(const IRect& r, int clearance) const {
    const IRect e{r.x - clearance, r.y - clearance, r.width + 2 * clearance, r.height + 2 * clearance};
    if (touchesWallOrDoor(L, e)) {
        return false;
    }
    for (IRect q : reserved_) {
        const bool approachX = q.height >= 300 && q.width <= 260;   // across a wall running along X
        const bool approachY = q.width >= 300 && q.height <= 260;
        if (approachX) {
            q = {q.x, q.y + 80, q.width, q.height - 160};
        } else if (approachY) {
            q = {q.x + 80, q.y, q.width - 160, q.height};
        }
        if (q.intersects(r)) {
            return false;
        }
    }
    return true;
}

// Cover pieces at believable heights (fraction of floor-to-ceiling):
// waist-high crates, sandbags and jersey barriers (~0.3) shield a crouched
// body; hedges, blast walls and stacked crates sit well above a standing man
// (0.52) so a kill behind them is out of the next soldier's sight.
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
            auto crate = [&](int cx, int cy) {
                wall({cx, cy, s, s}, WallMat::Crate, 0, rand_.nextDouble() < 0.45 ? 0.80f : 0.3f);
            };
            crate(x, y);
            if (pattern >= 1) {
                crate(x + s, y);
            }
            if (pattern >= 2) {
                crate(x, y + s);
            }
            if (pattern == 3) {
                crate(x + s, y + s);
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
            // Occasionally two stacked: floor to ceiling.
            wall(r, WallMat::Container, static_cast<uint8_t>(rand_.nextInt(kTintCount)),
                 rand_.nextDouble() < 0.45 ? 0.99f : 0.82f);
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
        case kCar: {
            bool horiz = rand_.nextBoolean();
            IRect r = horiz ? IRect{x, y, 176, 82} : IRect{x, y, 82, 176};
            if (!canPlace(r, std::min(clearance, 80))) {
                return false;
            }
            wall(r, WallMat::Car, static_cast<uint8_t>(rand_.nextInt(kTintCount)), 0.36f);
            return true;
        }
        case kSandbags: {
            bool horiz = rand_.nextBoolean();
            IRect r = horiz ? IRect{x, y, 170, 46} : IRect{x, y, 46, 170};
            if (!canPlace(r, clearance)) {
                return false;
            }
            wall(r, WallMat::Sandbag, 0, 0.3f);
            return true;
        }
        case kPlanter: {
            IRect r{x, y, range(90, 130), range(90, 130)};
            if (!canPlace(r, clearance)) {
                return false;
            }
            wall(r, WallMat::Planter, 0, 0.26f);
            return true;
        }
        case kLamp: {
            IRect r{x, y, 26, 26};
            if (!canPlace(r, std::min(clearance, 60))) {
                return false;
            }
            // Not in a carriageway: a pole there is driven through (and stops a body a car throws), #453 CI.
            for (const Road& road : L.roads) {
                const double cx = x + 13.0, cy = y + 13.0;
                const double dx = road.b.x - road.a.x, dy = road.b.y - road.a.y, len = std::hypot(dx, dy);
                if (len < 1) continue;
                const double along = ((cx - road.a.x) * dx + (cy - road.a.y) * dy) / len;
                const double across = std::fabs((cx - road.a.x) * dy - (cy - road.a.y) * dx) / len;
                if (along > -road.half && along < len + road.half && across < road.half + 13) {
                    return false;
                }
            }
            // A street lamp: a slim pole, full height, glows at night. It keeps the old 26-unit footprint for
            // clearance but is only 10 wide, so it does not hide a facade (or its second storey) behind it.
            wall({x + 8, y + 8, 10, 10}, WallMat::Lamp, 0, 1.0f);
            return true;
        }
        case kBarrel: {
            IRect r{x, y, 48, 48};
            if (!canPlace(r, std::min(clearance, 70))) {
                return false;
            }
            wall(r, WallMat::Barrel, static_cast<uint8_t>(rand_.nextInt(kTintCount)), 0.3f);
            // Sometimes a second drum beside it.
            if (rand_.nextBoolean() && canPlace({x + 52, y, 48, 48}, 60)) {
                wall({x + 52, y, 48, 48}, WallMat::Barrel, static_cast<uint8_t>(rand_.nextInt(kTintCount)), 0.3f);
            }
            return true;
        }
        case kDumpster: {
            bool horiz = rand_.nextBoolean();
            IRect r = horiz ? IRect{x, y, 132, 70} : IRect{x, y, 70, 132};
            if (!canPlace(r, std::min(clearance, 80))) {
                return false;
            }
            wall(r, WallMat::Dumpster, static_cast<uint8_t>(rand_.nextInt(2)), 0.34f);
            return true;
        }
        case kBoxes: {
            // A stack of cardboard boxes: one or two, one a bit taller.
            const int s = range(52, 70);
            const bool pair = rand_.nextBoolean();
            const IRect r{x, y, pair ? 2 * s : s, s};
            if (!canPlace(r, std::min(clearance, 70))) {
                return false;
            }
            wall({x, y, s, s}, WallMat::Cardboard, 0, rand_.nextDouble() < 0.4 ? 0.46f : 0.3f);
            if (pair) {
                wall({x + s, y, s, s}, WallMat::Cardboard, 0, 0.3f);
            }
            return true;
        }
        case kCooler: {
            IRect r{x, y, 34, 34};
            if (!canPlace(r, std::min(clearance, 60))) {
                return false;
            }
            wall(r, WallMat::Cooler, 0, 0.5f);
            return true;
        }
        case kHedge: {
            bool horiz = rand_.nextBoolean();
            IRect r = horiz ? IRect{x, y, 190, 56} : IRect{x, y, 56, 190};
            if (!canPlace(r, std::min(clearance, 80))) {
                return false;
            }
            wall(r, WallMat::Hedge, 0, static_cast<float>(0.80 + rand_.nextDouble() * 0.14));   // taller than a standing man
            return true;
        }
        case kTall: {
            const int pick = rand_.nextInt(3);
            const bool horiz = rand_.nextBoolean();
            if (pick == 0) {
                // A concrete blast wall (T-wall): a slab taller than a man.
                const int len = range(150, 220);
                const IRect r = horiz ? IRect{x, y, len, 34} : IRect{x, y, 34, len};
                if (!canPlace(r, clearance)) {
                    return false;
                }
                wall(r, WallMat::Barrier, 1, 0.92f);
                return true;
            }
            if (pick == 1) {
                // Crates stacked two high, sometimes three.
                const int s = range(80, 96);
                const IRect r = horiz ? IRect{x, y, 2 * s, s} : IRect{x, y, s, 2 * s};
                if (!canPlace(r, clearance)) {
                    return false;
                }
                wall({x, y, s, s}, WallMat::Crate, 0, rand_.nextBoolean() ? 0.92f : 0.80f);
                wall(horiz ? IRect{x + s, y, s, s} : IRect{x, y + s, s, s}, WallMat::Crate, 0, 0.80f);
                return true;
            }
            const int len = range(220, 280);
            const IRect r = horiz ? IRect{x, y, len, 92} : IRect{x, y, 92, len};
            if (!canPlace(r, clearance)) {
                return false;
            }
            wall(r, WallMat::Container, static_cast<uint8_t>(rand_.nextInt(kTintCount)), 0.99f);
            return true;
        }
        default: {
            bool horiz = rand_.nextBoolean();
            IRect r = horiz ? IRect{x, y, 150, 40} : IRect{x, y, 40, 150};
            if (!canPlace(r, clearance)) {
                return false;
            }
            wall(r, WallMat::Barrier, 0, 0.3f);
            return true;
        }
    }
}

int MapGenerator::scatter(const IRect& area, int count, int kinds, int clearance) {
    std::vector<int> pool;
    for (int k : {kCrates, kContainer, kPillar, kBarrier, kCar, kSandbags, kPlanter, kBarrel, kDumpster, kHedge, kLamp,
                  kBoxes, kCooler, kTall}) {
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

// Open ground gets roughly one tall piece per 0.4 million square units, so a man on his feet can always find
// something to stand behind. Roads stay clear for the traffic.
void MapGenerator::tallCover() {
    for (const Road& rd : L.roads) {
        const int x0 = static_cast<int>(std::min(rd.a.x, rd.b.x) - rd.half), x1 = static_cast<int>(std::max(rd.a.x, rd.b.x) + rd.half);
        const int y0 = static_cast<int>(std::min(rd.a.y, rd.b.y) - rd.half), y1 = static_cast<int>(std::max(rd.a.y, rd.b.y) + rd.half);
        reserved_.push_back({x0, y0, x1 - x0, y1 - y0});
    }
    const int want = static_cast<int>(static_cast<double>(mapW_) * mapH_ / 400000.0);
    int placed = 0;
    for (int attempt = 0; attempt < want * 40 && placed < want; attempt++) {
        const int x = kBorder + 60 + rand_.nextInt(std::max(1, mapW_ - 2 * kBorder - 400));
        const int y = kBorder + 60 + rand_.nextInt(std::max(1, mapH_ - 2 * kBorder - 400));
        // Out of doors only: inside a building's shell is for furniture.
        bool inside = false;
        for (const BuildingInfo& b : buildings_) {
            inside = inside || b.r.contains(x, y) || b.r.contains(x + 200, y + 200);
        }
        ZoneType z = L.baseZone;
        for (const Zone& zn : L.zones) {
            if (zn.r.contains(x + 100, y + 100)) {
                z = zn.type;
            }
        }
        if (inside || !outdoor(z)) {
            continue;
        }
        placed += placeCover(kTall, x, y, 110) ? 1 : 0;
    }
}

// ============================================================
// FLOORS ABOVE AND BELOW GROUND
// ============================================================
//
// Some buildings get a second floor, a basement, or both. Each is its own
// level: the building's footprint with solid ground all around it, a closed
// shell with no windows, and rooms inside. A staircase (a patch of striped
// floor) joins it to the ground floor at the same spot on both levels.

namespace {

constexpr int kStairW = 130;
constexpr int kStairH = 200;

// Axis-aligned rectangle minus a hole: up to four pieces that remain.
std::vector<IRect> without(const IRect& w, const IRect& h) {
    std::vector<IRect> out;
    if (!w.intersects(h)) {
        out.push_back(w);
        return out;
    }
    const int wx1 = w.x + w.width, wy1 = w.y + w.height;
    const int hx1 = h.x + h.width, hy1 = h.y + h.height;
    if (h.y > w.y) {
        out.push_back({w.x, w.y, w.width, h.y - w.y});
    }
    if (hy1 < wy1) {
        out.push_back({w.x, hy1, w.width, wy1 - hy1});
    }
    const int midY0 = std::max(w.y, h.y), midY1 = std::min(wy1, hy1);
    if (h.x > w.x) {
        out.push_back({w.x, midY0, h.x - w.x, midY1 - midY0});
    }
    if (hx1 < wx1) {
        out.push_back({hx1, midY0, wx1 - hx1, midY1 - midY0});
    }
    return out;
}

} // namespace

// Cuts a hole in every wall and doorway of this level (the stairwell).
void MapGenerator::carve(const IRect& hole) {
    std::vector<IRect> walls;
    std::vector<WallMat> mats;
    std::vector<uint8_t> tints;
    std::vector<float> heights;
    for (size_t i = 0; i < L.walls.size(); i++) {
        if (!L.walls[i].intersects(hole)) {
            walls.push_back(L.walls[i]);
            mats.push_back(L.wallMat[i]);
            tints.push_back(L.wallTint[i]);
            heights.push_back(L.wallHeight[i]);
            continue;
        }
        for (const IRect& piece : without(L.walls[i], hole)) {
            if (piece.width >= 12 && piece.height >= 12) {
                walls.push_back(piece);
                mats.push_back(L.wallMat[i]);
                tints.push_back(L.wallTint[i]);
                heights.push_back(L.wallHeight[i]);
            }
        }
    }
    L.walls = walls;
    L.wallMat = mats;
    L.wallTint = tints;
    L.wallHeight = heights;
    L.doors.erase(std::remove_if(L.doors.begin(), L.doors.end(), [&](const Door& d) { return d.rect().intersects(hole); }),
                  L.doors.end());
    L.arches.erase(std::remove_if(L.arches.begin(), L.arches.end(), [&](const IRect& r) { return r.intersects(hole); }),
                   L.arches.end());
    L.decor.erase(std::remove_if(L.decor.begin(), L.decor.end(), [&](const Decor& d) { return d.r.intersects(hole); }),
                  L.decor.end());
}

// Real geometry for a staircase patch: one flight climbing a whole storey, from the patch's low-coordinate end
// (where you step on, down below) to its high end (where you step off, up above). On the floor where the flight
// goes up it is a tread per step, each a little taller than the last, up to the ceiling; on the floor above (or
// below) the same patch is the open stairwell, with a guard rail along its two sides and across its low end. The
// treads and rails are scenery (kTintStep): they never block movement, paths, shots or sight. Invisible rails
// (kTintVoid) just outside the long sides, and across the low end of the opening, keep bodies from stepping on or
// off the flight sideways or falling into the well; shots and sight pass them.
void MapGenerator::stairGeometry(const IRect& stair, bool up) {
    constexpr int kSteps = 8;
    constexpr int kRail = 8;           // a guard rail's thickness
    const bool alongX = stair.width > stair.height;
    const int len = alongX ? stair.width : stair.height;
    const int wide = alongX ? stair.height : stair.width;
    if (len < kSteps * 6 || wide < 3 * kRail) {
        return;                        // too small a patch to read as steps
    }
    const uint8_t step = static_cast<uint8_t>(kTintStep);
    const uint8_t block = static_cast<uint8_t>(kTintVoid);
    // Side rails, just outside the long sides of the patch (bodies only).
    if (alongX) {
        wall({stair.x, stair.y - kRail, len, kRail}, WallMat::Concrete, block);
        wall({stair.x, stair.y + wide, len, kRail}, WallMat::Concrete, block);
    } else {
        wall({stair.x - kRail, stair.y, kRail, len}, WallMat::Concrete, block);
        wall({stair.x + wide, stair.y, kRail, len}, WallMat::Concrete, block);
    }
    if (!up) {
        // The stairwell: a waist-high guard rail round the opening, open at its high end where the flight arrives.
        if (alongX) {
            wall({stair.x, stair.y - kRail, len, kRail}, WallMat::Concrete, step, 0.55f);
            wall({stair.x, stair.y + wide, len, kRail}, WallMat::Concrete, step, 0.55f);
            wall({stair.x - kRail, stair.y - kRail, kRail, wide + 2 * kRail}, WallMat::Concrete, step, 0.55f);
            wall({stair.x - kRail, stair.y - kRail, kRail, wide + 2 * kRail}, WallMat::Concrete, block);
        } else {
            wall({stair.x - kRail, stair.y, kRail, len}, WallMat::Concrete, step, 0.55f);
            wall({stair.x + wide, stair.y, kRail, len}, WallMat::Concrete, step, 0.55f);
            wall({stair.x - kRail, stair.y - kRail, wide + 2 * kRail, kRail}, WallMat::Concrete, step, 0.55f);
            wall({stair.x - kRail, stair.y - kRail, wide + 2 * kRail, kRail}, WallMat::Concrete, block);
        }
        return;
    }
    // Nobody walks onto the flight from its top end down here: there it is a storey high.
    if (alongX) {
        wall({stair.x + len, stair.y - kRail, kRail, wide + 2 * kRail}, WallMat::Concrete, block);
    } else {
        wall({stair.x - kRail, stair.y + len, wide + 2 * kRail, kRail}, WallMat::Concrete, block);
    }
    // Treads, the full width of the flight, lowest at the end you step on from (its low-coordinate end), the last
    // one level with the floor above.
    const int tread = len / kSteps;
    for (int k = 0; k < kSteps; k++) {
        const int a = k * tread;
        const int d = (k == kSteps - 1 ? len - a : tread);
        const float h = static_cast<float>(kStairClimb * (k + 1) / kSteps);
        if (alongX) {
            wall({stair.x + a, stair.y, d, wide}, WallMat::Concrete, step, h);
        } else {
            wall({stair.x, stair.y + a, wide, d}, WallMat::Concrete, step, h);
        }
    }
}

// Where you stand on stepping off a flight onto a floor: just past its low end on the floor it goes up from, just
// past its high end on the floor it arrives at from below.
static Vec2 stairExit(const IRect& stair, bool upHere) {
    constexpr double kOff = 60;   // well onto the landing, clear of the flight
    const bool alongX = stair.width > stair.height;
    const double cx = stair.x + stair.width / 2.0, cy = stair.y + stair.height / 2.0;
    if (alongX) {
        return {upHere ? stair.x - kOff : stair.x + stair.width + kOff, cy};
    }
    return {cx, upHere ? stair.y - kOff : stair.y + stair.height + kOff};
}

// The floor a flight needs kept clear round it: a landing beyond each end (where you step on and off) and the
// strips along its sides where its rails stand.
static std::vector<IRect> stairClearance(const IRect& r) {
    constexpr int kLanding = 100, kSide = 14;
    if (r.width > r.height) {
        return {{r.x - kLanding, r.y - kSide, kLanding, r.height + 2 * kSide},
                {r.x + r.width, r.y - kSide, kLanding, r.height + 2 * kSide},
                {r.x, r.y - kSide, r.width, kSide},
                {r.x, r.y + r.height, r.width, kSide}};
    }
    return {{r.x - kSide, r.y - kLanding, r.width + 2 * kSide, kLanding},
            {r.x - kSide, r.y + r.height, r.width + 2 * kSide, kLanding},
            {r.x - kSide, r.y, kSide, r.height},
            {r.x + r.width, r.y, kSide, r.height}};
}

// A clear patch of floor inside a building, away from its doorways and cover.
bool MapGenerator::looseProp(size_t wall) const {
    const WallMat m = L.wallMat[wall];
    return L.wallHeight[wall] < 0.99f
           && (m == WallMat::Crate || m == WallMat::Cardboard || m == WallMat::Barrel || m == WallMat::Cooler
               || m == WallMat::Desk);
}

bool MapGenerator::findStairSpot(const BuildingInfo& b, bool upHere, IRect& out) {
    // How much of the building's floor can be walked from a spot before any stairs stand there is the measure a
    // flight must not lower: it may never wall a room off or cut the floor in two.
    // Prefer plenty of room round it; settle for less in tight buildings.
    // (Ignoring loose props, the search starts where it no longer asks canPlace, which counts every wall.)
    for (int tries = stairIgnoresProps_ ? 300 : 0; tries < 900; tries++) {
        const int clearance = tries < 160 ? 50 : tries < 300 ? 32 : tries < 500 ? 18 : tries < 700 ? 8 : 0;
        const bool tall = rand_.nextBoolean();
        // Late in the search settle for a smaller patch of stairs.
        const double shrink = tries < 500 ? 1.0 : 0.8;
        const int w = static_cast<int>((tall ? kStairW : kStairH) * shrink);
        const int h = static_cast<int>((tall ? kStairH : kStairW) * shrink);
        const int x = b.r.x + kOuterT + 110 + rand_.nextInt(std::max(1, b.r.width - 2 * kOuterT - 220 - w));
        const int y = b.r.y + kOuterT + 110 + rand_.nextInt(std::max(1, b.r.height - 2 * kOuterT - 220 - h));
        const IRect r{x, y, w, h};
        // Must be in the open (nothing within 90 of it) and nowhere near the ground floor's other stairs.
        bool clash = false;
        for (const Stair& s : L.stairs) {
            clash = clash || s.rect.intersects({r.x - 200, r.y - 200, r.width + 400, r.height + 400});
        }
        // Early on keep clear of the doorways' reserved approaches too; in a tight building, only of walls.
        bool ok = false;
        if (tries < 300) {
            ok = canPlace(r, clearance);
        } else {
            const IRect e{r.x - clearance, r.y - clearance, r.width + 2 * clearance, r.height + 2 * clearance};
            ok = true;
            for (size_t wi = 0; wi < L.walls.size(); wi++) {
                ok = ok && ((stairIgnoresProps_ && looseProp(wi)) || !L.walls[wi].intersects(e));
            }
            for (const Door& d : L.doors) {
                ok = ok && !d.rect().intersects({e.x - 30, e.y - 30, e.width + 60, e.height + 60});
            }
        }
        // Whatever else gives way in a tight building, the landings at both ends and the strips for the rails stay
        // clear: nothing may stand where you step on or off.
        for (const IRect& c : stairClearance(r)) {
            for (size_t wi = 0; wi < L.walls.size(); wi++) {
                ok = ok && ((stairIgnoresProps_ && looseProp(wi)) || !L.walls[wi].intersects(c));
            }
            for (const Door& d : L.doors) {
                ok = ok && !d.rect().intersects({c.x - 10, c.y - 10, c.width + 20, c.height + 20});
            }
            for (const IRect& a : L.arches) {
                ok = ok && !a.intersects(c);   // nor across a doorless opening
            }
        }
        // Never in front of a doorway or an opening, and never across the only way between two parts of the floor
        // (however tight the building: then it gets no stairs).
        if (!clash && ok && openingsCrowdedByStair(L, r) == 0
            && reachShare(L, b.r, r, upHere) >= reachShare(L, b.r, r, upHere, false) - 0.04) {
            out = r;
            return true;
        }
    }
    return false;
}

void MapGenerator::addFloors() {
    std::vector<BuildingInfo> pool;
    for (const BuildingInfo& b : buildings_) {
        if (b.r.width >= (everyBuildingHasUpper_ ? 520 : 600) && b.r.height >= (everyBuildingHasUpper_ ? 420 : 480)) {
            pool.push_back(b);
        }
    }
    for (size_t i = pool.size(); i > 1; i--) {
        std::swap(pool[i - 1], pool[static_cast<size_t>(rand_.nextInt(static_cast<int>(i)))]);
    }
    for (size_t i = 0; i < pool.size(); i++) {
        if (featured_.width > 0 && pool[i].r.x == featured_.x && pool[i].r.y == featured_.y) {
            std::swap(pool[0], pool[i]);   // the featured building always gets its floors
        }
    }
    const size_t take = everyBuildingHasUpper_ ? pool.size() : std::min<size_t>(pool.size(), innerArea_ > 20000000 ? 6 : 4);
    for (size_t k = 0; k < take; k++) {
        const BuildingInfo& b = pool[k];
        const bool isFeatured = featured_.width > 0 && b.r.x == featured_.x && b.r.y == featured_.y;
        const bool both = isFeatured || (k == 0 ? rand_.nextDouble() < 0.5 : rand_.nextDouble() < 0.25);
        const bool up = everyBuildingHasUpper_ || k == 0 || rand_.nextDouble() < 0.7;
        const bool down = both || (!up) || rand_.nextDouble() < 0.35;
        for (int pass = 0; pass < 2; pass++) {
            const bool basement = pass == 1;
            if (basement ? !down : !(up || both)) {
                continue;
            }
            // Swaps in other dice for the rest of this pass and puts the map's back when the pass ends.
            struct DiceSwap {
                MapGenerator& g;
                Rng saved;
                DiceSwap(MapGenerator& gen, Rng own) : g(gen), saved(gen.rand_) { g.rand_ = own; }
                ~DiceSwap() { g.rand_ = saved; }
                DiceSwap(const DiceSwap&) = delete;
                DiceSwap& operator=(const DiceSwap&) = delete;
            };
            std::optional<DiceSwap> ownDice;
            IRect stair;
            if (!findStairSpot(b, !basement, stair)) {
                // A town building is always two storeys (#412: a main block lost its stairs to the crates and desks
                // standing about). Look again with loose props out of the way, then clear the ones in the spot.
                if (basement || !everyBuildingHasUpper_) {
                    continue;
                }
                // On its own dice (seeded by the building and the map), so this search never shifts the map's
                // stream: everything generated after it is the same as before (#412).
                // The floor built below draws from them too; the map's own dice come back at the end of this pass.
                ownDice.emplace(*this, Rng(salt_ ^ (static_cast<uint64_t>(b.r.x) * 0x9E3779B97F4A7C15ull)
                                           ^ (static_cast<uint64_t>(b.r.y) * 0xC2B2AE3D27D4EB4Full)));
                stairIgnoresProps_ = true;
                const bool found = findStairSpot(b, true, stair);
                stairIgnoresProps_ = false;
                if (!found) {
                    continue;
                }
                std::vector<IRect> keep = stairClearance(stair);
                keep.push_back({stair.x - 90, stair.y - 90, stair.width + 180, stair.height + 180});
                eraseWallsIf(L, [&](size_t i) {
                    if (!looseProp(i)) {
                        return false;
                    }
                    for (const IRect& k : keep) {
                        if (L.walls[i].intersects(k)) {
                            return true;
                        }
                    }
                    return false;
                });
                pruneDecor(L);
            }
            const int idx = static_cast<int>(L.floors.size());
            // The flight goes up from the ground floor to an upper floor, and up from a basement to the ground floor.
            const Vec2 groundArrive = stairExit(stair, !basement);   // stepping off onto the ground floor
            const Vec2 floorArrive = stairExit(stair, basement);     // stepping off onto the other floor
            L.floors.push_back(makeFloor(b, basement, stair, idx, groundArrive));
            L.stairs.push_back({stair, idx + 1, floorArrive, !basement});   // the floor's patch is the same spot
            paintRect(stair, basement ? kPaintStairDown : kPaintStairUp);
            stairGeometry(stair, !basement);
            reserved_.push_back({stair.x - 30, stair.y - 30, stair.width + 60, stair.height + 60});
            for (const IRect& c : stairClearance(stair)) {
                reserved_.push_back(c);   // nothing placed later may block a landing
            }
            if (!basement) {
                // A building with an upper floor looks like one from outside: mark its exterior walls.
                for (size_t wi = 0; wi < L.walls.size(); wi++) {
                    const IRect& w = L.walls[wi];
                    const bool inside = w.x >= b.r.x - 2 && w.y >= b.r.y - 2 && w.x + w.width <= b.r.x + b.r.width + 2
                            && w.y + w.height <= b.r.y + b.r.height + 2;
                    // A shell piece is thin and flush with the outline, however short (the bits between a door
                    // and a window are short, and a gap in the second storey shows as sky). A pillar or stub
                    // that merely touches the outline is thicker than the shell and is left alone.
                    const int shellT = kOuterT + 4;
                    const bool onEdge = (w.x <= b.r.x + 2 && w.width <= shellT)
                            || (w.y <= b.r.y + 2 && w.height <= shellT)
                            || (w.x + w.width >= b.r.x + b.r.width - 2 && w.width <= shellT)
                            || (w.y + w.height >= b.r.y + b.r.height - 2 && w.height <= shellT);
                    // Only full-height building walls (not crates or fences that happen to stand against them).
                    if (inside && onEdge && L.wallHeight[wi] > 0.99f
                        && (L.wallMat[wi] == WallMat::Brick || L.wallMat[wi] == WallMat::Concrete || L.wallMat[wi] == WallMat::Plaster)) {
                        L.wallTint[wi] |= kTintStorey;
                    }
                }
            }
        }
    }
}

// Whether the landing at the end of a flight where you step off (on a floor it arrives at) reaches most of that
// floor's open area: a flood over a 20-unit grid inside the footprint, walls and the flight itself blocking, doors
// open.
bool MapGenerator::landingOpens(const MapLayout& L, const IRect& stair, bool upHere) {
    return reachShare(L, L.footprint, stair, upHere) >= 0.9;
}

int MapGenerator::openingsCrowdedByStair(const MapLayout& L, const IRect& stair) {
    const IRect body{stair.x - 16, stair.y - 16, stair.width + 32, stair.height + 32};   // the flight and its rails
    int n = 0;
    for (const Door& d : L.doors) {
        const IRect r = d.rect();
        n += IRect{r.x - 70, r.y - 70, r.width + 140, r.height + 140}.intersects(body);
    }
    for (const IRect& r : L.arches) {
        n += IRect{r.x - 70, r.y - 70, r.width + 140, r.height + 140}.intersects(body);
    }
    return n;
}

double MapGenerator::reachShare(const MapLayout& L, const IRect& f, const IRect& stair, bool upHere, bool flightBlocks) {
    constexpr int kCell = 20;
    const int gw = f.width / kCell, gh = f.height / kCell;
    if (gw <= 0 || gh <= 0) {
        return 1.0;
    }
    std::vector<uint8_t> blocked(static_cast<size_t>(gw) * gh, 0), seen(blocked.size(), 0);
    for (int y = 0; y < gh; y++) {
        for (int x = 0; x < gw; x++) {
            // Room for a body (about 22 units round) centred on the cell.
            const IRect c{f.x + x * kCell + kCell / 2 - 22, f.y + y * kCell + kCell / 2 - 22, 44, 44};
            bool b = flightBlocks && c.intersects(stair);
            for (size_t w = 0; w < L.walls.size() && !b; w++) {
                b = !(L.wallTint[w] & kTintStep) && L.walls[w].intersects(c)
                        && (flightBlocks || !L.walls[w].intersects({stair.x - 16, stair.y - 16, stair.width + 32, stair.height + 32}));
            }
            blocked[static_cast<size_t>(y) * gw + x] = b;
        }
    }
    const Vec2 from = stairExit(stair, upHere);
    const int sx = static_cast<int>((from.x - f.x) / kCell), sy = static_cast<int>((from.y - f.y) / kCell);
    if (sx < 0 || sy < 0 || sx >= gw || sy >= gh || blocked[static_cast<size_t>(sy) * gw + sx]) {
        return 0.0;
    }
    std::vector<int> stack{sy * gw + sx};
    seen[static_cast<size_t>(sy) * gw + sx] = 1;
    int reached = 0;
    while (!stack.empty()) {
        const int k = stack.back();
        stack.pop_back();
        reached++;
        const int x = k % gw, y = k / gw;
        const int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
        for (const auto& n : nb) {
            if (n[0] < 0 || n[1] < 0 || n[0] >= gw || n[1] >= gh) {
                continue;
            }
            const size_t j = static_cast<size_t>(n[1]) * gw + n[0];
            if (!blocked[j] && !seen[j]) {
                seen[j] = 1;
                stack.push_back(n[1] * gw + n[0]);
            }
        }
    }
    int open = 0;
    for (uint8_t b : blocked) {
        open += !b;
    }
    return open > 0 ? static_cast<double>(reached) / open : 1.0;
}

double MapGenerator::reachFromOutside(const MapLayout& L, const IRect& shell) {
    constexpr int kCell = 20, kRing = 60;
    const IRect f{shell.x - kRing, shell.y - kRing, shell.width + 2 * kRing, shell.height + 2 * kRing};
    const IRect in{shell.x + kOuterT, shell.y + kOuterT, shell.width - 2 * kOuterT, shell.height - 2 * kOuterT};
    const int gw = f.width / kCell, gh = f.height / kCell;
    if (gw <= 2 || gh <= 2) {
        return 1.0;
    }
    std::vector<uint8_t> blocked(static_cast<size_t>(gw) * gh, 0), seen(blocked.size(), 0);
    std::vector<int> stack;
    for (int y = 0; y < gh; y++) {
        for (int x = 0; x < gw; x++) {
            const IRect c{f.x + x * kCell + kCell / 2 - 22, f.y + y * kCell + kCell / 2 - 22, 44, 44};
            bool b = false;
            for (size_t w = 0; w < L.walls.size() && !b; w++) {
                b = !(L.wallTint[w] & kTintStep) && L.walls[w].intersects(c);
            }
            const size_t k = static_cast<size_t>(y) * gw + x;
            blocked[k] = b;
            if (!b && (x == 0 || y == 0 || x == gw - 1 || y == gh - 1)) {
                seen[k] = 1;
                stack.push_back(static_cast<int>(k));
            }
        }
    }
    while (!stack.empty()) {
        const int k = stack.back();
        stack.pop_back();
        const int x = k % gw, y = k / gw;
        const int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
        for (const auto& n : nb) {
            if (n[0] < 0 || n[1] < 0 || n[0] >= gw || n[1] >= gh) {
                continue;
            }
            const size_t j = static_cast<size_t>(n[1]) * gw + n[0];
            if (!blocked[j] && !seen[j]) {
                seen[j] = 1;
                stack.push_back(n[1] * gw + n[0]);
            }
        }
    }
    int open = 0, reached = 0;
    for (int y = 0; y < gh; y++) {
        for (int x = 0; x < gw; x++) {
            const size_t k = static_cast<size_t>(y) * gw + x;
            if (!blocked[k] && in.contains(f.x + x * kCell + kCell / 2.0, f.y + y * kCell + kCell / 2.0)) {
                open++;
                reached += seen[k];
            }
        }
    }
    return open > 0 ? static_cast<double>(reached) / open : 1.0;
}

std::shared_ptr<MapLayout> MapGenerator::makeFloor(const BuildingInfo& b, bool basement, const IRect& stair,
                                                   int /*groundIdx*/, Vec2 groundArrive) {
    // Its rooms are laid out afresh until the head of the flight opens onto the rest of the floor: you must never
    // step off the stairs into a room with no way out.
    for (int attempt = 0;; attempt++) {
        MapGenerator g(rand_);
        g.dressSalt_ = salt_ ^ (basement ? 0xB45Eull : 0x0BEEull);   // (its rooms dressed differently on each map)
        g.mapW_ = mapW_;
        g.mapH_ = mapH_;
        g.noWindows_ = true;
        g.L.name = L.name;
        g.L.level = basement ? -1 : 1;
        g.L.footprint = b.r;
        g.L.width = mapW_;
        g.L.height = mapH_;
        g.L.baseZone = basement ? ZoneType::Basement : ZoneType::Interior;
        g.L.paint.assign(static_cast<size_t>(mapW_ / PAINT_CELL) * (mapH_ / PAINT_CELL), kPaintNone);

        // Solid ground all round the building: this level is only the footprint. Round an upper floor it is open
        // air one storey up: it still stops bodies and paths, but sight and shots pass it (kTintVoid), and the
        // level outside the building counts as out of doors, so the street seen through a window is lit by the sky.
        const IRect r = b.r;
        const uint8_t around = basement ? 0 : kTintVoid;
        g.wall({0, 0, mapW_, r.y}, WallMat::Concrete, around);
        g.wall({0, r.y + r.height, mapW_, mapH_ - r.y - r.height}, WallMat::Concrete, around);
        g.wall({0, r.y, r.x, r.height}, WallMat::Concrete, around);
        g.wall({r.x + r.width, r.y, mapW_ - r.x - r.width, r.height}, WallMat::Concrete, around);
        if (!basement) {
            g.L.baseZone = ZoneType::Street;
        }

        const ZoneType zone = basement ? ZoneType::Basement : ZoneType::Interior;
        const WallMat inner = basement ? WallMat::Concrete : WallMat::Plaster;
        const WallMat outer = basement ? WallMat::Concrete : b.outer;
        // An upper floor has a row of windows in its outer walls, like the storey below (brick and concrete).
        g.noWindows_ = basement;
        // The stairwell with its landings is a hall no partition may cross: the rooms are laid out round it, so no
        // wall has to be cut for it and no door opens onto its rail. After many failed layouts: one open floor.
        const bool alongX = stair.width > stair.height;
        g.forceLook_ = b.look;       // the same building as the storey below: its colour (the rooms stay offices)
        g.keepClear_ = alongX ? IRect{stair.x - 115, stair.y - 75, stair.width + 230, stair.height + 150}
                              : IRect{stair.x - 75, stair.y - 115, stair.width + 150, stair.height + 230};
        const bool openFloor = attempt >= 30;
        g.building(r, outer, inner, zone, basement ? g.range(330, 400) : g.range(260, 330), 0, 0, !openFloor, 0);
        g.noWindows_ = true;
        const IRect hole{stair.x - 30, stair.y - 30, stair.width + 60, stair.height + 60};
        g.carve(hole);
        g.reserved_.push_back(hole);
        // The landings up here too: partitions and doors there are taken out, and furniture keeps off. (The flight
        // stands well inside the shell, so a landing never reaches the outer walls.)
        for (const IRect& c : stairClearance(stair)) {
            g.carve(c);
            g.reserved_.push_back(c);
        }

        g.furnishRooms();
        const IRect inside{r.x + kOuterT, r.y + kOuterT, r.width - 2 * kOuterT, r.height - 2 * kOuterT};
        if (basement) {
            g.scatter(inside, g.range(9, 13), g.kCrates | g.kBoxes | g.kBarrel | g.kBarrier, 90);
        } else {
            g.scatter(inside, g.range(2, 4), g.kBoxes | g.kCooler, 100);
        }
        g.paintRect(stair, basement ? kPaintStairUp : kPaintStairDown);
        g.stairGeometry(stair, basement);
        g.L.stairs.push_back({stair, 0, groundArrive, basement});
        g.L.spawn = stairExit(stair, basement);
        for (Door& d : g.L.doors) {
            d.locked = rand_.nextDouble() < 0.3;
        }
        if (openFloor || (landingOpens(g.L, stair, basement) && openingsCrowdedByStair(g.L, stair) == 0)) {
            return std::make_shared<MapLayout>(std::move(g.L));
        }
    }
}
