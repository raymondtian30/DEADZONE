#include <algorithm>
#include <cmath>
#include <limits>

#include "game/Game.h"
#include "game/RayMath.h"
#include "world/Windows.h"

using namespace cfg;
using namespace raymath;

// ============================================================
// LINES BETWEEN FLOORS
// ============================================================
//
// A soldier on the street sees (and shoots) you at an upper window, one at an upper window sees you in the street,
// and two upper floors see each other across a street. Each floor keeps its own walls (only one is swapped into
// Game's members at a time), so a line between floors is cut where it leaves or enters a building's footprint and
// each piece is tested on the floor it runs through: inside a building on that building's floor, outside on the
// ground. Where it crosses a facade it has to go through a window.

Game::FloorView Game::floorView(int level) const {
    FloorView v;
    v.level = level;
    if (level == curLevel || level < 0 || level >= static_cast<int>(levels.size())) {
        v.level = curLevel;
        v.kind = levelKind;
        v.footprint = levelFootprint;
        v.walls = &walls;
        v.height = &wallHeight;
        v.tint = &wallTint;
        v.mat = &wallMat;
        v.doors = &doorBoxes;
        v.gridStart = &gridStart;
        v.gridItems = &gridItems;
        v.broken = &brokenPanes;
        v.gridW = gridW;
        v.gridH = gridH;
        return v;
    }
    const LevelData& l = levels[static_cast<size_t>(level)];
    v.kind = l.kind;
    v.footprint = l.footprint;
    v.walls = &l.walls;
    v.height = &l.wallHeight;
    v.tint = &l.wallTint;
    v.mat = &l.wallMat;
    v.doors = &l.doorBoxes;
    v.gridStart = &l.gridStart;
    v.gridItems = &l.gridItems;
    v.broken = &l.brokenPanes;
    v.gridW = l.gridW;
    v.gridH = l.gridH;
    return v;
}

bool Game::viewBlocked(const FloorView& v, double x0, double y0, double h0, double x1, double y1, double h1, bool sight,
                       double skipX, double skipY, double skip2X, double skip2Y) const {
    const double dx = x1 - x0, dy = y1 - y0;
    const double len = std::hypot(dx, dy);
    if (len < 1e-6 || v.walls == nullptr || v.gridStart->empty()) {
        return false;
    }
    const double ca = dx / len, sa = dy / len;
    const std::vector<IRect>& W = *v.walls;
    // Each wall against the line's own height where it goes in and comes out of that wall (a line that rises or
    // falls over a long way clears a wall where it is high).
    const double hLow = std::min(h0, h1);
    bool hit = false;
    traverseGrid(x0, y0, ca, sa, len, v.gridW, v.gridH, [&](int cell, double, double) {
        for (int j = (*v.gridStart)[static_cast<size_t>(cell)]; j < (*v.gridStart)[static_cast<size_t>(cell) + 1]; j++) {
            const size_t i = static_cast<size_t>((*v.gridItems)[static_cast<size_t>(j)]);
            // On the ground a building with an upper floor stands two storeys (its upper storey is another level).
            const double wh = (*v.height)[i] * (v.kind == 0 && ((*v.tint)[i] & kTintStorey) ? 2.0 : 1.0);
            if (wh <= hLow || ((*v.tint)[i] & (kTintStep | kTintVoid)) || (sight && (*v.mat)[i] == WallMat::Rack)) {
                continue;
            }
            const IRect& r = W[i];
            auto near = [&](double px, double py) {
                return !std::isnan(px) && px >= r.x - 4 && px <= r.x + r.width + 4 && py >= r.y - 4 && py <= r.y + r.height + 4;
            };
            if (near(skipX, skipY) || near(skip2X, skip2Y)) {
                continue;   // the facade the line leaves or enters by: its window is judged on its own
            }
            if (!segmentHitsBox(x0, y0, ca, sa, len, r)) {
                continue;
            }
            const double tIn = std::clamp(rayBoxEntry(x0, y0, ca, sa, r), 0.0, len);
            const double tOut = std::clamp(rayBoxExit(x0, y0, ca, sa, r), 0.0, len);
            const double hIn = h0 + (h1 - h0) * tIn / len, hOut = h0 + (h1 - h0) * tOut / len;
            if (wh > std::min(hIn, hOut)) {
                hit = true;
                return true;
            }
        }
        return false;
    });
    if (hit) {
        return true;
    }
    for (const DoorBox& d : *v.doors) {
        if (d.solid && segmentHitsBox(x0, y0, ca, sa, len, d.r)) {
            return true;
        }
    }
    return false;
}

