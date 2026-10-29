#include <algorithm>
#include <cmath>
#include <limits>

#include "game/Game.h"
#include "gfx/Canvas.h"

using namespace cfg;

namespace {

// Entry distance of a ray into a half-open box, or -1 when it misses.
// The Java ray marcher took its first sample at d = 4, so nothing closer
// than that counts as a hit.
double rayBoxEntry(double x, double y, double ca, double sa, const IRect& r) {
    const double inf = std::numeric_limits<double>::infinity();
    double tmin = -inf;
    double tmax = inf;
    if (std::fabs(ca) < 1e-12) {
        if (x < r.x || x >= r.x + r.width) {
            return -1;
        }
    } else {
        double t1 = (r.x - x) / ca;
        double t2 = (r.x + r.width - x) / ca;
        tmin = std::max(tmin, std::min(t1, t2));
        tmax = std::min(tmax, std::max(t1, t2));
    }
    if (std::fabs(sa) < 1e-12) {
        if (y < r.y || y >= r.y + r.height) {
            return -1;
        }
    } else {
        double t1 = (r.y - y) / sa;
        double t2 = (r.y + r.height - y) / sa;
        tmin = std::max(tmin, std::min(t1, t2));
        tmax = std::min(tmax, std::max(t1, t2));
    }
    double t = std::max(tmin, 4.0);
    return t <= tmax ? t : -1;
}

} // namespace

// ============================================================
// COLLISION
// ============================================================

bool Game::isFree(double x, double y, double margin) const {
    IRect r{static_cast<int>(x - margin), static_cast<int>(y - margin),
            static_cast<int>(margin * 2), static_cast<int>(margin * 2)};
    if (wallsIntersect(r)) {
        return false;
    }
    for (const DoorBox& door : doorBoxes) {
        if (door.solid && door.r.intersects(r)) {
            return false;
        }
    }
    return x > 0 && x < MAP_W && y > 0 && y < MAP_H;
}

// ============================================================
// SPAWNING
// ============================================================

Vec2 Game::freeSpot(double margin) {
    for (int i = 0; i < 200; i++) {
        double x = 100 + rand.nextDouble() * (MAP_W - 200);
        double y = 100 + rand.nextDouble() * (MAP_H - 200);
        if (isFree(x, y, margin)) {
            return {x, y};
        }
    }
    return {MAP_W / 2.0 + 300, MAP_H / 2.0};
}

void Game::spawnEnemies(int count) {
    enemies.clear();
    for (int i = 0; i < count; i++) {
        Vec2 s{0, 0};
        for (int k = 0; k < 60; k++) {
            s = freeSpot(60);
            if (std::hypot(s.x - player.x, s.y - player.y) > 500) {
                break;
            }
        }
        enemies.emplace_back(s.x, s.y, rand);
    }
}

// ============================================================
// WALL GRID
// ============================================================

int Game::cellX(double v) const {
    int c = static_cast<int>(std::floor(v / GRID_CELL));
    return c < 0 ? 0 : (c >= gridW ? gridW - 1 : c);
}

int Game::cellY(double v) const {
    int c = static_cast<int>(std::floor(v / GRID_CELL));
    return c < 0 ? 0 : (c >= gridH ? gridH - 1 : c);
}

void Game::buildWallGrid() {
    gridW = MAP_W / GRID_CELL + 1;
    gridH = MAP_H / GRID_CELL + 1;

    const int n = static_cast<int>(walls.size());
    wallX0.resize(n);
    wallY0.resize(n);
    wallX1.resize(n);
    wallY1.resize(n);

    std::vector<std::vector<int>> cells(static_cast<size_t>(gridW) * gridH);
    for (int i = 0; i < n; i++) {
        const IRect& w = walls[i];
        wallX0[i] = w.x;
        wallY0[i] = w.y;
        wallX1[i] = w.x + w.width;
        wallY1[i] = w.y + w.height;
        for (int cy = cellY(w.y); cy <= cellY(w.y + w.height); cy++) {
            for (int cx = cellX(w.x); cx <= cellX(w.x + w.width); cx++) {
                cells[static_cast<size_t>(cy) * gridW + cx].push_back(i);
            }
        }
    }

    gridStart.assign(cells.size() + 1, 0);
    gridItems.clear();
    for (size_t k = 0; k < cells.size(); k++) {
        gridStart[k] = static_cast<int>(gridItems.size());
        gridItems.insert(gridItems.end(), cells[k].begin(), cells[k].end());
    }
    gridStart[cells.size()] = static_cast<int>(gridItems.size());
}

