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
    decor = std::move(m.decor);
    zones = std::move(m.zones);
    baseZone = m.baseZone;
    chokepoints = std::move(m.chokepoints);
    stairs = std::move(m.stairs);
    roads = m.roads;
    cars.clear();
    levelKind = m.level;
    levelFootprint = m.footprint;
    levelName = m.level == 1 ? "UPPER FLOOR" : m.level == -1 ? "BASEMENT" : "GROUND FLOOR";
    enemies.clear();
    grenades.clear();
    itemDrops.clear();
    soundEvents.clear();
    radioQueue.clear();
    bulletHoles.clear();
    wrecks.clear();
}

void Game::stashInto(LevelData& out) {
    out.name = levelName;
    out.kind = levelKind;
    out.footprint = levelFootprint;
    out.stairs = std::move(stairs);
    out.roads = std::move(roads);
    out.cars = std::move(cars);
    out.walls = std::move(walls);
    out.brokenPanes = std::move(brokenPanes);
    out.wallMat = std::move(wallMat);
    out.wallHp = std::move(wallHp);
    out.wallTint = std::move(wallTint);
    out.wallHeight = std::move(wallHeight);
    out.paint = std::move(paint);
    out.doors = std::move(doors);
    out.arches = std::move(arches);
    out.decor = std::move(decor);
    out.zones = std::move(zones);
    out.baseZone = baseZone;
    out.zoneGrid = std::move(zoneGrid);
    out.chokepoints = std::move(chokepoints);
    out.clearedSearchSpots = std::move(clearedSearchSpots);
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
    out.cams = std::move(cams);
    out.lightCell = std::move(lightCell);
    out.wallLight = std::move(wallLight);
    out.lightNominal = std::move(lightNominal);
    out.darkGrid = std::move(darkGrid);
    out.shadeGrid = std::move(shadeGrid);
    out.nav = std::move(nav);
    out.enemies = std::move(enemies);
    out.soundEvents = std::move(soundEvents);
    out.grenades = std::move(grenades);
    out.itemDrops = std::move(itemDrops);
    out.bulletHoles = std::move(bulletHoles);
    out.wrecks = std::move(wrecks);
    out.windowRows = std::move(windowRows_);   // (a moved vector keeps its buffer, so the walls.data() key stays good)
    out.windowRowsKey = windowRowsKey_;
    out.windowRowsSize = windowRowsSize_;
}

