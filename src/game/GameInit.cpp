#include <cmath>
#include <filesystem>
#include <cstdio>

#include "game/Game.h"
#include "core/MagWords.h"
#include "core/Pack.h"
#include "core/Objectives.h"
#include "world/MapGenerator.h"

using namespace cfg;

Game::Game(Audio& audio_, const std::string& assetsDir_, const GameOptions& options_)
    : audio(audio_), assetsDir(assetsDir_), options(options_) {
    setSoldierModelDir(assetsDir);
    if (options.seed != 0) {
        rand.seed(options.seed);
        fxRand.seed(options.seed ^ 0x5f3759df9e3779b9ull);
    }
    zbuffer.assign(NUM_RAYS, 999999);
    worldPx.assign(static_cast<size_t>(WIDTH) * HEIGHT, 0);
    worldRgba.assign(static_cast<size_t>(WIDTH) * HEIGHT, 0xFF000000u);
    pixDepth.assign(static_cast<size_t>(WIDTH) * HEIGHT, 1e9f);
    groundDepth.assign(static_cast<size_t>(WIDTH) * HEIGHT, 1e9f);
    viewDirX.assign(WIDTH, 0);
    viewInvCos.assign(WIDTH, 1);
    viewDirY.assign(WIDTH, 0);

    if (!options.profilePath.empty() && !profile_.load(options.profilePath)) {
        // An incompatible or unreadable save must survive the unconditional save on exit.
        std::error_code error;
        if (std::filesystem::exists(options.profilePath, error) || error) {
            options.profileReadOnly = true;
            std::fprintf(stderr, "Cannot load profile %s. Progress will not be saved this session.\n",
                         options.profilePath.c_str());
        }
    }
    if (profile_.fromNewerBuild()) {
        options.profileReadOnly = true;   // a newer build's profile: played from, never written over (#519)
    }
    profile_.locks = options.locks;
    profile_.sanitizeKit(profile_.kit);   // nothing above the rank (a saved kit from before ranks is granted)
    profile_.sanitizeLooks();
    kit = profile_.kit;   // the loadout last built (the menu sends it again on deploy)
    settings_.load(options.settingsPath);
    if (settings_.upgraded) {
        saveSettings();   // written once in the new format, so the migration (and its notice) is not repeated (#79)
    }
    envChoice = options.env;
    loadSounds();
    loadLevel(options.layout);
}

void Game::loadLevel(int layout) {
    levelRand_ = rand;   // (restartMap and a checkpoint retry rebuild this level from here: the same map and garrison)
    levelLayoutArg_ = layout;
    checkpoint_ = Checkpoint();
    MapLayout level = MapGenerator::generate(rand, layout);
    freshLevel_ = true;
    levelPlayed_ = false;
    mapName = level.name;
    playedLayout_ = level.layout;
    transits.clear();
    levels.clear();
    levels.resize(1 + level.floors.size());
    upperBuildings.clear();
    upperFacadeRows_.clear();
    for (const auto& f : level.floors) {
        if (f->level == 1) {
            upperBuildings.push_back(f->footprint);
        }
    }
    curLevel = 0;
    applyEnvironment();   // first, so every floor's baked shading uses this map's sun
    // The floors above and below are built and put away; the ground floor is the one in play.
    for (size_t k = 0; k < level.floors.size(); k++) {
        adoptLayout(*level.floors[k]);
        onMapBuilt();
        buildCameras();
        if (levelKind == 1) {
            for (size_t i = 0; i < walls.size(); ++i) {
                if (isWindowWall(static_cast<int>(i)))
                    upperFacadeRows_.push_back({walls[i], windowRow(static_cast<int>(i)), static_cast<int>(k + 1)});
            }
        }
        stashInto(levels[k + 1]);
    }
    adoptLayout(level);
    levelSpawn = level.spawn;
    compound = level.compound;
    buildMist();
    onMapBuilt();
    setupStages(level);
    placeExtractionLz();
    buildNests();   // machine-gun nests (sandbags) on the ground floor, clear of doors, stairs and paths
    setupObjectives(level);   // last, so they stand clear of the nests and the extraction where it ended up (#764)
    buildCameras();
    resetRound();
}

void Game::onMapBuilt() {
    belowCache_.clear();   // (floor numbers are the new map's now)
    uppers_.clear();
    invalidateWindowRows();
    paneAge.clear();
    brokenPanes.clear();
    belowLevel = -1;
    initWallHp();
    buildWallGrid();
    rebuildDoorCache();
    buildZoneGrid();
    buildLights();
    buildShading();
    buildNav();
}

