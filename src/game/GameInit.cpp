#include <cmath>

#include "game/Game.h"
#include "world/MapGenerator.h"

using namespace cfg;

Game::Game(Audio& audio_, const std::string& assetsDir_, const GameOptions& options_)
    : audio(audio_), assetsDir(assetsDir_), options(options_), startTime(std::chrono::steady_clock::now()) {
    if (options.seed != 0) {
        rand.seed(options.seed);
    }
    zbuffer.assign(NUM_RAYS, 999999);
    worldPx.assign(static_cast<size_t>(WIDTH) * HEIGHT, 0);
    worldRgba.assign(static_cast<size_t>(WIDTH) * HEIGHT, 0xFF000000u);
    pixDepth.assign(static_cast<size_t>(WIDTH) * HEIGHT, 1e9f);
    viewDirX.assign(WIDTH, 0);
    viewDirY.assign(WIDTH, 0);

    loadVisualAssets();
    loadSounds();
    loadLevel(options.layout);
}

double Game::nowSec() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
}

void Game::loadLevel(int layout) {
    MapLayout level = MapGenerator::generate(rand, layout);
    mapName = level.name;
    walls = std::move(level.walls);
    wallMat = std::move(level.wallMat);
    wallTint = std::move(level.wallTint);
    wallHeight = std::move(level.wallHeight);
    paint = std::move(level.paint);
    doors = std::move(level.doors);
    zones = std::move(level.zones);
    baseZone = level.baseZone;
    chokepoints = std::move(level.chokepoints);
    levelSpawn = level.spawn;
    onMapBuilt();
    resetRound();
}

void Game::onMapBuilt() {
    buildWallGrid();
    rebuildDoorCache();
    buildZoneGrid();
    buildNav();
}

void Game::resetRound() {
    bullets.clear();
    enemyBullets.clear();
    tracers.clear();
    particles.clear();
    impacts.clear();
    pings.clear();
    soundEvents.clear();
    radioQueue.clear();
    grenades.clear();
    velX = velY = 0;
    player.health = 100;
    player.grenades = bal::GRENADES_PER_LIFE;
    player.reloading = false;
    meterDb = meterPeak = bal::NOISE_IDLE;
    heardT = alertedT = 0;
    kills = shotsFired = shotsHit = 0;
    throwT = 0;
    aliveTime = 0;
    fadeIn = 1.0;
    damageDirs.clear();
    killFeed.clear();
    pickDoor = -1;
    pickProgress = 0;
    player.suppressorT = 0;
    placePlayerAtSpawn(levelSpawn);
    if (options.enemies) {
        spawnEnemies(bal::ENEMY_COUNT);
    } else {
        enemies.clear();
    }
}

// The layout's insertion point, snapped to the main walkable area and
// facing the centre of the map.
void Game::placePlayerAtSpawn(const Vec2& preferred) {
    Vec2 p = preferred;
    int cx, cy;
    if (nav.nearestWalkable(p.x, p.y, 6, cx, cy) && nav.component(cx, cy) == nav.largestComponent()) {
        p = nav.center(cx, cy);
    } else {
        for (int i = 0; i < 400; i++) {
            Vec2 s = freeSpot(40);
            if (nav.componentAt(s.x, s.y) == nav.largestComponent()) {
                p = s;
                break;
            }
        }
    }
    player.x = p.x;
    player.y = p.y;
    player.angle = std::atan2(MAP_H / 2.0 - p.y, MAP_W / 2.0 - p.x);
    player.pitch = 0;
}

// N key: throw away the level and build a fresh random one.
void Game::regenerateMap() {
    loadLevel(options.layout);
    shootMsg("NEW MAP: " + mapName);
}

// ============================================================
// INPUT
// ============================================================

void Game::setInput(const InputState& in) {
    input = in;
}

void Game::addMouseLook(double dx, double dy) {
    pendingLook += std::max<double>(-MOUSE_EVENT_MAX, std::min<double>(MOUSE_EVENT_MAX, dx));
    pendingPitch += std::max<double>(-MOUSE_EVENT_MAX, std::min<double>(MOUSE_EVENT_MAX, dy));
}

void Game::pressTrigger() {
    triggerEdge = true;
    if (player.weapon == 0 && player.fireMode == 1) {
        player.burstLeft = 3;
    }
    shootOne();
    triggerEdge = player.weapon == 0 && player.fireMode == 1 && player.burstLeft > 0;
}

