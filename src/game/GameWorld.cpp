#include <algorithm>
#include <cmath>
#include <limits>

#include "game/Game.h"
#include "game/RayMath.h"
#include "world/Materials.h"

using namespace cfg;

using namespace raymath;

// ============================================================
// COLLISION
// ============================================================

bool Game::isFree(double x, double y, double margin, float ignoreBelow, bool slopesOpen) const {
    IRect r{static_cast<int>(x - margin), static_cast<int>(y - margin),
            static_cast<int>(margin * 2), static_cast<int>(margin * 2)};
    if (wallsIntersect(r, ignoreBelow, slopesOpen)) {
        return false;
    }
    for (const DoorBox& door : doorBoxes) {
        if (door.solid && door.r.intersects(r)) {
            return false;
        }
    }
    return x > 0 && x < mapW && y > 0 && y < mapH;
}

// ============================================================
// SPAWNING
// ============================================================

Vec2 Game::freeSpot(double margin) {
    // An upper floor or basement is only its building; elsewhere is solid ground.
    const bool floor = levelKind != 0;
    const double x0 = floor ? levelFootprint.x : 100.0;
    const double y0 = floor ? levelFootprint.y : 100.0;
    const double w = floor ? levelFootprint.width : mapW - 200.0;
    const double h = floor ? levelFootprint.height : mapH - 200.0;
    for (int i = 0; i < 400; i++) {
        double x = x0 + rand.nextDouble() * w;
        double y = y0 + rand.nextDouble() * h;
        if (isFree(x, y, margin)) {
            return {x, y};
        }
    }
    return floor ? Vec2{x0 + w / 2, y0 + h / 2} : Vec2{mapW / 2.0 + 300, mapH / 2.0};
}

// Enemies start spread over the main connected area, far from the player
// and out of their sight, with a mix of personalities.
// `area` confines them to one section of a staged map (tagged with `stage`; -2 works the stage out from where
// each one stands); `append` keeps the soldiers already placed.
void Game::spawnEnemies(int count, const IRect* area, int stage, bool append) {
    if (!append) {
        enemies.clear();
        grenades.clear();
        itemDrops.clear();
    }
    const int main = nav.largestComponent();
    const size_t first = enemies.size();
    std::vector<Vec2> placed;
    // On a map with an outside, the garrison is in the compound (a few guards walk the perimeter, see
    // spawnPerimeterGuards).
    if (area == nullptr && compound.width > 0 && levelKind == 0) {
        area = &compound;
    }
    auto spot = [&]() {
        if (area == nullptr) {
            return freeSpot(40);
        }
        for (int t = 0; t < 300; t++) {
            const double x = area->x + 60 + rand.nextDouble() * std::max(1, area->width - 120);
            const double y = area->y + 60 + rand.nextDouble() * std::max(1, area->height - 120);
            if (enemyFree(x, y, 40)) {
                return Vec2{x, y};
            }
        }
        return Vec2{area->x + area->width / 2.0, area->y + area->height / 2.0};
    };
    for (int i = 0; i < count; i++) {
        Vec2 best = spot();
        double bestScore = -1e18;
        for (int k = 0; k < 80; k++) {
            Vec2 s = spot();
            if (nav.componentAt(s.x, s.y) != main) {
                continue;
            }
            double dPlayer = std::hypot(s.x - player.x, s.y - player.y);
            double dOthers = 1e9;
            for (const Vec2& o : placed) {
                dOthers = std::min(dOthers, std::hypot(s.x - o.x, s.y - o.y));
            }
            double score = std::min(dPlayer, 2400.0) + std::min(dOthers, 700.0) * 1.5;
            if (dPlayer < 1300 || los(s.x, s.y, player.x, player.y)) {
                score -= 5000;
            }
            if (score > bestScore) {
                bestScore = score;
                best = s;
            }
        }
        for (int k = 0; k < 400 && nav.componentAt(best.x, best.y) != main; k++) {
            best = spot();   // nowhere good turned up: anywhere on the main walkable area will do
        }
        placed.push_back(best);
        Enemy enemy(best.x, best.y, rand);
        enemy.id = nextEnemyId++;
        enemy.stage = stage == -2 ? stageAt(best.x, best.y) : stage;
        double r = rand.nextDouble();
        enemy.personality = r < 0.3 ? bal::Personality::Aggressive
                : r < 0.55 ? bal::Personality::Cautious
                : r < 0.8 ? bal::Personality::Flanker
                : bal::Personality::Sentry;
        // The mix: mostly riflemen, a few machine gunners and snipers (more in later sections), each kind capped.
        EnemyType type = rollEnemyType(enemy.stage);
        const int cap = std::max(1, static_cast<int>(count * bal::POSTED_TYPE_CAP));
        int same = 0;
        for (size_t k = first; k < enemies.size(); k++) {
            same += enemies[k].type == type;
        }
        if (type != EnemyType::Rifleman && same >= cap) {
            type = EnemyType::Rifleman;
        }
        applyEnemyType(enemy, type);
        enemies.push_back(enemy);
    }
    assignPosts(first, area);
    spawnEnemyPatrols();
}

// Riflemen walking the outside of the perimeter wall, each up and down his own stretch of it. They belong to no
// stage (a staged map's sections are cleared without them), and they start well away from the player and out of
// his sight.
void Game::spawnPerimeterGuards(int count) {
    if (compound.width <= 0 || levelKind != 0) {
        return;
    }
    const int main = nav.largestComponent();
    const IRect& c = compound;
    const double off = 170;   // out from the wall
    int placed = 0;
    for (int t = 0; t < 400 && placed < count; t++) {
        const int side = rand.nextInt(4);
        const bool horiz = side == 0 || side == 2;
        const double a = (horiz ? c.x : c.y) + 300 + rand.nextDouble() * std::max(1, (horiz ? c.width : c.height) - 600);
        const double b = side == 0 ? c.y - off : side == 2 ? c.y + c.height + off : side == 3 ? c.x - off : c.x + c.width + off;
        const Vec2 p = horiz ? Vec2{a, b} : Vec2{b, a};
        if (!enemyFree(p.x, p.y, 40) || nav.componentAt(p.x, p.y) != main
            || std::hypot(p.x - player.x, p.y - player.y) < 1800 || los(p.x, p.y, player.x, player.y)) {
            continue;
        }
        bool spaced = true;
        for (const Enemy& e : enemies) {
            spaced = spaced && (e.dead || std::hypot(e.x - p.x, e.y - p.y) > 900);
        }
        if (!spaced) {
            continue;
        }
        Enemy& e = spawnEnemy(EnemyType::Rifleman, p, -1);
        e.patrol.clear();
        e.patrol.push_back(p);
        for (double d : {650.0, -650.0}) {
            const Vec2 q = horiz ? Vec2{a + d, b} : Vec2{b, a + d};
            if (isFree(q.x, q.y, 30) && nav.componentAt(q.x, q.y) == main) {
                e.patrol.push_back(q);
            }
        }
        e.tactic = Tactic::Patrol;
        placed++;
    }
}

// ============================================================
// ENEMY TYPES AND POSTS
// ============================================================

void Game::applyEnemyType(Enemy& e, EnemyType type) {
    e.type = type;
    const bal::TypeStats& st = e.stats();
    e.health = e.maxHealth = st.health;
    e.ammo = st.mag;
    e.aimT = 0;
    if (type == EnemyType::Heavy) {
        e.personality = bal::Personality::Aggressive;   // #855: walks into the fight behind his plate
    } else if (type != EnemyType::Rifleman) {
        e.personality = bal::Personality::Sentry;   // holds the post, keen ears, keeps an angle
    }
}

EnemyType Game::rollEnemyType(int stage) {
    const int s = std::max(0, stage);
    const double mg = std::min(bal::POSTED_TYPE_CAP, bal::MG_CHANCE + bal::MG_CHANCE_PER_STAGE * s);
    const double sn = std::min(bal::POSTED_TYPE_CAP, bal::SNIPER_CHANCE + bal::SNIPER_CHANCE_PER_STAGE * s);
    const double hv = std::min(bal::POSTED_TYPE_CAP, bal::HEAVY_CHANCE + bal::HEAVY_CHANCE_PER_STAGE * s);
    const double r = rand.nextDouble();
    return r < mg ? EnemyType::MachineGunner : r < mg + sn ? EnemyType::Sniper : r < mg + sn + hv ? EnemyType::Heavy
                                                                                                : EnemyType::Rifleman;
}

Enemy& Game::spawnEnemy(EnemyType type, Vec2 pos, int stage) {
    Enemy e(pos.x, pos.y, rand);
    e.id = nextEnemyId++;
    e.stage = stage == -2 ? stageAt(pos.x, pos.y) : stage;
    if (type == EnemyType::Rifleman) {
        const double r = rand.nextDouble();
        e.personality = r < 0.4 ? bal::Personality::Aggressive : r < 0.7 ? bal::Personality::Flanker : bal::Personality::Cautious;
    }
    applyEnemyType(e, type);
    e.post = pos;
    if (e.posted()) {
        setupPost(e);
    } else {
        e.patrol.push_back(e.post);
        for (int k = 0; k < 3; k++) {
            Vec2 p;
            if (randomReachableNear(e.post, 250, 800, p)) {
                e.patrol.push_back(p);
            }
        }
        e.tactic = Tactic::Patrol;
    }
    enemies.push_back(e);
    return enemies.back();
}