void Game::resetRound() {
    pendingSounds_.clear();
    pendingAt_.clear();
    crouchLatch_ = sprintLatch_ = leanLeftLatch_ = leanRightLatch_ = false;   // a new round starts standing (#74)
    aimLatched = false;
    resetHeli();
    extract_ = Extract::Idle;
    extractT_ = extractNoiseT_ = 0;
    lzWaveT_ = -1;
    boardT_ = 0;
    music_.calm();   // a new round starts with the quiet layer
    musicDeathPlayed_ = false;
    inspectT = -1;
    ammoCheckT = -1;
    compassUp = false;
    compassRaise = gpsRaise = 0;
    showBigMap = false;
    paneAge.clear();
    bullets.clear();
    enemyBullets.clear();
    spentStreaks.clear();
    particles.clear();
    impacts.clear();
    bulletHoles.clear();
    wrecks.clear();
    pings.clear();
    soundEvents.clear();
    radioQueue.clear();
    grenades.clear();
    smokes.clear();
    itemDrops.clear();
    fireballs.clear();
    trauma = 0;
    camFeel_.reset();
    flinch_ = flinch::Punch();
    eyeStepOffset_ = 0;
    landDip_ = landdip::Dip();
    landSlowT_ = landSlowLen_ = jumpCooldownT_ = 0;
    mantleT = -1;
    recoilPitch = recoilYawV = climbed = climbedYaw = bloom = 0;   // a burst cut short by death owes nothing to the next round
    sinceShot = 1.0;
    scopeStep = 0;
    lpvoStep = 2;
    stairRise = 0;
    stairTread = stairDip = 0;
    for (uint8_t& cell : paint) {
        if (cell == kPaintBlood || cell == kPaintScorch) {
            cell = kPaintNone;   // a fresh round starts on a clean floor
        }
    }
    velX = velY = 0;
    player.health = 100;
    player.holstered = false;   // #743: a new round starts with the gun in hand, even if the last ended holstered
    player.jumpH = player.jumpV = 0;
    player.fallHurts = false;
    player.crouched = input.crouch = input.leanLeft = input.leanRight = false;
    player.crouchAmount = player.lean = 0;
    applyLoadout();
    cancelReload();
    meterDb = meterPeak = bal::NOISE_IDLE;
    heardT = alertedT = 0;
    player.score = 0;
    scoreFade_ = {};
    kills = shotsFired = shotsHit = 0;
    mission_ = prog::MissionStats();
    mission_.xpStart = profile_.xp;
    resetAlert();   // Snapshot detections from this round.
    endT_ = 0;
    throwT = 0;
    deathCause.clear();
    unequipUtility();
    equipAnim = 0;
    sprint01 = sprintRecoverT = swapT = swapTotal = 0;
    gunBobX = gunBobY = gunRoll = gunKick = gunDrive = {};
    swayYaw = swayYawV = swayPitch = swayPitchV = strafeRoll = gunTuck = 0;
    clearedSearchSpots.clear();
    sprintShotQueued = queuedSpace = false;
    aliveTime = 0;
    fadeIn = 1.0;
    lensDrops.clear();
    lensDrops.seed(static_cast<uint32_t>(options.seed * 2654435761ull) ^ static_cast<uint32_t>(renderSerial));
    painVoiceCooldown = 0;
    sinceHurt = 1e9;
    hurtPulse = strain = exertion = suppressionLevel = 0;
    sweatT = heartPhase = breathT = 0;
    breathOut = false;
    killFeed.clear();
    pickDoor = -1;
    pickProgress = 0;
    mirrorTags.clear();
    mirrorDoor = -1;
    mirrorProgress = 0;
    mirrorLook = 0;
    arrestId_ = -1;
    arrestT_ = 0;
    shoutCd_ = 0;
    placePlayerAtSpawn(levelSpawn);
    player.knockVX = player.knockVY = 0;
    player.carHitT = 0;
    spawnCars();
    if (options.enemies) {
        // Bigger maps have bigger garrisons.
        // The garrison goes by the size of the compound, not of the country round it.
        const bool walled = compound.width > 0 && levelKind == 0;
        const double groundArea = walled ? static_cast<double>(compound.width) * compound.height : static_cast<double>(mapW) * mapH;
        if (stages.size() <= 1) {
            // A standard map: its usual garrison, the one section of its operation (if it is not free-roam).
            const double area = groundArea / (static_cast<double>(cfg::MAP_W) * cfg::MAP_H);
            const int count = garrisonCount(std::max(bal::ENEMY_COUNT, static_cast<int>(std::lround(bal::ENEMY_COUNT * area))));
            spawnEnemies(count, nullptr, stages.empty() ? -1 : 0);
            if (!stages.empty()) stageStart[0] = count;
        } else {
            spawnStageEnemies();
        }
        if (walled) {
            spawnPerimeterGuards(garrisonCount(groundArea > 20000000.0 ? 4 : 3));
        }
        spawnFloorEnemies();
        ensureSafeSpawn();
        spawnGraceT = bal::SPAWN_GRACE;
    } else {
        enemies.clear();
    }
    assignStageOfficers();   // (a section with no one to be its officer falls back to a clear)
}

