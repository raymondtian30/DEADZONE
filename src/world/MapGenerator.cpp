#include "world/MapGenerator.h"

#include <algorithm>
#include <cmath>

#include "core/Config.h"

using cfg::MAP_H;
using cfg::MAP_W;

namespace {
constexpr int kNoCut = -1;
const char* const kArchetypeNames[4] = {"ROOMS", "MAZE", "ARENA", "OFFICE"};
} // namespace

std::string MapGenerator::generate(std::vector<IRect>& walls, std::vector<Door>& doors, Rng& rand) {
    MapGenerator gen(walls, doors, rand);
    gen.build();
    return kArchetypeNames[gen.archetype_];
}

void MapGenerator::build() {
    walls_.clear();
    doors_.clear();

    // Outer border.
    walls_.push_back({0, 0, MAP_W, 30});
    walls_.push_back({0, 0, 30, MAP_H});
    walls_.push_back({0, MAP_H - 30, MAP_W, 30});
    walls_.push_back({MAP_W - 30, 0, 30, MAP_H});

    int cols = 2 + rand_.nextInt(2);
    int rows = 2 + rand_.nextInt(2);

    // Random archetype per map: ROOMS / MAZE / ARENA / OFFICE.
    // Columns/rows/hall widths are re-rolled per archetype so two
    // consecutive maps rarely share a layout.
    archetype_ = rand_.nextInt(4);
    if (archetype_ == 1) {
        cols = 3 + rand_.nextInt(2);
        rows = 3 + rand_.nextInt(2);
    } else if (archetype_ == 2) {
        cols = 2;
        rows = 2;
    } else if (archetype_ == 3) {
        cols = 2 + rand_.nextInt(3);
        rows = 2 + rand_.nextInt(2);
    }

    // Wider corridors.
    int hallW = archetype_ == 2 ? 520 : 300 + rand_.nextInt(160);

    const int mx0 = 140;
    const int my0 = 140;
    const int mx1 = MAP_W - 140;
    const int my1 = MAP_H - 140;

    std::vector<int> xs(cols + 1);
    std::vector<int> ys(rows + 1);
    xs[0] = mx0;
    xs[cols] = mx1;
    for (int i = 1; i < cols; i++) {
        xs[i] = mx0 + (mx1 - mx0) * i / cols;
    }
    ys[0] = my0;
    ys[rows] = my1;
    for (int i = 1; i < rows; i++) {
        ys[i] = my0 + (my1 - my0) * i / rows;
    }

    const int wallThickness = 26;

    for (int cx = 0; cx < cols; cx++) {
        for (int cy = 0; cy < rows; cy++) {
            int bx0 = xs[cx] + (cx > 0 ? hallW / 2 : 0);
            int bx1 = xs[cx + 1] - (cx < cols - 1 ? hallW / 2 : 0);
            int by0 = ys[cy] + (cy > 0 ? hallW / 2 : 0);
            int by1 = ys[cy + 1] - (cy < rows - 1 ? hallW / 2 : 0);

            if (bx1 - bx0 < 320 || by1 - by0 < 260) {
                continue;
            }

            // Max 2 doorways per room (pick at most 2 sides, 1 cut each).
            int doorSide = rand_.nextInt(4);
            int doorSide2 = rand_.nextInt(4);
            bool needX = doorSide == 0 || doorSide == 1 || doorSide2 == 0 || doorSide2 == 1;
            bool needY = doorSide == 2 || doorSide == 3 || doorSide2 == 2 || doorSide2 == 3;
            if (doorSide2 == doorSide) {
                needX = doorSide == 0 || doorSide == 1;
                needY = doorSide == 2 || doorSide == 3;
            }
            int topCut = kNoCut, botCut = kNoCut, leftCut = kNoCut, rightCut = kNoCut;
            if (needX) {
                int cut = singleCut(bx0, bx1);
                if (doorSide == 0 || doorSide2 == 0) {
                    topCut = cut;
                }
                if (doorSide == 1 || doorSide2 == 1) {
                    botCut = topCut >= 0 ? topCut : cut;
                }
                if (topCut < 0 && botCut < 0 && cut != kNoCut) {
                    if (rand_.nextBoolean()) {
                        topCut = cut;
                    } else {
                        botCut = cut;
                    }
                }
            }
            if (needY) {
                int cut = singleCut(by0, by1);
                if (doorSide == 2 || doorSide2 == 2) {
                    leftCut = cut;
                }
                if (doorSide == 3 || doorSide2 == 3) {
                    rightCut = leftCut >= 0 ? leftCut : cut;
                }
                if (leftCut < 0 && rightCut < 0 && cut != kNoCut) {
                    if (rand_.nextBoolean()) {
                        leftCut = cut;
                    } else {
                        rightCut = cut;
                    }
                }
            }

            // Only cut the wall where a door will actually be placed, so a
            // skipped door never leaves an open hole behind.
            bool willTop = topCut >= 0 && !doorNear(topCut, by0, true);
            bool willBot = botCut >= 0 && !doorNear(botCut, by1 - wallThickness, true);
            bool willLeft = leftCut >= 0 && !doorNear(bx0, leftCut, false);
            bool willRight = rightCut >= 0 && !doorNear(bx1 - wallThickness, rightCut, false);

            wallRunX(bx0, bx1, by0, wallThickness, willTop ? topCut : kNoCut);
            if (willTop) {
                addDoorX(topCut, by0, wallThickness);
            }
            wallRunX(bx0, bx1, by1 - wallThickness, wallThickness, willBot ? botCut : kNoCut);
            if (willBot) {
                addDoorX(botCut, by1 - wallThickness, wallThickness);
            }
            wallRunY(by0, by1, bx0, wallThickness, willLeft ? leftCut : kNoCut);
            if (willLeft) {
                addDoorY(bx0, leftCut, wallThickness);
            }
            wallRunY(by0, by1, bx1 - wallThickness, wallThickness, willRight ? rightCut : kNoCut);
            if (willRight) {
                addDoorY(bx1 - wallThickness, rightCut, wallThickness);
            }

            // Interior divider: shape depends on archetype. MAZE gets
            // extra dividers + pillars, ARENA gets center cover blocks,
            // OFFICE gets a cross divider, ROOMS keeps the single wall.
            int dividers = archetype_ == 1 ? 2 : 1;
            double divChance = archetype_ == 2 ? 0.0 : 0.6;
            for (int div = 0; div < dividers; div++) {
                if (rand_.nextDouble() < divChance && bx1 - bx0 > 600 && by1 - by0 > 500) {
                    if (rand_.nextBoolean()) {
                        int dx = bx0 + 150 + rand_.nextInt(std::max(1, (bx1 - bx0) - 300));
                        int gapY = by0 + 100 + rand_.nextInt(std::max(1, (by1 - by0) - 280));
                        wallRunY(by0 + 40, gapY - 90, dx, wallThickness, kNoCut);
                        wallRunY(gapY + 90, by1 - 40, dx, wallThickness, kNoCut);
                    } else {
                        int dyy = by0 + 120 + rand_.nextInt(std::max(1, (by1 - by0) - 240));
                        int gapX = bx0 + 100 + rand_.nextInt(std::max(1, (bx1 - bx0) - 300));
                        wallRunX(bx0 + 40, gapX - 90, dyy, wallThickness, kNoCut);
                        wallRunX(gapX + 90, bx1 - 40, dyy, wallThickness, kNoCut);
                    }
                }
            }

            // ARENA: chunky center cover. OFFICE: extra cross wall.
            // MAZE: random pillar so lanes never feel empty.
            if (archetype_ == 2 && bx1 - bx0 > 500 && by1 - by0 > 400) {
                int cw = 140 + rand_.nextInt(120);
                int ch = 100 + rand_.nextInt(100);
                int cxp = (bx0 + bx1) / 2 + rand_.nextInt(160) - 80;
                int cyp = (by0 + by1) / 2 + rand_.nextInt(120) - 60;
                walls_.push_back({cxp - cw / 2, cyp - ch / 2, cw, ch});
            } else if (archetype_ == 3 && bx1 - bx0 > 700 && by1 - by0 > 500) {
                int dyy = (by0 + by1) / 2 + rand_.nextInt(120) - 60;
                int gapX = (bx0 + bx1) / 2 + rand_.nextInt(200) - 100;
                wallRunX(bx0 + 40, gapX - 80, dyy, wallThickness, kNoCut);
                wallRunX(gapX + 80, bx1 - 40, dyy, wallThickness, kNoCut);
            } else if (archetype_ == 1 && bx1 - bx0 > 420 && by1 - by0 > 380) {
                int pw = 60 + rand_.nextInt(60);
                int px = bx0 + 80 + rand_.nextInt(std::max(1, bx1 - bx0 - 160 - pw));
                int py = by0 + 80 + rand_.nextInt(std::max(1, by1 - by0 - 160 - pw));
                walls_.push_back({px, py, pw, pw});
            }
        }
    }

    // Killhouse block: a few small rooms with kickable doors, so
    // breaching matters even on a random map.
    int killhouses = archetype_ == 2 ? 0 : 1 + rand_.nextInt(2);
    for (int k = 0; k < killhouses; k++) {
        buildKillhouse();
    }
}