// A posted soldier guards his spot: a gunner looks down his gun, anyone else along the longest open view.
void Game::setupPost(Enemy& e) {
    e.post = {e.x, e.y};
    e.patrol.clear();
    if (e.nest >= 0 && e.nest < static_cast<int>(nests.size())) {
        e.postFacing = nests[static_cast<size_t>(e.nest)].facing;
    } else {
        double bestLen = -1;
        const double eyeH = std::min(0.95, standZ(e) + 0.5);   // (on a hilltop: the view from up there)
        for (int k = 0; k < 8; k++) {
            const double a = k * kPi / 4;
            const RayHit hit = raycast(e.x, e.y, a, 3000, eyeH);
            if (hit.dist > bestLen) {
                bestLen = hit.dist;
                e.postFacing = a;
            }
        }
    }
    e.facing = e.postFacing;
    e.tactic = Tactic::Guard;
}

// A far-seeing spot near `from` (a sniper's post): the longest clear view, well away from the player.
bool Game::sniperSpot(Vec2 from, const IRect* area, Vec2& out) {
    const int main = nav.largestComponent();
    double best = -1;
    // Random spots in reach, and every hilltop in reach (a sniper likes the high ground).
    std::vector<Vec2> tops;
    for (const Vec2& h : hilltops()) {
        if (std::hypot(h.x - from.x, h.y - from.y) < 1200) {
            tops.push_back(h);
        }
    }
    for (int t = 0; t < 36 + static_cast<int>(tops.size()); t++) {
        Vec2 s;
        if (t >= 36) {
            s = tops[static_cast<size_t>(t - 36)];
        } else if (!randomReachableNear(from, 0, 1200, s, 6)) {
            continue;
        }
        if ((area != nullptr && !area->contains(static_cast<int>(s.x), static_cast<int>(s.y))) || nav.componentAt(s.x, s.y) != main
                || !walkerFree(s.x, s.y, 30) || std::hypot(s.x - player.x, s.y - player.y) < bal::SPAWN_CLEAR_DIST) {
            continue;
        }
        bool taken = false;   // another sniper already there (two would stand on the same hilltop point)
        for (const Enemy& o : enemies) {
            taken = taken || (!o.dead && o.type == EnemyType::Sniper && (o.x != from.x || o.y != from.y)
                              && std::hypot(o.x - s.x, o.y - s.y) < 150);
        }
        if (taken) {
            continue;
        }
        // The view from there: from a hilltop it is over the low things round about.
        const double z = slopeHeightAt(s.x, s.y);
        const double eyeH = std::min(0.95, z + 0.5);
        double longest = 0, sum = 0;
        for (int k = 0; k < 8; k++) {
            const double len = raycast(s.x, s.y, k * kPi / 4, 3200, eyeH).dist;
            longest = std::max(longest, len);
            sum += len;
        }
        const double score = longest + sum * 0.1 + z * 2500;
        if (score > best) {
            best = score;
            out = s;
        }
    }
    return best > 0;
}

// The soldiers spawned from `first` on: each free nest in reach gets a machine gunner (a rifleman is handed the gun
// when no gunner was rolled, as long as a few riflemen are left), moved behind its sandbags; snipers move to a spot
// with a long view.
void Game::assignPosts(size_t first, const IRect* area) {
    if (levelKind == 0 && enemies.size() > first) {
        for (size_t n = 0; n < nests.size(); n++) {
            const Nest& nest = nests[n];
            if (area != nullptr ? !area->contains(static_cast<int>(nest.spot.x), static_cast<int>(nest.spot.y)) : stages.size() > 1) {
                continue;
            }
            bool manned = false;
            for (const Enemy& e : enemies) {
                manned = manned || (!e.dead && e.nest == static_cast<int>(n));
            }
            if (manned) {
                continue;
            }
            int riflemen = 0;
            for (size_t k = first; k < enemies.size(); k++) {
                riflemen += enemies[k].type == EnemyType::Rifleman;
            }
            Enemy* pick = nullptr;
            double bd = 1e18;
            for (int pass = 0; pass < 2 && pick == nullptr; pass++) {
                const EnemyType want = pass == 0 ? EnemyType::MachineGunner : EnemyType::Rifleman;
                if (pass == 1 && riflemen < 3) {
                    break;
                }
                for (size_t k = first; k < enemies.size(); k++) {
                    Enemy& e = enemies[k];
                    if (e.type != want || e.nest >= 0) {
                        continue;
                    }
                    const double d = std::hypot(e.x - nest.spot.x, e.y - nest.spot.y);
                    if (d < bd) {
                        bd = d;
                        pick = &e;
                    }
                }
            }
            if (pick == nullptr) {
                continue;
            }
            applyEnemyType(*pick, EnemyType::MachineGunner);
            pick->nest = static_cast<int>(n);
            pick->x = nest.spot.x;
            pick->y = nest.spot.y;
        }
    }
    for (size_t k = first; k < enemies.size(); k++) {
        Enemy& e = enemies[k];
        Vec2 s;
        if (e.type == EnemyType::Sniper && sniperSpot({e.x, e.y}, area, s)) {
            e.x = s.x;
            e.y = s.y;
        }
    }
}

namespace {
// The box round a machine-gun nest's three sandbag walls.
IRect nestBounds(const IRect (&r)[3]) {
    int x0 = r[0].x, y0 = r[0].y, x1 = r[0].x + r[0].width, y1 = r[0].y + r[0].height;
    for (const IRect& w : r) {
        x0 = std::min(x0, w.x);
        y0 = std::min(y0, w.y);
        x1 = std::max(x1, w.x + w.width);
        y1 = std::max(y1, w.y + w.height);
    }
    return IRect{x0, y0, x1 - x0, y1 - y0};
}
} // namespace

// Does a nest with these walls, its gunner at `spot`, keep out of everyone's way? Open ground all round (no wall,
// door, arch or stair close by, off the roads), on the main walkable area, well away from the start and the exit.
bool Game::nestFits(const IRect (&r)[3], Vec2 spot) const {
    const IRect b = nestBounds(r);
    const int c = static_cast<int>(bal::NEST_CLEARANCE);
    const IRect box{b.x - c, b.y - c, b.width + 2 * c, b.height + 2 * c};
    // (Walls keep a body's width further off still, so the ground round the bags is really walkable.)
    if (box.x < 100 || box.y < 100 || box.x + box.width > mapW - 100 || box.y + box.height > mapH - 100
        || wallsIntersect(IRect{box.x - 40, box.y - 40, box.width + 80, box.height + 80})) {
        return false;
    }
    // Inside the compound, clear of its perimeter wall.
    if (compound.width > 0 && (box.x < compound.x + 100 || box.y < compound.y + 100 || box.x + box.width > compound.x + compound.width - 100
                               || box.y + box.height > compound.y + compound.height - 100)) {
        return false;
    }
    for (const DoorBox& d : doorBoxes) {
        if (d.r.intersects(box)) {
            return false;
        }
    }
    const double cx = (b.x + (b.x + b.width)) / 2.0, cy = (b.y + (b.y + b.height)) / 2.0;
    auto nearRect = [&](const IRect& q, double clear) {
        const double dx = std::max({static_cast<double>(q.x) - cx, 0.0, cx - (q.x + q.width)});
        const double dy = std::max({static_cast<double>(q.y) - cy, 0.0, cy - (q.y + q.height)});
        return std::hypot(dx, dy) < clear;
    };
    for (const Door& d : doors) {
        if (nearRect(d.rect(), bal::NEST_DOOR_CLEAR)) {
            return false;
        }
    }
    for (const IRect& a : arches) {
        if (nearRect(a, bal::NEST_DOOR_CLEAR)) {
            return false;
        }
    }
    for (const Stair& st : stairs) {
        if (nearRect(st.rect, bal::NEST_DOOR_CLEAR)) {
            return false;
        }
    }
    for (const Road& rd : roads) {
        const double vx = rd.b.x - rd.a.x, vy = rd.b.y - rd.a.y;
        const double t = std::max(0.0, std::min(1.0, ((cx - rd.a.x) * vx + (cy - rd.a.y) * vy) / std::max(1e-9, vx * vx + vy * vy)));
        if (std::hypot(cx - (rd.a.x + vx * t), cy - (rd.a.y + vy * t)) < rd.half + bal::NEST_CLEARANCE + b.width / 2.0) {
            return false;
        }
    }
    if (std::hypot(cx - levelSpawn.x, cy - levelSpawn.y) < bal::NEST_SPAWN_CLEAR
            || (!stages.empty() && std::hypot(cx - extraction.x, cy - extraction.y) < bal::NEST_DOOR_CLEAR + 200)) {
        return false;
    }
    for (const Nest& o : nests) {
        if (std::hypot(o.spot.x - spot.x, o.spot.y - spot.y) < bal::NEST_SPACING) {
            return false;
        }
    }
    return nav.componentAt(spot.x, spot.y) == nav.largestComponent() && outdoor(zoneAt(spot.x, spot.y));
}