// The start must not expose the player: no soldier close by and none with a clear line of sight. If the
// spawn point is exposed (patrols and the garrison spread are random), look for the safest reachable spot in
// the player's own section instead.
void Game::ensureSafeSpawn() {
    const int main = nav.largestComponent();
    // Higher is safer: the distance to the nearest soldier, with a heavy penalty for being in view.
    auto safety = [&](Vec2 p) {
        double nearest = 1e9;
        double score = 0;
        for (const Enemy& e : enemies) {
            if (e.dead) {
                continue;
            }
            const double d = std::hypot(e.x - p.x, e.y - p.y);
            nearest = std::min(nearest, d);
            if (d < bal::SPAWN_CLEAR_SIGHT && los(e.x, e.y, p.x, p.y)) {
                score -= 6000;
            }
        }
        return score + std::min(nearest, 4000.0);
    };
    auto safeEnough = [&](Vec2 p) {
        for (const Enemy& e : enemies) {
            if (e.dead) {
                continue;
            }
            const double d = std::hypot(e.x - p.x, e.y - p.y);
            if (d < bal::SPAWN_CLEAR_DIST || (d < bal::SPAWN_CLEAR_SIGHT && los(e.x, e.y, p.x, p.y))) {
                return false;
            }
        }
        return true;
    };
    const Vec2 start{player.x, player.y};
    if (safeEnough(start)) {
        return;
    }
    auto nearStairs = [&](Vec2 p) {   // a staircase patch would carry the player to another floor
        for (const Stair& st : stairs) {
            for (double dx : {-100.0, 0.0, 100.0}) {
                for (double dy : {-100.0, 0.0, 100.0}) {
                    if (st.rect.contains(p.x + dx, p.y + dy)) {
                        return true;
                    }
                }
            }
        }
        return false;
    };
    Vec2 best = start;
    double bestScore = safety(start);
    for (int i = 0; i < 500; i++) {
        const Vec2 s = freeSpot(40);
        if (nav.componentAt(s.x, s.y) != main || (!stages.empty() && stageAt(s.x, s.y) != 0) || nearStairs(s)
            || (compound.width > 0 && levelKind == 0 && compound.contains(s.x, s.y))) {   // the start stays outside
            continue;
        }
        const double sc = safety(s);
        if (sc > bestScore) {
            bestScore = sc;
            best = s;
            if (safeEnough(s)) {
                break;
            }
        }
    }
    player.x = best.x;
    player.y = best.y;
    stairLatch = true;
    player.angle = std::atan2(mapH / 2.0 - best.y, mapW / 2.0 - best.x);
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
    player.angle = std::atan2(mapH / 2.0 - p.y, mapW / 2.0 - p.x);
    player.pitch = 0;
}

// Pause menu NEW MAP: throw away the level and build a fresh one of the chosen layout (random stays random).
void Game::regenerateMap() {
    loadLevel(options.layout);
    shootMsg("NEW MAP: " + mapName);
}

// Pause menu RESTART MAP, debrief RETRY: the same draws build the same map, sky and garrison again (#76).
void Game::restartMap() {
    rand = levelRand_;
    loadLevel(levelLayoutArg_);
    shootMsg("RESTART: " + mapName);
}

// ============================================================
// INPUT
// ============================================================

void Game::setInput(const InputState& in) {
    input = applyToggles(in);
    rawInput_ = in;
}

// Settings > CROUCH / SPRINT / LEAN / AIM: TOGGLE turns a press of the held key into a switch (#74); the game below
// still sees plain held keys. A toggled sprint ends when you stop going forward or fire; sprinting, crouching and a
// jump (Game::jump) end each other's toggles; aim toggles only with a gun in hand (the aim button's other uses, the
// underhand throw and the orbit camera, stay held).
InputState Game::applyToggles(const InputState& raw) {
    using namespace settings;
    InputState in = raw;
    auto pressed = [](bool now, bool before) { return now && !before; };
    const bool dead = player.health <= 0;
    if (settings_.sprintMode == MODE_TOGGLE && !dead) {
        if (pressed(raw.sprint, rawInput_.sprint)) {
            sprintLatch_ = !sprintLatch_;
        }
        if (!raw.forward || raw.back || raw.fireHeld) {
            sprintLatch_ = false;
        }
        in.sprint = sprintLatch_;
    } else {
        sprintLatch_ = false;
    }
    if (settings_.crouchMode == MODE_TOGGLE && !dead) {
        if (pressed(raw.crouch, rawInput_.crouch)) {
            crouchLatch_ = !crouchLatch_;
            if (crouchLatch_) {
                sprintLatch_ = false;
                in.sprint = settings_.sprintMode == MODE_TOGGLE ? false : in.sprint;
            }
        } else if (in.sprint && raw.forward) {
            crouchLatch_ = false;   // breaking into a sprint stands you up
        }
        in.crouch = crouchLatch_;
    } else {
        crouchLatch_ = false;
    }
    if (settings_.leanMode == MODE_TOGGLE && !dead) {
        if (pressed(raw.leanLeft, rawInput_.leanLeft)) {
            leanLeftLatch_ = !leanLeftLatch_;
            leanRightLatch_ = false;
        }
        if (pressed(raw.leanRight, rawInput_.leanRight)) {
            leanRightLatch_ = !leanRightLatch_;
            leanLeftLatch_ = false;
        }
        if (in.sprint) {
            leanLeftLatch_ = leanRightLatch_ = false;   // a sprint straightens you up
        }
        in.leanLeft = leanLeftLatch_;
        in.leanRight = leanRightLatch_;
    } else {
        leanLeftLatch_ = leanRightLatch_ = false;
    }
    const bool gunUp = !dead && !player.holstered && !utilEquipped && !medEquipped && !meleeEquipped;
    if (settings_.aimMode == MODE_TOGGLE && gunUp) {
        if (pressed(raw.aimHeld, rawInput_.aimHeld)) {
            toggleAim();   // the same latch as the aim toggle key
        }
        in.aimHeld = false;
    }
    return in;
}

void Game::addMouseLook(double dx, double dy) {
    pendingLook += dx;
    pendingPitch += dy;
}

void Game::pressTrigger() {
    inspectT = -1;
    ammoCheckT = -1;
    if (medEquipped) {
        useMedkit();      // click uses the medkit in hand
        return;
    }
    if (player.holstered) {
        return;
    }
    if (meleeEquipped) {
        meleeKey();       // click swings the blade in hand
        return;
    }
    if (utilEquipped) {
        if (!gDown) {     // hold to aim (the arc shows after a moment), release throws
            gDown = true;
            gDownT = 0;
        }
        return;
    }
    triggerEdge = true;
    dryClicked = false;   // a fresh pull
    if (fm() == loadout::BURST) {
        player.burstLeft = 3;
    }
    shootOne();
    triggerEdge = fm() == loadout::BURST && player.burstLeft > 0;
}

