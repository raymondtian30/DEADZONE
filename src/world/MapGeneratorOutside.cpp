#include <algorithm>
#include <cmath>
#include <vector>

#include "core/Config.h"
#include "world/MapGenerator.h"

// ============================================================
// THE OUTSIDE
// ============================================================
//
// Every layout is a walled compound in open country. The finished layout is moved into the middle of a bigger
// map; its old border becomes the compound's perimeter wall, with gaps in it to sneak through (on an office,
// doors in the building's outer wall). Round it:
//
//   - a band of mountains at the map edge (tall rock you cannot climb), with rock ledges at their foot that you
//     can jump up on: vantage points that see over the perimeter wall into the compound
//   - on one side a deep open field, where the player starts at the far edge
//   - bushes, trees, boulders, outcrops and ditches to hide and sneak in
//
// A staged map keeps its order: the field lies off the first section, and only that section's stretch of the
// perimeter has gaps, so the later sections are still entered through their gates.

namespace {

constexpr int kBorderT = 30;        // the old map border, now the compound's perimeter (as thick)
constexpr int kSideMargin = 1600;   // the outside on three sides (multiples of 64 keep the zone grid in line)
constexpr int kFieldDepth = 3584;   // the open field on the fourth side
constexpr float kPerimeterH = 0.72f;  // a compound wall: higher than a jump, low enough to see over from a ledge
constexpr int kKeepOff = 340;       // open ground kept along the outside of the perimeter (no hopping it off a rock)
constexpr int kMountMin = 260, kMountMax = 500;   // depth of the mountain band at the map edge
constexpr float kLedgeH = 0.6f;     // a vantage ledge: just under bal::PERCH_MAX, so a jump lands on it
constexpr float kStepH = 0.3f;

} // namespace

void MapGenerator::addOutside() {
    const int innerW = mapW_, innerH = mapH_;
    innerArea_ = innerW * innerH;
    const ZoneType inner = L.baseZone;
    const bool staged = !L.stages.empty();

    // The field goes off the first section of a staged map (where the player has to start); anywhere otherwise.
    int side;
    if (staged) {
        const IRect& s0 = L.stages[0].area;
        const double cx = (s0.x + s0.width / 2.0 - innerW / 2.0) / innerW, cy = (s0.y + s0.height / 2.0 - innerH / 2.0) / innerH;
        side = std::fabs(cx) > std::fabs(cy) ? (cx < 0 ? 3 : 1) : (cy < 0 ? 0 : 2);
    } else {
        side = rand_.nextInt(4);
    }
    const int mT = side == 0 ? kFieldDepth : kSideMargin, mR = side == 1 ? kFieldDepth : kSideMargin;
    const int mB = side == 2 ? kFieldDepth : kSideMargin, mL = side == 3 ? kFieldDepth : kSideMargin;

    // The old border (border() put it up first) makes way for the perimeter.
    if (L.walls.size() >= 4 && L.walls[0].x == 0 && L.walls[0].y == 0 && L.walls[0].width == innerW) {
        L.walls.erase(L.walls.begin(), L.walls.begin() + 4);
        L.wallMat.erase(L.wallMat.begin(), L.wallMat.begin() + 4);
        L.wallTint.erase(L.wallTint.begin(), L.wallTint.begin() + 4);
        L.wallHeight.erase(L.wallHeight.begin(), L.wallHeight.begin() + 4);
    }
    shiftLayout(mL, mT);

    // The floor paint moves with it.
    const int opw = innerW / PAINT_CELL, oph = innerH / PAINT_CELL;
    std::vector<uint8_t> old = std::move(L.paint);
    mapW_ = innerW + mL + mR;
    mapH_ = innerH + mT + mB;
    const int npw = mapW_ / PAINT_CELL, nph = mapH_ / PAINT_CELL;
    L.paint.assign(static_cast<size_t>(npw) * nph, kPaintNone);
    for (int y = 0; y < oph; y++) {
        for (int x = 0; x < opw; x++) {
            L.paint[static_cast<size_t>(y + mT / PAINT_CELL) * npw + x + mL / PAINT_CELL] = old[static_cast<size_t>(y) * opw + x];
        }
    }

    compound_ = {mL, mT, innerW, innerH};
    L.compound = compound_;
    L.fieldSide = side;
    L.zones.insert(L.zones.begin(), Zone{compound_, inner});
    L.baseZone = ZoneType::Field;
    if (staged) {
        // The first section reaches out over the field to the map edge: the start is in it.
        IRect& a = L.stages[0].area;
        if (side == 3) { a.width += a.x; a.x = 0; }
        else if (side == 1) { a.width = mapW_ - a.x; }
        else if (side == 0) { a.height += a.y; a.y = 0; }
        else { a.height = mapH_ - a.y; }
    }

    perimeter(side, outdoor(inner));
    mountains();
    L.spawn = outsideSpawn(side);
    vantageLedges(side);
    hills();
    fieldCover();
    outsideDetail();
}