void Game::restoreFrom(LevelData& in) {
    mirrorTags.clear();   // a new floor: the old marks and the door index mean nothing here
    mirrorDoor = -1;
    mirrorProgress = 0;
    mirrorLook = 0;
    levelName = in.name;
    levelKind = in.kind;
    levelFootprint = in.footprint;
    stairs = std::move(in.stairs);
    roads = std::move(in.roads);
    cars = std::move(in.cars);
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
    decor = std::move(in.decor);
    zones = std::move(in.zones);
    baseZone = in.baseZone;
    zoneGrid = std::move(in.zoneGrid);
    chokepoints = std::move(in.chokepoints);
    clearedSearchSpots = std::move(in.clearedSearchSpots);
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
    cams = std::move(in.cams);
    lightCell = std::move(in.lightCell);
    wallLight = std::move(in.wallLight);
    lightNominal = std::move(in.lightNominal);
    darkGrid = std::move(in.darkGrid);
    shadeGrid = std::move(in.shadeGrid);
    nav = std::move(in.nav);
    enemies = std::move(in.enemies);
    soundEvents = std::move(in.soundEvents);
    grenades = std::move(in.grenades);
    itemDrops = std::move(in.itemDrops);
    bulletHoles = std::move(in.bulletHoles);
    wrecks = std::move(in.wrecks);
    windowRows_ = std::move(in.windowRows);
    windowRowsKey_ = in.windowRowsKey;
    windowRowsSize_ = in.windowRowsSize;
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
    if (stairs.empty()) {
        return;   // (#772: the floor switched to above may have no flight of its own: stairs[0] was out of bounds)
    }
    // At the end of the flight you would step on from, looking along it: up the treads into the well above, or
    // down the open well to the floor below.
    const Stair& s = stairs[0];
    const Vec2 c = stairCentre(s);
    const bool alongX = s.rect.width > s.rect.height;
    const double len = alongX ? s.rect.width : s.rect.height;
    const double dir = s.up ? 1.0 : -1.0;   // which way along the flight you walk onto it
    for (double back : {90.0, 60.0, 40.0, 140.0}) {
        const double off = len / 2.0 + back;
        const double x = alongX ? c.x - dir * off : c.x, y = alongX ? c.y : c.y - dir * off;
        if (isFree(x, y, 24)) {
            player.x = x;
            player.y = y;
            player.angle = alongX ? (dir > 0 ? 0.0 : kPi) : (dir > 0 ? kPi / 2 : -kPi / 2);
            player.pitch = s.up ? 0.32 : -0.42;
            stairLatch = true;
            return;
        }
    }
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

// Screenshots (--below, after --floor): one of the floor below's own soldiers stands where the flight from here comes
// down, under the open well you look down, so his feet against the floor below can be checked (#36).
bool Game::standSoldierBelow() {
    if (stairs.empty()) {
        return false;
    }
    const Stair& s = stairs[0];
    if (s.up || s.toLevel < 0 || s.toLevel >= static_cast<int>(levels.size()) || s.toLevel == curLevel) {
        return false;
    }
    std::vector<Enemy>& below = levels[static_cast<size_t>(s.toLevel)].enemies;
    for (Enemy& e : below) {
        if (!e.dead) {
            // A little past the foot of the flight, away from you, so the near edge of this floor does not hide him.
            const double dx = s.arrive.x - player.x, dy = s.arrive.y - player.y, d = std::max(1.0, std::hypot(dx, dy));
            e.x = s.arrive.x + dx / d * 60;
            e.y = s.arrive.y + dy / d * 60;
            return true;
        }
    }
    return false;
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
        spawnEnemies(garrisonCount(count), nullptr, -2);   // tagged with the section the building stands in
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
void Game::switchLevel(int to, Vec2 arrive, bool seamless) {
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
            // #783: not a posted gunner or sniper (they hold their post), a surrendered man, a stunned one, or one
            // running away: their thinking does not run the walk to the flight, so they were left in limbo.
            const bool canFollow = !e.posted() && !e.surrendered && e.stun <= 0 && e.tactic != Tactic::Flee
                                   && e.tactic != Tactic::Retreat;
            if (!e.dead && canFollow && e.aw.atLeast(AwareState::Alert) && d < 1300
                && sightLos(e.x, e.y, player.x, player.y, 0.0)) {
                // They run to the flight after you (this floor keeps running) and step off it on the other floor.
                const double flight = std::max(used->rect.width, used->rect.height);
                headForStairs(e, to, stairExitHere(*used), used->arrive, flight, used->arrive, true);
            }
            i++;
        }
    }

    stashInto(levels[static_cast<size_t>(curLevel)]);
    curLevel = to;
    restoreFrom(levels[static_cast<size_t>(to)]);
    belowLevel = -1;   // the ground may have changed since the view from up here was last built
    windowCallers.clear();   // back on the ground they hunt for themselves
    for (Enemy& e : enemies) {
        e.wellSeen = 0;      // a fresh look when you next meet through a stairwell
        e.wellShotT = 0;
    }

    player.x = arrive.x;
    player.y = arrive.y;
    player.knockVX = player.knockVY = 0;
    if (!seamless) {
        velX = velY = 0;
    }
    bullets.clear();
    enemyBullets.clear();
    spentStreaks.clear();
    particles.clear();
    fireballs.clear();   // world coordinates of the floor we just left
    trauma = 0;
    camFeel_.reset();
    flinch_ = flinch::Punch();
    if (!seamless) {
        eyeStepOffset_ = 0;   // (walking up a flight keeps easing over the kerb you just crossed)
    }
    landDip_ = landdip::Dip();
    landSlowT_ = landSlowLen_ = jumpCooldownT_ = 0;
    mantleT = -1;
    climbed = climbedYaw = 0;   // a new floor sets your facing: no recoil owed back on top of it
    lpvoStep = 2;
    impacts.clear();
    pings.clear();
    traj.clear();
    if (seamless) {
        return;   // walked: no fade, no chime, the flight carries on under your feet
    }
    fadeIn = 1.0;
    stairT = 0;
    stairTread = stairDip = 0;
    stairLatch = true;
    shootMsg(levelName);
    // The floor change is carried by a heavy step on the stair material of the floor you arrive on, no beeps.
    playerStepSound(3.0);
}

// A staircase is walked: one flight climbs a whole storey along the long side of its patch, from the low-coordinate
// end to the high one. On the floor it goes up from you stand on its treads; on the floor above it is the open
// well, the same flight seen from the top. The eye follows the treads, and half way up (or down) you are simply on
// the other floor, in the same place: nothing jumps, and through the well you see (and can shoot) the floor you
// are leaving or coming to.
namespace {
constexpr double kStairSwitchUp = 0.52;     // past this far along, the floor above is the one you are on...
constexpr double kStairSwitchDown = 0.48;   // ...and below this, the floor below (a little apart, so it never flickers)

// 0 at the flight's low end, 1 at its high end.
double stairAlong(const Stair& s, double x, double y) {
    const bool alongX = s.rect.width > s.rect.height;
    const double len = alongX ? s.rect.width : s.rect.height;
    const double p = ((alongX ? x - s.rect.x : y - s.rect.y)) / len;
    return std::max(0.0, std::min(1.0, p));
}
}

double Game::stairRiseAt(const Stair& s, double x, double y) {
    const double p = stairAlong(s, x, y);
    return s.up ? p : p - 1.0;   // storeys over this floor
}