void Game::releaseTrigger() {
    const bool aiming = gDown && utilEquipped;
    if (aiming) {
        throwUtility();   // (before the pin-pulled state is cleared: the throw takes the cooked time with it)
    }
    gDown = false;
    traj.clear();
}

void Game::selectKey(int slot) {
    if (player.health <= 0) {
        return;
    }
    aimLatched = false;
    if (!player.holstered && !utilEquipped && !medEquipped && !meleeEquipped && player.weapon == slot) {
        toggleHolster();   // the key of the gun in hand puts it away
        return;
    }
    selectWeapon(slot);
}

void Game::utilityKey(int dir) {
    if (player.health <= 0 || throwT > 0) {
        return;
    }
    // The belt slots that hold something, in order.
    std::vector<int> have;
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        if (player.utilSlot[i] >= 0) {
            have.push_back(i);
        }
    }
    aimLatched = false;
    if (have.empty()) {
        unequipUtility();
        shootMsg("NO UTILITIES ON YOUR BELT  -  DRAG SOME IN THE BACKPACK");
        return;
    }
    int pos = -1;   // where the one in hand is in that list
    if (utilEquipped) {
        for (size_t k = 0; k < have.size(); k++) {
            if (have[k] == player.utilHeld) {
                pos = static_cast<int>(k);
            }
        }
    }
    int next = dir >= 0 ? pos + 1 : (pos < 0 ? static_cast<int>(have.size()) - 1 : pos - 1);
    unequipUtility();
    if (next < 0 || next >= static_cast<int>(have.size())) {
        shootMsg("GUN READY");   // past the last one: put it away
        return;
    }
    equipUtilSlot(have[static_cast<size_t>(next)]);
}

// Takes the utility on belt slot `slot` in hand (it must hold one).
void Game::equipUtilSlot(int slot) {
    unequipUtility();
    const int type = player.utilSlot[slot];
    player.utilHeld = slot;
    player.utilSel = type;
    utilEquipped = true;
    player.holstered = false;
    cancelReload();
    player.burstLeft = 0;
    inspectT = -1;
    ammoCheckT = -1;
    shootMsg(std::string(loadout::utilDef(type).name) + (type == loadout::UTIL_BREACH ? " READY  -  FACE A DOOR, CLICK TO PLACE IT"
                                                                                       : " READY  -  HOLD CLICK TO AIM, RELEASE TO THROW"));
}

// Next / previous weapon (the mouse wheel by default, #114): primary, secondary, melee weapon, then each utility on
// the belt, round and round.
void Game::cycleWeapon(int dir) {
    if (player.health <= 0 || player.meleeT > 0 || throwT > 0) {
        return;
    }
    if (player.holstered || medEquipped) {
        selectWeapon(player.weapon);   // empty hands (or the medkit out): the wheel draws the gun first
        return;
    }
    std::vector<int> order{0, 1, 2};
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        if (player.utilSlot[i] >= 0) {
            order.push_back(3 + i);
        }
    }
    const int cur = utilEquipped ? 3 + player.utilHeld : meleeEquipped ? 2 : player.weapon;
    int at = 0;
    for (size_t k = 0; k < order.size(); k++) {
        if (order[k] == cur) {
            at = static_cast<int>(k);
        }
    }
    const int n = static_cast<int>(order.size());
    const int next = order[static_cast<size_t>(((at + (dir >= 0 ? 1 : -1)) % n + n) % n)];
    if (next <= 1) {
        unequipUtility();
        selectWeapon(next);
        shootMsg(wdef().name);
    } else if (next == 2) {
        equipMeleeKey();
    } else {
        aimLatched = false;
        equipUtilSlot(next - 3);
    }
}

void Game::equipMeleeKey() {
    if (player.health <= 0 || player.meleeT > 0 || throwT > 0) {
        return;
    }
    aimLatched = false;
    if (meleeEquipped) {
        unequipUtility();
        shootMsg("GUN READY");
        return;
    }
    unequipUtility();
    meleeEquipped = true;
    player.holstered = false;
    cancelReload();
    player.burstLeft = 0;
    inspectT = -1;
    ammoCheckT = -1;
    shootMsg(std::string(loadout::melee(player.melee).name) + " READY  -  CLICK TO SWING");
}

void Game::medkitKey() {
    if (player.health <= 0 || player.healT > 0) {
        return;
    }
    if (medEquipped) {
        unequipUtility();
        shootMsg("GUN READY");
        return;
    }
    if (!medkitWanted()) {
        return;
    }
    unequipUtility();
    medEquipped = true;
    player.holstered = false;
    cancelReload();
    player.burstLeft = 0;
    shootMsg("MEDKIT READY  -  CLICK TO USE");
}

// Held door interactions take precedence over either press action.
Game::InteractPress Game::interactPress() const {
    if (player.health <= 0 || doorInFront() >= 0) return InteractPress::None;
    const int i = objectiveInReach();
    if (i >= 0 && objectives_[static_cast<size_t>(i)].kind == static_cast<int>(objective::Kind::Intel))
        return InteractPress::Intel;
    return InteractPress::Pickup;
}

void Game::interactKey() {
    switch (interactPress()) {
        case InteractPress::Intel: takeObjective(); break;
        case InteractPress::Pickup: pickUpItem(); break;
        case InteractPress::None: break;
    }
}