void MapGenerator::shiftLayout(int dx, int dy) {
    auto move = [&](IRect& r) {
        r.x += dx;
        r.y += dy;
    };
    auto movePt = [&](Vec2& p) {
        p.x += dx;
        p.y += dy;
    };
    for (IRect& r : L.walls) move(r);
    for (Door& d : L.doors) {
        d.x += dx;
        d.y += dy;
    }
    for (IRect& r : L.arches) move(r);
    for (Zone& z : L.zones) move(z.r);
    for (Vec2& p : L.chokepoints) movePt(p);
    for (Road& rd : L.roads) {
        movePt(rd.a);
        movePt(rd.b);
    }
    movePt(L.spawn);
    for (Stage& s : L.stages) move(s.area);
    movePt(L.extraction);
    for (BuildingInfo& b : buildings_) {
        move(b.r);
        move(b.in);
    }
    if (featured_.width > 0) move(featured_);
    for (IRect& r : reserved_) move(r);
    for (Opening& o : openings_) {
        o.x += dx;
        o.y += dy;
    }
    for (Room& rm : rooms_) move(rm.r);
}

// The compound's wall, where the old border stood. Gaps (doors on an office) let you in: a few on the field side,
// fewer elsewhere. Each opens onto open floor inside, never into the back of a building. On a staged map only
// the first section's stretch has them.
void MapGenerator::perimeter(int fieldSide, bool lowWall) {
    const IRect c = compound_;
    const int t = kBorderT;
    const bool staged = !L.stages.empty();
    const IRect s0 = staged ? L.stages[0].area : IRect{};
    // Where gaps may go along side s (lo >= hi: none).
    auto span = [&](int s, int& lo, int& hi) {
        const bool horiz = s == 0 || s == 2;
        lo = (horiz ? c.x : c.y) + 260;
        hi = (horiz ? c.x + c.width : c.y + c.height) - 260;
        if (staged) {
            const bool touches = s == 0 ? s0.y <= c.y + t : s == 2 ? s0.y + s0.height >= c.y + c.height - t
                               : s == 3 ? s0.x <= c.x + t : s0.x + s0.width >= c.x + c.width - t;
            if (!touches) {
                hi = lo;
                return;
            }
            lo = std::max(lo, (horiz ? s0.x : s0.y) + 200);
            hi = std::min(hi, (horiz ? s0.x + s0.width : s0.y + s0.height) - 200);
        }
    };
    // Up to `want` gaps on side s whose inside opens onto `depth` units of open floor.
    auto findGaps = [&](int s, int want, int depth) {
        std::vector<Gap> gaps;
        int lo, hi;
        span(s, lo, hi);
        if (hi <= lo) {
            return gaps;
        }
        const std::vector<int>& hints = gapHints_[s];
        const int origin = (s == 0 || s == 2) ? c.x : c.y;
        for (int tries = 0; tries < 400 + static_cast<int>(hints.size()) && static_cast<int>(gaps.size()) < want; tries++) {
            const int gw = lowWall ? range(150, 200) : 135;
            const bool hinted = tries < static_cast<int>(hints.size());
            const int p = hinted ? origin + hints[static_cast<size_t>(tries)] : lo + rand_.nextInt(std::max(1, hi - lo));
            if (hinted && (p < lo || p > hi)) {
                continue;
            }
            bool spaced = true;
            for (const Gap& g : gaps) {
                spaced = spaced && std::abs(g.pos - p) > 700;
            }
            if (!spaced) {
                continue;
            }
            IRect strip;
            switch (s) {
                case 0: strip = {p - gw / 2 - 40, c.y + t, gw + 80, depth}; break;
                case 2: strip = {p - gw / 2 - 40, c.y + c.height - t - depth, gw + 80, depth}; break;
                case 3: strip = {c.x + t, p - gw / 2 - 40, depth, gw + 80}; break;
                default: strip = {c.x + c.width - t - depth, p - gw / 2 - 40, depth, gw + 80}; break;
            }
            bool clear = true;
            for (size_t i = 0; i < L.walls.size() && clear; i++) {
                clear = !L.walls[i].intersects(strip);
            }
            for (const Door& d : L.doors) {
                clear = clear && !d.rect().intersects(strip);
            }
            if (clear) {
                gaps.push_back({p, gw, !lowWall});
            }
        }
        return gaps;
    };
    // The approach to each gap from outside is kept clear of cover.
    auto keepApproach = [&](int s, const Gap& g) {
        const int a0 = g.pos - g.width / 2 - 60, w = g.width + 120;
        switch (s) {
            case 0: reserved_.push_back({a0, c.y - 420, w, 420 + t}); break;
            case 2: reserved_.push_back({a0, c.y + c.height - t, w, 420 + t}); break;
            case 3: reserved_.push_back({c.x - 420, a0, 420 + t, w}); break;
            default: reserved_.push_back({c.x + c.width - t, a0, 420 + t, w}); break;
        }
    };

    int made = 0;
    for (int s = 0; s < 4; s++) {
        const bool horiz = s == 0 || s == 2;
        int want = s == fieldSide ? 3 : s == (fieldSide + 2) % 4 ? 1 : 2;
        if (staged && s != fieldSide) {
            want = 1;
        }
        std::vector<Gap> gaps = findGaps(s, want, 200);
        made += static_cast<int>(gaps.size());
        for (const Gap& g : gaps) {
            keepApproach(s, g);
        }
        if (lowWall) {
            std::sort(gaps.begin(), gaps.end(), [](const Gap& a, const Gap& b) { return a.pos < b.pos; });
            int cur = horiz ? c.x : c.y;
            const int end = horiz ? c.x + c.width : c.y + c.height;
            const int at = s == 0 ? c.y : s == 2 ? c.y + c.height - t : s == 3 ? c.x : c.x + c.width - t;
            auto piece = [&](int a, int b) {
                if (b - a >= 12) {
                    wall(horiz ? IRect{a, at, b - a, t} : IRect{at, a, t, b - a}, WallMat::Concrete, 0, kPerimeterH);
                }
            };
            for (const Gap& g : gaps) {
                piece(cur, g.pos - g.width / 2);
                L.chokepoints.push_back(horiz ? Vec2{static_cast<double>(g.pos), at + t / 2.0} : Vec2{at + t / 2.0, static_cast<double>(g.pos)});
                cur = g.pos + g.width / 2;
            }
            piece(cur, end);
        } else {
            // The office is one building: its outer wall, windows and all, with doors in it.
            runTint_ = kTintWindows;
            if (horiz) {
                runX(c.x, c.x + c.width, s == 0 ? c.y : c.y + c.height - t, t, WallMat::Concrete, gaps);
            } else {
                runY(c.y, c.y + c.height, s == 3 ? c.x : c.x + c.width - t, t, WallMat::Concrete, gaps);
            }
            runTint_ = 0;
        }
    }
    if (made > 0) {
        return;
    }
    // Nowhere had room behind it: settle for a shallower opening, cut into the wall already standing.
    for (int s = 0; s < 4; s++) {
        const bool horiz = s == 0 || s == 2;
        for (const Gap& g : findGaps(s, s == fieldSide ? 2 : 1, 90)) {
            keepApproach(s, g);
            const IRect hole = horiz ? IRect{g.pos - g.width / 2, s == 0 ? c.y : c.y + c.height - t, g.width, t}
                                     : IRect{s == 3 ? c.x : c.x + c.width - t, g.pos - g.width / 2, t, g.width};
            carve(hole);
            L.chokepoints.push_back({hole.x + hole.width / 2.0, hole.y + hole.height / 2.0});
            if (!lowWall) {
                L.doors.emplace_back(hole.x, hole.y, hole.width, hole.height, horiz ? 120 : 0, horiz ? 0 : 120);
            }
        }
    }
}