void Game::updateStairs(double dt) {
    int on = -1;
    for (size_t i = 0; i < stairs.size(); i++) {
        if (stairs[i].rect.contains(player.x, player.y)) {
            on = static_cast<int>(i);
        }
    }
    stairLatch = false;
    if (on < 0) {
        onStairs = false;
        stairT = 0;
        stairRise -= stairRise * ease60(dt, 12.0);
        stairTread = 0;
        stairDip -= stairDip * ease60(dt, 12.0);
        return;
    }
    stairT += dt;
    onStairs = true;
    const Stair s = stairs[static_cast<size_t>(on)];
    {
        // One footstep per tread; the eye sinks a touch as each foot lands (the step cycle's phase 0) (#161).
        const double len = s.rect.width > s.rect.height ? s.rect.width : s.rect.height;
        stairTread = len / bal::STAIR_TREADS;
        const double pace = std::min(1.0, std::hypot(velX, velY) / bal::WALK_SPEED);
        stairDip = bal::STAIR_TREAD_DIP * 0.5 * (1.0 + std::cos(2.0 * kPi * player.stepAccum)) * pace * settings_.viewBob;
    }
    const double p = stairAlong(s, player.x, player.y);
    stairRise = stairRiseAt(s, player.x, player.y);
    if ((s.up && p > kStairSwitchUp) || (!s.up && p < kStairSwitchDown)) {
        switchLevel(s.toLevel, {player.x, player.y}, true);
        // The same flight on the new floor: the eye is where it was, measured from this floor.
        stairRise += s.up ? -1.0 : 1.0;
        onStairs = true;
    }
}

// The floors you are not on keep running, a step at a time: swapped in, the soldiers there hear and move and
// search as they would anywhere, but the player is not on that floor, so nobody sees them and nobody shoots them.
void Game::headForStairs(Enemy& e, int to, Vec2 entry, Vec2 arrive, double flightLen, Vec2 look, bool chase) {
    e.stairTo = to;
    e.stairEntry = entry;
    e.stairArrive = arrive;
    e.stairLook = look;
    e.stairLen = flightLen;
    e.stairChase = chase;
    e.knockVX = e.knockVY = 0;
    e.hasGoal = false;   // (setGoal keeps an old goal within 30 units: start clean)
    setGoal(e, entry, chase ? 4 : 3);
}