int Game::viewPaneAt(const FloorView& v, double x, double y, double h) const {
    if (h < windows::kLow || h > windows::kHigh) {
        return -1;
    }
    const std::vector<IRect>& W = *v.walls;
    const int cx = std::clamp(static_cast<int>(std::floor(x / GRID_CELL)), 0, v.gridW - 1);
    const int cy = std::clamp(static_cast<int>(std::floor(y / GRID_CELL)), 0, v.gridH - 1);
    const size_t cell = static_cast<size_t>(cy * v.gridW + cx);
    for (int j = (*v.gridStart)[cell]; j < (*v.gridStart)[cell + 1]; j++) {
        const int i = (*v.gridItems)[static_cast<size_t>(j)];
        const size_t u = static_cast<size_t>(i);
        if (!((*v.tint)[u] & kTintWindows) || (*v.height)[u] <= 0.99f) {
            continue;
        }
        const IRect& r = W[u];
        if (x < r.x - 4 || x > r.x + r.width + 4 || y < r.y - 4 || y > r.y + r.height + 4) {
            continue;
        }
        // The window row as the game lays it out (world/Windows.h; partitions meeting the wall take a window out):
        // from the floor's own cache when it has one, worked out here otherwise.
        const bool alongX = r.width >= r.height;
        const double a0 = alongX ? r.x : r.y, a1 = a0 + (alongX ? r.width : r.height);
        windows::Row row = windows::rowFor(a0, a1);
        bool cached = false;
        if (v.level == curLevel) {
            row = windowRow(i);
            cached = true;
        } else if (v.level >= 0 && v.level < static_cast<int>(levels.size())) {
            const LevelData& l = levels[static_cast<size_t>(v.level)];
            if (l.windowRowsKey == l.walls.data() && l.windowRowsSize == l.walls.size() && l.windowRows.size() == l.walls.size()) {
                row = l.windowRows[u];
                cached = true;
            }
        }
        for (size_t o = 0; o < W.size() && row.count > 0 && !cached; o++) {
            const WallMat om = (*v.mat)[o];
            if (o == u || (*v.height)[o] <= 0.99f || ((*v.tint)[o] & (kTintStep | kTintVoid))
                || (om != WallMat::Brick && om != WallMat::Concrete && om != WallMat::Plaster)) {
                continue;
            }
            const IRect& q = W[o];
            if (q.x > r.x + r.width + 1 || q.x + q.width < r.x - 1 || q.y > r.y + r.height + 1 || q.y + q.height < r.y - 1) {
                continue;
            }
            const double o0 = alongX ? q.x : q.y, o1 = o0 + (alongX ? q.width : q.height);
            if (o0 <= a0 + 1 || o1 >= a1 - 1) {
                continue;
            }
            for (int k = 0; k < row.count; k++) {
                const double ws = row.windowStart(k), we = ws + windows::kWidth;
                if (o1 > ws - 10 && o0 < we + 10) {
                    row.blocked |= 1u << k;
                }
            }
        }
        const int pane = windows::paneAt(row, alongX ? x : y);
        if (pane >= 0) {
            return i * 64 + pane;
        }
    }
    return -1;
}