// Tall rock all along the map edge: an uneven band of crags, some with a lower spur in front. Nothing gets past
// it, and it is far too high to climb.
void MapGenerator::mountains() {
    auto crag = [&](int s, int a, int len, int depth, float h) {
        IRect r;
        switch (s) {
            case 0: r = {a, 0, len, depth}; break;
            case 2: r = {a, mapH_ - depth, len, depth}; break;
            case 3: r = {0, a, depth, len}; break;
            default: r = {mapW_ - depth, a, depth, len}; break;
        }
        wall(r, WallMat::Rock, static_cast<uint8_t>(rand_.nextInt(6)), h);
    };
    for (int s = 0; s < 4; s++) {
        const int total = s == 0 || s == 2 ? mapW_ : mapH_;
        int a = 0;
        while (a < total) {
            const int len = std::min(total - a, range(280, 640));
            const int depth = range(kMountMin, kMountMax);
            crag(s, a, len, depth, static_cast<float>(1.8 + rand_.nextDouble() * 1.4));
            if (rand_.nextDouble() < 0.3 && len > 200) {
                // A lower spur standing out from the face.
                const int sl = len / 2, so = a + range(0, len - sl);
                crag(s, so, sl, depth + range(110, 200), static_cast<float>(1.45 + rand_.nextDouble() * 0.3));
            }
            a += len - range(0, 50);
        }
    }
}

// How far in from the map edge the rock reaches over a stretch [a0, a1) of side s.
static int rockFace(const MapLayout& L, int s, int a0, int a1, int mapW, int mapH) {
    int face = 0;
    for (size_t i = 0; i < L.walls.size(); i++) {
        if (L.wallMat[i] != WallMat::Rock || L.wallHeight[i] < 1.0f) {
            continue;
        }
        const IRect& r = L.walls[i];
        const bool horiz = s == 0 || s == 2;
        const int r0 = horiz ? r.x : r.y, r1 = r0 + (horiz ? r.width : r.height);
        if (r1 <= a0 || r0 >= a1) {
            continue;
        }
        switch (s) {
            case 0: if (r.y == 0) face = std::max(face, r.height); break;
            case 2: if (r.y + r.height == mapH) face = std::max(face, r.height); break;
            case 3: if (r.x == 0) face = std::max(face, r.width); break;
            default: if (r.x + r.width == mapW) face = std::max(face, r.width); break;
        }
    }
    return face;
}