// Door in a horizontal wall run (wall spans X). 110 wide so it reads as a
// doorway; slides sideways when kicked.
void MapGenerator::addDoorX(int cx, int y, int thickness) {
    doors_.emplace_back(cx - 55, y - 6, 110, thickness + 12, 120, 0);
}

// Door in a vertical wall run (wall spans Y).
void MapGenerator::addDoorY(int x, int cy, int thickness) {
    doors_.emplace_back(x - 6, cy - 55, thickness + 12, 110, 0, 120);
}

// Small killhouse-style room cluster with exactly 2 kickable doors.
void MapGenerator::buildKillhouse() {
    for (int attempt = 0; attempt < 40; attempt++) {
        int kw = 520 + rand_.nextInt(260);
        int kh = 420 + rand_.nextInt(220);
        int kx = 200 + rand_.nextInt(std::max(1, MAP_W - 400 - kw));
        int ky = 200 + rand_.nextInt(std::max(1, MAP_H - 400 - kh));

        IRect footprint{kx - 60, ky - 60, kw + 120, kh + 120};
        bool overlaps = std::any_of(walls_.begin(), walls_.end(),
                [&](const IRect& wall) { return wall.intersects(footprint); });
        if (overlaps) {
            continue;
        }

        const int t = 26;
        int midX = kx + kw / 2;
        int midY = ky + kh / 2;

        // Outer shell: only 2 doors total (one on the top/bottom pair, one on
        // the left/right pair). Walls are only split where a door goes.
        if (rand_.nextBoolean()) {
            wallRunXDoor(kx, midX - 55, ky, t);
            wallRunXDoor(midX + 55, kx + kw, ky, t);
            walls_.push_back({kx, ky + kh - t, kw, t});
            addDoorX(midX, ky, t);
        } else {
            walls_.push_back({kx, ky, kw, t});
            wallRunXDoor(kx, midX - 55, ky + kh - t, t);
            wallRunXDoor(midX + 55, kx + kw, ky + kh - t, t);
            addDoorX(midX, ky + kh - t, t);
        }

        if (rand_.nextBoolean()) {
            wallRunYDoor(ky, midY - 55, kx, t);
            wallRunYDoor(midY + 55, ky + kh, kx, t);
            walls_.push_back({kx + kw - t, ky, t, kh});
            addDoorY(kx, midY, t);
        } else {
            walls_.push_back({kx, ky, t, kh});
            wallRunYDoor(ky, midY - 55, kx + kw - t, t);
            wallRunYDoor(midY + 55, ky + kh, kx + kw - t, t);
            addDoorY(kx + kw - t, midY, t);
        }
        return;
    }
}