// Machine-gun nests for the ground floor: one or two on an open map, one in most sections of a staged map (not
// the first, where the player starts). Each is a U of sandbags open at the back, its gun pointing down the
// longest open line. Placed with dice seeded by the map itself, so the round's own dice are untouched. A nest is
// only kept if the main walkable area loses no more than the ground the nest itself stands on (no path is cut).
void Game::buildNests() {
    nests.clear();
    if (levelKind != 0) {
        return;
    }
    uint64_t seed = 1469598103934665603ull ^ (static_cast<uint64_t>(mapW) * 31) ^ (static_cast<uint64_t>(mapH) * 131);
    for (const IRect& w : walls) {
        seed = (seed ^ static_cast<uint64_t>(w.x * 7 + w.y * 13 + w.width * 17 + w.height)) * 1099511628211ull;
    }
    Rng nr(seed);
    std::vector<std::pair<IRect, int>> regions;   // where to look, and the stage it belongs to
    if (stages.size() <= 1) {   // an open map, or a standard map's one-section operation
        const double ground = compound.width > 0 ? static_cast<double>(compound.width) * compound.height : static_cast<double>(mapW) * mapH;
        const double area = ground / (static_cast<double>(cfg::MAP_W) * cfg::MAP_H);
        const int want = area > 1.5 ? 2 : 1;
        for (int k = 0; k < want; k++) {
            regions.push_back({compound.width > 0 ? compound : IRect{0, 0, mapW, mapH}, -1});
        }
    } else {
        for (size_t i = 1; i < stages.size(); i++) {
            if (nr.nextDouble() < 0.75) {
                regions.push_back({stages[i].area, static_cast<int>(i)});
            }
        }
    }
    auto mainCells = [&]() {
        const int main = nav.largestComponent();
        int n = 0;
        for (int cy = 0; cy < nav.height(); cy++) {
            for (int cx = 0; cx < nav.width(); cx++) {
                n += nav.component(cx, cy) == main;
            }
        }
        return n;
    };
    int cellsBefore = mainCells();
    const int F = bal::NEST_FRONT, S = bal::NEST_SIDE, T = bal::NEST_THICK;
    bool added = false;
    for (const auto& reg : regions) {
        const IRect& a = reg.first;
        int navTries = 0;
        for (int t = 0; t < 2500 && navTries < 6; t++) {
            const Vec2 spot{a.x + 200 + nr.nextDouble() * std::max(1, a.width - 400), a.y + 200 + nr.nextDouble() * std::max(1, a.height - 400)};
            if (!outdoor(zoneAt(spot.x, spot.y)) || !isFree(spot.x, spot.y, 60)) {
                continue;
            }
            // The gun covers the longest open line from here (axis directions only: the bags are laid square).
            int dir = 0;
            double longest = -1;
            for (int k = 0; k < 4; k++) {
                const double len = raycast(spot.x, spot.y, k * kPi / 2, 3000, 0.5).dist;
                if (len > longest) {
                    longest = len;
                    dir = k;
                }
            }
            if (longest < 800) {
                continue;   // nothing to cover
            }
            const int du = dir == 0 ? 1 : dir == 2 ? -1 : 0, dv = dir == 1 ? 1 : dir == 3 ? -1 : 0;   // the gun's direction
            // Local (u along the gun, v across it) to a world rectangle.
            auto rect = [&](int u0, int u1, int v0, int v1) {
                const int sx = static_cast<int>(spot.x), sy = static_cast<int>(spot.y);
                const int ax = sx + du * u0 - dv * v0, ay = sy + dv * u0 + du * v0;
                const int bx = sx + du * u1 - dv * v1, by = sy + dv * u1 + du * v1;
                return IRect{std::min(ax, bx), std::min(ay, by), std::abs(bx - ax), std::abs(by - ay)};
            };
            const IRect r[3] = {rect(40, 40 + T, -F / 2, F / 2), rect(40 + T - S, 40 + T, -F / 2, -F / 2 + T),
                                rect(40 + T - S, 40 + T, F / 2 - T, F / 2)};
            if (!nestFits(r, spot)) {
                continue;
            }
            const size_t base = walls.size();
            for (int k = 0; k < 3; k++) {
                walls.push_back(r[k]);
                wallMat.push_back(WallMat::Sandbag);
                wallTint.push_back(static_cast<uint8_t>(k == 0 ? 1 + dir : 0));   // tint 1..4: the front wall carries the gun (pointing dir)
                wallHeight.push_back(bal::NEST_HEIGHT);
            }
            buildWallGrid();
            buildNav();
            navTries++;
            // The ground the nest and a soldier's width round it cover is all the walkable area may lose.
            const int c = static_cast<int>(bal::NEST_CLEARANCE);
            const IRect b = nestBounds(r);
            const int allowed = ((b.width + 2 * c) / NavGrid::CELL + 1) * ((b.height + 2 * c) / NavGrid::CELL + 1);
            const int cellsAfter = mainCells();
            if (cellsBefore - cellsAfter > allowed || nav.componentAt(spot.x, spot.y) != nav.largestComponent()) {
                walls.resize(base);
                wallMat.resize(base);
                wallTint.resize(base);
                wallHeight.resize(base);
                buildWallGrid();
                buildNav();
                continue;
            }
            cellsBefore = cellsAfter;
            Nest n;
            n.spot = spot;
            n.facing = dir * kPi / 2;
            n.stage = reg.second;
            for (int k = 0; k < 3; k++) {
                n.walls[k] = static_cast<int>(base) + k;
            }
            nests.push_back(n);
            added = true;
            break;
        }
    }
    if (added) {
        onMapBuilt();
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
    gridW = mapW / GRID_CELL + 1;
    gridH = mapH / GRID_CELL + 1;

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

// Index of the lowest-numbered wall at least minHeight tall containing the
// point, or -1.
int Game::wallAt(double px, double py, double minHeight) const {
    const size_t k = raymath::gridIndex(cellX(px), cellY(py), gridW);
    for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
        int i = gridItems[j];
        if (wallHeight[i] < minHeight || (wallTint[i] & (kTintStep | kTintVoid))) {
            continue;   // a stair tread is walked on, never bumped into; the air outside an upper floor is shot through
        }
        if (px >= wallX0[i] && px < wallX1[i] && py >= wallY0[i] && py < wallY1[i]) {
            return i;
        }
    }
    return -1;
}

bool Game::wallsIntersect(const IRect& r, float ignoreBelow, bool slopesOpen) const {
    if (r.width <= 0 || r.height <= 0) {
        return false;
    }
    int rx1 = r.x + r.width;
    int ry1 = r.y + r.height;
    for (int cy = cellY(r.y); cy <= cellY(ry1); cy++) {
        for (int cx = cellX(r.x); cx <= cellX(rx1); cx++) {
            const size_t k = raymath::gridIndex(cx, cy, gridW);
            for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
                int i = gridItems[j];
                if ((wallHeight[i] < ignoreBelow && wallMat[i] != WallMat::Water) || (wallTint[i] & kTintStep)
                    || (slopesOpen && isSlope(static_cast<size_t>(i)))) {
                    continue;   // low enough to jump over, a step you walk up (water is never walked on), or a hill
                }
                if (r.x < wallX1[i] && rx1 > wallX0[i] && r.y < wallY1[i] && ry1 > wallY0[i]) {
                    return true;
                }
            }
        }
    }
    return false;
}

float Game::footClear() const {
    const double base = std::max(player.jumpH, supportAt(player.x, player.y, 22));
    return static_cast<float>(std::max(player.jumpH > 0.12 ? player.jumpH + 0.01 : 0.0, base + bal::STEP_UP));
}

double Game::slopeHeightAt(double x, double y) const {
    if (gridStart.empty() || x <= 0 || y <= 0 || x >= mapW || y >= mapH) {
        return 0;
    }
    const size_t k = raymath::gridIndex(cellX(x), cellY(y), gridW);
    double top = 0;
    for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
        const int i = gridItems[j];
        if (isSlope(static_cast<size_t>(i)) && x >= wallX0[i] && x < wallX1[i] && y >= wallY0[i] && y < wallY1[i]) {
            top = std::max(top, static_cast<double>(wallHeight[i]));
        }
    }
    return top;
}

// The hill ground under a point on a floor that may not be the one swapped in (#36: a soldier in the street seen
// from an upper floor stands on its hills, not on flat ground with his feet in the slope).
double Game::slopeHeightOn(int level, double x, double y) const {
    if (level == curLevel || level < 0 || level >= static_cast<int>(levels.size())) {
        return level == curLevel ? slopeHeightAt(x, y) : 0.0;
    }
    const LevelData& l = levels[static_cast<size_t>(level)];
    if (l.gridStart.empty() || x <= 0 || y <= 0 || x >= mapW || y >= mapH) {
        return 0;
    }
    const int cx = std::clamp(static_cast<int>(std::floor(x / GRID_CELL)), 0, l.gridW - 1);
    const int cy = std::clamp(static_cast<int>(std::floor(y / GRID_CELL)), 0, l.gridH - 1);
    const size_t k = static_cast<size_t>(cy * l.gridW + cx);
    if (k + 1 >= l.gridStart.size()) {
        return 0;
    }
    double top = 0;
    for (int j = l.gridStart[k]; j < l.gridStart[k + 1]; j++) {
        const size_t i = static_cast<size_t>(l.gridItems[static_cast<size_t>(j)]);
        const IRect& r = l.walls[i];
        if (l.wallMat[i] == WallMat::Rock && (l.wallTint[i] & kTintSlope) && x >= r.x && x < r.x + r.width && y >= r.y
            && y < r.y + r.height) {
            top = std::max(top, static_cast<double>(l.wallHeight[i]));
        }
    }
    return top;
}