// The start: at the far edge of the field, just in front of the mountains, across from the compound (on a staged
// map, across from the first section).
Vec2 MapGenerator::outsideSpawn(int side) {
    const bool horiz = side == 0 || side == 2;
    int lo = horiz ? compound_.x : compound_.y;
    int hi = lo + (horiz ? compound_.width : compound_.height);
    if (!L.stages.empty()) {
        const IRect& s0 = L.stages[0].area;
        lo = std::max(lo, horiz ? s0.x : s0.y);
        hi = std::min(hi, horiz ? s0.x + s0.width : s0.y + s0.height);
    }
    const int span = hi - lo;
    const int along = lo + span / 2 + static_cast<int>((rand_.nextDouble() - 0.5) * span * 0.5);
    const int in = rockFace(L, side, along - 200, along + 200, mapW_, mapH_) + 230;
    switch (side) {
        case 0: return {static_cast<double>(along), static_cast<double>(in)};
        case 2: return {static_cast<double>(along), static_cast<double>(mapH_ - in)};
        case 3: return {static_cast<double>(in), static_cast<double>(along)};
        default: return {static_cast<double>(mapW_ - in), static_cast<double>(along)};
    }
}

// Rock ledges at the foot of the mountains, a step in front of each: jump up and you look out over the field and
// the perimeter wall into the compound. Three on the field side, one on each of the others.
void MapGenerator::vantageLedges(int fieldSide) {
    for (int s = 0; s < 4; s++) {
        const int count = s == fieldSide ? 3 : 1;
        const bool horiz = s == 0 || s == 2;
        const int lo = (horiz ? compound_.x : compound_.y) + 200;
        const int hi = lo - 400 + (horiz ? compound_.width : compound_.height);
        for (int k = 0; k < count; k++) {
            for (int tries = 0; tries < 12; tries++) {
                const int along = lo + (hi - lo) * (2 * k + 1) / (2 * count) + range(-250, 250);
                const int len = range(230, 300), dep = range(170, 220);
                const int face = rockFace(L, s, along - len / 2, along + len / 2, mapW_, mapH_);
                if (face <= 0) {
                    continue;
                }
                const int in0 = face - 10;   // tucked into the rock face
                const int stepAlong = along + (rand_.nextBoolean() ? -1 : 1) * (len / 2 - 70) - 55;
                IRect slab, step;
                switch (s) {
                    case 0:
                        slab = {along - len / 2, in0, len, dep};
                        step = {stepAlong, in0 + dep, 110, 100};
                        break;
                    case 2:
                        slab = {along - len / 2, mapH_ - in0 - dep, len, dep};
                        step = {stepAlong, mapH_ - in0 - dep - 100, 110, 100};
                        break;
                    case 3:
                        slab = {in0, along - len / 2, dep, len};
                        step = {in0 + dep, stepAlong, 100, 110};
                        break;
                    default:
                        slab = {mapW_ - in0 - dep, along - len / 2, dep, len};
                        step = {mapW_ - in0 - dep - 100, stepAlong, 100, 110};
                        break;
                }
                // Well clear of the perimeter (nobody jumps the wall off a ledge), the start, and other cover.
                const IRect keep{compound_.x - kKeepOff - 60, compound_.y - kKeepOff - 60, compound_.width + 2 * (kKeepOff + 60),
                                 compound_.height + 2 * (kKeepOff + 60)};
                if (keep.intersects(slab) || keep.intersects(step)
                    || std::hypot(L.spawn.x - (slab.x + slab.width / 2.0), L.spawn.y - (slab.y + slab.height / 2.0)) < 420) {
                    continue;
                }
                bool clear = true;
                const IRect around{step.x - 60, step.y - 60, step.width + 120, step.height + 120};
                for (size_t i = 0; i < L.walls.size() && clear; i++) {
                    clear = L.wallMat[i] == WallMat::Rock ? !L.walls[i].intersects(step) : !L.walls[i].intersects(around);
                }
                for (const IRect& res : reserved_) {
                    clear = clear && !res.intersects(slab) && !res.intersects(step);
                }
                if (!clear) {
                    continue;
                }
                wall(slab, WallMat::Rock, 6, kLedgeH);
                wall(step, WallMat::Rock, 7, kStepH);
                reserved_.push_back({slab.x - 90, slab.y - 90, slab.width + 180, slab.height + 180});
                reserved_.push_back({step.x - 120, step.y - 120, step.width + 240, step.height + 240});
                break;
            }
        }
    }
}

