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

    profile_.load(options.profilePath);
    envChoice = options.env;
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
    applyEnvironment();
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
    applyLoadout();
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
    if (fm() == loadout::BURST) {
        player.burstLeft = 3;
    }
    shootOne();
    triggerEdge = fm() == loadout::BURST && player.burstLeft > 0;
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
    player.burstLeft = 0;
}

// Fresh ammo, fire modes and utilities for the chosen loadout.
void Game::applyLoadout() {
    player.slotWeapon[0] = kit.primary;
    player.slotWeapon[1] = kit.secondary;
    for (int slot = 0; slot < 2; slot++) {
        const loadout::WeaponDef& wd = loadout::def(player.slotWeapon[slot]);
        player.mag[slot] = wd.magSize;
        player.reserve[slot] = wd.reserve;
        player.fireMode[slot] = (wd.modes & loadout::kAuto) ? loadout::AUTO
                : (wd.modes & loadout::kBurst) ? loadout::BURST : loadout::SEMI;
    }
    player.weapon = 0;
    player.burstLeft = 0;
    for (int& n : player.util) {
        n = 0;
    }
    for (int t : kit.util) {
        player.util[t] = loadout::utilDef(t).count;
    }
    player.utilSel = kit.util[0];
    player.suppressor = false;
    player.suppressorT = 0;
    nvgOn = false;
    player.blindT = 0;
    player.deafT = 0;
    audio.setMasterVolume(1.0f);
}

// Takes effect on the next deployment (new map / restart).
void Game::setLoadout(const loadout::Loadout& l) {
    kit = l;
}

// T key: screw the suppressor onto the rifle (or off). Takes a moment
// during which the gun cannot fire; only some primaries can take one.
void Game::toggleSuppressor() {
    if (player.health <= 0 || player.suppressorT > 0) {
        return;
    }
    if (player.weapon != 0) {
        shootMsg("SUPPRESSOR: PRIMARY ONLY");
        return;
    }
    if (wdef().suppressedDb <= 0) {
        shootMsg(std::string(wdef().name) + ": NO SUPPRESSOR");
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

// H: switch which utility G throws.
void Game::cycleUtility() {
    for (int k = 1; k <= loadout::UTIL_COUNT; k++) {
        int t = (player.utilSel + k) % loadout::UTIL_COUNT;
        if (kit.util[0] == t || kit.util[1] == t) {
            player.utilSel = t;
            break;
        }
    }
    shootMsg(std::string(loadout::utilDef(player.utilSel).name) + "  x" + std::to_string(player.util[player.utilSel]));
    clickSound();
}

// G: lob the selected utility along the view direction.
void Game::throwUtility() {
    const int type = player.utilSel;
    if (player.health <= 0 || throwT > 0) {
        return;
    }
    if (player.util[type] <= 0) {
        shootMsg(std::string("NO ") + loadout::utilDef(type).name);
        return;
    }
    player.util[type]--;
    throwT = 0.5;
    throwKind = type;
    double power = 520 + std::max(0.0, -player.pitch) * 600;
    double sx = player.x + std::cos(player.angle) * 30;
    double sy = player.y + std::sin(player.angle) * 30;
    if (!isFree(sx, sy, 6)) {
        sx = player.x;
        sy = player.y;
    }
    Grenade gr(sx, sy, std::cos(player.angle) * power + velX * 0.5, std::sin(player.angle) * power + velY * 0.5,
               loadout::utilDef(type).fuse);
    gr.kind = type;
    gr.vh = 0.9 + std::max(0.0, -player.pitch) * 1.5;
    grenades.push_back(gr);
    playLocal(sfx.whoosh, 0.7);
    playerNoise(26, sound::Category::Footstep, "THROW");
    shootMsg(std::string(loadout::utilDef(type).name) + " OUT  (" + std::to_string(player.util[type]) + " LEFT)");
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

// B: flip the night-vision goggles down / up (if any are fitted).
void Game::toggleNvg() {
    if (player.health <= 0) {
        return;
    }
    if (profile_.nvg == 0) {
        shootMsg("NO NIGHT VISION - BUY SOME IN CHARACTER");
        return;
    }
    nvgOn = !nvgOn;
    shootMsg(nvgOn ? "NIGHT VISION ON" : "NIGHT VISION OFF");
    audio.playTone(nvgOn ? 5200 : 3200, 160, 0.10);
}

// ============================================================
// TIME OF DAY / WEATHER
// ============================================================

// Settles this map's time and weather (resolving "random"), then resets
// the weather effects and the rain loop.
void Game::applyEnvironment() {
    envResolved = envChoice;
    if (envResolved.time < 0) {
        envResolved.time = rand.nextInt(env::TIME_COUNT);
    }
    if (envResolved.weather < 0) {
        double r = rand.nextDouble();
        envResolved.weather = r < 0.4 ? env::CLEAR : r < 0.65 ? env::RAIN : r < 0.8 ? env::STORM : env::FOG;
    }
    envLook = env::look(envResolved);
    flashLevel = 0;
    reflashT = 0;
    thunderMaskT = 0;
    thunders.clear();
    nextBolt = 4 + 6 * 0.5;
    audio.setRain(envLook.rain, static_cast<float>(0.16 + 0.2 * envLook.rainDensity));
}

// Lightning, the thunder that follows it, and its masking of noise.
void Game::updateEnvironment(double dt) {
    flashLevel = std::max(0.0, flashLevel - dt * 3.0);
    if (reflashT > 0) {
        reflashT -= dt;
        if (reflashT <= 0) {
            flashLevel = std::max(flashLevel, 0.8);
        }
    }
    thunderMaskT = std::max(0.0, thunderMaskT - dt);
    if (envLook.lightning) {
        nextBolt -= dt;
        if (nextBolt <= 0) {
            flashLevel = 1.0;
            reflashT = 0.14;
            double delay = 0.25 + rand.nextDouble() * 2.6;   // the farther, the longer the wait
            thunders.push_back({delay, delay < 0.9});
            nextBolt = bal::LIGHTNING_MIN_GAP + rand.nextDouble() * (bal::LIGHTNING_MAX_GAP - bal::LIGHTNING_MIN_GAP);
        }
    }
    for (Thunder& t : thunders) {
        t.delay -= dt;
        if (t.delay <= 0) {
            playLocal(t.close ? sfx.thunderClose : sfx.thunderFar, t.close ? 1.0 : 0.85);
            thunderMaskT = bal::THUNDER_MASK_TIME;
        }
    }
    thunders.erase(std::remove_if(thunders.begin(), thunders.end(), [](const Thunder& t) { return t.delay <= 0; }),
                   thunders.end());
}