bool Game::hillBase(size_t wall) const {
    if (!isSlope(wall)) {
        return false;
    }
    const IRect& r = walls[wall];
    for (size_t j = 0; j < walls.size(); j++) {
        const IRect& o = walls[j];
        if (j != wall && isSlope(j) && o.x <= r.x && o.y <= r.y && o.x + o.width >= r.x + r.width
            && o.y + o.height >= r.y + r.height && (o.width > r.width || o.height > r.height)) {
            return false;
        }
    }
    return true;
}

std::vector<float> Game::hillField(size_t baseWall, int n) const {
    const IRect& r = walls[baseWall];
    const int s = n + 1;
    std::vector<float> z(static_cast<size_t>(s) * s, 0.0f), t(z.size());
    for (int j = 0; j < s; j++) {
        for (int i = 0; i < s; i++) {
            // (inside the foot by a hair, so the edge samples read the ring they sit on)
            const double x = r.x + 0.5 + (r.width - 1.0) * i / n, y = r.y + 0.5 + (r.height - 1.0) * j / n;
            z[static_cast<size_t>(j) * s + i] = static_cast<float>(slopeHeightAt(x, y));
        }
    }
    // A few 3x3 box blurs turn the terraces into a slope; the foot is held at the ground so the mound meets it.
    for (int pass = 0; pass < bal::HILL_SMOOTH_PASSES; pass++) {
        for (int j = 0; j < s; j++) {
            for (int i = 0; i < s; i++) {
                float sum = 0;
                int cnt = 0;
                for (int dj = -1; dj <= 1; dj++) {
                    for (int di = -1; di <= 1; di++) {
                        const int ii = i + di, jj = j + dj;
                        if (ii >= 0 && jj >= 0 && ii < s && jj < s) {
                            sum += z[static_cast<size_t>(jj) * s + ii];
                            cnt++;
                        }
                    }
                }
                t[static_cast<size_t>(j) * s + i] = sum / cnt;
            }
        }
        for (int j = 0; j < s; j++) {
            for (int i = 0; i < s; i++) {
                const bool edge = i == 0 || j == 0 || i == n || j == n;
                z[static_cast<size_t>(j) * s + i] = edge ? 0.0f : t[static_cast<size_t>(j) * s + i];
            }
        }
    }
    return z;
}

double Game::hillSurfaceAt(double x, double y) const {
    if (gridStart.empty() || x <= 0 || y <= 0 || x >= mapW || y >= mapH) {
        return 0;
    }
    // The hill's foot: the largest slope ring under the point (the rings nest).
    const int k = cellY(y) * gridW + cellX(x);
    int base = -1;
    long long area = -1;
    for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
        const int i = gridItems[j];
        if (isSlope(static_cast<size_t>(i)) && x >= wallX0[i] && x < wallX1[i] && y >= wallY0[i] && y < wallY1[i]) {
            const long long a = static_cast<long long>(walls[i].width) * walls[i].height;
            if (a > area) {
                area = a;
                base = i;
            }
        }
    }
    if (base < 0) {
        return 0;
    }
    const IRect& r = walls[static_cast<size_t>(base)];
    const int n = bal::HILL_GRID, s = n + 1;
    // Bilinear between the field's samples, placed as hillField places them.
    const double fx = std::clamp((x - r.x - 0.5) / std::max(1.0, r.width - 1.0) * n, 0.0, static_cast<double>(n));
    const double fy = std::clamp((y - r.y - 0.5) / std::max(1.0, r.height - 1.0) * n, 0.0, static_cast<double>(n));
    const int i0 = std::min(n - 1, static_cast<int>(fx)), j0 = std::min(n - 1, static_cast<int>(fy));
    const double tx = fx - i0, ty = fy - j0;
    std::lock_guard<std::mutex> lock(hillCacheMu_);
    HillCache& c = hillCache_[static_cast<size_t>(base)];
    if (c.z.empty() || c.r.x != r.x || c.r.y != r.y || c.r.width != r.width || c.r.height != r.height) {
        c.r = r;
        c.z = hillField(static_cast<size_t>(base), n);   // (the same mound appendRock draws)
    }
    auto at = [&](int i, int j) { return static_cast<double>(c.z[static_cast<size_t>(j) * s + i]); };
    return (at(i0, j0) * (1 - tx) + at(i0 + 1, j0) * tx) * (1 - ty) + (at(i0, j0 + 1) * (1 - tx) + at(i0 + 1, j0 + 1) * tx) * ty;
}

std::vector<Vec2> Game::hilltops() const {
    std::vector<Vec2> tops;
    for (size_t i = 0; i < walls.size(); i++) {
        if (isSlope(i) && (wallTint[i] & 7) == 6 && wallHeight[i] > 0) {
            tops.push_back({walls[i].x + walls[i].width / 2.0, walls[i].y + walls[i].height / 2.0});
        }
    }
    return tops;
}

double Game::supportAt(double x, double y, double margin) const {
    const int rx0 = static_cast<int>(x - margin);
    const int ry0 = static_cast<int>(y - margin);
    const int rx1 = rx0 + static_cast<int>(margin * 2);
    const int ry1 = ry0 + static_cast<int>(margin * 2);
    double top = 0;
    for (int cy = cellY(ry0); cy <= cellY(ry1); cy++) {
        for (int cx = cellX(rx0); cx <= cellX(rx1); cx++) {
            const size_t k = raymath::gridIndex(cx, cy, gridW);
            for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
                const int i = gridItems[j];
                const double h = wallHeight[i];
                if (h <= 0 || h > bal::PERCH_MAX || (wallTint[i] & (kTintStep | kTintVoid)) || wallMat[i] == WallMat::Water) {
                    continue;
                }
                if (rx0 < wallX1[i] && rx1 > wallX0[i] && ry0 < wallY1[i] && ry1 > wallY0[i]) {
                    top = std::max(top, h);
                }
            }
        }
    }
    return top;
}

// ============================================================
// RAYCASTING
// ============================================================

// Intersect one axis of a box with the ray's current interval.
static bool clipRayAxis(double origin, double dir, double lo, double hi, double& entry, double& exit) {
    if (std::fabs(dir) < 1e-12) {
        return origin >= lo && origin <= hi;
    }
    const double a = (lo - origin) / dir, b = (hi - origin) / dir;
    entry = std::max(entry, std::min(a, b));
    exit = std::min(exit, std::max(a, b));
    return entry < exit;
}

// Open (kicked / slid-away) doors don't block sight or shots at all; only
// closed footprints do. Thread-safe: reads only immutable per-frame data.
RayHit Game::raycast(double x, double y, double angle, double maxDist, double minHeight, LowHits* low,
                   int skipWall, const BulletRay* bulletRay) const {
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

    // Exact ray / box entry against the walls of each crossed grid cell.
    double best = std::min(maxDist, doorT);
    int bestWall = -1;
    double bestCarExit = -1;
    traverseGrid(x, y, ca, sa, best, gridW, gridH, [&](int k, double, double tExit) {
        for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
            int i = gridItems[j];
            if (i == skipWall || (wallTint[i] & kTintVoid)) {
                continue;   // the open air round an upper floor: seen and shot through
            }
            // A truck's cab sits at one end, unlike a car's cabin, so a round still meets its whole box.
            const bool bulletCar = bulletRay && wallMat[i] == WallMat::Car && !(wallTint[i] & kTintTruck);
            double t = bulletCar ? 0.0 : rayBoxEntry(x, y, ca, sa, walls[i]);
            // Stair pieces are drawn, never hit: however low the bar is set, a tread is scenery.
            if (t >= 0 && (wallHeight[i] < minHeight || (wallTint[i] & kTintStep))) {
                if (low != nullptr && t < best) {
                    bool seen = false;
                    for (int q = 0; q < low->n; q++) {
                        seen = seen || low->h[q].idx == i;
                    }
                    if (!seen && low->n < LowHits::kMax) {
                        low->h[low->n++] = {t, rayBoxExit(x, y, ca, sa, walls[i]), i};
                    }
                }
                continue;
            }
            double carExit = -1;
            if (bulletCar) {
                GrenadePart parts[3];
                const int count = grenadeParts(i, parts);
                t = std::numeric_limits<double>::infinity();
                for (int p = 0; p < count; p++) {
                    const GrenadePart& part = parts[p];
                    double entry = 0, exit = std::numeric_limits<double>::infinity();
                    if (!clipRayAxis(x, ca, part.x0, part.x1, entry, exit)
                        || !clipRayAxis(y, sa, part.y0, part.y1, entry, exit)
                        || !clipRayAxis(bulletRay->height, bulletRay->slope, part.z0, part.z1, entry, exit)) {
                        continue;
                    }
                    // Merge the intervals when the round crosses the waist inside the cabin.
                    if (entry <= carExit && exit >= t) {
                        t = std::min(t, entry);
                        carExit = std::max(carExit, exit);
                    } else if (entry < t) {
                        t = entry;
                        carExit = exit;
                    }
                }
            }
            if (t >= 0 && (t < best || (t == best && bestWall >= 0 && i < bestWall))) {
                best = t;
                bestWall = i;
                bestCarExit = carExit;
            }
        }
        return bestWall >= 0 && best <= tExit;
    });

    if (bestWall >= 0 && (doorIdx < 0 || best <= doorT)) {
        return RayHit{best, bestWall, -1, x + ca * best, y + sa * best, bestCarExit};
    }
    if (doorIdx >= 0) {
        return RayHit{doorT, -1, doorIdx, x + ca * doorT, y + sa * doorT};
    }
    return RayHit{maxDist, -1, -1, x + ca * maxDist, y + sa * maxDist};
}

