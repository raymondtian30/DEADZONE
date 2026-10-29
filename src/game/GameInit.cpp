#include <cmath>

#include "game/Game.h"
#include "world/MapGenerator.h"

using namespace cfg;

Game::Game(Audio& audio_, const std::string& assetsDir_)
    : audio(audio_), assetsDir(assetsDir_), startTime(std::chrono::steady_clock::now()) {
    zbuffer.assign(NUM_RAYS, 999999);
    worldPx.assign(static_cast<size_t>(WIDTH) * HEIGHT, 0);
    worldRgba.assign(static_cast<size_t>(WIDTH) * HEIGHT, 0xFF000000u);
    viewDirX.assign(WIDTH, 0);
    viewDirY.assign(WIDTH, 0);

    loadVisualAssets();

    mapName = MapGenerator::generate(walls, doors, rand);
    onMapBuilt();
    placePlayerAtSpawn();
    spawnEnemies(14);
}

double Game::nowSec() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
}

void Game::onMapBuilt() {
    buildWallGrid();
    rebuildDoorCache();
}

// Spawn near the killhouse (if one was built) so doors are visible
// immediately and face the first door; otherwise map centre.
void Game::placePlayerAtSpawn() {
    double px = MAP_W / 2.0;
    double py = MAP_H / 2.0;

    if (!doors.empty()) {
        const Door& d0 = doors.front();
        for (int i = 0; i < 120; i++) {
            double ang = rand.nextDouble() * kPi * 2;
            double dist = 260 + rand.nextDouble() * 200;
            double tx = d0.centerX() + std::cos(ang) * dist;
            double ty = d0.centerY() + std::sin(ang) * dist;
            if (isFree(tx, ty, 60) && los(tx, ty, d0.centerX(), d0.centerY())) {
                px = tx;
                py = ty;
                break;
            }
        }
    }

    if (!isFree(px, py, 50)) {
        Vec2 s = freeSpot(50);
        px = s.x;
        py = s.y;
    }

    player.x = px;
    player.y = py;

    if (!doors.empty()) {
        const Door& d0 = doors.front();
        player.angle = std::atan2(d0.centerY() - py, d0.centerX() - px);
    }
}

// N key: throw away the level and build a fresh random one.
void Game::regenerateMap() {
    mapName = MapGenerator::generate(walls, doors, rand);
    onMapBuilt();
    bullets.clear();
    enemyBullets.clear();
    tracers.clear();
    particles.clear();
    impacts.clear();
    pings.clear();
    placePlayerAtSpawn();
    player.health = 100;
    spawnEnemies(14);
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
}