bool Game::crossFloorLine(int la, double ax, double ay, double za, int lb, double bx, double by, double zb,
                          std::vector<CrossPane>* panes) const {
    if (la == lb || la < 0 || lb < 0 || la >= static_cast<int>(levels.size()) || lb >= static_cast<int>(levels.size())) {
        return false;
    }
    const FloorView A = floorView(la), B = floorView(lb);
    if (A.kind < 0 || B.kind < 0) {
        return false;   // a basement has no windows
    }
    const double d = std::hypot(bx - ax, by - ay);
    if (d < 1) {
        return false;
    }
    const double ca = (bx - ax) / d, sa = (by - ay) / d;
    auto zAt = [&](double t) { return za + (zb - za) * t / d; };
    const bool sight = panes == nullptr;
    // Out of A's building (if A is an upper floor) and into B's (if B is one).
    double tA = 0, tB = d;
    if (A.kind == 1) {
        tA = rayBoxExit(ax, ay, ca, sa, A.footprint);
        if (tA < 0 || tA >= d) {
            return false;
        }
    }
    if (B.kind == 1) {
        const double back = rayBoxExit(bx, by, -ca, -sa, B.footprint);
        if (back < 0 || back >= d) {
            return false;
        }
        tB = d - back;
    }
    if (tB < tA) {
        return false;   // (the two buildings overlap along the line: not a way through)
    }
    const double nan = std::numeric_limits<double>::quiet_NaN();
    // Through a window on floor v at distance t along the line (just inside the facade).
    auto window = [&](const FloorView& v, double t, double inward) {
        const double wx = ax + ca * (t + inward), wy = ay + sa * (t + inward);
        const int key = viewPaneAt(v, wx, wy, zAt(t) - v.kind);
        if (key < 0) {
            return false;
        }
        if (panes != nullptr && !(v.broken->count(key) > 0)) {
            panes->push_back({v.level, key, wx, wy});
        }
        return true;
    };
    const FloorView G = floorView(0);
    if (A.kind == 1) {
        const double wx = ax + ca * tA, wy = ay + sa * tA;
        if (viewBlocked(A, ax, ay, za - 1, wx, wy, zAt(tA) - 1, sight, wx, wy) || !window(A, tA, -3)) {
            return false;
        }
    }
    {
        const double gx0 = ax + ca * tA, gy0 = ay + sa * tA, gx1 = ax + ca * tB, gy1 = ay + sa * tB;
        if (viewBlocked(G, gx0, gy0, zAt(tA), gx1, gy1, zAt(tB), sight, A.kind == 1 ? gx0 : nan, A.kind == 1 ? gy0 : nan,
                        B.kind == 1 ? gx1 : nan, B.kind == 1 ? gy1 : nan)) {
            return false;
        }
    }
    if (B.kind == 1) {
        const double wx = ax + ca * tB, wy = ay + sa * tB;
        if (!window(B, tB, 3) || viewBlocked(B, wx, wy, zAt(tB) - 1, bx, by, zb - 1, sight, wx, wy)) {
            return false;
        }
    }
    return true;
}

void Game::breakPaneOn(int level, int key, double x, double y, double z) {
    if (level == curLevel) {
        breakPane(key, x, y);
        return;
    }
    if (level < 0 || level >= static_cast<int>(levels.size()) || !levels[static_cast<size_t>(level)].brokenPanes.insert(key).second) {
        return;
    }
    glassShards(x, y, &z);
    if (std::hypot(x - player.x, y - player.y) < 1800) {
        glassSound(x, y);
    }
    // The soldiers up there hear it like a pane broken on their own floor (breakPane): the noise waits in that
    // floor's events until it is next run (simulateEnemies there processes them).
    std::vector<SoundEvent>& events = levels[static_cast<size_t>(level)].soundEvents;
    if (static_cast<int>(events.size()) >= bal::MAX_SOUND_EVENTS) {
        auto oldest = std::find_if(events.begin(), events.end(), [](const SoundEvent& e) { return e.processed; });
        if (oldest == events.end()) {
            return;
        }
        events.erase(oldest);
    }
    SoundEvent ev;
    ev.x = x;
    ev.y = y;
    ev.db = 90;
    ev.cat = sound::Category::Impact;
    ev.source = -1;
    ev.life = 0.8;
    ev.radius = sound::audibleRadius(ev.db, bal::HEARING_FLOOR_DB);
    events.push_back(ev);
}