void Game::rebuildDoorCache() {
    doorBoxes.resize(doors.size());
    for (size_t i = 0; i < doors.size(); i++) {
        doorBoxes[i] = DoorBox{doors[i].rect(), doors[i].closed()};
    }
}

// Index of the lowest-numbered wall containing the point, or -1.
int Game::wallAt(double px, double py) const {
    int k = cellY(py) * gridW + cellX(px);
    for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
        int i = gridItems[j];
        if (px >= wallX0[i] && px < wallX1[i] && py >= wallY0[i] && py < wallY1[i]) {
            return i;
        }
    }
    return -1;
}

bool Game::wallsIntersect(const IRect& r) const {
    if (r.width <= 0 || r.height <= 0) {
        return false;
    }
    int rx1 = r.x + r.width;
    int ry1 = r.y + r.height;
    for (int cy = cellY(r.y); cy <= cellY(ry1); cy++) {
        for (int cx = cellX(r.x); cx <= cellX(rx1); cx++) {
            int k = cy * gridW + cx;
            for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
                int i = gridItems[j];
                if (r.x < wallX1[i] && rx1 > wallX0[i] && r.y < wallY1[i] && ry1 > wallY0[i]) {
                    return true;
                }
            }
        }
    }
    return false;
}

// ============================================================
// RAYCASTING
// ============================================================

// Open (kicked / slid-away) doors don't block sight or shots at all; only
// closed footprints do. Thread-safe: reads only immutable per-frame data.
RayHit Game::raycast(double x, double y, double angle, double maxDist) const {
    const double ca = std::cos(angle);
    const double sa = std::sin(angle);

    double doorT = maxDist;
    int doorIdx = -1;
    for (size_t i = 0; i < doorBoxes.size(); i++) {
        if (!doorBoxes[i].solid) {
            continue;
        }
        double t = rayBoxEntry(x, y, ca, sa, doorBoxes[i].r);
        if (t >= 0 && t < doorT) {
            doorT = t;
            doorIdx = static_cast<int>(i);
        }
    }

    for (int d = 4; d < maxDist; d += 4) {
        if (doorIdx >= 0 && d > doorT) {
            break;
        }
        int wi = wallAt(x + ca * d, y + sa * d);
        if (wi < 0) {
            continue;
        }
        // Bisect the last step so the hit lies on the wall surface rather
        // than up to 4 units inside it: steadier texture coordinates.
        double lo = d - 4;
        double hi = d;
        for (int k = 0; k < 5; k++) {
            double mid = (lo + hi) * 0.5;
            int w = wallAt(x + ca * mid, y + sa * mid);
            if (w >= 0) {
                hi = mid;
                wi = w;
            } else {
                lo = mid;
            }
        }
        return RayHit{hi, wi, -1, x + ca * hi, y + sa * hi};
    }

    if (doorIdx >= 0) {
        return RayHit{doorT, -1, doorIdx, x + ca * doorT, y + sa * doorT};
    }
    return RayHit{maxDist, -1, -1, x + ca * maxDist, y + sa * maxDist};
}