void Game::stairArrivals() {
    for (size_t i = 0; i < enemies.size();) {
        Enemy& e = enemies[i];
        if (e.dead || e.stairTo < 0 || std::hypot(e.x - e.stairEntry.x, e.y - e.stairEntry.y) > 60) {
            i++;
            continue;
        }
        // At the foot of the flight: up (or down) it, seen on the treads at the other end (transitOnFlight).
        // (as long as transitOnFlight's walk: the flight, and on to where he steps off over there)
        const double run = std::max(e.stairLen, std::hypot(e.stairArrive.x - e.stairEntry.x, e.stairArrive.y - e.stairEntry.y));
        Transit tr{e, e.stairTo, run / 150.0 + 0.05, e.stairArrive, e.stairLook, e.stairChase};
        tr.fromLevel = curLevel;
        tr.total = tr.t;
        tr.enemy.stairTo = -1;
        tr.enemy.hasGoal = false;
        tr.enemy.path.clear();
        transits.push_back(tr);
        enemies.erase(enemies.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

bool Game::levelLive(size_t li) const {
    if (li >= levels.size()) {
        return false;
    }
    const LevelData& l = levels[li];
    if (l.kind == 0) {
        return true;   // the ground: the building you are in stands on it (its streets, its traffic)
    }
    // Your building, or another within 40 m of you.
    const IRect& f = l.footprint;
    const double dx = std::max({f.x - player.x, 0.0, player.x - (f.x + f.width)});
    const double dy = std::max({f.y - player.y, 0.0, player.y - (f.y + f.height)});
    return std::hypot(dx, dy) <= bal::LIVE_FLOOR_RANGE;
}

void Game::simulateOtherFloors(double dt) {
    if (levels.size() < 2 || groundSwap || offFloorSim) {
        return;
    }
    offFloorT.resize(levels.size(), 0.0);
    offSquadT.resize(levels.size(), 0.0);
    const double chunk = 0.1;   // swapping floors is not free: far floors run in chunks
    for (size_t li = 0; li < levels.size(); li++) {
        if (static_cast<int>(li) == curLevel) {
            offFloorT[li] = 0;
            continue;
        }
        offFloorT[li] = std::min(0.5, offFloorT[li] + dt);
        const bool live = levelLive(li);   // near you: every frame, and everything on it runs (not only soldiers)
        if (!live && offFloorT[li] < chunk) {
            continue;
        }
        bool anyone = false;
        for (const Enemy& e : levels[li].enemies) {
            anyone = anyone || !e.dead;
        }
        const bool busy = !levels[li].grenades.empty() || (levels[li].kind == 0 && !levels[li].cars.empty());
        const double t = offFloorT[li];
        offFloorT[li] = 0;
        if (!anyone && !busy) {
            continue;
        }
        const int here = curLevel;
        playerLevel_ = here;
        std::vector<RadioMsg> radio = std::move(radioQueue);
        radioQueue.clear();
        stashInto(levels[static_cast<size_t>(here)]);
        restoreFrom(levels[li]);
        radioQueue = std::move(levels[li].radio);   // this floor's own calls still on their way (#760)
        levels[li].radio.clear();
        curLevel = static_cast<int>(li);
        groundSwap = true;
        offFloorSim = true;
        std::swap(squadT, offSquadT[li]);
        // A background floor has its own search allowance. Do not replenish
        // the active floor's budget halfway through a sub-stepped frame.
        const int savedPaths = pathBudget, savedLong = longPathBudget;
        const double gate = longGate_;
        pathBudget = bal::PATHS_PER_FRAME;
        longPathBudget = 1;
        longGate_ = 0;
        for (const Enemy& e : enemies) {
            if (!e.dead && e.hasGoal && e.needLong && e.stun <= 0) {
                longGate_ = std::max(longGate_, e.longWait);
            }
        }
        simulateEnemies(t);
        pathBudget = savedPaths;
        longPathBudget = savedLong;
        longGate_ = gate;
        // A door a soldier up there has started opening swings open on his floor too (the per-frame door update
        // only runs for the floor you are on, so he would wait at it for ever).
        bool doorsMoved = false;
        for (Door& door : doors) {
            if (door.opening && door.open01 < 1) {
                door.open01 = std::min(1.0, door.open01 + t * (door.kicked ? 5.0 : 3.2));
                door.kicked = door.kicked && door.open01 < 1;
                doorsMoved = true;
            }
        }
        if (doorsMoved) {
            rebuildDoorCache();
        }
        updateGrenades(t);          // their grenades fly, roll and go off (far floors too, in coarser steps)
        if (live && levelKind == 0) {
            updateCars(t);          // the street keeps moving under you
        }
        std::swap(squadT, offSquadT[li]);
        offFloorSim = false;
        groundSwap = false;
        levels[li].radio = std::move(radioQueue);   // (#760: kept for this floor's next turn, not thrown away)
        radioQueue.clear();
        curLevel = here;
        stashInto(levels[li]);
        restoreFrom(levels[static_cast<size_t>(here)]);
        refreshWindowRows();
        radioQueue = std::move(radio);
    }
}

// A soldier in a fight walking a flight on your floor (#31: they used to hold fire on the stairs): with a clear line
// to you he fires single paced shots from his height on the treads, wider than standing (he is walking).
void Game::transitFire(Transit& t) {
    if (offFloorSim || player.health <= 0 || t.enemy.stun > 0 || t.enemy.ammo <= 0 || t.enemy.shotT > 0
        || t.enemy.surrendered || t.enemy.aw.state != AwareState::Combat) {
        return;
    }
    Enemy walker = t.enemy;
    double rise = 0;
    // (Only on the near half of the flight: the line test is flat and knows nothing of the floor slab he is
    // climbing through.)
    if (!transitOnFlight(t, walker, rise) || std::fabs(rise) >= 0.6 || !los(walker.x, walker.y, player.x, player.y)) {
        return;
    }
    const double d = std::hypot(player.x - walker.x, player.y - walker.y);
    const double spread = bal::AIM_SPREAD * walker.prof().aim * bal::AIM_SPREAD_MOVING * 1.4 * (1.0 + std::min(d, 2400.0) / 4800.0);
    const size_t before = enemyBullets.size();
    fireEnemyShot(walker, {player.x, player.y}, spread);
    if (enemyBullets.size() > before) {
        // From the tread he stands on: the round starts that much higher and comes down to you along its run.
        Bullet& b = enemyBullets.back();
        b.height01 += rise;
        b.vVel -= rise / std::max(1.0, d) * b.speed;
    }
    t.enemy.ammo = walker.ammo;
    t.enemy.muzzleT = walker.muzzleT;
    t.enemy.shotT = bal::SHOT_INTERVAL * 4 * (0.9 + rand.nextDouble() * 0.4);
}

// Soldiers on the stairs reach the other floor.
void Game::updateTransits(double dt) {
    for (size_t i = 0; i < transits.size();) {
        Transit& t = transits[i];
        t.enemy.hitT = std::max(0.0, t.enemy.hitT - dt);
        t.enemy.muzzleT = std::max(0.0, t.enemy.muzzleT - dt);
        t.enemy.shotT = std::max(0.0, t.enemy.shotT - dt);
        t.t -= dt;
        if (t.t > 0) {
            transitFire(t);
            i++;
            continue;
        }
        Enemy e = t.enemy;
        const double a = rand.nextDouble() * kPi * 2;
        // Off the flight and clear of walls: arrivals are placed on the floor they arrive at, which may not be the
        // one being played. On the played floor its walls are checked; on another floor (whose walls are not loaded)
        // he stands on the arrival point itself, the foot of the flight, which is clear by construction (#768: a
        // random step of 30 units there could put him inside a wall or prop, stuck and holding up the section).
        Vec2 spot = t.arrive;
        if (t.toLevel == curLevel) {
            spot = freeSpotNear({t.arrive.x + std::cos(a) * 30, t.arrive.y + std::sin(a) * 30}, 20);
        }
        e.x = spot.x;
        e.y = spot.y;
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

bool Game::transitOnFlight(const Transit& t, Enemy& out, double& rise) const {
    constexpr double kSpeed = 150;   // a steady walk on the treads
    if (t.toLevel != curLevel && t.fromLevel == curLevel && t.total > 0) {
        // Leaving this floor (#31): up or down this floor's flight to his floor, from its end here, until he is off
        // the far end. The flight is the one to that floor nearest where he stepped on.
        const Stair* s = nullptr;
        double best = 600;
        for (const Stair& st : stairs) {
            const Vec2 c = stairCentre(st);
            const double d = std::hypot(c.x - t.enemy.x, c.y - t.enemy.y);
            if (st.toLevel == t.toLevel && d < best) {
                best = d;
                s = &st;
            }
        }
        if (s == nullptr) {
            return false;
        }
        const bool alongX = s->rect.width > s->rect.height;
        const double len = alongX ? s->rect.width : s->rect.height;
        const double lo = alongX ? s->rect.x : s->rect.y;
        const double across = alongX ? s->rect.y + s->rect.height / 2.0 : s->rect.x + s->rect.width / 2.0;
        const double from = s->up ? lo : lo + len;   // this floor's end (stairAlong 0 for a flight up, 1 down)
        const double dir = s->up ? 1.0 : -1.0;
        const double walkT = len / kSpeed;
        const double gone = t.total - t.t;
        if (gone < 0 || gone >= walkT) {
            return false;
        }
        const double along = from + dir * len * (gone / walkT);
        out = t.enemy;
        out.x = alongX ? along : across;
        out.y = alongX ? across : along;
        out.facing = alongX ? (dir > 0 ? 0.0 : kPi) : (dir > 0 ? kPi / 2 : -kPi / 2);
        out.vx = std::cos(out.facing) * kSpeed;
        out.vy = std::sin(out.facing) * kSpeed;
        out.walk = gone * gaitRate(kSpeed, runBlend(kSpeed));
        out.dead = false;
        rise = stairRiseAt(*s, out.x, out.y);
        return true;
    }
    if (t.toLevel != curLevel) {
        return false;
    }
    // The flight he comes by: the one by the spot he steps off at (a flight's patch is the same on both floors).
    const Stair* s = nullptr;
    double best = 600;
    for (const Stair& st : stairs) {
        const Vec2 c = stairCentre(st);
        const double d = std::hypot(c.x - t.arrive.x, c.y - t.arrive.y);
        if (d < best) {
            best = d;
            s = &st;
        }
    }
    if (s == nullptr) {
        return false;
    }
    const bool alongX = s->rect.width > s->rect.height;
    const double len = alongX ? s->rect.width : s->rect.height;
    const double lo = alongX ? s->rect.x : s->rect.y;
    const double across = alongX ? s->rect.y + s->rect.height / 2.0 : s->rect.x + s->rect.width / 2.0;
    // From the far end (a storey up for a flight that climbs from here, a storey down for a well) to this floor's
    // end, then on to where he steps off.
    const double from = s->up ? lo + len : lo;
    const double dir = s->up ? -1.0 : 1.0;
    const double to = alongX ? t.arrive.x : t.arrive.y;
    const double run = std::max(len, (to - from) * dir);
    const double walkT = run / kSpeed;
    if (t.t >= walkT) {
        return false;
    }
    const double along = from + dir * run * std::max(0.0, std::min(1.0, 1.0 - t.t / walkT));
    out = t.enemy;
    out.x = alongX ? along : across;
    out.y = alongX ? across : along;
    out.facing = alongX ? (dir > 0 ? 0.0 : kPi) : (dir > 0 ? kPi / 2 : -kPi / 2);
    out.vx = std::cos(out.facing) * kSpeed;
    out.vy = std::sin(out.facing) * kSpeed;
    out.walk = (walkT - t.t) * gaitRate(kSpeed, runBlend(kSpeed));
    out.dead = false;
    rise = stairRiseAt(*s, out.x, out.y);
    return true;
}

// A loud noise near a stairwell carries to the floor at the other end: soldiers there
// who are near enough come to see what it was.
void Game::hearAcrossFloors(double x, double y, double db) {
    if (levels.size() < 2 || db < 75 || groundSwap || noFloorHearing) {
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
            if (e.dead || outside || d1 + d2 >= reach) {
                i++;
                continue;
            }
            // He walks to the flight on his floor (s.arrive is its foot over there) and steps off it here.
            headForStairs(e, curLevel, s.arrive, stairExitHere(s), std::max(s.rect.width, s.rect.height), {x, y}, false);
            i++;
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

void Game::strikeOtherEnemy(int level, size_t idx, double damage, bool head) {
    if (level < 0 || level >= static_cast<int>(levels.size()) || level == curLevel
        || idx >= levels[static_cast<size_t>(level)].enemies.size()) {
        return;
    }
    const int here = curLevel;
    std::vector<RadioMsg> radio = std::move(radioQueue);
    radioQueue.clear();
    stashInto(levels[static_cast<size_t>(here)]);
    restoreFrom(levels[static_cast<size_t>(level)]);
    curLevel = level;
    groundSwap = true;
    damageEnemy(enemies[idx], damage, player.x, player.y, head);
    groundSwap = false;
    curLevel = here;
    stashInto(levels[static_cast<size_t>(level)]);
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
        // Out through the nearest broken pane: the sound goes from the shot to the opening, then out to him.
        double via = 1e18;
        for (int key : brokenPanes) {
            const int wi = key / 64, k = (key % 64) / 2, pane = key % 2;
            if (wi < 0 || wi >= static_cast<int>(walls.size()) || !isWindowWall(wi)) {
                continue;
            }
            const IRect& r = walls[static_cast<size_t>(wi)];
            const windows::Row row = windowRow(wi);
            const double a = row.windowStart(k) + windows::kWidth * (pane == 0 ? 0.25 : 0.75);
            const bool alongX = r.width >= r.height;
            const double px = alongX ? a : r.x + r.width / 2.0, py = alongX ? r.y + r.height / 2.0 : a;
            via = std::min(via, std::hypot(px - x, py - y) + std::hypot(e.x - px, e.y - py));
        }
        if (e.dead || !outsideBuilding(e.x, e.y) || via >= reach) {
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
            if (e.id != id || e.dead) {
                continue;
            }
            headForStairs(e, curLevel, s.arrive, stairExitHere(s), std::max(s.rect.width, s.rect.height), e.heardPos, false);
            break;
        }
    }
}

// ============================================================
// SHOOTING UP AND DOWN A STAIRWELL
// ============================================================

bool Game::onStairFlight(double x, double y, double margin) const {
    const IRect r{static_cast<int>(x - margin), static_cast<int>(y - margin), static_cast<int>(margin * 2), static_cast<int>(margin * 2)};
    for (const Stair& st : stairs) {
        if (st.rect.intersects(r)) {
            return true;
        }
    }
    return false;
}

Vec2 Game::stairExitHere(const Stair& s) const {
    // The other floor's matching stair knows where it puts you down here.
    if (s.toLevel >= 0 && s.toLevel < static_cast<int>(levels.size())) {
        for (const Stair& o : levels[static_cast<size_t>(s.toLevel)].stairs) {
            if (o.toLevel == curLevel && o.rect.x == s.rect.x && o.rect.y == s.rect.y) {
                return o.arrive;
            }
        }
    }
    return stairCentre(s);
}

Vec2 Game::freeSpotNear(Vec2 p, double margin) const {
    if (enemyFree(p.x, p.y, margin)) {
        return p;
    }
    for (double r = 16; r <= 160; r += 16) {
        for (int k = 0; k < 12; k++) {
            const double a = k * kPi / 6;
            const double x = p.x + std::cos(a) * r, y = p.y + std::sin(a) * r;
            if (enemyFree(x, y, margin)) {
                return {x, y};
            }
        }
    }
    return p;
}

int Game::wellAt(double x, double y, int* toLevel) const {
    for (const Stair& st : stairs) {
        if (st.rect.contains(x, y)) {
            if (toLevel != nullptr) {
                *toLevel = st.toLevel;
            }
            return st.up ? 1 : -1;
        }
    }
    return 0;
}

bool Game::flyWellRound(Bullet& bullet) {
    const int level = bullet.storeyLevel;
    if (level < 0 || level >= static_cast<int>(levels.size()) || level == curLevel) {
        return false;   // no floor that way to fly in
    }
    const double h = bullet.height01 - bullet.storey;   // over the other floor's own floor
    // Back through the well it came up (or down) by: it is on this floor again.
    const int well = wellAt(bullet.x, bullet.y);
    if ((bullet.storey > 0 && h < 0 && well > 0) || (bullet.storey < 0 && h > 1 && well < 0)) {
        bullet.storey = 0;
        return true;
    }
    // Into that floor's floor or ceiling (the floor is open over the well itself).
    const bool overWell = bullet.storey > 0 && well > 0;
    if ((h <= 0.02 && !overWell) || h >= 1.0 || h < -1.0) {
        return false;
    }
    const double legLen = std::hypot(bullet.x - bullet.px, bullet.y - bullet.py);
    const double wallT = otherFloorWallHit(level, bullet.px, bullet.py, bullet.x, bullet.y, h);
    Bullet probe = bullet;
    if (wallT >= 0) {
        probe.x = bullet.px + (bullet.x - bullet.px) * wallT / std::max(1e-6, legLen);
        probe.y = bullet.py + (bullet.y - bullet.py) * wallT / std::max(1e-6, legLen);
    }
    // A soldier on the flight itself (half up the well) is met first.
    {
        const double end = wallT >= 0 ? wallT : legLen;
        const double slope = (bullet.vVel + (bullet.age * bullet.speed < bullet.convDist ? bullet.vConv : 0.0))
                / std::max(1.0, bullet.speed);
        const std::vector<BulletLeg> leg{{bullet.px, bullet.py, probe.x, probe.y}};
        if (shootTransits(bullet, leg, bullet.height01 - slope * (legLen - end), false)) {
            return false;
        }
    }
    std::vector<Enemy>& there = levels[static_cast<size_t>(level)].enemies;
    for (size_t i = 0; i < there.size(); i++) {
        const Enemy& enemy = there[i];
        if (enemy.dead || h < 0.1 || h > 0.95 || !lineHits(probe, enemy)) {
            continue;
        }
        const bool head = h > 0.74;
        strikeOtherEnemy(level, i, bullet.damage * enemyHitMult(enemy, head), head);
        confirmHit(bullet, head, levels[static_cast<size_t>(level)].enemies[i].dead);
        return false;
    }
    return wallT < 0;
}

bool Game::seesThroughWell(const Enemy& e, int level, int dz, const Stair& s) const {
    const double pz = eyeFrac();                       // your eye, in storeys over this floor
    const double ez = dz + 0.8;                        // theirs (standing)
    const double plane = dz > 0 ? 1.0 : 0.0;           // this floor's ceiling (up) or floor (down): the well is in it
    if ((pz - plane) * (ez - plane) >= 0) {
        return false;
    }
    const double t = (plane - pz) / (ez - pz);
    const double cx = player.x + (e.x - player.x) * t, cy = player.y + (e.y - player.y) * t;
    const IRect& r = s.rect;
    if (cx < r.x + 3 || cx > r.x + r.width - 3 || cy < r.y + 3 || cy > r.y + r.height - 3) {
        return false;   // the line goes through the floor or ceiling, not the opening
    }
    if (!los(player.x, player.y, cx, cy, 0.6)) {
        return false;   // a wall on this floor between you and the opening
    }
    return otherFloorWallHit(level, cx, cy, e.x, e.y, 0.5) < 0;   // and none on theirs
}

void Game::updateWellFire(double dt) {
    if (levels.size() < 2) {
        return;
    }
    // The other floors are run (simulateOtherFloors); a body there still has to fall and settle.
    for (size_t li = 0; li < levels.size(); li++) {
        if (static_cast<int>(li) == curLevel || (li == 0 && groundBelow())) {
            continue;
        }
        for (Enemy& e : levels[li].enemies) {
            if (e.dead) {
                e.deathT = std::min(13.0, e.deathT + dt);
                stepBody(e, dt, &levels[li]);
            }
        }
    }
    if (player.health <= 0) {
        return;
    }
    for (const Stair& s : stairs) {
        const Vec2 c = stairCentre(s);
        if (std::hypot(c.x - player.x, c.y - player.y) > 1400 || s.toLevel < 0 || s.toLevel >= static_cast<int>(levels.size())) {
            continue;
        }
        const int dz = s.up ? 1 : -1;
        std::vector<Enemy>& there = levels[static_cast<size_t>(s.toLevel)].enemies;
        for (Enemy& e : there) {
            if (e.dead || e.surrendered || std::hypot(e.x - c.x, e.y - c.y) > 1600) {   // (#762: hands up: no sight, no fire)
                continue;
            }
            // The same eyes as on your own floor (perceive): no sight while blinded or not yet reached, a range
            // that night and fog shorten, a cone to look through, and how much of you shows.
            const double d = std::hypot(e.x - player.x, e.y - player.y);
            const bool alert = e.aw.atLeast(AwareState::Alert);
            const double range = (alert ? bal::VIEW_RANGE_ALERT : bal::VIEW_RANGE_UNAWARE) * envLook.sight * diff().sightRange;
            const double fovDeg = e.aw.state == AwareState::Unaware && !e.aw.fought ? bal::FOV_UNAWARE_DEG
                    : e.aw.state == AwareState::Unaware ? bal::FOV_SUSPICIOUS_DEG
                    : e.aw.state == AwareState::Suspicious ? bal::FOV_SUSPICIOUS_DEG : bal::FOV_ALERT_DEG;
            const double rel = std::fabs(normAng(std::atan2(player.y - e.y, player.x - e.x) - e.facing));
            const bool sees = e.blindT <= 0 && !dormant(e) && spawnGraceT <= 0 && d < range
                    && (rel < toRadians(fovDeg) / 2 || d < bal::NEAR_SENSE) && seesThroughWell(e, s.toLevel, dz, s);
            if (!sees) {
                e.wellSeen = 0;
                e.aw.notSeeing(dt);
                continue;
            }
            if (e.wellSeen == 0) {
                // #763: the same difficulty and noticing terms as on your own floor (perceive). (No shadow term:
                // through the well he sees you against the opening.)
                const double fovRad = toRadians(fovDeg);
                e.reaction = (alert ? bal::REACTION_ALERT : bal::REACTION_UNAWARE) * e.prof().reaction * (0.85 + rand.nextDouble() * 0.3)
                        * diff().reaction
                        * reactionNotice(d / range, d < bal::NEAR_SENSE ? 0.0 : rel / (fovRad / 2), 0.0, envLook.detect);
                e.reaction = std::max(e.reaction, bal::REACTION_FLOOR * diff().reaction);
            }
            e.wellSeen += dt;
            e.reaction -= dt;
            double vis = (1.0 - 0.75 * d / range) * e.prof().sight * envLook.detect;
            if (player.crouched) {
                vis *= bal::VIS_CROUCH;
            }
            if (player.sprinting) {
                vis *= bal::VIS_SPRINT;
            }
            const double detect = e.aw.state == AwareState::Unaware ? bal::DETECT_TIME_UNAWARE
                    : e.aw.state == AwareState::Suspicious ? bal::DETECT_TIME_SUSPICIOUS : bal::DETECT_TIME_ALERT;
            e.aw.see(vis / (detect * diff().detect), dt);
            if (e.aw.atLeast(AwareState::Suspicious)) {
                const double want = std::atan2(player.y - e.y, player.x - e.x);
                const double rate = alert ? bal::TURN_RATE_ALERT : bal::TURN_RATE_CALM;
                e.facing = normAng(e.facing + std::max(-rate * dt, std::min(rate * dt, normAng(want - e.facing))));
            }
            if (e.aw.state != AwareState::Combat) {
                continue;
            }
            e.hasLkp = true;
            e.lkp = {player.x, player.y};
            e.lkpAge = 0;
            e.wellShotT -= dt;
            if (e.reaction > 0 || e.wellShotT > 0 || e.stun > 0 || e.reloadT > 0) {
                continue;
            }
            if (e.ammo <= 0) {
                e.reloadT = e.stats().reload;
                continue;
            }
            e.ammo--;
            e.wellShotT = 0.45 + rand.nextDouble() * 0.35;
            e.muzzleT = 0.08;
            enemyShotSound(e);
            emitSound(c.x, c.y, bal::NOISE_ENEMY_GUNFIRE, sound::Category::Gunfire, -1, 0.6);   // heard on this floor
            pings.emplace_back(e.x, e.y);
            // A real round down (or up) the well, along the line he sees you by (seesThroughWell: his eye to yours
            // through the opening). It flies in this floor's frame, so it can miss, hit cover or hit you.
            const double err = (rand.nextDouble() + rand.nextDouble() + rand.nextDouble() - 1.5) / 1.5 * bal::AIM_SPREAD * e.prof().aim * e.stats().aim * (1.0 + std::hypot(velX, velY) * bal::AIM_SPREAD_TARGET_SPEED)
                    * diff().aimSpread;   // (#763: difficulty, as fireEnemyShot)
            const double ang = std::atan2(player.y - e.y, player.x - e.x) + err;
            Bullet b = Bullet::enemyShot(e.x, e.y, ang);
            b.tracer = e.nextRoundIsTracer();
            b.damage = (bal::ENEMY_DAMAGE_MIN + rand.nextDouble() * (bal::ENEMY_DAMAGE_MAX - bal::ENEMY_DAMAGE_MIN)) * e.stats().damage
                    * diff().enemyDamage;   // (#763: difficulty, as fireEnemyShot)
            b.height01 = dz + 0.8;
            b.vVel = (eyeFrac() - b.height01) / std::max(1.0, d) * b.speed;
            b.groundH = std::min(0.0, static_cast<double>(dz)) - 0.05;
            enemyBullets.push_back(b);
        }
    }
}

// C09f: set-up for the Metal check of soldiers on other floors (Game.h). Not used in play.
Game::FloorsForCheck Game::floorsForCheck() const {
    FloorsForCheck f;
    f.level = curLevel;
    f.otherLevel = otherLevel;
    f.otherDz = otherDz;
    f.footprint = levelFootprint;
    f.stairs = stairs;
    for (size_t i = 0; i < walls.size(); i++) {
        if (!isWindowWall(static_cast<int>(i))) continue;
        const windows::Row row = windowRow(static_cast<int>(i));
        const IRect& w = walls[i];
        for (int k = 0; k < row.count; k++) {
            if (!row.has(k)) continue;
            const double a = row.windowStart(k) + windows::kWidth / 2;
            f.windows.push_back(w.width >= w.height ? Vec2{a, w.y + w.height / 2.0} : Vec2{w.x + w.width / 2.0, a});
        }
    }
    return f;
}

bool Game::climbForCheck() {
    if (curLevel != 0) return false;
    for (const Stair& s : stairs) {
        if (s.up && s.toLevel > 0 && s.toLevel < static_cast<int>(levels.size()) &&
            levels[static_cast<size_t>(s.toLevel)].kind == 1) {
            switchLevel(s.toLevel, s.arrive);
            stairLatch = true;
            return curLevel == s.toLevel && levelKind == 1;
        }
    }
    return false;
}

void Game::clearSoldiersForCheck() {
    enemies.clear();
    transits.clear();
    for (LevelData& l : levels) l.enemies.clear();
}

bool Game::placeForCheck(double x, double y, double angle, double pitch) {
    player.x = x;
    player.y = y;
    player.angle = angle;
    player.pitch = pitch;
    velX = velY = 0;
    return isFree(x, y, 24);
}

void Game::putSoldierForCheck(int level, double x, double y, double facing) {
    if (level == curLevel || level < 0 || level >= static_cast<int>(levels.size())) return;
    Enemy e(x, y, rand);
    e.facing = facing;
    e.walk = 0;
    levels[static_cast<size_t>(level)].enemies.push_back(e);
}