void Game::pressSpaceTrigger() {
    triggerEdge = true;
    player.burstLeft = 3;
    shootOne();
    triggerEdge = false;
}

void Game::toggleBigMap() {
    showBigMap = !showBigMap;
}

void Game::toggleCamera() {
    thirdPerson = !thirdPerson;
    shootMsg(thirdPerson ? "THIRD-PERSON CAMERA" : "FIRST-PERSON CAMERA");
}

void Game::selectWeapon(int weapon) {
    player.weapon = weapon;
    player.reloading = false;
    player.reloadT = 0;
    player.suppressorT = 0;  // switching away abandons a half-done fit
}

// T key: screw the suppressor onto the rifle (or off). Takes a moment
// during which the rifle cannot fire; pistols cannot take one.
void Game::toggleSuppressor() {
    if (player.health <= 0 || player.suppressorT > 0) {
        return;
    }
    if (player.weapon != 0) {
        shootMsg("SUPPRESSOR: RIFLE ONLY");
        return;
    }
    if (player.reloading) {
        return;
    }
    player.suppressorFitting = !player.suppressor;
    player.suppressorT = bal::SUPPRESSOR_FIT_TIME;
    player.burstLeft = 0;
    shootMsg(player.suppressorFitting ? "FITTING SUPPRESSOR..." : "REMOVING SUPPRESSOR...");
    playerNoise(24, sound::Category::Reload, "FITTING");
    clickSound();
}

// 0 -> 1 over the fit / remove animation, 0 when idle.
double Game::suppressorFit01() const {
    return player.suppressorT > 0 ? 1.0 - player.suppressorT / bal::SUPPRESSOR_FIT_TIME : 0.0;
}

// G key: lob a frag grenade along the view direction.
void Game::throwGrenade() {
    if (player.health <= 0 || player.grenades <= 0) {
        if (player.grenades <= 0) {
            shootMsg("NO GRENADES");
        }
        return;
    }
    player.grenades--;
    throwT = 0.5;
    double power = 520 + std::max(0.0, -player.pitch) * 600;
    double sx = player.x + std::cos(player.angle) * 30;
    double sy = player.y + std::sin(player.angle) * 30;
    if (!isFree(sx, sy, 6)) {
        sx = player.x;
        sy = player.y;
    }
    Grenade gr(sx, sy, std::cos(player.angle) * power + velX * 0.5, std::sin(player.angle) * power + velY * 0.5,
               bal::GRENADE_FUSE);
    gr.vh = 0.9 + std::max(0.0, -player.pitch) * 1.5;
    grenades.push_back(gr);
    playerNoise(26, sound::Category::Footstep, "GRENADE THROW");
    shootMsg("FRAG OUT  (" + std::to_string(player.grenades) + " LEFT)");
}

// Screenshot helper: stand a few metres in front of the nearest enemy with
// a clear view of it.
void Game::frameNearestEnemy() {
    for (const Enemy& e : enemies) {
        for (int k = 0; k < 16; k++) {
            double a = e.facing + (k % 2 ? 1 : -1) * (k / 2) * 0.25;
            double px = e.x + std::cos(a) * 340;
            double py = e.y + std::sin(a) * 340;
            if (isFree(px, py, 24) && los(px, py, e.x, e.y)) {
                player.x = px;
                player.y = py;
                player.angle = std::atan2(e.y - py, e.x - px);
                return;
            }
        }
    }
}

void Game::newLevel(int layout) {
    options.layout = layout;
    loadLevel(layout);
}

// Screenshot helper: a grenade resting on the floor ahead, in view.
void Game::dropDemoGrenade() {
    for (double d = 260; d > 60; d -= 20) {
        double x = player.x + std::cos(player.angle) * d;
        double y = player.y + std::sin(player.angle) * d;
        if (isFree(x, y, 12)) {
            Grenade gr(x, y, 0, 0, 60);
            gr.h = 0.04;
            gr.vh = 0;
            grenades.push_back(gr);
            return;
        }
    }
}

// Screenshot helper: stand in the open middle of the map.
void Game::moveToCenter() {
    placePlayerAtSpawn({MAP_W / 2.0, MAP_H / 2.0});
    player.angle = 0.6;
}