bool Game::los(double x1, double y1, double x2, double y2) const {
    double dx = x2 - x1;
    double dy = y2 - y1;
    double distance = std::hypot(dx, dy);
    if (distance < 1) {
        return true;
    }
    int steps = static_cast<int>(distance / 12) + 1;
    for (int i = 1; i < steps; i++) {
        double t = i / static_cast<double>(steps);
        double px = x1 + dx * t;
        double py = y1 + dy * t;
        if (wallAt(px, py) >= 0) {
            return false;
        }
        // Closed doors block sight like walls.
        for (const DoorBox& door : doorBoxes) {
            if (door.solid && door.r.contains(px, py)) {
                return false;
            }
        }
    }
    return true;
}

bool Game::lineHits(const Bullet& bullet, const Enemy& enemy) const {
    double ax = bullet.px;
    double ay = bullet.py;
    double dx = bullet.x - ax;
    double dy = bullet.y - ay;
    double l2 = dx * dx + dy * dy;
    double distance;
    if (l2 == 0) {
        distance = std::hypot(enemy.x - ax, enemy.y - ay);
    } else {
        double t = ((enemy.x - ax) * dx + (enemy.y - ay) * dy) / l2;
        t = std::max(0.0, std::min(1.0, t));
        distance = std::hypot(enemy.x - (ax + t * dx), enemy.y - (ay + t * dy));
    }
    return distance < enemy.radius + 8;
}

// Vertical (Y) hit check in crosshair-relative screen space. Uses the same
// calibrated projection as walls and enemies so a round aimed at the
// crosshair hits what the crosshair is on.
bool Game::bulletHitsEnemyY(int bulletScreenY, double distance) const {
    double horizon = cameraHorizon();
    double wallH = HEIGHT * WALL_SCALE / std::max(1.0, distance);
    wallH = std::max(24.0, std::min(HEIGHT * 2.0, wallH));
    double projectedHeight = wallH * 0.52;
    int feetY = static_cast<int>(horizon) + static_cast<int>(wallH / 2.0);
    int bodyH = std::max(24, static_cast<int>(projectedHeight));
    int headR = std::max(9, bodyH / 7);
    int bodyY = feetY - bodyH;
    int headY = bodyY - headR + 4;
    // Top of helmet -> bottom of feet, with a little forgiveness.
    int top = headY - headR - 6 - 20;
    int bottom = feetY + 12;
    return bulletScreenY >= top && bulletScreenY <= bottom;
}

bool Game::hitsWall(const Bullet& bullet) const {
    if (wallAt(bullet.x, bullet.y) >= 0) {
        return true;
    }
    for (const DoorBox& door : doorBoxes) {
        if (door.solid && door.r.contains(bullet.x, bullet.y)) {
            return true;
        }
    }
    return false;
}

bool Game::lineHitsPlayer(const Bullet& bullet) const {
    double dx = bullet.x - bullet.px;
    double dy = bullet.y - bullet.py;
    double l2 = dx * dx + dy * dy;
    if (l2 == 0) {
        return std::hypot(player.x - bullet.x, player.y - bullet.y) < 24;
    }
    double t = ((player.x - bullet.px) * dx + (player.y - bullet.py) * dy) / l2;
    t = std::max(0.0, std::min(1.0, t));
    double closestX = bullet.px + t * dx;
    double closestY = bullet.py + t * dy;
    return std::hypot(player.x - closestX, player.y - closestY) < 24;
}

// ============================================================
// CAMERA
// ============================================================

double Game::cameraHorizon() const {
    return HEIGHT / 2.0 + player.pitch * 900 - player.crouchAmount * 90;
}

// Sideways eye offset (world units) from leaning. Q leans left so the eye
// moves left, E leans right so the eye moves right.
double Game::leanEyeX() const {
    return std::cos(player.angle + kPi / 2) * player.lean * LEAN_EYE_SHIFT;
}

double Game::leanEyeY() const {
    return std::sin(player.angle + kPi / 2) * player.lean * LEAN_EYE_SHIFT;
}