bool Game::los(double x1, double y1, double x2, double y2, double minHeight, bool glassClear) const {
    double dx = x2 - x1;
    double dy = y2 - y1;
    double distance = std::hypot(dx, dy);
    if (distance < 1) {
        return true;
    }
    const double ca = dx / distance;
    const double sa = dy / distance;
    // Closed doors block sight like walls.
    for (const DoorBox& door : doorBoxes) {
        if (door.solid && segmentHitsBox(x1, y1, ca, sa, distance, door.r)) {
            return false;
        }
    }
    bool blocked = false;
    traverseGrid(x1, y1, ca, sa, distance, gridW, gridH, [&](int k, double, double) {
        for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
            const int wi = gridItems[j];
            // Shelving racks are open frames: sight passes between the shelves (they still block movement, and
            // rounds hit them as before).
            if (wallHeight[wi] >= minHeight && !(wallTint[wi] & (kTintStep | kTintVoid)) && wallMat[wi] != WallMat::Rack
                && segmentHitsBox(x1, y1, ca, sa, distance, walls[wi])) {
                // A window with no glass in it lets anything through; an intact one only an eye, at window height.
                const bool glassHeight = minHeight >= windows::kLow && minHeight <= windows::kHigh;
                if ((!brokenPanes.empty() || (glassClear && glassHeight)) && isWindowWall(wi)) {
                    const double t = rayBoxEntry(x1, y1, ca, sa, walls[wi]);
                    const int key = t >= 0 ? paneKey(wi, x1 + ca * t, y1 + sa * t) : -1;
                    // The opening goes through the wall: the line must leave by a pane on the far face too, or a
                    // slanting line that clips the jamb would see one way only (in at the pane on his face, into
                    // brick on yours: he saw and shot at you while you saw him behind the frame, #46).
                    const double tOut = t >= 0 ? std::min(distance, rayBoxExit(x1, y1, ca, sa, walls[wi])) : -1;
                    const int keyOut = t >= 0 ? paneKey(wi, x1 + ca * tOut, y1 + sa * tOut) : -1;
                    // (For an eye the line's height is known: under the sill or over the lintel it meets wall, broken
                    // pane or not. Other callers pass a threshold, not a height, and keep "broken lets through".)
                    // (A threshold of nothing, "any part of you", still goes through an empty frame.)
                    auto open = [&](int k) {
                        return k >= 0 && (glassClear ? (glassHeight || (minHeight < 0.05 && paneBroken(k))) : paneBroken(k));
                    };
                    if (open(key) && open(keyOut)) {
                        continue;
                    }
                }
                blocked = true;
                return true;
            }
        }
        return false;
    });
    return !blocked;
}

// Distinct walls and closed doors a straight line passes through (sound
// transmission loss).
void Game::occluders(double x1, double y1, double x2, double y2, int& wallsCrossed, int& doorsCrossed) const {
    wallsCrossed = 0;
    doorsCrossed = 0;
    double dx = x2 - x1;
    double dy = y2 - y1;
    double distance = std::hypot(dx, dy);
    if (distance < 1) {
        return;
    }
    const double ca = dx / distance;
    const double sa = dy / distance;
    for (const DoorBox& door : doorBoxes) {
        if (door.solid && segmentHitsBox(x1, y1, ca, sa, distance, door.r)) {
            doorsCrossed++;
        }
    }
    int seen[8];
    traverseGrid(x1, y1, ca, sa, distance, gridW, gridH, [&](int k, double, double) {
        for (int j = gridStart[k]; j < gridStart[k + 1]; j++) {
            int i = gridItems[j];
            if (wallHeight[i] < 0.7f || isSlope(static_cast<size_t>(i))) {
                continue;  // Nested hill rings describe terrain, not separate sound barriers.
            }
            if (std::find(seen, seen + std::min(wallsCrossed, 8), i) != seen + std::min(wallsCrossed, 8)) {
                continue;
            }
            if (segmentHitsBox(x1, y1, ca, sa, distance, walls[i])) {
                if (wallsCrossed < 8) {
                    seen[wallsCrossed] = i;
                }
                wallsCrossed++;
            }
        }
        return wallsCrossed >= 8;
    });
}

// Can a body of the given margin slide straight from A to B?
bool Game::segmentWalkable(double x1, double y1, double x2, double y2, double margin) const {
    double d = std::hypot(x2 - x1, y2 - y1);
    int steps = std::max(1, static_cast<int>(d / 12));
    for (int i = 1; i <= steps; i++) {
        double t = i / static_cast<double>(steps);
        if (!isFree(x1 + (x2 - x1) * t, y1 + (y2 - y1) * t, margin, 0.0f, true)) {   // (soldiers: hills are open)
            return false;
        }
    }
    return true;
}

// ============================================================
// ZONES
// ============================================================

void Game::buildZoneGrid() {
    zoneGrid.assign(static_cast<size_t>(gridW) * gridH, static_cast<uint8_t>(baseZone));
    for (const Zone& z : zones) {
        for (int cy = cellY(z.r.y); cy <= cellY(z.r.y + z.r.height - 1); cy++) {
            for (int cx = cellX(z.r.x); cx <= cellX(z.r.x + z.r.width - 1); cx++) {
                zoneGrid[static_cast<size_t>(cy) * gridW + cx] = static_cast<uint8_t>(z.type);
            }
        }
    }
}

ZoneType Game::zoneAt(double x, double y) const {
    return static_cast<ZoneType>(zoneGrid[static_cast<size_t>(cellY(y)) * gridW + cellX(x)]);
}

bool Game::ceilingOverPlayer() const {
    if (zoneGrid.empty() || (levelKind == 1 && !levelFootprint.contains(player.x, player.y))) return false;
    const ZoneType cell = zoneAt(player.x, player.y);
    if (outdoor(cell)) return false;
    for (const Stair& st : stairs) {
        if (st.up && st.rect.contains(player.x, player.y)) return false;
    }
    if (cell == baseZone) return true;
    for (const Zone& zone : zones) {
        if (zone.type == cell && zone.r.contains(player.x, player.y)) return true;
    }
    return false;
}

bool Game::lineHits(const Bullet& bullet, const Enemy& enemy) const {
    const Vec2 centre = enemy.peekFrom(enemy.coverLean);
    double ax = bullet.px;
    double ay = bullet.py;
    double dx = bullet.x - ax;
    double dy = bullet.y - ay;
    double l2 = dx * dx + dy * dy;
    double distance;
    if (l2 == 0) {
        distance = std::hypot(centre.x - ax, centre.y - ay);
    } else {
        double t = ((centre.x - ax) * dx + (centre.y - ay) * dy) / l2;
        t = std::max(0.0, std::min(1.0, t));
        distance = std::hypot(centre.x - (ax + t * dx), centre.y - (ay + t * dy));
    }
    const double flown = std::min(cfg::HIT_FORGIVENESS_MAX, bullet.age * bullet.speed * cfg::HIT_FORGIVENESS_PER_UNIT);
    return distance < enemy.radius + 8 + flown;
}

// Vertical (Y) hit check in crosshair-relative screen space. Uses the same
// calibrated projection as walls and enemies so a round aimed at the
// crosshair hits what the crosshair is on.
bool Game::bulletHitsEnemyY(int bulletScreenY, double distance, double drop, double tall) const {
    double horizon = cameraHorizon();
    double wallH = projScale() / std::max(1.0, distance);
    wallH = std::max(24.0, std::min(projCap(), wallH));
    double projectedHeight = wallH * 0.52 * tall;
    int feetY = static_cast<int>(horizon) + static_cast<int>(wallH * (eyeFrac() + drop));
    int bodyH = std::max(24, static_cast<int>(projectedHeight));
    int headR = std::max(9, bodyH / 7);
    int bodyY = feetY - bodyH;
    int headY = bodyY - headR + 4;
    // Top of helmet -> bottom of feet, with a little forgiveness.
    int top = headY - headR - 6 - 20;
    int bottom = feetY + 12;
    return bulletScreenY >= top && bulletScreenY <= bottom;
}

