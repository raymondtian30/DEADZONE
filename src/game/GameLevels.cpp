#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

// ============================================================
// FLOORS
// ============================================================
//
// Upper floors and basements are separate levels, each the footprint of one
// building. Only the floor being played is loaded into Game's own members;
// the rest wait in a LevelData. Taking a staircase swaps them. Enemies on
// the floors you are not on stand where they were, but they can hear: a
// loud noise by a stairwell sends them to look, and enemies who were
// fighting you follow you up or down.

void Game::adoptLayout(MapLayout& m) {
    mapW = m.width;
    mapH = m.height;
    walls = std::move(m.walls);
    invalidateWindowRows();
    wallMat = std::move(m.wallMat);
    wallTint = std::move(m.wallTint);
    wallHeight = std::move(m.wallHeight);
    paint = std::move(m.paint);
    doors = std::move(m.doors);
    arches = std::move(m.arches);
    zones = std::move(m.zones);
    baseZone = m.baseZone;
    chokepoints = std::move(m.chokepoints);
    stairs = std::move(m.stairs);
    levelKind = m.level;
    levelFootprint = m.footprint;
    levelName = m.level == 1 ? "UPPER FLOOR" : m.level == -1 ? "BASEMENT" : "GROUND FLOOR";
    enemies.clear();
    grenades.clear();
    gunDrops.clear();
    soundEvents.clear();
    radioQueue.clear();
}

void Game::stashInto(LevelData& out) {
    out.name = levelName;
    out.kind = levelKind;
    out.footprint = levelFootprint;
    out.stairs = std::move(stairs);
    out.walls = std::move(walls);
    out.brokenPanes = std::move(brokenPanes);
    out.wallMat = std::move(wallMat);
    out.wallHp = std::move(wallHp);
    out.wallTint = std::move(wallTint);
    out.wallHeight = std::move(wallHeight);
    out.paint = std::move(paint);
    out.doors = std::move(doors);
    out.arches = std::move(arches);
    out.zones = std::move(zones);
    out.baseZone = baseZone;
    out.zoneGrid = std::move(zoneGrid);
    out.chokepoints = std::move(chokepoints);
    out.gridW = gridW;
    out.gridH = gridH;
    out.gridStart = std::move(gridStart);
    out.gridItems = std::move(gridItems);
    out.wallX0 = std::move(wallX0);
    out.wallY0 = std::move(wallY0);
    out.wallX1 = std::move(wallX1);
    out.wallY1 = std::move(wallY1);
    out.doorBoxes = std::move(doorBoxes);
    out.lights = std::move(lights);
    out.lightCell = std::move(lightCell);
    out.wallLight = std::move(wallLight);
    out.lightNominal = std::move(lightNominal);
    out.darkGrid = std::move(darkGrid);
    out.shadeGrid = std::move(shadeGrid);
    out.nav = std::move(nav);
    out.enemies = std::move(enemies);
    out.soundEvents = std::move(soundEvents);
    out.grenades = std::move(grenades);
    out.gunDrops = std::move(gunDrops);
}