// Render camera position: player + lean offset, or behind the shoulder in
// third person. Falls back to the player when the shifted eye would sit
// inside a wall.
Vec2 Game::eye() const {
    double back = thirdPerson ? 380 : 0;
    double shoulder = thirdPersonShoulder();
    double ex = player.x - std::cos(player.angle) * back
            + std::cos(player.angle + kPi / 2) * shoulder + leanEyeX();
    double ey = player.y - std::sin(player.angle) * back
            + std::sin(player.angle + kPi / 2) * shoulder + leanEyeY();
    if (isFree(ex, ey, 22)) {
        return {ex, ey};
    }
    return {player.x, player.y};
}

// Over-the-shoulder side. Neutral/lean-right keeps the camera on the right;
// leaning left swings it to the left so Q/E both lean AND swap shoulders.
double Game::thirdPersonShoulder() const {
    if (!thirdPerson) {
        return 0;
    }
    return player.lean < -0.25 ? 46 : -46;
}

// Effective field of view: narrows while aiming (zoom feel).
double Game::viewFov() const {
    return FOV + (ADS_FOV - FOV) * ads01;
}

// Camera roll in radians. Leaning left tilts the head left, which rotates
// the world clockwise on screen.
double Game::leanRoll() const {
    if (std::fabs(player.lean) < 0.004) {
        return 0;
    }
    return -player.lean * LEAN_ROLL_MAX;
}

// Zoom needed so the rotated frame still covers the screen corners.
double Game::leanZoom() const {
    double r = std::fabs(leanRoll());
    return std::cos(r) + 1.4 * std::sin(r);
}

// Apply the lean roll about the screen centre (the crosshair stays put).
void Game::applyLeanRoll(Canvas& g) const {
    double r = leanRoll();
    if (r == 0) {
        return;
    }
    double z = leanZoom();
    g.translate(WIDTH / 2.0, HEIGHT / 2.0);
    g.rotate(r);
    g.scale(z, z);
    g.translate(-WIDTH / 2.0, -HEIGHT / 2.0);
}

// Inverse of applyLeanRoll: the scene-space point that ends up at the given
// true screen position.
Vec2 Game::sceneFromScreen(double x, double y) const {
    double r = leanRoll();
    if (r == 0) {
        return {x, y};
    }
    double z = leanZoom();
    double dx = x - WIDTH / 2.0;
    double dy = y - HEIGHT / 2.0;
    double c = std::cos(r);
    double s = std::sin(r);
    return {WIDTH / 2.0 + (dx * c + dy * s) / z, HEIGHT / 2.0 + (-dx * s + dy * c) / z};
}

// 3D projection of a point at a fractional wall height (0 = floor,
// 1 = ceiling), for bullets, impacts and particles.
Projection Game::projectHeight(double dist, double height01) const {
    int horizon = static_cast<int>(cameraHorizon());
    double wallH = HEIGHT * WALL_SCALE / std::max(1.0, dist);
    wallH = std::max(24.0, std::min(HEIGHT * 2.0, wallH));
    int feetY = horizon + static_cast<int>(wallH / 2.0);
    int y = feetY - static_cast<int>(wallH * height01);
    return Projection{horizon, feetY, static_cast<int>(wallH), y};
}

// Screen column of a world point. On success distance is the
// fisheye-corrected depth; on failure it is the raw distance (0 when the
// point is on the eye).
bool Game::worldToScreen(double x, double y, int& screenX, double& distance) const {
    Vec2 e = eye();
    double dx = x - e.x;
    double dy = y - e.y;
    double d = std::hypot(dx, dy);
    if (d < 1) {
        distance = 0;
        return false;
    }
    double angle = normAng(std::atan2(dy, dx) - player.angle);
    if (std::fabs(angle) >= viewFov() / 2 + 0.15) {
        distance = d;
        return false;
    }
    screenX = WIDTH / 2 + static_cast<int>(angle / (viewFov() / 2) * (WIDTH / 2));
    distance = d * std::cos(angle);
    return true;
}

bool Game::occluded(int screenX, double distance) const {
    int index = static_cast<int>(screenX * NUM_RAYS / static_cast<double>(WIDTH));
    index = std::max(0, std::min(NUM_RAYS - 1, index));
    return zbuffer[index] < distance - 25;
}