bool Game::roundIntoUpperFloor(Bullet& bullet, double sky0) {
    const double len = std::hypot(bullet.x - bullet.px, bullet.y - bullet.py);
    if (len < 1e-6) {
        return true;
    }
    const double ca = (bullet.x - bullet.px) / len, sa = (bullet.y - bullet.py) / len;
    for (size_t li = 1; li < levels.size(); li++) {
        const LevelData& l = levels[li];
        const IRect& f = l.footprint;
        if (l.kind != 1 || f.contains(static_cast<int>(bullet.px), static_cast<int>(bullet.py))
            || !f.contains(static_cast<int>(bullet.x), static_cast<int>(bullet.y))) {
            continue;
        }
        const double tW = std::max(0.0, rayBoxEntry(bullet.px, bullet.py, ca, sa, f));
        const double hW = sky0 + (bullet.skyH - sky0) * tW / len;
        if (hW <= 1.0 || hW >= 2.0) {
            continue;   // under the storey line (this floor's own walls had it) or over the roof
        }
        const double wx = bullet.px + ca * tW, wy = bullet.py + sa * tW;
        const int key = viewPaneAt(floorView(static_cast<int>(li)), wx + ca * 3, wy + sa * 3, hW - 1.0);
        if (key < 0) {
            // Into the wall of the upper storey: it stops there (the ground floor's storey wall carries the hole).
            Impact hit(wx, wy);
            hit.height01 = hW;
            impacts.push_back(hit);
            impactSound(wx, wy, ImpactMat::Concrete);
            addBulletHole(wx - ca * 1, wy - sa * 1, hW);
            createWallDebris(wx, wy, hW);
            return false;
        }
        if (!(l.brokenPanes.count(key) > 0)) {
            bullet.damage *= 0.92;
            breakPaneOn(static_cast<int>(li), key, wx, wy, hW);
        }
        // In through the window: from here on it flies in that floor (flyWellRound), a storey up.
        bullet.storey = 1;
        bullet.storeyLevel = static_cast<int>(li);
        bullet.height01 = bullet.skyH;
        bullet.px = wx;   // (the rest of this step is flown in there now, from the window on)
        bullet.py = wy;
        return true;
    }
    return true;
}

bool Game::floorFree(int level, double x, double y, double r) const {
    const FloorView v = floorView(level);
    if (v.walls == nullptr || v.gridStart->empty() || x <= 0 || y <= 0 || x >= mapW || y >= mapH) {
        return false;
    }
    const int cx0 = std::clamp(static_cast<int>(std::floor((x - r) / GRID_CELL)), 0, v.gridW - 1);
    const int cx1 = std::clamp(static_cast<int>(std::floor((x + r) / GRID_CELL)), 0, v.gridW - 1);
    const int cy0 = std::clamp(static_cast<int>(std::floor((y - r) / GRID_CELL)), 0, v.gridH - 1);
    const int cy1 = std::clamp(static_cast<int>(std::floor((y + r) / GRID_CELL)), 0, v.gridH - 1);
    for (int cy = cy0; cy <= cy1; cy++) {
        for (int cx = cx0; cx <= cx1; cx++) {
            const size_t cell = static_cast<size_t>(cy * v.gridW + cx);
            for (int j = (*v.gridStart)[cell]; j < (*v.gridStart)[cell + 1]; j++) {
                const size_t i = static_cast<size_t>((*v.gridItems)[static_cast<size_t>(j)]);
                if ((*v.height)[i] <= 0 || ((*v.tint)[i] & (kTintStep | kTintVoid))) {
                    continue;
                }
                const IRect& q = (*v.walls)[i];
                if (x + r > q.x && x - r < q.x + q.width && y + r > q.y && y - r < q.y + q.height) {
                    return false;
                }
            }
        }
    }
    for (const DoorBox& d : *v.doors) {
        if (d.solid && x + r > d.r.x && x - r < d.r.x + d.r.width && y + r > d.r.y && y - r < d.r.y + d.r.height) {
            return false;
        }
    }
    return true;
}