void Game::pressSpaceTrigger() {
    triggerEdge = true;
    dryClicked = false;   // a fresh pull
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

void Game::toggleHolster() {
    if (player.health <= 0) {
        return;
    }
    unequipUtility();
    player.holstered = !player.holstered;
    if (!player.holstered) {   // out of the holster, the gun has to be drawn (#130)
        swapTotal = loadout::drawTime(player.slotWeapon[player.weapon]);
        swapT = swapTotal;
    }
    cancelReload();
    player.burstLeft = 0;
    shootMsg(player.holstered ? "GUN AWAY" : "GUN READY");
}

void Game::addOrbit(double dx, double dy) {
    orbitHeld = true;
    orbitYaw += dx * MOUSE_SENS * settings_.mouseSens;
    orbitPitch = std::max(-pitchMax(), std::min(pitchMax(), orbitPitch - dy * MOUSE_SENS * settings_.verticalSens * settings_.mouseSens));
}

void Game::selectWeapon(int weapon) {
    if (weapon != player.weapon || player.holstered) {
        // A different gun (or one out of the holster) has to be brought up before it fires or aims (#130).
        swapTotal = loadout::drawTime(player.slotWeapon[weapon < 0 || weapon > 1 ? 0 : weapon]);
        swapT = swapTotal;
    }
    if (weapon != player.weapon) {
        scopeStep = 0;   // a variable scope comes up at its full power, not the last gun's setting (#506)
        lpvoStep = 2;    // (and an LPVO at its own default, no zoom)
    }
    player.holstered = false;
    unequipUtility();
    player.weapon = weapon;
    cancelReload();
    player.burstLeft = 0;
    dryClicked = false;   // the gun now in hand has not clicked yet
}

// Fresh ammo, fire modes and utilities for the chosen loadout.
void Game::applyLoadout() {
    heldGunValid_ = false;   // a new kit: the gun in hand is built afresh, not matched by key (#521)
    player.slotWeapon[0] = kit.primary;
    player.slotWeapon[1] = kit.secondary;
    player.melee = kit.melee;
    player.meleeT = 0;
    loadout::Loadout pk = kit;
    pack::sanitize(pk);   // never more than the backpack takes
    player.medkits = pk.medkits;
    player.healT = 0;
    player.backpack = pk.backpack;
    player.loadT = 0;
    for (int slot = 0; slot < 2; slot++) {
        boltOwed[slot] = false;   // a fresh gun comes with a round chambered
        slotFit[slot] = profile_.fit[player.slotWeapon[slot]];
        magIn[slot] = false;   // a magnifier starts flipped out
        slotDef[slot] = attach::effective(player.slotWeapon[slot], slotFit[slot]);
        const loadout::WeaponDef& wd = slotDef[slot];
        player.mag[slot] = wd.magSize;
        player.reserve[slot] = pk.mags[slot] * wd.magSize;
        player.magsHeld[slot] = pk.mags[slot];
        player.boxes[slot] = pk.boxes[slot];
        player.loose[slot] = pk.boxes[slot] * pack::boxRounds(wd.magSize);
        player.fireMode[slot] = (wd.modes & loadout::kAuto) ? loadout::AUTO
                : (wd.modes & loadout::kBurst) ? loadout::BURST : loadout::SEMI;
    }
    player.weapon = 0;
    player.burstLeft = 0;
    for (int& n : player.util) {
        n = 0;
    }
    for (int& sl : player.utilSlot) {
        sl = -1;
    }
    for (int t = 0; t < loadout::UTIL_COUNT; t++) {
        player.util[t] = pk.utils[t];
    }
    // The first three go on the belt, grenades first; the rest ride in the backpack.
    {
        int slot = 0;
        for (int t = 0; t < loadout::UTIL_COUNT; t++) {
            for (int k = 0; k < pk.utils[t] && slot < bal::UTIL_EQUIP_SLOTS; k++) {
                player.utilSlot[slot++] = t;
            }
        }
    }
    player.utilHeld = -1;
    player.utilSel = loadout::UTIL_FRAG;
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        if (player.utilSlot[i] >= 0) {
            player.utilSel = player.utilSlot[i];
            break;
        }
    }
    meleeEquipped = false;
    // The suppressor is a muzzle part fitted in the gunsmith: the gun deploys with whatever is on it.
    for (int slot = 0; slot < 2; slot++) {
        player.suppressors[slot] = attach::suppressorFitted(player.slotWeapon[slot], slotFit[slot])
                && slotDef[slot].suppressedDb > 0;
    }
    nvgOn = false;
    nvgCharge = 1.0;
    player.blindT = 0;
    player.deafT = 0;
    player.concussT = player.concussLen = 0;
    applyAudioSettings();
}

void Game::setSettings(const settings::Settings& s) {
    settings_ = s;
    settings_.clamp();
    applyAudioSettings();
}

// The rain's share of the RAIN AND THUNDER and AMBIENCE sliders (the beds are scaled by AMBIENCE alone; #98).
double Game::rainLevel() const {
    return settings_.weatherVolume * settings_.ambienceVolume;
}

// Master volume = the player's setting x the flashbang deafness; each volume channel its own slider (#98).
void Game::applyAudioSettings() {
    const double deaf = 1.0 - 0.8 * std::min(1.0, player.deafT / 1.5);
    audio.setMasterVolume(static_cast<float>(settings_.masterVolume * deaf));
    for (int ch = 0; ch < audiomix::CH_COUNT; ch++) {
        audio.setChannelVolume(ch, static_cast<float>(settings_.channelVolume(ch)));   // (#98)
    }
    audio.setRainVolume(static_cast<float>((0.16 + 0.2 * envLook.rainDensity) * rainLevel() * rainMuffle()
                                           * mixer.ambienceGain()));   // (ducked under gunfire and blasts, #175)
}

