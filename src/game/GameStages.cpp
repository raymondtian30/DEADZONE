#include <algorithm>
#include <cmath>

#include "core/Objectives.h"
#include "core/Hints.h"
#include "game/Game.h"

using namespace cfg;

namespace {

// Nearest walkable cell on the nav's largest connected area to (x, y), ring by ring.
bool nearestOnMain(const NavGrid& nav, double x, double y, int maxRing, int& outX, int& outY) {
    const int main = nav.largestComponent();
    if (main < 0) {
        return false;
    }
    const int cx = nav.cellX(x);
    const int cy = nav.cellY(y);
    for (int ring = 0; ring <= maxRing; ring++) {
        double best = 1e18;
        bool found = false;
        for (int dy = -ring; dy <= ring; dy++) {
            for (int dx = -ring; dx <= ring; dx++) {
                const int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
                if (std::max(adx, ady) != ring || nav.component(cx + dx, cy + dy) != main) {
                    continue;
                }
                const Vec2 c = nav.center(cx + dx, cy + dy);
                const double d = (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y);
                if (d < best) {
                    best = d;
                    outX = cx + dx;
                    outY = cy + dy;
                    found = true;
                }
            }
        }
        if (found) {
            return true;
        }
    }
    return false;
}

// Nearest cell of the largest connected area anywhere on the map.
bool nearestOnMainAnywhere(const NavGrid& nav, double x, double y, int& outX, int& outY) {
    const int main = nav.largestComponent();
    if (main < 0) {
        return false;
    }
    double best = 1e18;
    bool found = false;
    for (int cy = 0; cy < nav.height(); cy++) {
        for (int cx = 0; cx < nav.width(); cx++) {
            if (nav.component(cx, cy) != main) {
                continue;
            }
            const Vec2 c = nav.center(cx, cy);
            const double d = (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y);
            if (d < best) {
                best = d;
                outX = cx;
                outY = cy;
                found = true;
            }
        }
    }
    return found;
}

} // namespace

// ============================================================
// STAGES
// ============================================================
//
// The large maps are cut into three sections by walls with sealed gates. Each
// section has its own garrison. Clear it and the gate to the next one opens
// (and pays out); clear the last and go to the extraction point to finish.

std::string Game::insertionObjective() const {
    if (stages.empty()) return "FREE ROAM  /  EXPLORE THE AREA";
    return objective::sectionCount(stages.size()) + "  /  " + stages.front().title;
}