// Hills out in the open: rings of rock each a small step (bal::STEP_UP) above the one below, rising to a flat top at
// 0.6 of a wall (as high as a vantage ledge), so you walk up them without jumping, with a few trees round the foot.
// From the top you look over the field cover and the perimeter wall into the compound: places to snipe from. Big
// ones in the field, smaller ones in the side margins.
void MapGenerator::hills() {
    // Clear of the walk round the perimeter with room to pass between a hill and it (a hill never closes a margin).
    const IRect keep{compound_.x - kKeepOff - 220, compound_.y - kKeepOff - 220, compound_.width + 2 * (kKeepOff + 220),
                     compound_.height + 2 * (kKeepOff + 220)};
    const int want = range(5, 6);
    constexpr int kRings = 10;
    int sidesDone = 0;   // bit per side margin that has its small hill
    for (int n = 0, tries = 0; n < want && tries < 900; tries++) {
        // First a small hill in each side margin (the bands between the mountains and the walk round the perimeter),
        // then big ones anywhere (the field).
        int side = -1;
        for (int sd = 0; sd < 4 && side < 0; sd++) {
            if (sd != L.fieldSide && !(sidesDone & (1 << sd)) && tries < 360) {
                side = sd;
            }
        }
        if (tries >= 120 * (__builtin_popcount(static_cast<unsigned>(sidesDone)) + 1) && side >= 0) {
            sidesDone |= 1 << side;   // this margin has no room: move on
            continue;
        }
        const bool small = side >= 0;
        const int w = small ? range(300, 380) : range(620, 820), h = small ? range(300, 380) : range(580, 780);
        int x = range(kMountMax + 60, mapW_ - kMountMax - 60 - w), y = range(kMountMax + 60, mapH_ - kMountMax - 60 - h);
        if (small) {
            // Somewhere in that margin's band, along its whole length.
            const int lo = 260, hi = kSideMargin - kKeepOff - 220;   // from the map edge
            if (side == 0) y = range(lo, std::max(lo, hi - h));
            if (side == 2) y = mapH_ - range(lo, std::max(lo, hi - h)) - h;
            if (side == 3) x = range(lo, std::max(lo, hi - w));
            if (side == 1) x = mapW_ - range(lo, std::max(lo, hi - w)) - w;
        }
        const IRect base{x, y, w, h};
        if (keep.intersects(base) || std::hypot(L.spawn.x - (x + w / 2.0), L.spawn.y - (y + h / 2.0)) < 700
            || !(small ? canPlace(base, 30) : canPlace({x - 60, y - 60, w + 120, h + 120}, 40))) {
            continue;
        }
        bool clear = true;
        for (const IRect& r : reserved_) {
            clear = clear && !r.intersects(base);
        }
        if (!clear) {
            continue;
        }
        const int step = std::min(w, h) * 3 / (8 * kRings);   // each ring inset this much: the top is a quarter of the base
        for (int k = 0; k < kRings; k++) {
            const int in = k * step;
            wall({x + in, y + in, w - 2 * in, h - 2 * in}, WallMat::Rock, static_cast<uint8_t>((k == kRings - 1 ? 6 : 7) | kTintSlope),
                 static_cast<float>(0.06 * (k + 1)));
        }
        reserved_.push_back({x - 140, y - 140, w + 280, h + 280});
        // A few trees round the foot (never on the slopes: they would block the climb).
        const int trees = range(2, 5);
        for (int k = 0; k < trees; k++) {
            const int s = range(26, 36);
            const int side = rand_.nextInt(4);
            const int along = range(0, (side % 2 == 0 ? w : h) - s);
            IRect r = side == 0 ? IRect{x + along, y - s - range(30, 90), s, s}
                    : side == 1 ? IRect{x + w + range(30, 90), y + along, s, s}
                    : side == 2 ? IRect{x + along, y + h + range(30, 90), s, s}
                                : IRect{x - s - range(30, 90), y + along, s, s};
            if (!keep.intersects(r)) {
                wall(r, WallMat::Tree, static_cast<uint8_t>(rand_.nextInt(4)), static_cast<float>(1.8 + rand_.nextDouble() * 0.6));
            }
        }
        if (small) {
            sidesDone |= 1 << side;
        }
        n++;
    }
}