// Rounds fly over cover lower than their height.
// Is the bullet's screen height inside the soldier model's head (helmet top
// to chin)? The model is 0.52 of wall height tall, head centred near 0.9 of it.
bool Game::headshotY(int bulletScreenY, double distance, double drop, double tall) const {
    double horizon = cameraHorizon();
    double wallH = projScale() / std::max(1.0, distance);
    wallH = std::max(24.0, std::min(projCap(), wallH));
    double H = wallH * 0.52 * tall;
    double feetY = horizon + wallH * (eyeFrac() + drop);
    return bulletScreenY >= feetY - H * 1.0 - 10 && bulletScreenY <= feetY - H * 0.81;
}

double Game::groundWallHit(double x0, double y0, double x1, double y1, double hGround) const {
    if (!groundBelow()) {
        return -1;
    }
    const LevelData& g = levels[0];
    const double dx = x1 - x0, dy = y1 - y0;
    const double len = std::hypot(dx, dy);
    if (len < 1e-6 || g.gridStart.empty()) {
        return -1;
    }
    const double ca = dx / len, sa = dy / len;
    double best = -1;
    // Along the ground floor's wall grid (it used to test every wall of the ground floor): the first cell with a
    // hit in it, as far as that cell reaches, holds the nearest one.
    traverseGrid(x0, y0, ca, sa, len, g.gridW, g.gridH, [&](int cell, double, double tExit) {
        for (int j = g.gridStart[static_cast<size_t>(cell)]; j < g.gridStart[static_cast<size_t>(cell) + 1]; j++) {
            const size_t i = static_cast<size_t>(g.gridItems[static_cast<size_t>(j)]);
            const uint8_t tint = g.wallTint[i];
            if (tint & kTintStep) {
                continue;
            }
            const double top = g.wallHeight[i] * ((tint & kTintStorey) ? 2.0 : 1.0);
            if (top <= hGround) {
                continue;   // the round passes over it
            }
            const IRect& r = g.walls[i];
            if (levelFootprint.contains(r.x + r.width / 2.0, r.y + r.height / 2.0)) {
                continue;   // this building: the floor you are on stands on it
            }
            if (!segmentHitsBox(x0, y0, ca, sa, len, r)) {
                continue;
            }
            const double t = std::max(0.0, rayBoxEntry(x0, y0, ca, sa, r));
            if (best < 0 || t < best) {
                best = t;
            }
        }
        return best >= 0 && best <= tExit;
    });
    // A closed door down there stops the round like the walls round it (doors stand a storey tall, as they do for
    // rounds on their own floor); an open or broken one lets it through.
    if (hGround < 1.0) {
        for (const DoorBox& door : g.doorBoxes) {
            const IRect& r = door.r;
            if (!door.solid || levelFootprint.contains(r.x + r.width / 2.0, r.y + r.height / 2.0)
                || !segmentHitsBox(x0, y0, ca, sa, len, r)) {
                continue;
            }
            const double t = std::max(0.0, rayBoxEntry(x0, y0, ca, sa, r));
            if (best < 0 || t < best) {
                best = t;
            }
        }
    }
    return best;
}

double Game::otherFloorWallHit(int level, double x0, double y0, double x1, double y1, double h) const {
    if (level < 0 || level >= static_cast<int>(levels.size()) || level == curLevel) {
        return -1;
    }
    const LevelData& g = levels[static_cast<size_t>(level)];
    const double dx = x1 - x0, dy = y1 - y0;
    const double len = std::hypot(dx, dy);
    if (len < 1e-6 || g.gridStart.empty()) {
        return -1;
    }
    const double ca = dx / len, sa = dy / len;
    double best = -1;
    // Along that floor's wall grid (it used to test every wall of the floor): the first cell with a hit in it, as
    // far as that cell reaches, holds the nearest one.
    traverseGrid(x0, y0, ca, sa, len, g.gridW, g.gridH, [&](int cell, double, double tExit) {
        for (int j = g.gridStart[static_cast<size_t>(cell)]; j < g.gridStart[static_cast<size_t>(cell) + 1]; j++) {
            const size_t i = static_cast<size_t>(g.gridItems[static_cast<size_t>(j)]);
            if (g.wallTint[i] & (kTintStep | kTintVoid)) {
                continue;
            }
            if (g.wallHeight[i] <= h) {
                continue;   // over it
            }
            const IRect& r = g.walls[i];
            if (!segmentHitsBox(x0, y0, ca, sa, len, r)) {
                continue;
            }
            if (x0 >= r.x && x0 <= r.x + r.width && y0 >= r.y && y0 <= r.y + r.height) {
                continue;   // it starts inside this one (a round just in through a window): on its way out of it
            }
            const double t = std::max(0.0, rayBoxEntry(x0, y0, ca, sa, r));
            if (best < 0 || t < best) {
                best = t;
            }
        }
        return best >= 0 && best <= tExit;
    });
    for (const DoorBox& d : g.doorBoxes) {   // a shut door over there stops it too
        if (d.solid && segmentHitsBox(x0, y0, ca, sa, len, d.r)) {
            const double t = std::max(0.0, rayBoxEntry(x0, y0, ca, sa, d.r));
            if (best < 0 || t < best) {
                best = t;
            }
        }
    }
    return best;
}

// ---- windows ----

const windows::Row& Game::upperWindowRowAt(double x, double y, bool xFace) const {
    for (const UpperFacadeRow& facade : upperFacadeRows_) {
        const IRect& w = facade.wall;
        if (xFace == (w.width >= w.height)) continue;
        if (x >= w.x - 1 && x <= w.x + w.width + 1 && y >= w.y - 1 && y <= w.y + w.height + 1)
            return facade.row;
    }
    static const windows::Row blank;
    return blank;
}

bool Game::isWindowWall(int wallIdx) const {
    return (wallTint[static_cast<size_t>(wallIdx)] & kTintWindows) && wallHeight[static_cast<size_t>(wallIdx)] > 0.99f;
}

// Windows run along the wall's long axis.
double Game::windowAlong(int wallIdx, double hx, double hy) const {
    const IRect& r = walls[static_cast<size_t>(wallIdx)];
    return r.width >= r.height ? hx : hy;
}

windows::Row Game::computeWindowRow(int wallIdx) const {
    const IRect& r = walls[static_cast<size_t>(wallIdx)];
    const bool alongX = r.width >= r.height;
    const double a0 = alongX ? r.x : r.y, a1 = a0 + (alongX ? r.width : r.height);
    windows::Row row = windows::rowFor(a0, a1);
    // A partition (or any full-height wall) that meets this wall from either side takes out the windows it
    // would cut: no half window in a room's corner.
    for (size_t j = 0; j < walls.size() && row.count > 0; j++) {
        const WallMat jm = wallMat[j];
        if (static_cast<int>(j) == wallIdx || wallHeight[j] <= 0.99f || (wallTint[j] & (kTintStep | kTintVoid))
            || (jm != WallMat::Brick && jm != WallMat::Concrete && jm != WallMat::Plaster)) {
            continue;   // props and furniture against the wall do not take a window out
        }
        const IRect& o = walls[j];
        if (o.x > r.x + r.width + 1 || o.x + o.width < r.x - 1 || o.y > r.y + r.height + 1 || o.y + o.height < r.y - 1) {
            continue;
        }
        const double o0 = alongX ? o.x : o.y, o1 = o0 + (alongX ? o.width : o.height);
        if (o0 <= a0 + 1 || o1 >= a1 - 1) {
            continue;   // a corner or a neighbouring run meeting this wall at its end: the margin already keeps clear
        }
        for (int k = 0; k < row.count; k++) {
            const double ws = row.windowStart(k), we = ws + windows::kWidth;
            if (o1 > ws - 10 && o0 < we + 10) {
                row.blocked |= 1u << k;
            }
        }
    }
    return row;
}

void Game::refreshWindowRows() {
    if (windowRowsKey_ == walls.data() && windowRowsSize_ == walls.size() && windowRows_.size() == walls.size()) {
        return;
    }
    windowRows_.assign(walls.size(), windows::Row{});
    for (size_t i = 0; i < walls.size(); i++) {
        if (isWindowWall(static_cast<int>(i))) {
            windowRows_[i] = computeWindowRow(static_cast<int>(i));
        }
    }
    windowRowsKey_ = walls.data();
    windowRowsSize_ = walls.size();
}

windows::Row Game::windowRow(int wallIdx) const {
    if (wallIdx < 0 || wallIdx >= static_cast<int>(walls.size())) {
        return windows::Row{};
    }
    if (windowRowsKey_ == walls.data() && windowRowsSize_ == walls.size() && windowRows_.size() == walls.size()) {
        return windowRows_[static_cast<size_t>(wallIdx)];
    }
    return isWindowWall(wallIdx) ? computeWindowRow(wallIdx) : windows::Row{};
}