// Takes effect on the next deployment (new map / restart).
void Game::setLoadout(const loadout::Loadout& l) {
    kit = l;
    profile_.sanitizeKit(kit);   // a locked gun never deploys
}

// The utility as it leaves the hand: position, velocity and arc follow the view.
Grenade Game::makeThrown(int type) const {
    const double down = std::min(cfg::PITCH_MAX, std::max(0.0, -player.pitch));   // past 40 degrees down no harder throw
    double power = 1050 + down * 900;   // a hard, long throw
    const bool under = input.aimHeld;   // aim held: a gentle underhand toss for the room next door (#166)
    if (under) {
        power *= bal::UNDERHAND_POWER;
    }
    double sx = player.x + std::cos(player.angle) * 30;
    double sy = player.y + std::sin(player.angle) * 30;
    if (!isFree(sx, sy, 6)) {
        sx = player.x;
        sy = player.y;
    }
    // A frag or flashbang cooks from the moment the pin is pulled: what is left of the fuse goes with it (#166).
    const double fuse = cookable(type) ? std::max(0.05, loadout::utilDef(type).fuse - cookT()) : loadout::utilDef(type).fuse;
    Grenade gr(sx, sy, std::cos(player.angle) * power + velX * 0.5, std::sin(player.angle) * power + velY * 0.5, fuse);
    gr.kind = type;
    gr.vh = under ? 0.9 + down * 0.6 : 1.5 + down * 1.6;   // more loft, so more time in the air (an underhand toss is flat)
    return gr;
}

void Game::unequipUtility() {
    utilEquipped = false;
    medEquipped = false;
    meleeEquipped = false;
    gDown = false;
    traj.clear();
}

// Throw the selected utility (from the equipped state, or directly).
void Game::throwUtility() {
    const int type = player.utilSel;
    if (player.health <= 0 || throwT > 0) {
        return;
    }
    if (player.util[type] <= 0 || player.utilHeld < 0 || player.utilSlot[player.utilHeld] != type) {
        shootMsg(std::string("NO ") + loadout::utilDef(type).name);
        unequipUtility();
        return;
    }
    const bool breach = type == loadout::UTIL_BREACH;
    if (breach && !placeBreach()) {
        return;   // no door in front: the charge stays in hand
    }
    player.util[type]--;
    player.utilSlot[player.utilHeld] = -1;   // one item a slot: the next one has to be dragged in from the backpack
    throwT = 0.5;
    throwKind = type;
    if (!breach) {
        grenades.push_back(makeThrown(type));
    }
    playLocal(sfx.whoosh, 0.7);
    playerNoise(breach ? 36 : 42, sound::Category::Footstep, breach ? "CHARGE" : "THROW");
    shootMsg(std::string(loadout::utilDef(type).name) + " OUT  (" + std::to_string(player.util[type]) + " LEFT)");
    unequipUtility();
}