int Game::stageAt(double x, double y) const {
    for (size_t i = 0; i < stages.size(); i++) {
        if (stages[i].area.contains(x, y)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// Soldiers still alive in a stage, wherever they are: on this floor, on another, or on the stairs.
int Game::stageEnemiesLeft(int stage) const {
    int n = 0;
    auto count = [&](const std::vector<Enemy>& list) {
        for (const Enemy& e : list) {
            n += !e.dead && e.stage == stage;
        }
    };
    count(enemies);
    for (const LevelData& l : levels) {
        count(l.enemies);
    }
    for (const Transit& t : transits) {
        n += !t.enemy.dead && t.enemy.stage == stage;
    }
    n += heliPending(stage);   // still aboard the reinforcement helicopter, or on its ropes
    return n;
}

int Game::currentStage() const {
    for (size_t i = 0; i < stages.size(); i++) {
        if (!stageDone[i]) {
            return static_cast<int>(i);
        }
    }
    return static_cast<int>(stages.size());
}

// The objective of a standard map (one section, the whole map), by layout.
const char* Game::standardOperationTitle(int layout) {
    switch (layout) {
        case 0: return "CLEAR THE COMPOUND";
        case 1: return "SECURE THE WAREHOUSE";
        case 2: return "CLEAR THE OFFICE BLOCK";
        case 3: return "SWEEP THE TOWN";
        default: return "CLEAR THE COMPLEX";
    }
}

// Called once the ground floor is loaded: shut the gates, and find the extraction point. A standard map (no
// sections of its own) is a one-section operation over the whole map, extracted from where the player came in,
// unless it is played free-roam.
void Game::setupStages(const MapLayout& layout) {
    stages = layout.stages;
    Vec2 exit = layout.extraction;
    if (stages.empty() && !options.freeRoam) {
        stages.push_back({IRect{0, 0, mapW, mapH}, standardOperationTitle(layout.layout), -1});
        exit = layout.spawn;
    }
    // Each section past the first may have a goal of its own (#97); a standard map's one section always has (#864).
    const std::vector<objective::Goal> goals = objective::pickGoals(layout.objectiveKey(), static_cast<int>(stages.size()));
    for (size_t i = 0; i < stages.size(); i++) {
        stages[i].goal = static_cast<uint8_t>(goals[i]);
    }
    contract_ = stages.empty() ? 0 : static_cast<uint8_t>(objective::pickContract(layout.objectiveKey()));
    stageDone.assign(stages.size(), 0);
    stageStart.assign(stages.size(), 0);
    missionDone = false;
    bannerT = 0;
    banner.clear();
    for (const Stage& s : stages) {
        if (s.gate >= 0 && s.gate < static_cast<int>(doors.size())) {
            doors[static_cast<size_t>(s.gate)].locked = true;
            doors[static_cast<size_t>(s.gate)].sealed = true;
            doors[static_cast<size_t>(s.gate)].barricaded = false;   // a gate is its own thing
            doors[static_cast<size_t>(s.gate)].manual = true;
        }
    }
    extraction = exit;
    int cx, cy;
    if (!stages.empty() && (nearestOnMain(nav, extraction.x, extraction.y, 12, cx, cy)
            || nearestOnMainAnywhere(nav, extraction.x, extraction.y, cx, cy))) {
        extraction = nav.center(cx, cy);
    }
}

// A helicopter has to land on the extraction point: where it is indoors or cramped (the manor, the control room, a
// prop beside it), move it to the nearest open ground outside, in the same section. Run once the map's props are in.
void Game::placeExtractionLz() {
    if (!options.calledExtraction || stages.empty()) {
        return;
    }
    const int stage = stageAt(extraction.x, extraction.y);
    const int main = nav.largestComponent();
    for (const double clear : {bal::HELI_PAD_CLEAR, bal::HELI_SPOT_CLEAR}) {
        auto ok = [&](double x, double y) {
            return x >= 300 && y >= 300 && x <= mapW - 300 && y <= mapH - 300 && outdoor(zoneAt(x, y))
                && enemyFree(x, y, clear) && stageAt(x, y) == stage && nav.componentAt(x, y) == main;
        };
        if (ok(extraction.x, extraction.y)) {
            return;
        }
        for (double r = 60; r <= 4000; r += 60) {
            for (int k = 0; k < 32; k++) {
                const double a = k * kPi / 16;
                const double x = extraction.x + std::cos(a) * r, y = extraction.y + std::sin(a) * r;
                if (ok(x, y)) {
                    extraction = {x, y};
                    return;
                }
            }
        }
    }
    // The spiral can miss the open ground or run out before it: take the nearest outdoor spot on the
    // reachable floor, first in this section and with the hover clearance, relaxing only as a last resort.
    Vec2 best{};
    double bestD = 1e18;
    auto scan = [&](double clear, bool sameStage) {
        bool found = false;
        for (double y = 300; y <= mapH - 300; y += 60) {
            for (double x = 300; x <= mapW - 300; x += 60) {
                if (sameStage && stageAt(x, y) != stage) {
                    continue;
                }
                if (!outdoor(zoneAt(x, y)) || nav.componentAt(x, y) != main || !enemyFree(x, y, clear)) {
                    continue;
                }
                const double dx = x - extraction.x, dy = y - extraction.y;
                const double d = dx * dx + dy * dy;
                if (d < bestD) {
                    bestD = d;
                    best = {x, y};
                    found = true;
                }
            }
        }
        return found;
    };
    if (scan(bal::HELI_SPOT_CLEAR, true) || scan(60.0, true) || scan(bal::HELI_SPOT_CLEAR, false)
            || scan(60.0, false)) {
        extraction = best;
    }
}

// A garrison in every section.
void Game::spawnStageEnemies() {
    enemies.clear();
    grenades.clear();
    itemDrops.clear();
    for (size_t i = 0; i < stages.size(); i++) {
        IRect a = stages[i].garrisonArea(compound);
        const int count = Stage::baseGarrison(a);
        spawnEnemies(garrisonCount(count), &a, static_cast<int>(i), true);
        stageStart[i] = garrisonCount(count);
    }
}

// The officer of each Goal::Hvt section (#97): one of its riflemen on the ground floor, picked from a key of the section
// (not the game's random numbers, so the rest of the map is the same with or without him), a little tougher than his
// men. A section with no one to pick goes back to a plain clear.
void Game::assignStageOfficers() {
    for (size_t i = 0; i < stages.size(); i++) {
        if (stages[i].goal != static_cast<uint8_t>(objective::Goal::Hvt)) {
            continue;
        }
        std::vector<Enemy*> pick;
        for (Enemy& e : enemies) {
            if (!e.dead && e.stage == static_cast<int>(i) && e.type == EnemyType::Rifleman && !e.heliborne) {
                pick.push_back(&e);
            }
        }
        if (pick.empty()) {
            stages[i].goal = static_cast<uint8_t>(objective::Goal::Clear);
            continue;
        }
        const IRect& a = stages[i].area;
        const uint64_t key = objective::mix(0x0ff1ceull ^ static_cast<uint64_t>(a.x * 7919 + a.y * 31 + a.width) ^ (i << 20));
        Enemy& officer = *pick[static_cast<size_t>(key % pick.size())];
        officer.hvt = true;
        officer.health *= bal::HVT_HEALTH_MULT;
        officer.maxHealth *= bal::HVT_HEALTH_MULT;
    }
}

const Enemy* Game::stageOfficer(int stage) const {
    for (const Enemy& e : enemies) {
        if (e.hvt && !e.dead && e.stage == stage) return &e;
    }
    for (const LevelData& l : levels) {
        for (const Enemy& e : l.enemies) {
            if (e.hvt && !e.dead && e.stage == stage) return &e;
        }
    }
    for (const Transit& t : transits) {
        if (t.enemy.hvt && !t.enemy.dead && t.enemy.stage == stage) return &t.enemy;
    }
    return nullptr;
}

bool Game::stageGoalMet(int stage) const {
    if (stage < 0 || stage >= static_cast<int>(stages.size())) {
        return false;
    }
    switch (static_cast<objective::Goal>(stages[static_cast<size_t>(stage)].goal)) {
        case objective::Goal::Hvt:
            return stageOfficer(stage) == nullptr;   // killed, or arrested after he gave up
        case objective::Goal::Data:
        case objective::Goal::Destroy: {
            bool found = false;
            for (const Objective& o : objectives_) {
                if (!o.primary || o.stage != stage) continue;
                if (!o.done) return false;
                found = true;
            }
            return found;
        }
        default:
            return false;
    }
}

std::string Game::stageLine(int stage) const {
    const Stage& s = stages[static_cast<size_t>(stage)];
    const objective::Goal g = static_cast<objective::Goal>(s.goal);
    std::string line = objective::goalLine(g, s.title);
    for (const Objective& o : objectives_) {
        if (!o.primary || o.stage != stage || o.done) {
            continue;
        }
        if (g == objective::Goal::Data && o.plant > 0) {
            line += "   " + std::to_string(static_cast<int>(100 * o.plant / bal::OBJ_DOWNLOAD_TIME)) + "%";
        } else if (g == objective::Goal::Destroy && o.fuse >= 0) {
            line += "   CHARGE " + std::to_string(static_cast<int>(std::ceil(std::max(0.0, o.fuse)))) + " s";
        }
    }
    return line;
}

// The mission's earnings reach the profile only here (#103): all of them on extraction, bal::KIA_PAYOUT_FRAC of them
// when killed in action; quitting or restarting mid-mission settles nothing, so nothing is paid.
void Game::settleMission(bool extracted) {
    if (mission_.paid >= 0) {
        return;
    }
    const int pot = mission_.moneyTotal();
    mission_.kia = !extracted;
    mission_.paid = extracted ? pot : static_cast<int>(std::lround(pot * bal::KIA_PAYOUT_FRAC));
    if (extracted) {
        const int grade = mission_.graded ? mission_.grade.grade : gradeNow().grade;
        const MapResult r = profile_.recordWin(mapName, difficulty_, static_cast<int>(aliveTime), grade, !mission_.raid,
                                               envResolved.time == env::NIGHT, envResolved.weather == env::STORM);
        mission_.firstClear = r.firstClear;
        mission_.newBestTime = r.newBestTime;
        mission_.newBestGrade = r.newBestGrade;
    }
    profile_.money += mission_.paid;
    requestProfileSave();
}

// The gate a sealed door is, when it is the current section's (the one you are in, still to be passed).
int Game::gateStage(int door) const {
    const int cur = currentStage();
    if (door < 0 || cur >= static_cast<int>(stages.size()) || stages[static_cast<size_t>(cur)].gate != door) {
        return -1;
    }
    return cur;
}

void Game::completeStage(int stage, bool overridden) {
    stageDone[static_cast<size_t>(stage)] = 1;
    const Stage& s = stages[static_cast<size_t>(stage)];
    // How it was passed (#99): unseen, without the alarm, or loud; the quieter, the bigger the bonus on its pay.
    const prog::StageStealth how = prog::stageStealth(raid_, mission_.detections - stageDetect0_, stageBodies_);
    // Passed by its goal (#97) rather than by the last of its garrison: say which, and pay for it (#868).
    const objective::Goal goal = static_cast<objective::Goal>(s.goal);
    const bool byGoal = !overridden && goal != objective::Goal::Clear && stageGoalMet(stage);
    const int goalPay = !byGoal                         ? 0
                        : goal == objective::Goal::Hvt  ? bal::STAGE_HVT_BONUS
                        : goal == objective::Goal::Data ? bal::STAGE_DATA_BONUS
                                                        : bal::STAGE_RELAY_BONUS;
    const int reward = earn(prog::MONEY_STAGES, bal::STAGE_PAY * (stage + 1) + goalPay + prog::stageStealthBonus(how));
    const std::string tag = std::string("  -  ") + prog::stageStealthName(how);
    addPoints(bal::XP_STAGE * (stage + 1));
    requestProfileSave();
    if (s.gate >= 0) {
        // The gate may be on the ground floor while we are upstairs somewhere.
        Door& d = curLevel == 0 ? doors[static_cast<size_t>(s.gate)] : levels[0].doors[static_cast<size_t>(s.gate)];
        d.sealed = false;   // unsealed and unlocked, but it stays shut until the player opens it
        d.locked = false;
    }
    const bool last = currentStage() >= static_cast<int>(stages.size());
    const char* head = overridden ? "GATE LOCK OVERRIDDEN"
                       : !byGoal  ? "STAGE CLEARED"
                       : goal == objective::Goal::Hvt  ? "OFFICER DOWN"
                       : goal == objective::Goal::Data ? "DATA DOWNLOADED"
                                                       : "RELAY DESTROYED";
    banner = last ? (byGoal ? std::string(head) : std::string("ALL CLEAR")) + tag + (options.calledExtraction ? "  -  CALL EXTRACTION ON THE RADIO   +$" : "  -  FOLLOW THE CYAN MARKER TO THE EXTRACTION   +$") + std::to_string(reward)
                  : std::string(head) + tag + "  -  OPEN THE GATE TO CONTINUE   +$"
                    + std::to_string(reward);
    bannerRadio = last ? (options.calledExtraction ? "RADIO: AREA CLEAR. CALL EXTRACTION WHEN YOU ARE READY." : "RADIO: AREA CLEAR. EXTRACTION IS ON YOUR GPS.") : overridden ? "RADIO: GATE IS OPEN. THEY NEVER KNEW YOU WERE THERE." : byGoal ? "RADIO: GOOD WORK. THE GATE IS OPEN." : "RADIO: SECTION CLEAR. THE GATE IS OPEN.";
    if (!last && stage + 1 < static_cast<int>(stages.size()) && stages[static_cast<size_t>(stage) + 1].goal != 0) {
        bannerRadio += " NEXT: " + stageLine(stage + 1) + ".";   // the next section's job, on the radio
    }
    if (last && contractOpen()) {
        banner += "   CONTRACT +$" + std::to_string(earn(prog::MONEY_OBJECTIVE, bal::CONTRACT_REWARD));
    }
    bannerT = 5.0;
    music_.calm();   // the fight is over: the score settles at once, under a resolving cue (#174)
    audio.playStinger(music::STING_CLEAR, static_cast<float>(bal::MUSIC_STING_VOL));
    if (audio.valid(sfx.stageClear)) {
        playLocal(sfx.stageClear, 0.55);
    } else {
        audio.playTone(660, 120, 0.2, 0, audiomix::CH_UI);
        audio.playTone(880, 160, 0.2, 130, audiomix::CH_UI);
        audio.playTone(1320, 220, 0.2, 280, audiomix::CH_UI);
    }
}

bool Game::contractOpen() const {
    switch (static_cast<objective::Contract>(contract_)) {
        case objective::Contract::Swift: return aliveTime <= contractPar();
        case objective::Contract::Quiet: return !mission_.raid && mission_.detections == 0;
        default: return false;
    }
}

void Game::updateStages(double dt) {
    if (stages.empty()) {
        return;
    }
    bannerT = std::max(0.0, bannerT - dt);
    // #869: in order, the current section only. A later one whose men or target are already gone (a blast over the
    // wall) waits its turn, then completes.
    for (int i = currentStage(); i < static_cast<int>(stages.size()); i = currentStage()) {
        // Its garrison gone, or its goal done (#97): either opens the gate.
        // #773: a stage that started with no garrison (garrisonCount rounded it to 0) is cleared once nobody is in it,
        // instead of never: its gate stayed sealed for good. With enemies switched off (the test and screenshot
        // harnesses only) the gates stay as they are, sealed until a goal or a test opens them.
        const bool garrisoned = stageStart[static_cast<size_t>(i)] > 0 || options.enemies;
        if (!((garrisoned && stageEnemiesLeft(i) == 0) || stageGoalMet(i))) {
            break;
        }
        completeStage(i);
    }
    // In a section past a cleared one's gate for the first time: a checkpoint (#77).
    if (curLevel == 0 && player.health > 0 && !missionDone && difficulty::checkpoints(difficulty_)) {
        const int at = stageAt(player.x, player.y);
        if (at > checkpoint_.stage && at <= currentStage()) {
            takeCheckpoint(at);
        }
    }
    const bool atExtraction = !missionDone && currentStage() >= static_cast<int>(stages.size()) && curLevel == 0
        && player.health > 0 && extractionReached();
    if (!atExtraction) {
        boardT_ = 0;   // stepping out starts it over
    } else if (sinceHurt >= bal::EXTRACT_HURT_PAUSE) {
        boardT_ += dt;   // (a hit holds it a moment)
    }
    if (atExtraction && boardT_ >= bal::EXTRACT_HOLD) {
        missionDone = true;
        bankIntel();
        const int reward = 500;
        earn(prog::MONEY_EXTRACT, reward);
        addPoints(bal::XP_EXTRACT);
        if (!mission_.raid) {
            addPoints(bal::XP_GHOST);   // in and out without the alarm
            mission_.ghost = true;
        }
        // The grade is fixed now (the clock and the shot counts keep running until the debrief), its bonus paid.
        const prog::MissionGrade grade = gradeNow();
        mission_.graded = true;
        mission_.grade = grade;
        const int bonus = prog::gradeBonus(grade.grade);
        earn(prog::MONEY_GRADE, bonus);
        settleMission(true);   // out alive: the whole pot is paid
        endT_ = 0;
        requestProfileSave();
        banner = "MISSION COMPLETE   +$" + std::to_string(mission_.paid);
        bannerRadio = "RADIO: YOU'RE OUT. MISSION COMPLETE.";
        bannerT = 9.0;
        if (audio.valid(sfx.stageClear)) {
            playLocal(sfx.stageClear, 0.7, 1.12);   // the stage jingle, a little higher for the whole mission
        } else {
            audio.playTone(523, 160, 0.22, 0, audiomix::CH_UI);
            audio.playTone(659, 160, 0.22, 170, audiomix::CH_UI);
            audio.playTone(784, 160, 0.22, 340, audiomix::CH_UI);
            audio.playTone(1046, 320, 0.22, 510, audiomix::CH_UI);
        }
    }
}

// The pause screen's conditions line (#127): the classic HUD no longer shows these numbers all the time.
std::string Game::conditionsText() const {
    const int sight = static_cast<int>(std::round(envLook.sight * 100));
    const int hear = static_cast<int>(std::round(env::hearingRadiusFactor(noiseFloorRise()) * 100));
    return std::string(env::timeName(envResolved.time)) + " / " + env::weatherName(envResolved.weather) + "   -   ENEMY SIGHT "
            + std::to_string(sight) + "%   HEARING " + std::to_string(hear) + "%";
}

void Game::takeCheckpoint(int stage) {
    Checkpoint& cp = checkpoint_;
    cp.stage = stage;
    cp.player = player;
    cp.mission = mission_;
    cp.kills = kills;
    cp.shotsFired = shotsFired;
    cp.shotsHit = shotsHit;
    cp.aliveTime = aliveTime;
    cp.money = profile_.money;
    cp.xp = profile_.xp;
    cp.nvgCharge = nvgCharge;
    cp.objectives = objectives_;
    shootMsg("CHECKPOINT");
}

// Back to the checkpoint after a death: the same map built again from the same numbers, the sections before it done
// and empty, you where you stood with the kit you had, and the mission's money, experience and numbers put back as
// they were then (the K.I.A. payout and anything earned since are taken back, so nothing is paid twice).
bool Game::retryFromCheckpoint() {
    if (checkpoint_.stage <= 0 || stages.empty()) {
        return false;
    }
    const Checkpoint cp = checkpoint_;
    const int chosen = options.layout;
    rand = levelRand_;
    loadLevel(levelLayoutArg_);
    options.layout = chosen;
    if (cp.stage >= static_cast<int>(stages.size())) {
        return false;   // (not the same operation: cannot happen with the same numbers)
    }
    auto behind = [&](const Enemy& e) { return e.stage >= 0 && e.stage < cp.stage; };
    enemies.erase(std::remove_if(enemies.begin(), enemies.end(), behind), enemies.end());
    for (LevelData& l : levels) {
        l.enemies.erase(std::remove_if(l.enemies.begin(), l.enemies.end(), behind), l.enemies.end());
    }
    for (int s = 0; s < cp.stage; s++) {
        stageDone[static_cast<size_t>(s)] = 1;
        const int gate = stages[static_cast<size_t>(s)].gate;
        if (gate >= 0 && gate < static_cast<int>(doors.size())) {
            doors[static_cast<size_t>(gate)].sealed = false;
            doors[static_cast<size_t>(gate)].locked = false;
        }
    }
    checkpoint_ = cp;
    const Player& k = cp.player;
    placePlayerAtSpawn({k.x, k.y});
    player.angle = k.angle;
    player.health = k.health;
    player.weapon = k.weapon;
    player.backpack = k.backpack;
    player.medkits = k.medkits;
    player.laserOn = k.laserOn;
    player.flashOn = k.flashOn;
    player.score = k.score;
    for (int s = 0; s < 2; s++) {
        player.mag[s] = k.mag[s];
        player.reserve[s] = k.reserve[s];
        player.magsHeld[s] = k.magsHeld[s];
        player.loose[s] = k.loose[s];
        player.boxes[s] = k.boxes[s];
        player.fireMode[s] = k.fireMode[s];
    }
    for (int t = 0; t < loadout::UTIL_COUNT; t++) {
        player.util[t] = k.util[t];
    }
    for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
        player.utilSlot[i] = k.utilSlot[i];
    }
    player.utilHeld = -1;
    player.utilSel = k.utilSel;
    // #842: there is no resupply on the map, so a retry has a floor under it; a dry, bleeding checkpoint is a soft lock.
    player.health = std::max(player.health, bal::RETRY_MIN_HEALTH);
    player.medkits = std::max(player.medkits, bal::RETRY_MIN_MEDKITS);
    for (int s = 0; s < 2; s++) {
        player.reserve[s] = std::max(player.reserve[s], bal::RETRY_MIN_MAGS * slotDef[s].magSize);
        player.magsHeld[s] = std::max(player.magsHeld[s], bal::RETRY_MIN_MAGS);
    }
    nvgCharge = cp.nvgCharge;
    mission_ = cp.mission;
    resetAlert();   // Start quiet with the checkpoint’s detection count.
    kills = cp.kills;
    shotsFired = cp.shotsFired;
    shotsHit = cp.shotsHit;
    aliveTime = cp.aliveTime;
    profile_.money = cp.money;
    profile_.xp = cp.xp;
    objectives_ = cp.objectives;
    requestProfileSave();
    banner = "BACK AT THE CHECKPOINT";
    bannerRadio = "RADIO: BACK AT THE CHECKPOINT. TRY IT AGAIN.";
    bannerT = 3.0;
    return true;
}

// Under the weather chip: where you are in the operation and what to do next, plus a banner on big moments.
std::string Game::objectiveText() const {
    if (stages.empty()) {
        return {};
    }
    const int cur = currentStage();
    std::string text;
    if (missionDone) {
        text = "MISSION COMPLETE";
    } else if (boardT_ > 0) {
        text = "EXTRACTING   " + std::to_string(static_cast<int>(std::ceil(bal::EXTRACT_HOLD - boardT_))) + " s   STAY HERE";
    } else if (cur >= static_cast<int>(stages.size())) {
        const int d = static_cast<int>(std::hypot(player.x - extraction.x, player.y - extraction.y) / 43.0);
        if (curLevel != 0) {
            text = "GO BACK TO THE GROUND FLOOR, THEN TO THE EXTRACTION";
        } else if (!options.calledExtraction) {
            text = "REACH THE EXTRACTION   " + std::to_string(d) + " m";
        } else if (extract_ == Extract::Idle) {
            text = "CALL EXTRACTION ON THE RADIO   LZ " + std::to_string(d) + " m";
        } else if (extract_ == Extract::Called) {
            text = "EXTRACTION IN " + std::to_string(static_cast<int>(std::ceil(std::max(0.0, extractT_)))) + " s   HOLD THE LZ   " + std::to_string(d) + " m";
        } else if (heli_.phase == Game::Heli::Phase::Leaving) {
            text = "THE BIRD IS LEAVING";
        } else if (heli_.landed()) {
            text = "GET TO THE HELICOPTER   " + std::to_string(d) + " m   LEAVES IN " + std::to_string(static_cast<int>(std::ceil(std::max(0.0, bal::EXTRACT_WAIT - heli_.t)))) + " s";
        } else {
            text = "GET TO THE LZ   " + std::to_string(d) + " m   THE BIRD IS COMING IN";
        }
    } else {
        // (#867) A helicopter that has not flown in yet is announced, not counted as men you could go and find.
        const int waiting = heli_.phase == Game::Heli::Phase::Waiting ? heliPending(cur) : 0;
        text = (stages.size() > 1 ? "STAGE " + std::to_string(cur + 1) + "/" + std::to_string(stages.size()) + "   " : std::string())
                + stageLine(cur) + "   (" + std::to_string(stageEnemiesLeft(cur) - waiting) + " LEFT)" + (waiting > 0 ? "   REINFORCEMENTS INBOUND" : "");
    }
    if (!missionDone) {
        text += objectiveSuffix();
    }
    return text;
}


// When three or fewer soldiers are left in the current section they are picked out with a pulsing
// marker and their distance, visible through walls; one off screen gets an arrow at the screen edge.
// The last soldiers of a section, wherever they are: this floor, another floor (or on the stairs between two), with
// which way they are from here.
std::vector<Game::LastMark> Game::lastEnemyMarks(int cur) const {
    std::vector<LastMark> marks;
    for (const Enemy& enemy : enemies) {
        if (!enemy.dead && enemy.stage == cur) {
            marks.push_back({enemy.x, enemy.y, 0});
        }
    }
    auto dzOf = [&](int li) {
        const int k = li >= 0 && li < static_cast<int>(levels.size()) ? levels[static_cast<size_t>(li)].kind : 0;
        return li == curLevel ? 0 : k > levelKind ? 1 : k < levelKind ? -1 : 0;
    };
    for (size_t li = 0; li < levels.size(); li++) {
        if (static_cast<int>(li) == curLevel) {
            continue;
        }
        for (const Enemy& enemy : levels[li].enemies) {
            if (!enemy.dead && enemy.stage == cur) {
                marks.push_back({enemy.x, enemy.y, dzOf(static_cast<int>(li))});
            }
        }
    }
    for (const Transit& t : transits) {
        if (!t.enemy.dead && t.enemy.stage == cur) {
            marks.push_back({t.arrive.x, t.arrive.y, dzOf(t.toLevel)});
        }
    }
    // Still aboard the reinforcement helicopter or on its ropes (heliPending): at the heli or the rope's foot, on
    // the ground floor's map. While it is still waiting to fly in it has no place on the map yet.
    if (heliPending(cur) > 0 && heli_.phase != Heli::Phase::Waiting) {
        for (int i = 0; i < heli_.cargo; i++) {
            marks.push_back({heli_.x, heli_.y, dzOf(0)});
        }
        for (const Heli::Roper& r : heli_.ropers) {
            marks.push_back({r.ground.x, r.ground.y, dzOf(0)});
        }
    }
    return marks;
}


prog::MissionGrade Game::gradeNow() const {
    prog::GradeInput in;
    in.won = missionDone;
    in.detections = mission_.detections;
    in.raid = mission_.raid;
    in.kills = kills;
    in.headshots = mission_.headshots;
    in.undetectedKills = mission_.undetectedKills;
    in.shotsFired = shotsFired;
    in.shotsHit = shotsHit;
    in.time = aliveTime;
    in.executions = mission_.executions;
    return prog::gradeMission(in);
}

Game::Debrief Game::debrief() const {
    Debrief d;
    d.won = missionDone;
    d.map = mapName;
    d.cause = deathCause;
    d.env = envResolved;
    d.time = aliveTime;
    d.kills = kills;
    d.shotsFired = shotsFired;
    d.shotsHit = shotsHit;
    d.mission = mission_;
    d.grade = gradeNow();
    if (mission_.graded && d.won) {
        d.grade = mission_.grade;   // as it was when you got out
    }
    d.xpAfter = profile_.xp;
    return d;
}

void Game::forceMissionEnd(bool won) {
    if (won) {
        missionDone = true;
        endT_ = bal::DEBRIEF_DELAY_WIN;
    } else {
        player.health = 0;
        if (deathCause.empty()) {
            deathCause = "KILLED IN ACTION";
        }
        endT_ = bal::DEBRIEF_DELAY_DEAD;
    }
}

void Game::demoDebriefForShot(bool won) {
    kills = 9;
    shotsFired = 142;
    shotsHit = 71;
    aliveTime = 12 * 60 + 34;
    mission_.headshots = 4;
    mission_.undetectedKills = 3;
    mission_.detections = won ? 2 : 6;
    mission_.raid = !won;
    mission_.money[prog::MONEY_KILLS] = 9 * bal::REWARD_KILL + 4 * bal::REWARD_HEADSHOT + 3 * bal::REWARD_UNDETECTED;
    mission_.money[prog::MONEY_STAGES] = won ? 150 + 300 + 450 : 150;
    mission_.money[prog::MONEY_EXTRACT] = won ? 500 : 0;
    mission_.ghost = won;
    addPoints(9 * bal::XP_KILL + 4 * bal::XP_HEADSHOT + 3 * bal::XP_UNDETECTED
              + (won ? bal::XP_STAGE * 6 + bal::XP_EXTRACT + bal::XP_GHOST : bal::XP_STAGE));
    if (!won) {
        deathCause = "SHOT BY A RIFLEMAN";
    }
    forceMissionEnd(won);
    mission_.money[prog::MONEY_GRADE] = prog::gradeBonus(gradeNow().grade);
    settleMission(won);   // (what the report says was paid)
}

// ============================================================
// FIRST-RUN TIPS (#94)
// ============================================================
//
// A tip comes up the first time its moment does (the start of the first mission, a sealed gate, an empty magazine,
// being seen, ...), once ever: the profile records each one shown. Real play only (GameOptions::hints).

void Game::queueHint(int hint) {
    if (!options.hints || hint < 0 || hint >= hints::COUNT || (profile_.hintsSeen & hints::bit(static_cast<hints::Hint>(hint)))
        || hint == hintNow_ || std::find(hintQueue_.begin(), hintQueue_.end(), hint) != hintQueue_.end()) {
        return;
    }
    hintQueue_.push_back(hint);
}

void Game::updateHints(double dt) {
    if (!options.hints) {
        return;
    }
    hintT_ = std::max(0.0, hintT_ - dt);
    if (hintNow_ >= 0 && hintT_ <= bal::HINT_TIME - bal::HINT_SEEN_AFTER) {
        // Seen only once it has been up a moment: quitting before then brings it back next run (#876).
        const uint32_t bit = hints::bit(static_cast<hints::Hint>(hintNow_));
        if (!(profile_.hintsSeen & bit)) {
            profile_.hintsSeen |= bit;
            requestProfileSave();
        }
    }
    if (hintT_ <= 0) {
        hintNow_ = -1;
    }
    if (player.health > 0 && !missionDone) {
        if (aliveTime >= bal::HINT_FIRST_AT) {
            queueHint(hints::START);
            queueHint(hints::GPS);
            if (!settings_.classicHud()) {
                queueHint(hints::HUD);
            }
            bool utility = false;
            for (int i = 0; i < bal::UTIL_EQUIP_SLOTS; i++) {
                utility = utility || player.utilSlot[i] >= 0;
            }
            if (utility) {
                queueHint(hints::UTILITY);
            }
        }
        if (curLevel == 0) {
            for (const Stage& st : stages) {
                if (st.gate >= 0 && st.gate < static_cast<int>(doors.size()) && doors[static_cast<size_t>(st.gate)].sealed) {
                    const IRect r = doors[static_cast<size_t>(st.gate)].rect();
                    if (std::hypot(r.x + r.width / 2.0 - player.x, r.y + r.height / 2.0 - player.y) < bal::HINT_GATE_RANGE) {
                        queueHint(hints::GATE);
                    }
                }
            }
        }
        if (!meleeEquipped && !medEquipped && player.mag[player.weapon] == 0) {
            queueHint(hints::EMPTY);
        }
        if (mission_.detections > 0) {
            queueHint(hints::SPOTTED);
        }
        if (player.health < 50 && player.medkits > 0) {
            queueHint(hints::HURT);
        }
    }
    if (hintNow_ < 0 && !hintQueue_.empty()) {
        // The next one; it is marked seen only after HINT_SEEN_AFTER seconds up (#876).
        hintNow_ = hintQueue_.front();
        hintQueue_.erase(hintQueue_.begin());
        hintT_ = bal::HINT_TIME;
    }
}