int Game::paneKey(int wallIdx, double hx, double hy) const {
    if (!isWindowWall(wallIdx)) {
        return -1;
    }
    const int pane = windows::paneAt(windowRow(wallIdx), windowAlong(wallIdx, hx, hy));
    return pane < 0 ? -1 : wallIdx * 64 + pane;
}

// The first wall past the one a ray went through (a broken window), as a hit
// measured from the original origin.
RayHit Game::raycastBeyond(const RayHit& through, double angle, double maxDist, LowHits* low, double minHeight) const {
    const double ca = std::cos(angle);
    const double sa = std::sin(angle);
    const double ox = through.hx - ca * through.dist;
    const double oy = through.hy - sa * through.dist;
    // Carry on from the pane itself, ignoring only the window wall: a partition or corner that overlaps the
    // window wall's thickness must still block the view.
    const double startT = through.dist + 0.01;
    if (startT >= maxDist) {
        return RayHit{maxDist, -1, -1, ox + ca * maxDist, oy + sa * maxDist};
    }
    RayHit far = raycast(ox + ca * startT, oy + sa * startT, angle, maxDist - startT, minHeight, low, through.idx);
    far.dist += startT;
    if (low != nullptr) {
        for (int q = 0; q < low->n; q++) {
            low->h[q].t0 += startT;
            low->h[q].t1 += startT;
        }
    }
    return far;
}

// A grenade that meets a window pane at window height goes through it (the pane of an intact window breaks) and
// carries on outside; false when there is no pane there or no room on the far side.
bool Game::grenadeThroughGlass(Grenade& gr, double dt, int* glassKey) const {
    if (gr.h < windows::kLow || gr.h > windows::kHigh) {
        return false;
    }
    const double speed = std::hypot(gr.vx, gr.vy);
    if (speed < 1) {
        return false;
    }
    const double ca = gr.vx / speed, sa = gr.vy / speed;
    const RayHit h = raycast(gr.x, gr.y, std::atan2(gr.vy, gr.vx), speed * dt + 8, gr.h);
    if (h.idx < 0) {
        return false;
    }
    const int key = paneKey(h.idx, h.hx, h.hy);
    if (key < 0) {
        return false;
    }
    const double exitT = rayBoxExit(gr.x, gr.y, ca, sa, walls[static_cast<size_t>(h.idx)]);
    const double nx = gr.x + ca * (exitT + 7), ny = gr.y + sa * (exitT + 7);
    // (Out of an upper floor's window is open air: the street is a storey down.)
    const bool outOfUpper = levelKind == 1 && !levelFootprint.contains(static_cast<int>(nx), static_cast<int>(ny));
    if (!outOfUpper && !isFree(nx, ny, 5)) {
        return false;
    }
    const bool intact = !paneBroken(key);
    if (intact && glassKey != nullptr) {
        *glassKey = key;
    }
    const double keep = intact ? 0.75 : 0.95;
    gr.x = nx;
    gr.y = ny;
    gr.vx *= keep;
    gr.vy *= keep;
    return true;
}

// Strictly inside a wall or prop (more than a unit from every face), so not on any face a decal could sit on.
bool Game::insideSolid(double px, double py, int skipWall) const {
    for (size_t i = 0; i < walls.size(); i++) {
        const IRect& r = walls[i];
        if (static_cast<int>(i) != skipWall && wallHeight[i] > 0 && !(wallTint[i] & (kTintStep | kTintVoid)) && px > r.x + 1 && px < r.x + r.width - 1
            && py > r.y + 1 && py < r.y + r.height - 1) {
            return true;
        }
    }
    return false;
}

void Game::sweepBullet(Bullet& bullet, BulletPath& path, double h0) const {
    const double ca = std::cos(bullet.angle);
    const double sa = std::sin(bullet.angle);
    double x = bullet.px;
    double y = bullet.py;
    double remaining = std::hypot(bullet.x - bullet.px, bullet.y - bullet.py);
    // A step is a long way (160 units a frame): a round aimed a little up or down changes height a lot along it, so
    // what it meets is judged at its height where it gets there, not at the end of the step (from right at a window,
    // looking slightly down, the end of the step is under the sill and the glass was never hit).
    const double h1 = bullet.height01;
    const double hStart = h0 < -50 ? h1 : h0;
    const double total = remaining;
    auto heightAt = [&](double along) {
        return total > 1e-9 ? hStart + (h1 - hStart) * std::max(0.0, std::min(1.0, along / total)) : h1;
    };
    for (int pass = 0; pass < 8 && remaining > 0; pass++) {
        const double done = total - remaining;
        const BulletRay ray{heightAt(done), (h1 - hStart) / total};
        const RayHit h = raycast(x, y, bullet.angle, remaining, std::min(ray.height, h1), nullptr, -1, &ray);
        if (h.idx < 0 && h.door < 0) {
            path.legs.push_back({x, y, x + ca * remaining, y + sa * remaining});
            return;
        }
        path.legs.push_back({x, y, h.hx, h.hy});
        const IRect& box = h.idx >= 0 ? walls[static_cast<size_t>(h.idx)] : doorBoxes[static_cast<size_t>(h.door)].r;
        const double exitT = h.carExit >= 0 ? h.carExit : rayBoxExit(x, y, ca, sa, box);
        const double thickness = std::max(0.0, exitT - h.dist);
        const double hAt = heightAt(done + h.dist);   // the round's height where it meets this wall
        // A low prop the round, climbing along the step, is already over when it gets there.
        if (h.carExit < 0 && h.idx >= 0 && wallHeight[static_cast<size_t>(h.idx)] < hAt) {
            const double advance = exitT + 0.5;
            x += ca * advance;
            y += sa * advance;
            remaining -= advance;
            continue;
        }
        // Glass: a round at window height goes straight through, shattering an intact pane
        // (a little slower) and sailing through the gap of a broken one.
        if (h.idx >= 0 && hAt >= windows::kLow && hAt <= windows::kHigh) {
            const int key = paneKey(h.idx, h.hx, h.hy);
            if (key >= 0) {
                if (!paneBroken(key)) {
                    bullet.damage *= 0.92;
                    bullet.power = std::max(1.0, bullet.power - 6);
                    path.glass.push_back({key, h.hx, h.hy});
                }
                const double advance = exitT + 0.5;
                x += ca * advance;
                y += sa * advance;
                remaining -= advance;
                continue;
            }
        }
        // (A filing cabinet is a Desk with kTintCabinet: steel, not wood.)
        const double resist = h.idx < 0 ? materials::kDoorResist
                : (wallMat[static_cast<size_t>(h.idx)] == WallMat::Desk && (wallTint[static_cast<size_t>(h.idx)] & kTintCabinet))
                ? materials::kCabinetResist
                : materials::resist(wallMat[static_cast<size_t>(h.idx)]);
        const double cost = thickness * resist;
        if (h.idx >= 0 && wallMat[static_cast<size_t>(h.idx)] == WallMat::Lamp && hAt >= 0.6
            && wallLight[static_cast<size_t>(h.idx)] >= 0) {
            path.lamps.push_back(wallLight[static_cast<size_t>(h.idx)]);   // a hit on the lamp head
        }
        // (A round that began this frame already inside the door was counted when it went in.)
        if (h.door >= 0 && !doorBoxes[static_cast<size_t>(h.door)].r.contains(bullet.px, bullet.py) && std::none_of(path.doorHits.begin(), path.doorHits.end(),
                                        [&](const BulletPath::DoorHit& d) { return d.door == h.door; })) {
            path.doorHits.push_back({h.door, bullet.damage, h.hx, h.hy});   // the door takes the round's damage
        }
        if (h.idx >= 0 && materials::hitPoints(wallMat[static_cast<size_t>(h.idx)]) > 0) {
            path.struck.push_back({h.idx, bullet.damage, h.hx, h.hy, hAt});
        }
        if (bullet.power - cost < bullet.power * materials::kMinPowerLeft) {
            bullet.x = h.hx;
            bullet.y = h.hy;
            bullet.height01 = hAt;   // it stops where it struck, at that height
            path.stopped = true;
            path.stopWall = h.idx;
            return;
        }
        bullet.damage *= (bullet.power - cost) / bullet.power;
        bullet.power -= cost;
        // A hole only where the round crosses an open face: where pieces overlap, the points inside another piece
        // (or the odd hit reported inside the piece itself) are hidden, so a thick wall built of pieces gets one
        // entry and one exit, not a decal for every piece.
        const double ox = x + ca * exitT, oy = y + sa * exitT;
        const int skipWall = h.carExit >= 0 ? h.idx : -1;
        if (!insideSolid(h.hx, h.hy, skipWall)) {
            path.holes.push_back({h.hx, h.hy, hAt, h.idx});
        }
        if (!insideSolid(ox, oy, skipWall)) {
            path.holes.push_back({ox, oy, heightAt(done + exitT), h.idx});
        }
        const double advance = exitT + 0.5;
        x += ca * advance;
        y += sa * advance;
        remaining -= advance;
        if (remaining < 0) {
            // The step ended inside the wall it has already gone through: put the round out the far side, or next
            // frame starts inside it and strikes it again (a second hole for the same shot).
            bullet.x = x;
            bullet.y = y;
        }
    }
}