void Game::restoreFrom(LevelData& in) {
    levelName = in.name;
    levelKind = in.kind;
    levelFootprint = in.footprint;
    stairs = std::move(in.stairs);
    walls = std::move(in.walls);
    invalidateWindowRows();
    brokenPanes = std::move(in.brokenPanes);
    wallMat = std::move(in.wallMat);
    wallHp = std::move(in.wallHp);
    wallTint = std::move(in.wallTint);
    wallHeight = std::move(in.wallHeight);
    paint = std::move(in.paint);
    doors = std::move(in.doors);
    arches = std::move(in.arches);
    zones = std::move(in.zones);
    baseZone = in.baseZone;
    zoneGrid = std::move(in.zoneGrid);
    chokepoints = std::move(in.chokepoints);
    gridW = in.gridW;
    gridH = in.gridH;
    gridStart = std::move(in.gridStart);
    gridItems = std::move(in.gridItems);
    wallX0 = std::move(in.wallX0);
    wallY0 = std::move(in.wallY0);
    wallX1 = std::move(in.wallX1);
    wallY1 = std::move(in.wallY1);
    doorBoxes = std::move(in.doorBoxes);
    lights = std::move(in.lights);
    lightCell = std::move(in.lightCell);
    wallLight = std::move(in.wallLight);
    lightNominal = std::move(in.lightNominal);
    darkGrid = std::move(in.darkGrid);
    shadeGrid = std::move(in.shadeGrid);
    nav = std::move(in.nav);
    enemies = std::move(in.enemies);
    soundEvents = std::move(in.soundEvents);
    grenades = std::move(in.grenades);
    gunDrops = std::move(in.gunDrops);
}

void Game::standByStairs(bool onTheFloor) {
    if (stairs.empty()) {
        return;
    }
    if (onTheFloor) {
        const Stair s = stairs[0];
        switchLevel(s.toLevel, s.arrive);
        stairLatch = true;
    }
    const Vec2 c = stairCentre(stairs[0]);
    for (double d : {200.0, 260.0, 150.0}) {
        for (int k = 0; k < 8; k++) {
            const double a = k * kPi / 4;
            const double x = c.x + std::cos(a) * d, y = c.y + std::sin(a) * d;
            if (isFree(x, y, 24) && los(x, y, c.x, c.y)) {
                player.x = x;
                player.y = y;
                player.angle = std::atan2(c.y - y, c.x - x);
                player.pitch = -0.05;
                stairLatch = true;
                return;
            }
        }
    }
}

// A couple of soldiers on each floor above and below.
void Game::spawnFloorEnemies() {
    if (levels.size() < 2) {
        return;
    }
    LevelData ground;
    stashInto(ground);
    for (size_t i = 1; i < levels.size(); i++) {
        restoreFrom(levels[i]);
        const double area = static_cast<double>(levelFootprint.width) * levelFootprint.height;
        const int count = area > 1.1e6 ? 3 : 2;
        spawnEnemies(count, nullptr, -2);   // tagged with the section the building stands in
        stashInto(levels[i]);
    }
    restoreFrom(ground);
}

// Climb or descend: the floor you are on is put away and the other is brought out.
// Outside a building with an upper floor, far enough back to see both storeys of it.
void Game::standOutsideStoreyBuilding() {
    for (size_t i = 1; i < levels.size(); i++) {
        if (levels[i].kind != 1) {
            continue;
        }
        const IRect& b = levels[i].footprint;
        const double cx = b.x + b.width / 2.0, cy = b.y + b.height / 2.0;
        for (double d : {620.0, 480.0, 820.0, 360.0}) {
            for (int k = 0; k < 16; k++) {
                const double a = k * kPi / 8;
                const double dx = std::cos(a), dy = std::sin(a);
                // Where this direction leaves the footprint, and a spot d further out in the open.
                const double tx = std::fabs(dx) > 1e-6 ? (b.width / 2.0) / std::fabs(dx) : 1e9;
                const double ty = std::fabs(dy) > 1e-6 ? (b.height / 2.0) / std::fabs(dy) : 1e9;
                const double edge = std::min(tx, ty);
                const double ex = cx + dx * (edge + 30), ey = cy + dy * (edge + 30);
                const double x = cx + dx * (edge + d), y = cy + dy * (edge + d);
                if (x < 60 || y < 60 || x > mapW - 60 || y > mapH - 60 || !isFree(x, y, 24)) {
                    continue;
                }
                if (!outdoor(zoneAt(x, y)) || !outdoor(zoneAt(ex, ey)) || !los(x, y, ex, ey)) {
                    continue;   // the facade has to be in plain view from out here
                }
                player.x = x;
                player.y = y;
                player.angle = std::atan2(cy - y, cx - x);
                player.pitch = 0.1;
                return;
            }
        }
    }
}