// While G is held: simulate the throw with the same physics the grenade will use.
void Game::updateTrajectory() {
    traj.clear();
    if (!utilEquipped || !gDown || gDownT < 0.22 || player.util[player.utilSel] <= 0 || player.health <= 0
        || player.utilSel == loadout::UTIL_BREACH) {   // (a charge is stuck on a door, not thrown: no arc)
        return;
    }
    TrajPt end{0, 0, 0};
    simulateThrow(makeThrown(player.utilSel), traj, trajBounces, end);
    trajLanding = {end.x, end.y};
    trajLandingH = end.h;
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

void Game::dropDemoSmoke(double dist) {
    popSmoke(player.x + std::cos(player.angle) * dist, player.y + std::sin(player.angle) * dist);
    smokes.back().age = bal::SMOKE_GROW + 0.5;
}

// Screenshot helper: stand in the open middle of the map.
void Game::moveToCenter() {
    placePlayerAtSpawn({mapW / 2.0, mapH / 2.0});
    player.angle = 0.6;
}

void Game::inspectGun() {
    if (inspectT >= 0) {
        inspectT = -1;   // H again puts it back
        return;
    }
    if (player.health <= 0 || player.holstered || utilEquipped || medEquipped || meleeEquipped || player.reloading || player.healT > 0
        || player.meleeT > 0 || throwT > 0 || ads01 > 0.05 || aimLatched) {
        return;
    }
    inspectT = 0;
    inspectSlot = player.weapon;
}

void Game::checkAmmo() {
    if (ammoCheckT >= 0) {
        return;
    }
    if (player.health <= 0 || player.holstered || utilEquipped || medEquipped || meleeEquipped || player.reloading || player.healT > 0
        || player.loadT > 0 || player.meleeT > 0 || throwT > 0 || ads01 > 0.05 || aimLatched || gpsRaise > 0) {
        return;
    }
    inspectT = -1;
    ammoCheckT = 0;
    // The report: a word for the magazine and for the spares (REALISTIC), exact counts (CLASSIC).
    const int ms = std::max(1, wdef().magSize);
    const magwords::Feed feed = ammoFeed();
    // Spares: magazines with rounds in, or a tube's or a cylinder's loose rounds.
    const int spare = magwords::looseFed(feed)
                              ? player.reserve[player.weapon]
                              : std::min(player.magsHeld[player.weapon], (player.reserve[player.weapon] + ms - 1) / ms);
    shootMsg(magwords::report(settings_.classicHud(), ammoCheckRounds(), ms, spare, feed) + "  -  " + cfg::FIRE_MODE_NAMES[fm()]);
    hudMsgT = 2.2;
    ammoCheckSlot = player.weapon;
}

// What feeds the gun in hand: a pump gun's tube or a revolver's cylinder (loaded shell by shell), a belt-fed
// gun's box, a fitted drum, or a magazine.
magwords::Feed Game::ammoFeed() const {
    const int w = player.slotWeapon[player.weapon];
    const loadout::WeaponDef& wd = wdef();
    if (loadout::traits(w).shellFed) {
        return wd.style == loadout::GunStyle::Revolver ? magwords::Feed::Cylinder : magwords::Feed::Tube;
    }
    if (w == loadout::SNIPER) return magwords::Feed::Internal;
    if (w == loadout::RPK) return magwords::Feed::Drum;
    if (wd.style == loadout::GunStyle::Lmg) {
        return magwords::Feed::Box;
    }
    const int mag = slotFit[player.weapon].id[attach::MAG];
    if (mag == attach::DRUM_MAG && attach::fits(w, mag)) {
        return magwords::Feed::Drum;
    }
    return magwords::Feed::Magazine;
}

namespace {
double ss(double a, double b, double x) {   // smoothstep
    const double k = std::max(0.0, std::min(1.0, (x - a) / (b - a)));
    return k * k * (3 - 2 * k);
}
} // namespace

int Game::ammoCheckRounds() const {
    return std::clamp(player.mag[player.weapon] - (roundChambered() ? 1 : 0), 0, wdef().magSize);
}

double Game::ammoCheckPull() const {
    if (ammoCheckT < 0) {
        return 0;
    }
    const double t = ammoCheckT / bal::AMMO_CHECK_TIME;
    return ss(0.0, 0.22, t) * (1 - ss(0.5, 0.68, t));
}

double Game::ammoCheckGlance() const {
    if (ammoCheckT < 0) {
        return 0;
    }
    const double t = ammoCheckT / bal::AMMO_CHECK_TIME;
    return ss(0.55, 0.7, t) * (1 - ss(0.88, 1.0, t));
}

void Game::toggleAim() {
    inspectT = -1;
    ammoCheckT = -1;
    if (player.health <= 0 || player.holstered || utilEquipped || medEquipped || meleeEquipped) {
        aimLatched = false;
        return;
    }
    aimLatched = !aimLatched;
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
    if (!nvgOn && !nvgbat::canTurnOn(nvgCharge)) {
        shootMsg("NVG BATTERY DEAD");
        if (audio.valid(sfx.nvg)) {
            playLocal(sfx.nvg, 0.3, 0.5);   // a dull click, nothing powers up
        } else {
            audio.playTone(1800, 40, 0.08);
        }
        return;
    }
    nvgOn = !nvgOn;
    shootMsg(nvgOn ? "NIGHT VISION ON" : "NIGHT VISION OFF");
    if (audio.valid(sfx.nvg)) {
        playLocal(sfx.nvg, 0.5, nvgOn ? 1.0 : 0.8);   // the same power-up clip, slowed for "off"
    } else {
        audio.playTone(nvgOn ? 5200 : 3200, 160, 0.10);
    }
}

// ============================================================
// TIME OF DAY / WEATHER
// ============================================================

// Settles this map's time and weather (resolving "random"), then resets
// the weather effects and the rain loop.
void Game::resetWeatherFx() {
    flashLevel = 0;
    reflashT = 0;
    thunderMaskT = 0;
    thunders.clear();
    nextBolt = 4 + 6 * 0.5;
}

void Game::changeEnvironment(const env::Setting& s) {
    envChoice = s;
    if (curLevel != 0) {   // (the menu's backdrop is always on the ground floor; anything else gets a clean build)
        newLevel(options.layout);
        return;
    }
    applyEnvironment();
    // Every floor's lamps and baked shading follow the new sun, as loadLevel builds them.
    if (levels.size() > 1) {
        LevelData ground;
        stashInto(ground);
        for (size_t i = 1; i < levels.size(); i++) {
            restoreFrom(levels[i]);
            buildShading();
            stashInto(levels[i]);
        }
        restoreFrom(ground);
    }
    buildShading();
    belowLevel = -1;   // the floor seen down a stairwell is rebuilt with the new lamps
}

void Game::applyEnvironment() {
    envResolved = envChoice;
    if (envResolved.time < 0 || envResolved.time >= env::TIME_COUNT) {
        envResolved.time = rand.nextInt(env::TIME_COUNT);
    }
    if (envResolved.weather < 0 || envResolved.weather >= env::WEATHER_COUNT) {
        double r = rand.nextDouble();
        envResolved.weather = r < 0.4 ? env::CLEAR : r < 0.65 ? env::RAIN : r < 0.8 ? env::STORM : env::FOG;
    }
    envLook = env::look(envResolved);
    resetWeatherFx();
    audio.setRain(envLook.rain, static_cast<float>((0.16 + 0.2 * envLook.rainDensity) * rainLevel()));
}

// The moving background noise floor (see ambientDb).
void Game::updateAmbient(double dt) {
    ambientClock += dt;
    const double agitation = envLook.lightning ? 1.5 : envLook.rain ? 1.25 : envResolved.weather == env::FOG ? 0.6 : 1.0;
    const double c = ambientClock;
    const double wander = 2.4 * std::sin(c * 0.31 + 0.7) + 1.6 * std::sin(c * 0.83 + 2.1) + 0.9 * std::sin(c * 2.1 + 4.0);
    nextAmbientEvent -= dt;
    if (ambientEventKind >= 0) {
        ambientEventT += dt;
        if (ambientEventT >= ambientEventLen) {
            ambientEventKind = -1;
        }
    } else if (nextAmbientEvent <= 0) {
        // Something passes: a gust of wind, an aircraft, traffic on a far road, or (in rain) a downpour surge.
        static const double kLen[4] = {3.5, 11.0, 8.0, 7.0};
        static const double kDb[4] = {9.0, 12.0, 8.0, 11.0};
        const int kinds = envLook.rain ? 4 : 3;
        ambientEventKind = static_cast<int>(ambientRand() * kinds) % kinds;
        ambientEventLen = kLen[ambientEventKind] * (0.7 + 0.6 * ambientRand());
        ambientEventDb = kDb[ambientEventKind] * (0.7 + 0.5 * ambientRand()) * agitation;
        ambientEventT = 0;
        nextAmbientEvent = 5.0 + 14.0 * ambientRand();
        ambientPanDir = (static_cast<int>(ambientClock * 7.0) & 1) ? 1.0 : -1.0;   // which way an aircraft crosses
    }
    double event = 0;
    if (ambientEventKind >= 0) {
        const double u = ambientEventT / ambientEventLen;
        event = ambientEventDb * std::sin(3.14159265 * u);   // swells, peaks, fades
    }
    ambientDb = wander * agitation + event;
    {
        const double target = playerIndoors() ? 1.0 : 0.0;
        rainIndoor += (target - rainIndoor) * std::min(1.0, dt * 6.0);
    }
    // The ambient beds: wind, birds or crickets, the city, room tone indoors (ducked under gunfire like the rain).
    {
        const std::array<float, ambient::BED_COUNT> beds = ambientBedLevels();
        const double gain = settings_.ambienceVolume * mixer.ambienceGain();
        for (int k = 0; k < ambient::BED_COUNT; k++) {
            audio.setBed(k, static_cast<float>(beds[static_cast<size_t>(k)] * gain));
        }
    }
    updateAmbientBeds();
    if (envLook.rain) {
        // The rain on the roof swells and eases with the same moving noise floor.
        audio.setRain(envLook.rain, static_cast<float>((0.16 + 0.2 * envLook.rainDensity) * rainLevel() * rainMuffle()
                                                         * std::max(0.6, std::min(1.5, 1.0 + ambientDb / 24.0))));
    }
}

std::array<float, ambient::BED_COUNT> Game::ambientBedLevels() const {
    ambient::Context c;
    c.time = envResolved.time;
    c.weather = envResolved.weather;
    c.urban = ambient::urbanLayout(playedLayout_);
    c.indoors = levelKind != 0 ? 1.0 : rainIndoor;   // (an upper floor or a basement is always indoors)
    if (ambientEventKind == 0 && ambientEventLen > 0) {
        c.gust = std::sin(3.14159265 * std::min(1.0, ambientEventT / ambientEventLen));   // a gust passing
    }
    return ambient::levels(c);
}

// How loud a passing event's own sound is at share u (0..1) of it: the same sin(pi u) swell as its masking, full at
// bal::AMBIENT_EVENT_FULL_DB of masking, and turned down under a roof (muffle = rainMuffle()).
double Game::ambientBedLevel(double u, double eventDb, double muffle) {
    if (u <= 0 || u >= 1) {
        return 0;
    }
    return std::sin(3.14159265 * u) * std::min(1.0, std::max(0.0, eventDb / bal::AMBIENT_EVENT_FULL_DB)) * muffle;
}

// The gust, aircraft or traffic named on the noise meter is heard (#102): its loop swells and fades with the masking,
// an aircraft crossing the stereo field as it goes. The downpour surge is the rain bed's own swell.
void Game::updateAmbientBeds() {
    const int kind = ambientEventKind;
    const double u = kind >= 0 ? ambientEventT / std::max(1e-6, ambientEventLen) : 0.0;
    ambientBed = kind >= 0 && kind < 3 ? ambientBedLevel(u, ambientEventDb, rainMuffle()) : 0.0;
    ambientPan = kind == 1 ? ambientPanDir * bal::AMBIENT_AIRCRAFT_PAN * (2.0 * u - 1.0) : 0.0;
    const double volume = ambientBed * bal::AMBIENT_EVENT_VOLUME * settings_.ambienceVolume * mixer.ambienceGain();
    for (int k = 0; k < 3; k++) {
        audio.setLoop(sfx.ambient[k], k == kind ? static_cast<float>(volume) : 0.0f, static_cast<float>(ambientPan));
    }
}

const char* Game::ambientEventName() const {
    static const char* const kNames[4] = {"GUSTS", "AIRCRAFT", "TRAFFIC", "DOWNPOUR"};
    return ambientEventKind >= 0 && ambientDb > 4.0 ? kNames[ambientEventKind] : "";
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
    updateAmbient(dt);
    updatePendingSounds(dt);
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
            playLocal(t.close ? sfx.thunderClose : sfx.thunderFar, (t.close ? 1.0 : 0.85) * settings_.weatherVolume);
            thunderMaskT = bal::THUNDER_MASK_TIME;
        }
    }
    thunders.erase(std::remove_if(thunders.begin(), thunders.end(), [](const Thunder& t) { return t.delay <= 0; }),
                   thunders.end());
}