bool Game::lineHitsPlayer(const Bullet& bullet) const {
    // The body (a 24-unit circle), and a head leaning out past cover (#73).
    auto near = [&](double cx, double cy, double r) {
        const double dx = bullet.x - bullet.px;
        const double dy = bullet.y - bullet.py;
        const double l2 = dx * dx + dy * dy;
        if (l2 == 0) {
            return std::hypot(cx - bullet.x, cy - bullet.y) < r;
        }
        const double t = std::max(0.0, std::min(1.0, ((cx - bullet.px) * dx + (cy - bullet.py) * dy) / l2));
        return std::hypot(cx - (bullet.px + t * dx), cy - (bullet.py + t * dy)) < r;
    };
    if (near(player.x, player.y, 24)) {
        return true;
    }
    const double reach = leanReach();   // (once: it probes the walls)
    if (std::fabs(reach) > bal::LEAN_EXPOSED) {
        const double side = player.angle + kPi / 2;
        return near(player.x + std::cos(side) * reach * LEAN_EYE_SHIFT, player.y + std::sin(side) * reach * LEAN_EYE_SHIFT,
                    bal::LEAN_HEAD_RADIUS);
    }
    return false;
}

// ============================================================
// CAMERA
// ============================================================

double Game::cameraHorizon() const {
    return HEIGHT / 2.0 + focal() * std::tan(player.pitch);
}

bool Game::tiltPoint(double x, double y, double& ox, double& oy, double* scale) const {
    if (!tiltCam || player.pitch == 0) {
        ox = x;
        oy = y;
        if (scale) {
            *scale = 1;
        }
        return true;
    }
    // Slid picture: right r and up u per unit of level depth. Tilted: turn (forward, up) about the right axis.
    const double f = focal(), cp = std::cos(player.pitch), sp = std::sin(player.pitch);
    const double r = (x - WIDTH / 2.0) / f, u = (cameraHorizon() - y) / f;
    const double fwd = cp + u * sp;
    if (fwd < 0.02) {
        ox = x;
        oy = y;
        if (scale) {
            *scale = 1;
        }
        return false;
    }
    const double up = u * cp - sp;
    ox = WIDTH / 2.0 + f * r / fwd;
    oy = HEIGHT / 2.0 - f * up / fwd;
    if (scale) {
        *scale = 1.0 / fwd;
    }
    return true;
}

double Game::tiltDepth(double /*x*/, double y, double depth) const {
    if (!tiltCam || player.pitch == 0) {
        return depth;
    }
    const double u = (cameraHorizon() - y) / focal();
    return depth * std::max(0.02, std::cos(player.pitch) + u * std::sin(player.pitch));
}


// Sideways eye offset (world units) from leaning. Q leans left so the eye
// moves left, E leans right so the eye moves right.
// The lean the eye can actually reach: leaning into a wall stops where the wall is (the head rests against it)
// instead of the view jumping back to the middle.
double Game::leanReach() const {
    if (std::fabs(player.lean) < 0.004) {
        return 0;
    }
    const double px = std::cos(player.angle + kPi / 2), py = std::sin(player.angle + kPi / 2);
    for (int k = 12; k > 0; k--) {
        const double r = k / 12.0;
        if (isFree(player.x + px * player.lean * LEAN_EYE_SHIFT * r, player.y + py * player.lean * LEAN_EYE_SHIFT * r, 22, footClear())) {
            return player.lean * r;
        }
    }
    return 0;
}

double Game::leanEyeX() const {
    return std::cos(player.angle + kPi / 2) * leanReach() * LEAN_EYE_SHIFT;
}

double Game::leanEyeY() const {
    return std::sin(player.angle + kPi / 2) * leanReach() * LEAN_EYE_SHIFT;
}

// Render camera position: player + lean offset, or behind the shoulder in
// third person. Falls back to the player when the shifted eye would sit
// inside a wall.
Vec2 Game::eye() const {
    if (sceneEye_) return *sceneEye_;
    const double offset = thirdPersonShoulder() + leanReach() * LEAN_EYE_SHIFT;
    const double sideX = std::cos(player.angle + kPi / 2) * offset;
    const double sideY = std::sin(player.angle + kPi / 2) * offset;
    double back = thirdPerson ? 380 : 0;
    // Third person: pull the camera in along the line behind the player
    // until the body is clear of walls (the old fallback put the camera
    // inside the player, so the character vanished against any wall).
    if (thirdPerson) {
        while (back > 110 && !isFree(player.x - std::cos(player.angle) * back + sideX,
                                     player.y - std::sin(player.angle) * back + sideY, 22, footClear())) {
            back -= 20;
        }
    }
    double ex = player.x - std::cos(player.angle) * back + sideX;
    double ey = player.y - std::sin(player.angle) * back + sideY;
    if (isFree(ex, ey, 22, footClear())) {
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
    // The soldier is what the camera turns about: centred when your hands are empty or you are swinging the
    // camera round, over the shoulder only when armed and looking straight ahead.
    const double orbit = std::max(0.0, 1.0 - std::fabs(orbitYaw) / 0.35);
    const double armed = player.holstered ? 0.0 : 1.0;
    return (player.lean < -0.25 ? 46 : -46) * orbit * armed;
}

// Effective field of view: narrows while aiming (zoom feel).
double Game::viewFov() const {
    const double hip = baseFov();   // (aiming ends at the gun's own view, whatever the hip view: scopes keep their power)
    return hip + (wdef().adsFov * scopeFovMul() - hip) * ads01;
}

camfeel::CameraOffset Game::cameraFeelOffset() const {
    camfeel::CameraOffset o = camFeel_.sample(settings_.cameraShake, settings_.viewBob, suppressionLevel, ads01);
    // Both backends and every overlay (worldToScreen markers, hints, viewmodel depth) share only the roll and the
    // screen shift, so the small pitch/yaw jolts become their equivalent screen shift and the eye never moves.
    const double f = focal();
    o.shiftX -= f * std::tan(o.yaw);
    o.shiftY += f * std::tan(o.pitch);
    o.right = o.up = o.pitch = o.yaw = 0.0;
    return o;
}

// Camera roll in radians. Leaning left tilts the head left, which rotates
// the world clockwise on screen.
double Game::leanRoll() const {
    const double shakeR = trauma > 0 ? shakeRoll() : 0.0;   // a jolt rolls the camera too (#148)
    const double feelR = cameraFeelOffset().roll;           // presentational jolts, suppression tremor, head-bob sway
    const double totalR = shakeR + feelR;
    if (std::fabs(player.lean) < 0.004) {
        return totalR;
    }
    return -player.lean * LEAN_ROLL_MAX + totalR;
}

// Smallest zoom that keeps the rolled picture covering the whole screen (no black corners).
Vec2 Game::shakeOffset() const {
    const double amount = shownShake();
    const camfeel::CameraOffset feel = cameraFeelOffset();
    Vec2 off{feel.shiftX, feel.shiftY};
    if (amount != 0) {
        off.x += (std::sin(timeNow * 17.1) * 0.6 + std::sin(timeNow * 31.7 + 0.9) * 0.4) * amount;
        off.y += (std::sin(timeNow * 14.3 + 2.1) * 0.6 + std::sin(timeNow * 27.1 + 0.4) * 0.4) * amount * 0.8;
    }
    return off;
}

double Game::leanZoom() const {
    double r = std::fabs(leanRoll());
    const double shiftMag = shownShake() + cameraFeelOffset().shiftMag();
    if (r == 0 && shiftMag == 0) {
        return 1.0;
    }
    const double longSide = std::max(WIDTH, HEIGHT);
    const double shortSide = std::min(WIDTH, HEIGHT);
    return std::cos(r) + std::sin(r) * (longSide / shortSide) + 3 * shiftMag / shortSide;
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
    double wallH = projScale() / std::max(1.0, dist);
    wallH = std::max(24.0, std::min(projCap(), wallH));
    int feetY = horizon + static_cast<int>(wallH * eyeFrac());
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
    // A steeply tilted view takes in more to the sides at its top or bottom (round your feet looking down).
    const double reach = viewFov() / 2 + 0.15 + (tiltCam ? std::min(1.2, 1.4 * std::fabs(std::sin(player.pitch))) : 0.0);
    if (std::fabs(angle) >= std::min(1.45, std::max(viewFov() / 2 + 0.15, reach))) {
        distance = d;
        return false;
    }
    if (tiltCam && std::fabs(angle) >= viewFov() / 2 && !los(e.x, e.y, x, y)) {
        distance = d;   // outside the level view's columns there is no depth per column: ask the walls directly
        return false;
    }
    screenX = static_cast<int>(std::lround(screenXOfAngle(angle)));
    distance = d * std::cos(angle);
    return true;
}

bool Game::occluded(int screenX, double distance) const {
    if (tiltCam && (screenX < 0 || screenX >= WIDTH)) {
        return false;   // a tilted view's wider sides: worldToScreen already checked them against the walls
    }
    int index = static_cast<int>(screenX * NUM_RAYS / static_cast<double>(WIDTH));
    index = std::max(0, std::min(NUM_RAYS - 1, index));
    return zbuffer[index] < distance - 25;
}