// Enemies that were hunting you near the stairs come after you.
void Game::switchLevel(int to, Vec2 arrive) {
    if (to == curLevel || to < 0 || to >= static_cast<int>(levels.size())) {
        return;
    }
    paneAge.clear();   // keys are wall indices of this level: glass still falling here must not land on the next one
    // Who follows: anyone alert who is close enough to see you go.
    const Stair* used = nullptr;
    for (const Stair& s : stairs) {
        if (s.toLevel == to) {
            used = &s;
        }
    }
    if (used != nullptr) {
        const Vec2 here = stairCentre(*used);
        for (size_t i = 0; i < enemies.size();) {
            Enemy& e = enemies[i];
            const double d = std::hypot(e.x - here.x, e.y - here.y);
            if (!e.dead && e.aw.atLeast(AwareState::Alert) && d < 1300 && los(e.x, e.y, player.x, player.y, 0.0)) {
                Transit tr{e, to, d / 200.0 + 0.9, arrive, arrive, true};
                tr.enemy.hasGoal = false;
                tr.enemy.path.clear();
                transits.push_back(tr);
                enemies.erase(enemies.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                i++;
            }
        }
    }

    stashInto(levels[static_cast<size_t>(curLevel)]);
    curLevel = to;
    restoreFrom(levels[static_cast<size_t>(to)]);
    belowLevel = -1;   // the ground may have changed since the view from up here was last built
    windowCallers.clear();   // back on the ground they hunt for themselves

    player.x = arrive.x;
    player.y = arrive.y;
    velX = velY = 0;
    bullets.clear();
    enemyBullets.clear();
    tracers.clear();
    particles.clear();
    fireballs.clear();   // world coordinates of the floor we just left
    shake = 0;
    impacts.clear();
    pings.clear();
    traj.clear();
    fadeIn = 1.0;
    stairT = 0;
    stairLatch = true;
    shootMsg(levelName);
    if (!sfx.steps.empty()) {
        playLocal(sfx.steps[0], 0.5);
    }
    audio.playTone(210, 70, 0.1);
    audio.playTone(230, 70, 0.1, 160);
    audio.playTone(250, 70, 0.1, 320);
}

// A staircase is walked: it runs along the long side of its patch, rising from the low-coordinate end to the
// high one (a down staircase on the floor above is the same flight seen from the top, so you enter it at the
// high end). The eye rises or sinks with how far along you are, walking back undoes it, and reaching the far
// end puts you on the other floor.
namespace {
constexpr double kStairArrive = 0.97;   // progress along the flight at which you are on the next floor
constexpr double kStairStart = 0.12;    // where on the new floor's flight you stand after arriving

// 0 at the end you step on from, 1 at the end you step off at.
double stairProgress(const Stair& s, double x, double y) {
    const bool alongX = s.rect.width > s.rect.height;
    const double len = alongX ? s.rect.width : s.rect.height;
    const double p = ((alongX ? x - s.rect.x : y - s.rect.y)) / len;
    return std::max(0.0, std::min(1.0, s.up ? p : 1.0 - p));
}
}

void Game::updateStairs(double dt) {
    int on = -1;
    for (size_t i = 0; i < stairs.size(); i++) {
        if (stairs[i].rect.contains(player.x, player.y)) {
            on = static_cast<int>(i);
        }
    }
    stairLatch = false;
    const double settle = std::min(1.0, dt * 6.0);
    if (on < 0) {
        stairT = 0;
        stairRise -= stairRise * settle;
        return;
    }
    stairT += dt;
    const Stair s = stairs[static_cast<size_t>(on)];
    const double dir = s.up ? 1.0 : -1.0;
    const double prog = stairProgress(s, player.x, player.y);
    // Eased towards the step you are on rather than snapped to it, so the camera glides up a flight
    // instead of ticking tread by tread.
    const double target = dir * 0.5 * prog;
    stairRise += (target - stairRise) * std::min(1.0, dt * 14.0);
    if (prog < kStairArrive) {
        return;
    }
    // Where the same flight starts on the other floor, keeping the sideways position.
    double nx = s.arrive.x, ny = s.arrive.y;
    const bool alongX = s.rect.width > s.rect.height;
    const double len = alongX ? s.rect.width : s.rect.height;
    const bool partnerUp = !s.up;
    const double along = (partnerUp ? kStairStart : 1.0 - kStairStart) * len;
    if (alongX) {
        nx = s.rect.x + along;
        ny = std::max<double>(s.rect.y + 16, std::min<double>(s.rect.y + s.rect.height - 16, player.y));
    } else {
        ny = s.rect.y + along;
        nx = std::max<double>(s.rect.x + 16, std::min<double>(s.rect.x + s.rect.width - 16, player.x));
    }
    switchLevel(s.toLevel, {nx, ny});
    stairRise = -dir * 0.5 * kStairStart;
    stairT = 0;
}

// Soldiers on the stairs reach the other floor.
void Game::updateTransits(double dt) {
    for (size_t i = 0; i < transits.size();) {
        Transit& t = transits[i];
        t.t -= dt;
        if (t.t > 0) {
            i++;
            continue;
        }
        Enemy e = t.enemy;
        const double a = rand.nextDouble() * kPi * 2;
        e.x = t.arrive.x + std::cos(a) * 30;
        e.y = t.arrive.y + std::sin(a) * 30;
        e.vx = e.vy = 0;
        e.hasGoal = false;
        e.path.clear();
        e.needPath = false;
        e.stun = 0;
        const bool here = t.toLevel == curLevel;
        const bool chase = t.chase;
        const Vec2 look = t.lookAt;
        const int to = t.toLevel;
        transits.erase(transits.begin() + static_cast<std::ptrdiff_t>(i));
        if (!here) {
            levels[static_cast<size_t>(to)].enemies.push_back(e);
            continue;
        }
        enemies.push_back(e);
        Enemy& in = enemies.back();
        if (chase) {
            in.hasLkp = true;
            in.lkp = {player.x, player.y};
            in.lkpAge = 0;
            in.aw.alarm();
            in.duty = 0;                    // whatever lane he was holding upstairs, he is hunting now
            clearGoal(in);
            setTactic(in, Tactic::Search);
            buildSearch(in, in.lkp);
            in.thinkT = 0;
        } else {
            SoundEvent ev;
            ev.x = look.x;
            ev.y = look.y;
            ev.db = 100;
            ev.cat = sound::Category::Gunfire;
            ev.source = -1;
            enemyHears(in, ev, 25);
        }
    }
}

// A loud noise near a stairwell carries to the floor at the other end: soldiers there
// who are near enough come to see what it was.
void Game::hearAcrossFloors(double x, double y, double db) {
    if (levels.size() < 2 || db < 75 || groundSwap) {
        return;
    }
    const double reach = sound::audibleRadius(db - 24, bal::HEARING_FLOOR_DB);
    for (const Stair& s : stairs) {
        const Vec2 here = stairCentre(s);
        const double d1 = std::hypot(x - here.x, y - here.y);
        if (d1 >= reach) {
            continue;
        }
        std::vector<Enemy>& other = levels[static_cast<size_t>(s.toLevel)].enemies;
        for (size_t i = 0; i < other.size();) {
            Enemy& e = other[i];
            const double d2 = std::hypot(e.x - s.arrive.x, e.y - s.arrive.y);
            // Up on an upper floor, soldiers out in the street hear you through the windows, not the stairwell
            // (hearThroughWindows).
            const bool outside = levelKind == 1 && s.toLevel == 0 && outsideBuilding(e.x, e.y);
            if (e.dead || e.civilian || outside || d1 + d2 >= reach) {
                i++;
                continue;
            }
            transits.push_back({e, curLevel, d2 / 180.0 + 1.5, here, {x, y}, false});
            other.erase(other.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
}

// ============================================================
// UPPER-FLOOR WINDOWS
// ============================================================
//
// An upper floor has windows like the storey below. Break one and you look down on the ground level: it is drawn a
// storey below (buildBelowMesh), and the soldiers out there are drawn and can be shot (updateProjectiles). The ground
// floor is not run while you are up here, so a hit is dealt with the ground floor swapped in for a moment: the blood,
// a dropped gun and the alarm all happen down there. Gunfire out of a broken window is heard below, and soldiers
// outside who hear it come up the stairs to find you.

void Game::strikeGroundEnemy(size_t idx, double damage, bool head) {
    if (!groundBelow() || idx >= levels[0].enemies.size()) {
        return;
    }
    const int here = curLevel;
    std::vector<RadioMsg> radio = std::move(radioQueue);
    radioQueue.clear();
    stashInto(levels[static_cast<size_t>(here)]);
    restoreFrom(levels[0]);
    curLevel = 0;
    groundSwap = true;
    damageEnemy(enemies[idx], damage, player.x, player.y, head);
    groundSwap = false;
    curLevel = here;
    stashInto(levels[0]);
    restoreFrom(levels[static_cast<size_t>(here)]);
    refreshWindowRows();
    radioQueue = std::move(radio);   // radio calls made down there are for soldiers who are not running
}

void Game::hearThroughWindows(double x, double y, double db) {
    if (!groundBelow() || groundSwap || brokenPanes.empty() || db < 75 || stairs.empty()) {
        return;
    }
    const Stair& s = stairs[0];   // an upper floor's one flight down
    if (s.toLevel != 0) {
        return;
    }
    const double reach = sound::audibleRadius(db - 6, bal::HEARING_FLOOR_DB);   // out of an open window, a little muffled
    int sent = 0;
    for (Enemy& e : levels[0].enemies) {
        if (sent >= 3) {
            break;
        }
        if (e.dead || e.civilian || e.surrendered || !outsideBuilding(e.x, e.y) || std::hypot(e.x - x, e.y - y) >= reach) {
            continue;
        }
        const bool queued = std::any_of(windowCallers.begin(), windowCallers.end(),
                                        [&](const std::pair<int, double>& c) { return c.first == e.id; });
        if (!queued) {
            windowCallers.push_back({e.id, 1.8 + 0.4 * sent});
            e.aw.alarm();   // (onEnemyStateRaised is not called: the ground floor is not running, its squad logic waits)
            e.hasHeard = true;
            e.heardPos = {x, y};
            e.heardAge = 0;
            sent++;
        }
    }
}

void Game::updateWindowCallers(double dt) {
    if (!groundBelow() || stairs.empty() || stairs[0].toLevel != 0) {
        windowCallers.clear();
        return;
    }
    const Stair& s = stairs[0];
    std::vector<Enemy>& below = levels[0].enemies;
    for (size_t k = 0; k < windowCallers.size();) {
        windowCallers[k].second -= dt;
        if (windowCallers[k].second > 0) {
            k++;
            continue;
        }
        const int id = windowCallers[k].first;
        windowCallers.erase(windowCallers.begin() + static_cast<std::ptrdiff_t>(k));
        for (size_t i = 0; i < below.size(); i++) {
            Enemy& e = below[i];
            if (e.id != id || e.dead || e.surrendered) {
                continue;
            }
            const double walk = std::hypot(e.x - s.arrive.x, e.y - s.arrive.y);
            Transit tr{e, curLevel, walk / 180.0 + 1.0, stairCentre(s), e.heardPos, false};
            tr.enemy.hasGoal = false;
            tr.enemy.path.clear();
            transits.push_back(tr);
            below.erase(below.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
}