// The small things that make open country look lived in: tufts of grass, gravel and puddles on the ground, a dirt
// track worn from the start toward the compound, pallets, tyres and rubble lying about, and a lamp post off each
// corner of the compound (lit at night).
void MapGenerator::outsideDetail() {
    // Paint may run up to the wall; anything solid keeps off the walk round the outside of the perimeter.
    auto outsideCompound = [&](const IRect& r) {
        const IRect keep{compound_.x - 40, compound_.y - 40, compound_.width + 80, compound_.height + 80};
        return !keep.intersects(r);
    };
    auto clearOfPerimeter = [&](const IRect& r) {
        const IRect keep{compound_.x - kKeepOff - 30, compound_.y - kKeepOff - 30, compound_.width + 2 * (kKeepOff + 30),
                         compound_.height + 2 * (kKeepOff + 30)};
        return !keep.intersects(r);
    };
    auto blob = [&](int cx, int cy, int radius, uint8_t kind) {
        for (int dy = -radius; dy <= radius; dy += PAINT_CELL) {
            for (int dx = -radius; dx <= radius; dx += PAINT_CELL) {
                if (dx * dx + dy * dy > radius * radius || rand_.nextDouble() < 0.25) {
                    continue;
                }
                const IRect cell{cx + dx, cy + dy, PAINT_CELL, PAINT_CELL};
                if (outsideCompound(cell) && cell.x > 0 && cell.y > 0 && cell.x + PAINT_CELL < mapW_ && cell.y + PAINT_CELL < mapH_) {
                    paintRect(cell, kind);
                }
            }
        }
    };
    const double outside = static_cast<double>(mapW_) * mapH_ - static_cast<double>(compound_.width) * compound_.height;
    // Ground: grass tufts everywhere, gravel and puddles here and there.
    const int tufts = static_cast<int>(outside / 90000.0);
    for (int k = 0; k < tufts; k++) {
        blob(range(kMountMax, mapW_ - kMountMax), range(kMountMax, mapH_ - kMountMax), range(16, 40), kPaintGrass);
    }
    for (int k = 0; k < tufts / 8 + 3; k++) {
        blob(range(kMountMax, mapW_ - kMountMax), range(kMountMax, mapH_ - kMountMax), range(40, 90), kPaintGravel);
    }
    for (int k = 0; k < tufts / 12 + 3; k++) {
        blob(range(kMountMax, mapW_ - kMountMax), range(kMountMax, mapH_ - kMountMax), range(30, 70), kPaintPuddle);
    }
    // A dirt track from the start toward the middle of the compound's nearest side, wandering a little.
    {
        const double cx = compound_.x + compound_.width / 2.0, cy = compound_.y + compound_.height / 2.0;
        double x = L.spawn.x, y = L.spawn.y;
        double wobble = 0;
        for (int step = 0; step < 600; step++) {
            const double dx = cx - x, dy = cy - y, d = std::hypot(dx, dy);
            if (d < 40) {
                break;
            }
            wobble += (rand_.nextDouble() - 0.5) * 0.3;
            wobble = std::max(-0.5, std::min(0.5, wobble));
            const double a = std::atan2(dy, dx) + wobble;
            x += std::cos(a) * 24;
            y += std::sin(a) * 24;
            const IRect cell{static_cast<int>(x) - 24, static_cast<int>(y) - 24, 48, 48};
            if (!outsideCompound(cell)) {
                break;   // up to the compound, not through its wall
            }
            paintRect(cell, kPaintPath);
        }
    }
    // Clutter: pallets (low crates), tyres (low drums) and rubble, alone or in twos and threes.
    const int piles = static_cast<int>(outside / 1100000.0) + 8;
    for (int n = 0, tries = 0; n < piles && tries < piles * 30; tries++) {
        const int x = range(kMountMax + 60, mapW_ - kMountMax - 60), y = range(kMountMax + 60, mapH_ - kMountMax - 60);
        const int kind = rand_.nextInt(3);
        const int count = range(1, 3);
        bool placed = false;
        for (int k = 0; k < count; k++) {
            const int s = kind == 0 ? range(44, 60) : kind == 1 ? range(26, 34) : range(20, 40);
            const IRect r{x + k * (s + range(6, 30)), y + range(-20, 20), s, kind == 0 ? range(36, 50) : s};
            if (!clearOfPerimeter(r) || !canPlace(r, 30)) {
                continue;
            }
            const WallMat mat = kind == 0 ? WallMat::Crate : kind == 1 ? WallMat::Barrel : WallMat::Rock;
            const float h = kind == 0 ? 0.08f : kind == 1 ? 0.12f : static_cast<float>(0.06 + rand_.nextDouble() * 0.1);
            // (a tyre is a drum with a non-zero tint: tint 0 drums are the explosive ones)
            wall(r, mat, static_cast<uint8_t>(kind == 2 ? 7 : 1 + rand_.nextInt(3)), h);
            placed = true;
        }
        n += placed ? 1 : 0;
    }
    // Lamp posts off the compound's corners.
    const int off = kKeepOff + 60;
    for (int corner = 0; corner < 4; corner++) {
        const int x = corner % 2 == 0 ? compound_.x - off : compound_.x + compound_.width + off - 10;
        const int y = corner / 2 == 0 ? compound_.y - off : compound_.y + compound_.height + off - 10;
        // Where the corner spot is taken (a bush, a boulder), the nearest free spot a little further out.
        const int sx = corner % 2 == 0 ? -1 : 1, sy = corner / 2 == 0 ? -1 : 1;
        for (int d = 0; d <= 360; d += 30) {
            const IRect r{x + sx * d, y + sy * (d / 2), 10, 10};
            if (canPlace(r, 20)) {
                wall(r, WallMat::Lamp, 0, 1.0f);
                break;
            }
        }
    }
    // Floodlight masts outside the perimeter wall, a third of the way along each side (clear of a gate in the
    // middle), lighting the ground outside it after dark. Tint 1 marks a floodlight.
    for (int side = 0; side < 4; side++) {
        const bool alongX = side < 2;
        const int out = kKeepOff + 60;
        for (int d = 0; d <= 240; d += 40) {
            bool placed = false;
            for (int sgn : {1, -1}) {
                const int shift = d * sgn;
                const int x = alongX ? compound_.x + compound_.width / 3 + shift
                                     : (side == 2 ? compound_.x - out - 14 : compound_.x + compound_.width + out);
                const int y = alongX ? (side == 0 ? compound_.y - out - 14 : compound_.y + compound_.height + out)
                                     : compound_.y + compound_.height / 3 + shift;
                const IRect r{x, y, 14, 14};
                if (canPlace(r, 24)) {
                    wall(r, WallMat::Lamp, 1, 1.0f);
                    placed = true;
                    break;
                }
            }
            if (placed) {
                break;
            }
        }
    }
}