void MapGenerator::wallRunXDoor(int x0, int x1, int y, int t) {
    if (x1 - x0 >= 20) {
        walls_.push_back({x0, y, x1 - x0, t});
    }
}

void MapGenerator::wallRunYDoor(int y0, int y1, int x, int t) {
    if (y1 - y0 >= 20) {
        walls_.push_back({x, y0, t, y1 - y0});
    }
}

// One random cut (or kNoCut if the span is too short), so a room gets at
// most one door per chosen side.
int MapGenerator::singleCut(int a, int b) {
    if (b - a < 340) {
        return kNoCut;
    }
    int lo = a + 110;
    int hi = b - 110;
    if (hi <= lo) {
        return (a + b) / 2;
    }
    return lo + rand_.nextInt(hi - lo);
}

// Skip a door if one is already nearby (shared walls between neighbour
// rooms would otherwise stack 2 doors in the same spot).
bool MapGenerator::doorNear(int x, int y, bool horizontal) const {
    for (const Door& d : doors_) {
        double cx = horizontal ? d.centerX() : d.x;
        double cy = horizontal ? d.y : d.centerY();
        double px = horizontal ? x : x + 13;
        double py = horizontal ? y + 13 : y;
        if (std::hypot(cx - px, cy - py) < 120) {
            return true;
        }
    }
    return false;
}

// Horizontal wall run from x0 to x1, leaving a 110-wide gap centred on
// `gap` (or solid when gap == kNoCut).
void MapGenerator::wallRunX(int x0, int x1, int y, int thickness, int gap) {
    int cur = x0;
    if (gap != kNoCut) {
        int gs = gap - 55;
        int ge = gap + 55;
        if (ge > cur + 20 && gs < x1 - 20) {
            if (gs > cur) {
                walls_.push_back({cur, y, std::max(10, std::min(gs, x1) - cur), thickness});
            }
            cur = std::min(x1, std::max(cur, ge));
        }
    }
    if (x1 - cur > 20) {
        walls_.push_back({cur, y, x1 - cur, thickness});
    }
}

void MapGenerator::wallRunY(int y0, int y1, int x, int thickness, int gap) {
    int cur = y0;
    if (gap != kNoCut) {
        int gs = gap - 55;
        int ge = gap + 55;
        if (ge > cur + 20 && gs < y1 - 20) {
            if (gs > cur) {
                walls_.push_back({x, cur, thickness, std::max(10, std::min(gs, y1) - cur)});
            }
            cur = std::min(y1, std::max(cur, ge));
        }
    }
    if (y1 - cur > 20) {
        walls_.push_back({x, cur, thickness, y1 - cur});
    }
}