// A trench between two low earth banks, cut through every few metres: crouch in it and you are out of sight.
void MapGenerator::ditch(int x0, int y0, int len, bool alongX) {
    const int bank = 40, channel = 130;
    int a = 0;
    while (a < len) {
        const int seg = std::min(len - a, range(280, 440));
        if (alongX) {
            wall({x0 + a, y0, seg, bank}, WallMat::Rock, 7, 0.34f);
            wall({x0 + a, y0 + bank + channel, seg, bank}, WallMat::Rock, 7, 0.34f);
        } else {
            wall({x0, y0 + a, bank, seg}, WallMat::Rock, 7, 0.34f);
            wall({x0 + bank + channel, y0 + a, bank, seg}, WallMat::Rock, 7, 0.34f);
        }
        a += seg + 110;   // a way through
    }
    paintRect(alongX ? IRect{x0, y0 + bank, len, channel} : IRect{x0 + bank, y0, channel, len}, kPaintStain);
}

// Trees in groves, boulders and a few outcrops you can stand on, bushes in clumps (last: they fill the gaps), and ditches across the field.
void MapGenerator::fieldCover() {
    // Nothing right against the perimeter: it is a walk round the outside, and no rock to hop the wall from.
    reserved_.push_back({compound_.x - kKeepOff, compound_.y - kKeepOff, compound_.width + 2 * kKeepOff,
                         compound_.height + 2 * kKeepOff});
    const double outside = static_cast<double>(mapW_) * mapH_ - static_cast<double>(compound_.width) * compound_.height;
    auto randomSpot = [&]() { return Vec2{static_cast<double>(range(200, mapW_ - 200)), static_cast<double>(range(200, mapH_ - 200))}; };

    const int fs = L.fieldSide;

    // Ditches: across the field, roughly square to the way in.
    const int nd = range(2, 3);
    for (int n = 0, tries = 0; n < nd && tries < 80; tries++) {
        const bool alongX = fs == 0 || fs == 2;   // the field's long direction
        const int len = range(800, 1500);
        int x0, y0;
        if (alongX) {
            x0 = range(compound_.x - 600, compound_.x + compound_.width - len + 600);
            y0 = fs == 0 ? range(compound_.y - kFieldDepth + 650, compound_.y - kKeepOff - 600)
                         : range(compound_.y + compound_.height + kKeepOff + 400, compound_.y + compound_.height + kFieldDepth - 900);
        } else {
            y0 = range(compound_.y - 600, compound_.y + compound_.height - len + 600);
            x0 = fs == 3 ? range(compound_.x - kFieldDepth + 650, compound_.x - kKeepOff - 600)
                         : range(compound_.x + compound_.width + kKeepOff + 400, compound_.x + compound_.width + kFieldDepth - 900);
        }
        const IRect box = alongX ? IRect{x0, y0, len, 210} : IRect{x0, y0, 210, len};
        if (!canPlace(box, 90)) {
            continue;
        }
        ditch(x0, y0, len, alongX);
        n++;
    }

    // Trees, a few to a grove.
    const int groves = static_cast<int>(outside / 3800000.0);
    for (int n = 0, tries = 0; n < groves && tries < groves * 20; tries++) {
        const Vec2 c = randomSpot();
        if (!canPlace({static_cast<int>(c.x) - 30, static_cast<int>(c.y) - 30, 60, 60}, 90)) {
            continue;
        }
        n++;
        const int trees = range(1, 4);
        for (int k = 0; k < trees; k++) {
            const int s = range(26, 36);
            const IRect r{static_cast<int>(c.x) + range(-260, 260), static_cast<int>(c.y) + range(-260, 260), s, s};
            if (canPlace(r, 70)) {
                wall(r, WallMat::Tree, static_cast<uint8_t>(4 + rand_.nextInt(4)), static_cast<float>(1.7 + rand_.nextDouble() * 0.7));
            }
        }
    }
    // Boulders, and now and then an outcrop to stand on (only well out from the compound).
    const int rocks = static_cast<int>(outside / 600000.0);
    const IRect nearWall{compound_.x - kKeepOff - 300, compound_.y - kKeepOff - 300, compound_.width + 2 * (kKeepOff + 300),
                         compound_.height + 2 * (kKeepOff + 300)};
    for (int n = 0, tries = 0; n < rocks && tries < rocks * 20; tries++) {
        const Vec2 c = randomSpot();
        const bool outcrop = rand_.nextDouble() < 0.2;
        const IRect r{static_cast<int>(c.x), static_cast<int>(c.y), outcrop ? range(140, 220) : range(50, 130), outcrop ? range(120, 200) : range(50, 120)};
        if ((outcrop && nearWall.intersects(r)) || !canPlace(r, 70)) {
            continue;
        }
        wall(r, WallMat::Rock, static_cast<uint8_t>(rand_.nextInt(6)), outcrop ? kLedgeH : static_cast<float>(0.24 + rand_.nextDouble() * 0.24));
        n++;
    }
    // Bush clumps.
    const int clumps = static_cast<int>(outside / 1500000.0);
    for (int n = 0, tries = 0; n < clumps && tries < clumps * 20; tries++) {
        const Vec2 c = randomSpot();
        if (!canPlace({static_cast<int>(c.x) - 30, static_cast<int>(c.y) - 30, 60, 60}, 60)) {
            continue;
        }
        n++;
        const int bushes = range(2, 5);
        for (int b = 0; b < bushes; b++) {
            const int w = range(60, 130), h = range(60, 130);
            const int x = static_cast<int>(c.x) + range(-200, 200), y = static_cast<int>(c.y) + range(-200, 200);
            const IRect r{x, y, w, h};
            if (canPlace(r, 50)) {
                wall(r, WallMat::Hedge, 1, static_cast<float>(0.80 + rand_.nextDouble() * 0.14));
            }
        }
    }

    // A parked truck off the approach. Place it after random cover so other
    // vegetation and rock locations remain stable across this visual update.
    const bool horizontal = fs == 0 || fs == 2;
    const int midX = compound_.x + compound_.width / 2;
    const int midY = compound_.y + compound_.height / 2;
    bool truckPlaced = false;
    for (int distance : {800, 1050, 1300, 1600, 1900, 2200}) {
        for (int offset : {650, -650, 950, -950, 1250, -1250, 0, 1550, -1550}) {
            const int tx = horizontal ? midX + offset :
                           fs == 1 ? compound_.x + compound_.width + distance : compound_.x - distance;
            const int ty = horizontal ? (fs == 0 ? compound_.y - distance : compound_.y + compound_.height + distance) : midY + offset;
            const IRect r = horizontal ? IRect{tx - 190, ty - 75, 380, 150} : IRect{tx - 75, ty - 190, 150, 380};
            if (canPlace(r, 150)) {
                wall(r, WallMat::Car, kTintTruck | 2, 0.84f);
                truckPlaced = true;
                break;
            }
        }
        if (truckPlaced) break;
    }
    for (int y = 550; !truckPlaced && y < mapH_ - 550; y += 170) {
        for (int x = 550; !truckPlaced && x < mapW_ - 550; x += 170) {
            const bool inField = fs == 0 ? y < compound_.y - kKeepOff :
                                 fs == 2 ? y > compound_.y + compound_.height + kKeepOff :
                                 fs == 1 ? x > compound_.x + compound_.width + kKeepOff :
                                           x < compound_.x - kKeepOff;
            if (!inField) continue;
            const IRect r = horizontal ? IRect{x - 190, y - 75, 380, 150} : IRect{x - 75, y - 190, 150, 380};
            if (canPlace(r, 150)) {
                wall(r, WallMat::Car, kTintTruck | 2, 0.84f);
                truckPlaced = true;
            }
        }
    }
    for (int y = 550; !truckPlaced && y < mapH_ - 550; y += 170) {
        for (int x = 550; !truckPlaced && x < mapW_ - 550; x += 170) {
            const bool inField = fs == 0 ? y < compound_.y - kKeepOff :
                                 fs == 2 ? y > compound_.y + compound_.height + kKeepOff :
                                 fs == 1 ? x > compound_.x + compound_.width + kKeepOff :
                                           x < compound_.x - kKeepOff;
            if (!inField) continue;
            const IRect r = horizontal ? IRect{x - 190, y - 75, 380, 150} : IRect{x - 75, y - 190, 150, 380};
            if (canPlace(r, 90)) {
                wall(r, WallMat::Car, kTintTruck | 2, 0.84f);
                truckPlaced = true;
            }
        }
    }

    // A prefabricated field office gives the approach a recognisable occupied outpost.
    // The solid footprint keeps its walls consistent with movement and line of sight.
    for (int distance : {700, 950, 1200}) {
        bool placed = false;
        for (int offset : {-1250, 1250, -850, 850, 0}) {
            const int cx = horizontal ? midX + offset :
                           fs == 1 ? compound_.x + compound_.width + distance : compound_.x - distance;
            const int cy = horizontal ? (fs == 0 ? compound_.y - distance : compound_.y + compound_.height + distance) : midY + offset;
            const IRect cabin{cx - 240, cy - 108, 480, 216};
            if (!canPlace(cabin, 100)) continue;
            wall(cabin, WallMat::Container, kTintSiteCabin, 0.99f);
            placed = true;
            break;
        }
        if (placed) break;
    }

}
