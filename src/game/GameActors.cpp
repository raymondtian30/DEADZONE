#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

const char* tacticName(Tactic t) {
    switch (t) {
        case Tactic::Patrol: return "PATROL";
        case Tactic::Guard: return "GUARD";
        case Tactic::Investigate: return "INVESTIGATE";
        case Tactic::Pursue: return "PURSUE";
        case Tactic::Search: return "SEARCH";
        case Tactic::Assault: return "ASSAULT";
        case Tactic::Cover: return "COVER";
        case Tactic::Flank: return "FLANK";
        case Tactic::Ambush: return "AMBUSH";
        case Tactic::Flee: return "FLEE";
    }
    return "";
}

namespace {

double dist(Vec2 a, Vec2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

double angleTo(const Enemy& e, Vec2 p) {
    return std::atan2(p.y - e.y, p.x - e.x);
}

} // namespace

// ============================================================
// SETUP
// ============================================================

void Game::spawnEnemyPatrols() {
    for (Enemy& e : enemies) {
        if (e.civilian) {
            continue;
        }
        if (e.posted()) {
            setupPost(e);   // a machine gunner at his nest or a sniper at his spot
            continue;
        }
        e.post = {e.x, e.y};
        e.patrol.clear();
        if (e.personality == bal::Personality::Sentry) {
            // Face the longest open view from the post.
            double bestLen = -1;
            for (int k = 0; k < 8; k++) {
                double a = k * kPi / 4;
                RayHit hit = raycast(e.x, e.y, a, 2500, 0.5);
                if (hit.dist > bestLen) {
                    bestLen = hit.dist;
                    e.postFacing = a;
                }
            }
            e.facing = e.postFacing;
            e.tactic = Tactic::Guard;
            continue;
        }
        e.patrol.push_back(e.post);
        for (int k = 0; k < 3; k++) {
            Vec2 p;
            if (randomReachableNear(e.post, 250, 800, p)) {
                e.patrol.push_back(p);
            }
        }
        e.patrolIdx = 0;
        e.tactic = Tactic::Patrol;
    }
}

// ============================================================
// FRAME UPDATE
// ============================================================

void Game::updateEnemies(double dt) {
    pathBudget = bal::PATHS_PER_FRAME;
    spawnGraceT = std::max(0.0, spawnGraceT - dt);
    intimidateCd = std::max(0.0, intimidateCd - dt);
    voiceGlobalCd = std::max(0.0, voiceGlobalCd - dt);
    voiceLimiter.update(dt);
    stepWindowT -= dt;
    if (stepWindowT <= 0) {
        stepWindowT = bal::STEP_WINDOW;
        stepsInWindow = 0;
    }

    simulateEnemies(dt);
}

// The soldiers' own thinking for one floor (the one swapped into Game's members): hearing, radio, squads, sight,
// movement, shooting. Floors the player is not on run this too (simulateOtherFloors), with offFloorSim set.
void Game::simulateEnemies(double dt) {
    processSoundEvents(dt);
    updateRadio(dt);
    squadT -= dt;
    if (squadT <= 0) {
        updateSquad(dt);
        squadT = bal::SQUAD_INTERVAL;
    }

    for (Enemy& e : enemies) {
        if (e.dead) {
            continue;
        }
        e.flash = std::max(0.0, e.flash - dt);
        e.muzzleT = std::max(0.0, e.muzzleT - dt);
        e.voiceCd -= dt;
        e.radioCd -= dt;
        e.heardAge += dt;
        e.lkpAge += dt;
        e.tacticT += dt;
        e.roleT += dt;
        e.markerT += dt;
        e.lostSightT += dt;
        e.waitT -= dt;
        e.repositionT -= dt;
        e.blindT = std::max(0.0, e.blindT - dt);
        e.headShakeT = std::max(0.0, e.headShakeT - dt);
        if (e.surrendered) {
            e.surrenderT -= dt;
            e.vx = e.vy = 0;
            if (e.wasCivilian && e.surrenderT <= 0) {
                updateKneeling(e, dt);
                continue;
            }
            e.facing = std::atan2(player.y - e.y, player.x - e.x);
            continue;
        }
        if (e.civilian) {
            updateCivilian(e, dt);
            continue;
        }

        const AwareState before = e.aw.state;
        perceive(e, dt);
        e.aw.update(dt);
        if (e.aw.state > before) {
            onEnemyStateRaised(e, before);
        } else if (e.aw.state < before) {
            e.thinkT = 0;
            e.shownState = e.aw.state;
            e.markerT = 0;
        }

        e.thinkT -= dt;
        if (e.thinkT <= 0) {
            think(e);
            e.thinkT = bal::THINK_INTERVAL * (0.8 + rand.nextDouble() * 0.4);
        }
        moveEnemy(e, dt);
        updateFacing(e, dt);
        enemyWeapon(e, dt);
        enemyAudio(e, dt);
        e.raise = e.aw.atLeast(AwareState::Alert) ? 1 : 0;
    }
    spotBodies();
}

void Game::scareCivilian(Enemy& e, double t) {
    e.panicT = std::max(e.panicT, t);
    e.dangerT = std::max(e.dangerT, t);
}

// Bystanders wander near where they were found, and bolt when shots ring out or a gun is pointed at them.
// They only ever turn hostile by getting to a loose gun (one a dead soldier dropped) within a few metres.
void Game::updateCivilian(Enemy& e, double dt) {
    e.panicT = std::max(0.0, e.panicT - dt);
    e.dangerT = std::min(e.panicT, std::max(0.0, e.dangerT - dt));
    const Vec2 p{player.x, player.y};
    const double d = std::hypot(p.x - e.x, p.y - e.y);
    // People in a section the player has not reached yet go about their day: they neither notice nor react.
    const bool awake = !dormant(e);
    const bool sees = awake && d < 1300 && player.health > 0 && sightLos(e.x, e.y, p.x, p.y);
    const bool shooting = awake && meterPeak > 100 && d < 1600;
    const bool aimedAt = sees && ads01 > 0.5 && d < 600
            && std::fabs(normAng(std::atan2(e.y - player.y, e.x - player.x) - player.angle)) < 0.2;
    if (shooting) {
        scareCivilian(e, 7.0);
    } else if (aimedAt) {
        e.panicT = std::max(e.panicT, 7.0);   // a gun pointed at them: they run, but that alone never makes them hostile
    }
    // A bystander who has actually run from real danger for a moment is hostile from then on (shooting them is a
    // kill). The round that hits them never counts: it lands before they have had time to run, and one who was hit
    // while innocent stays innocent.
    if (e.dangerT > 0 && !e.hurtInnocent && !e.fledShout) {
        e.fledT += dt;
        if (e.fledT >= bal::CIVILIAN_FLEE_HOSTILE_TIME) {
            e.fledShout = true;
        }
    }
    if (awake && !e.gunShy) {
        // The nearest loose gun in reach: walk to it, and pick it up on arrival.
        size_t best = gunDrops.size();
        double bd = bal::CIVILIAN_GUN_RANGE;
        for (size_t i = 0; i < gunDrops.size(); i++) {
            const double gd = std::hypot(gunDrops[i].x - e.x, gunDrops[i].y - e.y);
            if (gd < bd && los(e.x, e.y, gunDrops[i].x, gunDrops[i].y)) {
                bd = gd;
                best = i;
            }
        }
        if (best < gunDrops.size()) {
            if (bd < bal::GUN_PICKUP_RADIUS) {
                gunDrops.erase(gunDrops.begin() + static_cast<std::ptrdiff_t>(best));
                armCivilian(e);
                return;
            }
            setGoal(e, {gunDrops[best].x, gunDrops[best].y}, 4);
            e.waitT = 0.5;
            moveEnemy(e, dt);
            updateFacing(e, dt);
            return;
        }
    }
    if (e.panicT > 0) {
        if (!e.hasGoal || e.waitT <= 0) {
            const double ax = (e.x - p.x) / std::max(1.0, d), ay = (e.y - p.y) / std::max(1.0, d);
            Vec2 away;
            if (randomReachableNear({e.x + ax * 520, e.y + ay * 520}, 0, 220, away, 10)) {
                setGoal(e, away, 4);
            }
            e.waitT = 1.2;
        }
    } else if (!e.hasGoal && e.waitT <= 0) {
        Vec2 w;
        if (randomReachableNear(e.post, 80, 650, w)) {
            setGoal(e, w, 2);
        }
        e.waitT = 2.0 + rand.nextDouble() * 4.0;
    }
    moveEnemy(e, dt);
    updateFacing(e, dt);
}

// A bystander kneeling with hands on head. They stay put while the player is near or in view; once the player
// has been gone a few seconds they decide once: if a loose gun is in reach and the dice say so they get up and
// go for it (updateCivilian does the walking and arming), otherwise they stand and are bystanders again.
void Game::updateKneeling(Enemy& e, double dt) {
    e.surrenderT = 0;
    const double d = std::hypot(player.x - e.x, player.y - e.y);
    const bool inArea = player.health > 0 && !offFloorSim && (d < bal::KNEEL_AREA_RADIUS || los(e.x, e.y, player.x, player.y));
    if (inArea) {
        e.kneelAwayT = 0;
        if (player.health > 0) {
            e.facing = std::atan2(player.y - e.y, player.x - e.x);
        }
        return;
    }
    e.kneelAwayT += dt;
    if (e.kneelAwayT < bal::KNEEL_AWAY_TIME) {
        return;
    }
    bool gunNear = false;
    for (const GunDrop& gd : gunDrops) {
        gunNear = gunNear || (std::hypot(gd.x - e.x, gd.y - e.y) < bal::CIVILIAN_GUN_RANGE && los(e.x, e.y, gd.x, gd.y));
    }
    const bool wantsGun = rand.nextDouble() < bal::KNEEL_ARM_CHANCE && gunNear;
    e.surrendered = false;
    e.civilian = true;
    e.kneelAwayT = 0;
    e.gunShy = !wantsGun;
    e.waitT = 0;
}

// ============================================================
// THE ALERT BAR
// ============================================================
//
// One bar for the whole garrison. Gunfire and blasts near soldiers, bodies they find and fights they are in fill it;
// after ALERT_COOLDOWN seconds of quiet it drains. Only a full bar turns stealth into a raid, and only a raid calls
// the reinforcement helicopter (updateHeli). A raid lasts until the next stage (or round) starts the bar over.

Game::CompoundState Game::compoundState() const {
    CompoundState st;
    st.raiding = raid_;
    st.suspicion = raid_ ? 1.0 : std::max(0.0, std::min(1.0, alertBar_));
    return st;
}

void Game::resetAlert() {
    alertBar_ = 0;
    alertQuietT_ = 0;
    raid_ = false;
    alertStage_ = stages.empty() ? -1 : currentStage();
}

void Game::addAlert(double amount) {
    if (amount <= 0) {
        return;
    }
    alertQuietT_ = 0;
    alertBar_ = std::min(1.0, alertBar_ + amount);
    if (alertBar_ >= 1.0) {
        raid_ = true;
    }
}

void Game::alertNoise(double x, double y, double amount, double radius) {
    double nearest = 1e18;
    for (Enemy& e : enemies) {
        if (e.dead || e.civilian || e.surrendered || dormant(e)) {
            continue;
        }
        const double d = std::hypot(e.x - x, e.y - y);
        if (d > radius) {
            continue;
        }
        nearest = std::min(nearest, d);
        // Heard it: alert, and off to where it came from (placed less precisely the farther off it was).
        const AwareState before = e.aw.state;
        const double err = 25 + d * 0.12;
        const double a = rand.nextDouble() * kPi * 2;
        e.prevHeardPos = e.heardPos;
        e.heardPos = {x + std::cos(a) * err * rand.nextDouble(), y + std::sin(a) * err * rand.nextDouble()};
        e.hasHeard = true;
        e.heardAge = 0;
        e.aw.alarm();
        if (e.aw.state > before) {
            onEnemyStateRaised(e, before);
        } else {
            e.thinkT = 0;   // retarget the search
        }
    }
    if (nearest <= radius) {
        addAlert(amount * (1.0 - nearest / radius));
    }
}

void Game::updateAlert(double dt) {
    const int stage = stages.empty() ? -1 : currentStage();
    if (stage != alertStage_) {
        resetAlert();   // a new section: its garrison has not heard any of it
    }
    // A soldier fighting you is the loudest alarm of all.
    for (const Enemy& e : enemies) {
        if (!e.dead && !e.civilian && !e.surrendered && !dormant(e) && e.aw.state == AwareState::Combat) {
            addAlert(bal::ALERT_SEEN_RATE * dt);
            break;
        }
    }
    if (raid_) {
        alertBar_ = 1.0;
        return;
    }
    alertQuietT_ += dt;
    if (alertQuietT_ > bal::ALERT_COOLDOWN) {
        alertBar_ = std::max(0.0, alertBar_ - bal::ALERT_DECAY * dt);
    }
}

// A body nobody has found yet, in a soldier's view cone, range and line of sight: he calls it out, turns alert and
// goes to look, and the bar jumps by ALERT_BODY_FOUND. Each body is found once.
void Game::spotBodies() {
    for (Enemy& body : enemies) {
        if (!body.dead || body.bodyFound) {
            continue;
        }
        for (Enemy& o : enemies) {
            if (o.dead || o.civilian || o.surrendered || dormant(o) || o.blindT > 0) {
                continue;
            }
            const double dx = body.x - o.x, dy = body.y - o.y;
            const double d = std::hypot(dx, dy);
            if (d > bal::BODY_SPOT_RANGE * envLook.sight) {
                continue;
            }
            const double fovDeg = o.aw.state == AwareState::Unaware ? bal::FOV_UNAWARE_DEG
                    : o.aw.state == AwareState::Suspicious ? bal::FOV_SUSPICIOUS_DEG
                    : bal::FOV_ALERT_DEG;
            const double rel = std::fabs(normAng(std::atan2(dy, dx) - o.facing));
            if ((rel >= toRadians(fovDeg) / 2 && d >= bal::NEAR_SENSE) || !sightLos(o.x, o.y, body.x, body.y, 0.2)) {
                continue;
            }
            body.bodyFound = true;
            enemyVoice(o, Voice::Medic);
            const AwareState before = o.aw.state;
            o.aw.alarm();
            o.hasHeard = true;
            o.prevHeardPos = o.heardPos;
            o.heardPos = {body.x, body.y};
            o.heardAge = 0;
            if (o.aw.state > before) {
                onEnemyStateRaised(o, before);
            } else {
                o.thinkT = 0;
            }
            addAlert(bal::ALERT_BODY_FOUND);
            break;
        }
    }
}

// The intimidate key: shout at whoever the crosshair is on. Anyone unaware, suspicious or merely a
// bystander drops what they hold and puts their hands up (and is gone a moment later, for a few points); a
// soldier who is already alert opens fire instead. The shout is loud enough for others nearby to hear.

const Enemy* Game::intimidateTarget() const {
    const Vec2 eyePos = eye();
    const Enemy* target = nullptr;
    double best = 1e18;
    for (const Enemy& e : enemies) {
        if (e.dead || e.surrendered) {
            continue;
        }
        const double d = std::hypot(e.x - eyePos.x, e.y - eyePos.y);
        if (d > bal::INTIMIDATE_RANGE) {
            continue;
        }
        const double off = std::fabs(normAng(std::atan2(e.y - eyePos.y, e.x - eyePos.x) - player.angle));
        if (off > std::atan2(30.0, std::max(1.0, d)) + 0.1 || !los(eyePos.x, eyePos.y, e.x, e.y)) {
            continue;
        }
        if (d < best) {
            best = d;
            target = &e;
        }
    }
    return target;
}

void Game::intimidate() {
    if (player.health <= 0 || intimidateCd > 0 || player.holstered) {
        return;
    }
    intimidateCd = bal::INTIMIDATE_COOLDOWN;
    Enemy* target = const_cast<Enemy*>(intimidateTarget());
    intimidateHints = 400;   // they know the key now
    playerNoise(bal::INTIMIDATE_NOISE, sound::Category::Voice, "SHOUTING");
    if (target == nullptr) {
        return;   // no captions: nobody answered, and that is all there is to see
    }
    Enemy& e = *target;
    const bool alert = !e.civilian && e.aw.atLeast(AwareState::Alert);
    // Not everyone gives up: an alert soldier never does, anyone else only half the time (a bystander who already
    // ran from a shout, less often).
    const double chance = e.fledShout ? bal::FLED_SURRENDER_CHANCE : bal::SURRENDER_CHANCE;
    if (alert || rand.nextDouble() >= chance) {
        if (e.civilian) {
            // A bystander who will not put their hands up runs, and is hostile from then on, whatever happens:
            // shooting them is a kill, not a civilian casualty. Shouting again may still make them give up.
            scareCivilian(e, 6.0);   // hostile once they have run a moment (updateCivilian)
            e.waitT = 0;
            return;
        }
        const AwareState before = e.aw.state;
        e.aw.alarm();
        e.headShakeT = bal::HEAD_SHAKE_TIME;
        e.reaction = bal::HEAD_SHAKE_TIME;
        e.hasLkp = true;
        e.lkp = {player.x, player.y};
        e.lkpAge = 0;
        if (!alert && rand.nextDouble() < bal::REFUSE_RUN_CHANCE) {
            // He runs, and calls for backup on the way.
            setTactic(e, Tactic::Flee);
            e.radioCd = 0;
            radioReport(e);
        } else {
            setTactic(e, Tactic::Assault);   // he shakes his head (no) and opens fire
        }
        if (e.aw.state > before) {
            onEnemyStateRaised(e, before);
        }
        return;
    }
    const bool innocent = e.civilian && !e.fledShout;   // one who ran gives up like a soldier: points, then gone
    e.surrendered = true;
    e.wasCivilian = innocent;
    e.surrenderT = bal::SURRENDER_TIME;
    e.civilian = false;
    e.panicT = e.dangerT = 0;
    e.burstLeft = 0;
    clearGoal(e);
    e.vx = e.vy = 0;
    surrenders++;
    if (!innocent) {
        addPoints(bal::SURRENDER_SCORE);
        saveProfile();   // a bystander is no prize; no caption either way, the hands say it
    }
}

// The bystander has picked up a loose gun: they turn hostile and open fire.
void Game::armCivilian(Enemy& e) {
    e.civilian = false;
    e.personality = bal::Personality::Aggressive;
    e.ammo = bal::ENEMY_MAG;
    // A soldier's toughness, but keep the damage already taken.
    const double taken = std::max(0.0, e.maxHealth - e.health);
    e.maxHealth = 60;
    e.health = std::max(1.0, e.maxHealth - taken);
    e.hasLkp = true;
    e.lkp = {player.x, player.y};
    e.lkpAge = 0;
    clearGoal(e);
    const AwareState before = e.aw.state;
    e.aw.alarm();
    e.aw.alarm();
    setTactic(e, Tactic::Assault);
    if (e.aw.state > before) {
        onEnemyStateRaised(e, before);
    }
}

// ============================================================
// PERCEPTION
// ============================================================

void Game::perceive(Enemy& e, double dt) {
    e.canSee = false;
    if (dormant(e) || spawnGraceT > 0) {   // not yet reached, or the player has only just arrived
        e.visibleFor = 0;
        e.aw.notSeeing(dt);
        return;
    }
    if (e.blindT > 0) {
        e.visibleFor = 0;
        e.aw.notSeeing(dt);
        return;
    }
    if (player.health <= 0 || offFloorSim) {   // (off the floor being played, the player is not here to be seen)
        e.visibleFor = 0;
        e.aw.notSeeing(dt);
        return;
    }
    const double dx = player.x - e.x;
    const double dy = player.y - e.y;
    const double d = std::hypot(dx, dy);
    const bool alert = e.aw.atLeast(AwareState::Alert);
    // Night, fog and storms shorten sight; a lightning flash lights everything for an instant.
    const bool lit = flashLevel > 0.3;
    // Standing where the lights have been shot out makes you a little harder to pick out.
    const double shadow = darkness(player.x, player.y);
    const double range = (alert ? bal::VIEW_RANGE_ALERT : bal::VIEW_RANGE_UNAWARE) * envLook.sight
            * (lit ? bal::LIGHTNING_SIGHT_BOOST : 1.0) * (1.0 - bal::SHADOW_RANGE * shadow);
    const double fovDeg = e.aw.state == AwareState::Unaware ? bal::FOV_UNAWARE_DEG
            : e.aw.state == AwareState::Suspicious ? bal::FOV_SUSPICIOUS_DEG
            : bal::FOV_ALERT_DEG;
    const double fov = toRadians(fovDeg);
    const double rel = std::fabs(normAng(std::atan2(dy, dx) - e.facing));
    const bool inCone = rel < fov / 2 || d < bal::NEAR_SENSE;

    if (d >= range || !inCone || !sightLos(e.x, e.y, player.x, player.y, playerHeadHeight())) {
        e.visibleFor = 0;
        e.aw.notSeeing(dt);
        return;
    }

    e.canSee = true;
    if (e.visibleFor == 0) {
        double base = e.tactic == Tactic::Ambush ? bal::REACTION_AMBUSH
                : alert ? bal::REACTION_ALERT
                : bal::REACTION_UNAWARE;
        e.reaction = base * e.prof().reaction * (0.85 + rand.nextDouble() * 0.3);
    }
    e.visibleFor += dt;
    e.reaction -= dt;

    double vis = (1.0 - 0.75 * d / range) * e.prof().sight * envLook.detect * (lit ? 1.3 : 1.0)
            * (1.0 - bal::SHADOW_DETECT * shadow);
    if (flashlightOn()) {
        vis *= 1.4;   // a torch beam shows them where you are
    }
    if (bladeSneak()) {
        vis *= bal::VIS_CROUCH_BLADE;
    } else if (player.crouched) {
        vis *= bal::VIS_CROUCH;
    }
    if (player.sprinting) {
        vis *= bal::VIS_SPRINT;
    }
    if (timeNow - firedT < 0.3) {
        vis *= suppressedNow() ? bal::VIS_FIRING_SUPPRESSED : 1.0 + (bal::VIS_FIRING - 1.0) * wdef().firingVis;
    }
    if (rel > fov * 0.3 && d >= bal::NEAR_SENSE) {
        vis *= bal::VIS_PERIPHERAL;
    }
    double detect = e.aw.state == AwareState::Unaware ? bal::DETECT_TIME_UNAWARE
            : e.aw.state == AwareState::Suspicious ? bal::DETECT_TIME_SUSPICIOUS
            : bal::DETECT_TIME_ALERT;
    e.aw.see(vis / detect, dt);

    if (e.aw.state == AwareState::Combat) {
        e.hasLkp = true;
        e.lkp = {player.x, player.y};
        e.lkpVel = {velX, velY};
        e.lkpAge = 0;
        e.lostSightT = 0;
        e.suppressed = false;
    } else {
        // A glimpse: something moved over there.
        e.hasHeard = true;
        e.heardAge = 0;
        e.heardPos = {player.x + (rand.nextDouble() - 0.5) * 120, player.y + (rand.nextDouble() - 0.5) * 120};
    }
}

void Game::onEnemyStateRaised(Enemy& e, AwareState from) {
    e.thinkT = 0;
    e.markerT = 0;
    e.shownState = e.aw.state;
    switch (e.aw.state) {
        case AwareState::Suspicious:
            if (rand.nextDouble() < 0.35) {
                enemyVoice(e, Voice::Hold);
            }
            break;
        case AwareState::Alert:
            if (from < AwareState::Alert) {
                enemyVoice(e, rand.nextBoolean() ? Voice::LookOut : Voice::WatchMyBack);
            }
            break;
        case AwareState::Combat:
            e.duty = 0;
            enemyVoice(e, Voice::TargetEngaged, true);
            emitSound(e.x, e.y, bal::NOISE_ENEMY_SHOUT, sound::Category::Voice, e.id);
            radioReport(e);
            break;
        default:
            break;
    }
}

// ============================================================
// DECISIONS
// ============================================================

void Game::setTactic(Enemy& e, Tactic t) {
    if (e.tactic == t) {
        return;
    }
    e.tactic = t;
    if (t != Tactic::Ambush) {
        e.duty = 0;   // a hold order only lasts while holding
    }
    e.tacticT = 0;
    e.pausing = false;
    e.searchIdx = 0;
}

void Game::think(Enemy& e) {
    if (e.tactic == Tactic::Flee && e.tacticT < 2.6) {
        return;
    }
    switch (e.aw.state) {
        case AwareState::Unaware: thinkCalm(e); break;
        case AwareState::Suspicious: thinkSuspicious(e); break;
        case AwareState::Alert: thinkAlert(e); break;
        case AwareState::Combat: thinkCombat(e); break;
    }
}

// Patrol the route with pauses, or hold a sentry post.
void Game::thinkCalm(Enemy& e) {
    const bool sentry = e.personality == bal::Personality::Sentry || e.patrol.size() < 2;
    e.duty = 0;
    if (e.tactic != Tactic::Patrol && e.tactic != Tactic::Guard) {
        setTactic(e, sentry ? Tactic::Guard : Tactic::Patrol);
        clearGoal(e);
        e.hasFocus = false;
        e.waitT = 1.0;
    }
    if (e.tactic == Tactic::Guard) {
        if (dist({e.x, e.y}, e.post) > 40) {
            setGoal(e, e.post, 3);
        }
        return;
    }
    if (e.hasGoal) {
        return;
    }
    if (!e.pausing) {
        e.pausing = true;
        e.waitT = 1.5 + rand.nextDouble() * 3.0;
        e.postFacing = e.facing;
        return;
    }
    if (e.waitT > 0) {
        return;
    }
    e.pausing = false;
    e.patrolIdx = (e.patrolIdx + 1) % static_cast<int>(e.patrol.size());
    setGoal(e, e.patrol[e.patrolIdx], 3);
}

// Heard or glimpsed something: stop, turn, then go and look - or, for
// stalkers, quietly follow a noise that is moving away.
void Game::thinkSuspicious(Enemy& e) {
    if (e.posted()) {
        // A gunner or a sniper does not leave the post to look: he turns to the noise and watches it.
        if (e.tactic == Tactic::Flee) {
            setTactic(e, Tactic::Guard);
        }
        e.hasFocus = true;
        e.focus = e.heardPos;
        if (dist({e.x, e.y}, e.post) > 40) {
            setGoal(e, e.post, 2);
        }
        return;
    }
    if (e.tactic == Tactic::Patrol || e.tactic == Tactic::Guard || e.tactic == Tactic::Flee) {
        setTactic(e, Tactic::Investigate);
        clearGoal(e);
        e.waitT = 0.6 + rand.nextDouble() * 0.7;  // freeze and listen
    }
    e.hasFocus = true;
    e.focus = e.heardPos;

    const Vec2 self{e.x, e.y};
    if (e.tactic == Tactic::Investigate && soundMovingAway(e)) {
        setTactic(e, Tactic::Pursue);
    }

    if (e.tactic == Tactic::Pursue) {
        if (e.heardAge > 6) {
            setTactic(e, Tactic::Investigate);
            return;
        }
        pursueStep(e);
        return;
    }

    if (e.waitT > 0) {
        return;
    }
    // Phase 0: walk to the noise. 1+: look around, check a nearby spot.
    if (e.hasGoal) {
        if (dist(e.goal, e.heardPos) > 140 && e.heardAge < 0.5) {
            setGoal(e, e.heardPos, 2);
        }
        return;
    }
    if (e.searchIdx == 0 && dist(self, e.heardPos) > 70) {
        setGoal(e, e.heardPos, 2);
        e.searchIdx = 1;
        return;
    }
    if (!e.pausing) {
        e.pausing = true;
        e.waitT = 2.0 + rand.nextDouble() * 2.0;
        e.postFacing = e.facing;
        e.hasFocus = false;
        return;
    }
    e.pausing = false;
    Vec2 p;
    if (e.searchIdx < 3 && randomReachableNear(e.heardPos, 100, 300, p, 10)) {
        setGoal(e, p, 2);
        e.searchIdx++;
    }
}

// The noise came from somewhere new, further away than last time: someone
// walked past. Stalkers follow instead of turning to confront it.
bool Game::soundMovingAway(const Enemy& e) const {
    const Vec2 self{e.x, e.y};
    return e.prof().pursues && e.heardAge < 1.0 && dist(e.prevHeardPos, e.heardPos) > 60
            && dist(self, e.heardPos) > dist(self, e.prevHeardPos);
}

// Sneak after the latest noise, staying a few metres behind it.
void Game::pursueStep(Enemy& e) {
    e.hasFocus = true;
    e.focus = e.heardPos;
    if (dist({e.x, e.y}, e.heardPos) > bal::PURSUE_GAP) {
        setGoal(e, e.heardPos, 1);
    } else {
        clearGoal(e);
        e.gait = 1;
    }
}

// Alert / on edge: knows something is wrong. Search the last known
// position, hold an ambush, or follow a flank order from the squad.
void Game::thinkAlert(Enemy& e) {
    const Vec2 self{e.x, e.y};
    const Vec2 target = e.hasLkp && e.lkpAge < 45 ? e.lkp : e.heardPos;
    if (e.posted()) {
        // Holds the post and covers the threat from it.
        setTactic(e, Tactic::Ambush);
        e.duty = 1;
        if (dist(self, e.post) > 40) {
            setGoal(e, e.post, 3);
        } else if (!e.hasGoal) {
            e.gait = 0;
        }
        e.focus = target;
        e.hasFocus = true;
        return;
    }

    switch (e.tactic) {
        case Tactic::Pursue:
            // Still only an ear on them: keep stalking the noise.
            if (!e.hasLkp && e.heardAge < 6) {
                pursueStep(e);
                return;
            }
            setTactic(e, Tactic::Search);
            buildSearch(e, target);
            break;
        case Tactic::Flank:
            if (e.hasGoal && e.tacticT < 14) {
                return;
            }
            setTactic(e, Tactic::Search);
            buildSearch(e, target);
            break;
        case Tactic::Ambush:
            // A holder is not left sitting if the ones sent to look are gone (dead, or never came), or after a while:
            // the squad never goes entirely passive while the alarm is up.
            if (e.duty == 1 && e.personality != bal::Personality::Sentry && (e.tacticT > bal::HOLD_MAX || !squadActive(e))) {
                e.duty = 0;
                setTactic(e, Tactic::Search);
                buildSearch(e, target);
                break;
            }
            if (e.tacticT < bal::AMBUSH_WAIT || holdsPosition(e)) {
                // Holders keep their angle until the alarm dies down; they go back to their post, not out to hunt.
                if (!e.hasGoal) {
                    e.gait = 0;
                }
                return;
            }
            setTactic(e, Tactic::Search);
            buildSearch(e, target);
            break;
        case Tactic::Search:
            break;
        case Tactic::Assault:
        case Tactic::Cover:
            if (e.lostSightT < bal::SUPPRESS_WINDOW) {
                return;
            }
            setTactic(e, Tactic::Search);
            buildSearch(e, target);
            break;
        default: {
            // Just alerted.
            if ((e.tactic == Tactic::Investigate || e.tactic == Tactic::Patrol || e.tactic == Tactic::Guard)
                    && !e.hasLkp && soundMovingAway(e)) {
                setTactic(e, Tactic::Pursue);
                pursueStep(e);
                return;
            }
            Vec2 spot;
            Vec2 watch;
            // Trigger discipline: a noise or a report sends a pair to look. The rest cover the lanes and doorways
            // (a sentry stays on its post) instead of all walking at the same spot.
            if (holdsPosition(e) || checkRank(e, target) >= bal::CHECK_PAIR) {
                e.duty = 1;
                setTactic(e, Tactic::Ambush);
                if (e.personality != bal::Personality::Sentry && ambushSpot(e, target, spot, watch)) {
                    setGoal(e, spot, 2);
                    e.focus = watch;
                } else {
                    if (dist(self, e.post) > 60 && e.personality == bal::Personality::Sentry) {
                        setGoal(e, e.post, 2);
                    }
                    e.focus = target;
                }
                e.hasFocus = true;
                return;
            }
            if (e.prof().ambushes && e.hasLkp && rand.nextDouble() < 0.6 && ambushSpot(e, target, spot, watch)) {
                setTactic(e, Tactic::Ambush);
                setGoal(e, spot, 2);
                e.focus = watch;
                e.hasFocus = true;
                return;
            }
            setTactic(e, Tactic::Search);
            buildSearch(e, target);
            break;
        }
    }

    // Search: sweep the points, pausing to look at each.
    e.hasFocus = false;
    if (e.hasGoal) {
        return;
    }
    if (!e.pausing && e.searchIdx > 0) {
        e.pausing = true;
        e.waitT = 1.0 + rand.nextDouble() * 1.4;
        e.postFacing = e.facing;
        return;
    }
    if (e.waitT > 0) {
        return;
    }
    e.pausing = false;
    if (e.searchIdx >= static_cast<int>(e.searchPts.size())) {
        // Sweep finished: widen the search around a fresh spot.
        Vec2 p;
        if (randomReachableNear(target, 300, 900, p, 12)) {
            buildSearch(e, p);
        } else {
            return;
        }
    }
    // Nobody sprints at a noise: a search is a walk (cautious types creep) and only a sight makes them run.
    const bool brisk = e.personality == bal::Personality::Aggressive || dist(self, e.searchPts[e.searchIdx]) > 700;
    setGoal(e, e.searchPts[e.searchIdx], brisk ? 3 : 2);
    e.searchIdx++;
}

// Player identified: fight with a personality-dependent stance and keep
// moving so they are never a static target.
void Game::thinkCombat(Enemy& e) {
    if (e.posted()) {
        // Fights from the post: back to it if pushed off, and keeps the gun on where the target was last seen.
        setTactic(e, Tactic::Cover);
        if (dist({e.x, e.y}, e.post) > 40) {
            setGoal(e, e.post, 4);
        } else {
            clearGoal(e);
            e.gait = 0;
        }
        e.focus = e.lkp;
        e.hasFocus = !e.canSee && e.hasLkp;
        return;
    }
    if (!e.canSee) {
        // Briefly hold the angle (suppressive fire happens in enemyWeapon),
        // then push to where the player was last seen.
        if (e.lostSightT > bal::SUPPRESS_WINDOW && e.tactic != Tactic::Flank) {
            const bool alreadyPushing = e.hasGoal && dist(e.goal, e.lkp) < 150;
            if (!alreadyPushing && soldiersPushing(e) >= bal::MAX_PUSHERS) {
                // Enough are closing in: this one covers the corner from a spot with a line on it, or holds.
                if (e.tactic == Tactic::Cover) {
                    return;
                }
                Vec2 spot;
                setTactic(e, Tactic::Cover);
                if (coverSpot(e, e.lkp, 250, 900, spot)) {
                    setGoal(e, spot, 2);
                } else {
                    clearGoal(e);
                    e.focus = e.lkp;
                    e.hasFocus = true;
                }
                return;
            }
            // Close in carefully, a couple at a time.
            const int gait = e.personality == bal::Personality::Aggressive && e.health > e.maxHealth * 0.5 ? 3 : 2;
            setGoal(e, e.lkp, gait);
        }
        return;
    }

    const Vec2 p{player.x, player.y};
    const Vec2 self{e.x, e.y};
    const double d = dist(self, p);
    const double want = e.prof().preferredRange;

    bool restance = (e.tactic != Tactic::Assault && e.tactic != Tactic::Cover) || e.repositionT <= 0;
    if (!restance) {
        if (!e.hasGoal && e.tactic == Tactic::Assault) {
            e.repositionT = std::min(e.repositionT, 0.6);
        }
        return;
    }
    e.repositionT = bal::REPOSITION_MIN + rand.nextDouble() * (bal::REPOSITION_MAX - bal::REPOSITION_MIN);
    e.hasFocus = false;

    bool preferCover = soldiersAssaulting(e) >= bal::MAX_ASSAULTERS
            || e.personality == bal::Personality::Cautious || e.personality == bal::Personality::Sentry
            || (e.personality == bal::Personality::Flanker && rand.nextBoolean())
            || e.health < e.maxHealth * 0.4;
    Vec2 spot;
    if (preferCover && coverSpot(e, p, want * 0.55, want * 1.5, spot)) {
        setTactic(e, Tactic::Cover);
        setGoal(e, spot, d < 500 ? 4 : 3);
        return;
    }

    // Assault / strafe: hold the preferred range and side-step.
    setTactic(e, Tactic::Assault);
    if (rand.nextDouble() < 0.45) {
        e.strafeDir = -e.strafeDir;
    }
    double a = std::atan2(self.y - p.y, self.x - p.x);
    double r = std::max(160.0, std::min(d, want + (d > want ? -150 : 60)));
    double side = a + e.strafeDir * 0.55;
    Vec2 goal{p.x + std::cos(side) * r, p.y + std::sin(side) * r};
    int cx, cy;
    if (nav.nearestWalkable(goal.x, goal.y, 3, cx, cy) && nav.component(cx, cy) == nav.largestComponent()) {
        setGoal(e, nav.center(cx, cy), d > want + 200 ? 4 : 3);
    }
}

// ============================================================
// SQUAD
// ============================================================

// A soldier told to hold (by radio, or a sentry) keeps an angle rather than going to look.
// Is anyone else in the alarm actually going after it (not holding a lane, not a sentry)?
bool Game::squadActive(const Enemy& self) const {
    for (const Enemy& o : enemies) {
        if (&o != &self && !o.dead && !o.civilian && !o.surrendered && !dormant(o) && o.aw.atLeast(AwareState::Alert)
                && !holdsPosition(o)) {
            return true;
        }
    }
    return false;
}

bool Game::holdsPosition(const Enemy& e) const {
    return e.duty == 1 || e.personality == bal::Personality::Sentry || e.posted();
}

// How many alerted soldiers are nearer to the target than this one: 0 and 1 are the pair who go and check it.
int Game::checkRank(const Enemy& self, Vec2 target) const {
    const double mine = dist({self.x, self.y}, target);
    int rank = 0;
    for (const Enemy& o : enemies) {
        if (&o == &self || o.dead || o.civilian || o.surrendered || dormant(o) || !o.aw.atLeast(AwareState::Alert)
                || o.aw.state == AwareState::Combat || holdsPosition(o) || o.tactic == Tactic::Flee || o.stun > 0
                || o.blindT > 0) {
            continue;
        }
        const double theirs = dist({o.x, o.y}, target);
        if (theirs < mine || (theirs == mine && o.id < self.id)) {   // ties break on id
            rank++;
        }
    }
    return rank;
}

// Soldiers who have lost sight of the player and are already walking up to where they last saw them.
int Game::soldiersPushing(const Enemy& self) const {
    int n = 0;
    for (const Enemy& o : enemies) {
        if (&o != &self && !o.dead && !o.civilian && !o.surrendered && o.aw.state == AwareState::Combat && !o.canSee
                && o.hasGoal && o.hasLkp && dist(o.goal, o.lkp) < 150) {
            n++;
        }
    }
    return n;
}

// Soldiers out in the open pressing a target they can see.
int Game::soldiersAssaulting(const Enemy& self) const {
    int n = 0;
    for (const Enemy& o : enemies) {
        if (&o != &self && !o.dead && !o.civilian && !o.surrendered && o.canSee && o.tactic == Tactic::Assault) {
            n++;
        }
    }
    return n;
}

// Once a second: if several enemies are hunting the player, one keeps the
// player busy from the front while up to two flank wide (from opposite
// sides) and cautious ones set ambushes on the routes ahead.
void Game::updateSquad(double) {
    std::vector<Enemy*> hunters;
    for (Enemy& e : enemies) {
        if (!e.dead && !e.civilian && !e.surrendered && e.aw.atLeast(AwareState::Alert) && e.hasLkp && e.lkpAge < 15) {
            hunters.push_back(&e);
        }
    }
    if (hunters.size() < 2) {
        return;
    }
    std::sort(hunters.begin(), hunters.end(), [](const Enemy* a, const Enemy* b) {
        return std::hypot(a->x - a->lkp.x, a->y - a->lkp.y) < std::hypot(b->x - b->lkp.x, b->y - b->lkp.y);
    });
    Enemy* anchor = hunters.front();
    for (Enemy* e : hunters) {
        if (e->canSee) {
            anchor = e;
            break;
        }
    }

    int flankers = 0;
    int ambushers = 0;
    for (Enemy* e : hunters) {
        flankers += e->tactic == Tactic::Flank;
        ambushers += e->tactic == Tactic::Ambush;
    }

    int side = rand.nextBoolean() ? 1 : -1;
    for (Enemy* e : hunters) {
        if (e == anchor || e->roleT < bal::ROLE_MIN_TIME || e->tactic == Tactic::Flank
                || e->tactic == Tactic::Ambush || e->tactic == Tactic::Flee || e->posted()) {
            continue;
        }
        const bool wantsFlank = e->prof().flanks
                || (e->personality == bal::Personality::Aggressive && rand.nextDouble() < 0.4);
        // Flanking is coordinated: the pair of flankers needs someone pinning the target from the front. Without a
        // sighting, at most one soldier works round the side.
        const int flankCap = anchor->canSee ? bal::MAX_FLANKERS : 1;
        if (flankers < flankCap && wantsFlank && std::hypot(e->x - e->lkp.x, e->y - e->lkp.y) > 250) {
            Vec2 fp;
            if (flankPoint(*e, e->lkp, side, fp)) {
                setTactic(*e, Tactic::Flank);
                e->flankSide = side;
                setGoal(*e, fp, 3);
                e->roleT = 0;
                flankers++;
                side = -side;
                enemyVoice(*e, Voice::CoverMe);
                enemyVoice(*anchor, anchor->personality == bal::Personality::Aggressive ? Voice::GoGoGo
                                                                                         : Voice::SuppressingFire);
                continue;
            }
        }
        if (ambushers < bal::MAX_AMBUSHERS && e->prof().ambushes && !e->canSee) {
            Vec2 predicted{e->lkp.x + e->lkpVel.x * 1.5, e->lkp.y + e->lkpVel.y * 1.5};
            Vec2 spot;
            Vec2 watch;
            if (ambushSpot(*e, predicted, spot, watch)) {
                setTactic(*e, Tactic::Ambush);
                setGoal(*e, spot, 2);
                e->focus = watch;
                e->hasFocus = true;
                e->roleT = 0;
                ambushers++;
            }
        }
    }
}

// Spotter calls it in: the nearest few squad mates in radio range learn
// roughly where the player is, after a short delay.
void Game::radioReport(Enemy& reporter) {
    if (reporter.radioCd > 0) {
        return;
    }
    reporter.radioCd = bal::RADIO_COOLDOWN;
    std::vector<Enemy*> allies;
    for (Enemy& e : enemies) {
        if (&e != &reporter && !e.dead && !e.civilian && !e.surrendered && !dormant(e) && !e.aw.atLeast(AwareState::Combat)
                && e.personality != bal::Personality::Sentry   // a sentry holds his post anyway: he must not take a slot
                && std::hypot(e.x - reporter.x, e.y - reporter.y) < bal::RADIO_RANGE) {
            allies.push_back(&e);
        }
    }
    std::sort(allies.begin(), allies.end(), [&](const Enemy* a, const Enemy* b) {
        return std::hypot(a->x - reporter.x, a->y - reporter.y) < std::hypot(b->x - reporter.x, b->y - reporter.y);
    });
    int checkers = 0;
    for (size_t i = 0; i < allies.size() && static_cast<int>(i) < bal::RADIO_MAX_RECIPIENTS; i++) {
        double a = rand.nextDouble() * kPi * 2;
        double r = rand.nextDouble() * bal::RADIO_ERROR;
        RadioMsg msg;
        msg.to = allies[i]->id;
        msg.delay = bal::RADIO_DELAY_MIN + rand.nextDouble() * (bal::RADIO_DELAY_MAX - bal::RADIO_DELAY_MIN) + i * 0.25;
        const Vec2 around = offFloorSim ? (reporter.hasLkp ? reporter.lkp : Vec2{reporter.x, reporter.y}) : Vec2{player.x, player.y};
        msg.pos = {around.x + std::cos(a) * r, around.y + std::sin(a) * r};
        // The nearest pair (not sentries, not too far) go and look; everyone else holds and covers a lane.
        const bool near = std::hypot(allies[i]->x - reporter.x, allies[i]->y - reporter.y) < bal::RADIO_CHECK_RANGE;
        if (near && checkers < bal::RADIO_CHECKERS && allies[i]->personality != bal::Personality::Sentry) {
            checkers++;
            msg.duty = 0;
        } else {
            msg.duty = 1;
        }
        msg.line = i == 0 ? Voice::CallForBackup : msg.duty == 1 ? Voice::Hold : Voice::TargetEngaged;
        radioQueue.push_back(msg);
    }
    if (checkers == 0 && !allies.empty() && !radioQueue.empty()) {
        // Someone must go and look, however far the nearest man is.
        for (size_t k = radioQueue.size(); k-- > 0;) {
            if (radioQueue[k].to == allies[0]->id) {
                radioQueue[k].duty = 0;
                radioQueue[k].line = Voice::TargetEngaged;
                break;
            }
        }
    }
}

void Game::updateRadio(double dt) {
    for (RadioMsg& m : radioQueue) {
        m.delay -= dt;
        if (m.delay > 0) {
            continue;
        }
        Enemy* e = enemyById(m.to);
        if (e == nullptr || e->surrendered || dormant(*e)) {
            continue;
        }
        const AwareState before = e->aw.state;
        e->aw.alarm();
        if (before < AwareState::Alert) {
            e->duty = m.duty;   // roles are given to those just woken; someone already busy keeps theirs
        }
        e->hasLkp = true;
        e->lkp = m.pos;
        e->lkpVel = {0, 0};
        e->lkpAge = 0;
        e->hasHeard = true;
        e->heardPos = m.pos;
        e->heardAge = 0;
        radioChatter(*e, m.line);
        if (e->aw.state > before) {
            onEnemyStateRaised(*e, before);
        } else {
            e->thinkT = 0;
        }
    }
    radioQueue.erase(std::remove_if(radioQueue.begin(), radioQueue.end(),
                                    [](const RadioMsg& m) { return m.delay <= 0; }),
                     radioQueue.end());
}

// ============================================================
// BODY: FACING, WEAPON, AUDIO
// ============================================================

void Game::updateFacing(Enemy& e, double dt) {
    e.lookT += dt;
    if (e.blindT > 0) {
        // Staggering, rubbing their eyes.
        e.facing = normAng(e.facing + std::sin(timeNow * 4.0 + e.id) * dt * 2.4);
        return;
    }
    double desired = e.facing;
    const bool moving = std::hypot(e.vx, e.vy) > 15;
    const bool scanning = e.tactic == Tactic::Search || e.tactic == Tactic::Investigate || e.aw.atLeast(AwareState::Alert);

    if (e.canSee && e.aw.atLeast(AwareState::Suspicious)) {
        desired = angleTo(e, {player.x, player.y});
    } else if (e.aw.state == AwareState::Combat && e.hasLkp) {
        desired = angleTo(e, e.lkp);
    } else if (e.hasFocus && (!moving || e.tactic == Tactic::Ambush || e.tactic == Tactic::Pursue)) {
        desired = angleTo(e, e.focus) + (moving ? 0 : std::sin(e.lookT * 1.1) * 0.25);
    } else if (moving) {
        desired = std::atan2(e.vy, e.vx) + (scanning ? std::sin(e.lookT * 1.3) * 0.55 : 0);
    } else if (e.tactic == Tactic::Guard) {
        desired = e.postFacing + std::sin(e.lookT * 0.45) * 1.0;
    } else if (e.pausing) {
        desired = e.postFacing + std::sin(e.lookT * 0.8) * (scanning ? 1.4 : 0.9);
    }

    double rate = (e.aw.atLeast(AwareState::Alert) ? bal::TURN_RATE_ALERT : bal::TURN_RATE_CALM) * e.stats().turn;
    double diff = normAng(desired - e.facing);
    e.facing = normAng(e.facing + std::max(-rate * dt, std::min(rate * dt, diff)));
}

void Game::fireEnemyShot(Enemy& e, Vec2 target, double spread) {
    // Sum of uniforms: most rounds near the aim point, a few wide.
    double err = (rand.nextDouble() + rand.nextDouble() + rand.nextDouble() - 1.5) / 1.5 * spread;
    double angle = angleTo(e, target) + err;
    Bullet b = Bullet::enemyShot(e.x + std::cos(angle) * 25, e.y + std::sin(angle) * 25, angle);
    // Aimed at the chest: waist-high cover stops it if the player crouches.
    b.height01 = player.crouched ? 0.22 : 0.38;
    b.damage = (bal::ENEMY_DAMAGE_MIN + rand.nextDouble() * (bal::ENEMY_DAMAGE_MAX - bal::ENEMY_DAMAGE_MIN)) * e.stats().damage;
    if (e.type == EnemyType::Sniper) {
        // A full-power rifle round: fast enough to reach across the map, and through more cover.
        b.speed = 2600;
        b.life = 1.4;
        b.power = 110;
    }
    enemyBullets.push_back(b);
    e.ammo--;
    e.muzzleT = 0.08;
    enemyShotSound(e);
    emitSound(e.x, e.y, bal::NOISE_ENEMY_GUNFIRE, sound::Category::Gunfire, e.id, 0.6);
    pings.emplace_back(e.x, e.y);
}

void Game::enemyWeapon(Enemy& e, double dt) {
    const bal::TypeStats& st = e.stats();
    e.shotT -= dt;
    if (e.reloadT > 0) {
        e.aimT = 0;
        e.reloadT -= dt;
        if (e.reloadT <= 0) {
            e.ammo = st.mag;
        }
        return;
    }
    if (e.ammo <= 0) {
        e.reloadT = st.reload;
        e.burstLeft = 0;
        playAt(pick(sfx.enemyReload), e.x, e.y, 0.6, 700);
        if (rand.nextDouble() < 0.6) {
            enemyVoice(e, Voice::Reloading);
        }
        return;
    }
    if (e.stun > 0) {
        e.aimT = 0;   // a hit throws a sniper off his aim
        return;
    }

    // Blinded: spray wildly in whatever direction they happen to face.
    if (e.blindT > 0) {
        if (e.aw.atLeast(AwareState::Alert) && e.shotT <= 0 && e.ammo > 0) {
            fireEnemyShot(e, {e.x + std::cos(e.facing) * 600, e.y + std::sin(e.facing) * 600}, 0.55);
            e.shotT = 0.3 + rand.nextDouble() * 0.5;
        }
        return;
    }

    auto facingOk = [&](Vec2 t) { return std::fabs(normAng(angleTo(e, t) - e.facing)) < bal::FACING_TOLERANCE; };
    const Vec2 p{player.x, player.y};
    const double d = std::hypot(p.x - e.x, p.y - e.y);
    const bool onTarget = e.aw.state == AwareState::Combat && e.canSee && e.reaction <= 0 && d < st.range && facingOk(p);

    if (e.type == EnemyType::Sniper) {
        // One aimed shot at a time: the aim builds while he holds the target in his scope (the glint and the laser
        // show it), then a single heavy round; losing sight lets the aim fade.
        if (onTarget && e.shotT <= 0) {
            e.aimT += dt;
            if (e.aimT >= bal::SNIPER_AIM_TIME) {
                const double spread = bal::AIM_SPREAD * e.prof().aim * st.aim
                        * (1.0 + std::hypot(velX, velY) * bal::AIM_SPREAD_TARGET_SPEED)
                        * (e.flash > 0 ? 2.2 : 1.0);
                fireEnemyShot(e, p, spread);
                e.aimT = 0;
                e.shotT = bal::SNIPER_CYCLE;
            }
        } else {
            e.aimT = std::max(0.0, e.aimT - dt * 2.0);
        }
        return;
    }

    if (onTarget) {
        if (e.burstLeft <= 0 && e.shotT <= 0) {
            e.burstLeft = st.burstMin + rand.nextInt(st.burstMax - st.burstMin + 1);
        }
        if (e.burstLeft > 0 && e.shotT <= 0) {
            // Up close the aim tightens: rushing a soldier gets you shot.
            const double close = d < bal::AIM_CLOSE_RANGE ? bal::AIM_CLOSE_MULT + (1.0 - bal::AIM_CLOSE_MULT) * d / bal::AIM_CLOSE_RANGE : 1.0;
            double spread = bal::AIM_SPREAD * e.prof().aim * st.aim * close
                    * (e.moveSpeed > 10 ? bal::AIM_SPREAD_MOVING : 1.0)
                    * (1.0 + std::hypot(velX, velY) * bal::AIM_SPREAD_TARGET_SPEED)
                    * (d > 900 ? 1.3 : 1.0)
                    * (1.0 + std::min(d, 2400.0) / 4800.0)                             // accuracy fades smoothly with range
                    * (e.flash > 0 || e.stun > 0 ? 2.2 : 1.0);   // flinching from a hit
            fireEnemyShot(e, p, spread);
            e.burstLeft--;
            e.shotT = e.burstLeft > 0 ? bal::SHOT_INTERVAL * st.shotInterval * (0.9 + rand.nextDouble() * 0.3)
                    : st.pauseMin + rand.nextDouble() * (st.pauseMax - st.pauseMin);
        }
        return;
    }

    // Suppressive fire: just lost the player behind cover - pin the spot
    // they vanished at (only if that spot itself is in view, so rounds
    // hit the corner rather than passing through walls).
    // A machine gunner keeps hammering the spot in long bursts for several seconds; a rifleman fires one burst.
    const bool mg = e.type == EnemyType::MachineGunner;
    if (e.prof().suppresses && e.aw.atLeast(AwareState::Alert) && !e.canSee && e.hasLkp && !e.suppressed
            && e.lostSightT > 0.25 && e.lostSightT < st.suppressWindow && e.shotT <= 0
            && e.aw.sinceSeen < st.suppressWindow + 0.3 && e.lkpAge >= e.aw.sinceSeen - 0.3   // they saw it themselves
            && std::hypot(e.lkp.x - e.x, e.lkp.y - e.y) < (mg ? 1600 : 1000) && facingOk(e.lkp) && sightLos(e.x, e.y, e.lkp.x, e.lkp.y)) {
        if (e.burstLeft <= 0) {
            e.burstLeft = mg ? 6 + rand.nextInt(4) : 3;
            enemyVoice(e, Voice::SuppressingFire);
        }
        fireEnemyShot(e, e.lkp, bal::AIM_SPREAD_SUPPRESS * (mg ? 1.3 : 1.0));
        e.burstLeft--;
        e.shotT = bal::SHOT_INTERVAL * st.shotInterval * 1.3;
        if (e.burstLeft <= 0) {
            e.suppressed = !mg;
            e.shotT = mg ? st.pauseMin : bal::BURST_PAUSE_MAX;
        }
        return;
    }
    if (!e.canSee) {
        e.burstLeft = 0;
    }
}

void Game::enemyAudio(Enemy& e, double) {
    double stride = e.gait == 4 ? 112 : e.gait == 1 ? 70 : 84;
    if (e.stepAccum >= stride) {
        e.stepAccum -= stride * (0.85 + rand.nextDouble() * 0.3);
        enemyStepSound(e);
    }
}

// ============================================================
// DAMAGE
// ============================================================

void Game::damageEnemy(Enemy& e, double damage, double fromX, double fromY, bool headshot) {
    e.health -= damage;
    e.flash = 0.12;
    e.stun = std::max(e.stun, 0.12);
    spillBlood(e.x, e.y, fromX, fromY, headshot ? 1.7 : 1.0, false);
    if (e.civilian) {
        // A bystander hit: they scream and run, and the other bystanders nearby run with them. Being hit never makes
        // them hostile: one who was innocent when the round landed stays innocent (killing them costs the penalty).
        e.panicT = 9.0;
        e.waitT = 0;
        if (!e.fledShout) {
            e.hurtInnocent = true;
        }
        for (Enemy& o : enemies) {
            if (&o != &e && !o.dead && o.civilian
                    && std::hypot(o.x - e.x, o.y - e.y) < 800 && sightLos(o.x, o.y, e.x, e.y)) {
                scareCivilian(o, 6.0);
                o.waitT = 0;
            }
        }
        if (e.health <= 0) {
            if (e.fledShout) {
                addPoints(100);   // ran from a shout: hostile, so a kill like any other (before killEnemy saves)
            }
            killEnemy(e, headshot);
        } else {
            enemyCry(e, sfx.pain, false, 0.85, 1200, 1.15);
        }
        return;
    }
    if (e.health <= 0) {
        if (!e.wasCivilian) {
            addPoints(100);   // before killEnemy, which saves the profile (a surrendered civilian earns nothing)
        }
        killEnemy(e, headshot);
        return;
    }
    if (e.voiceCd <= 0.5 && rand.nextDouble() < 0.75) {
        enemyCry(e, sfx.pain, false, 0.85, 1200, 0.95 + rand.nextDouble() * 0.1);
        e.voiceCd = std::max(e.voiceCd, 0.8);
    }
    // Being shot is credible evidence: they know the rough direction.
    const AwareState before = e.aw.state;
    e.aw.alarm();
    if (!e.canSee) {
        double a = rand.nextDouble() * kPi * 2;
        e.hasLkp = true;
        e.lkp = {fromX + std::cos(a) * 120, fromY + std::sin(a) * 120};
        e.lkpAge = 0;
        e.heardPos = e.lkp;
        e.hasHeard = true;
        e.heardAge = 0;
        e.focus = e.lkp;
        e.hasFocus = true;
    }
    if (e.aw.state > before) {
        onEnemyStateRaised(e, before);
    }
    e.thinkT = 0;
}

void Game::killEnemy(Enemy& enemy, bool headshot) {
    if (enemy.dead) {
        return;
    }
    enemy.dead = true;
    enemy.vx = 0;
    enemy.vy = 0;
    enemy.health = 0;
    enemy.deathT = 0;
    enemy.bodyLife = bal::BODY_DESPAWN_MIN + rand.nextDouble() * (bal::BODY_DESPAWN_MAX - bal::BODY_DESPAWN_MIN);
    enemy.bodyFound = false;
    // They crumple where they stand: only a small stagger from the blow.
    enemy.ragdollVX = (rand.nextDouble() - 0.5) * 40;
    enemy.ragdollVY = (rand.nextDouble() - 0.5) * 40;
    spillBlood(enemy.x, enemy.y, player.x, player.y, headshot ? 1.6 : 1.0, true);
    enemy.ragdollAngle = (rand.nextBoolean() ? 1 : -1) * (0.15 + rand.nextDouble() * 0.25);
    if ((enemy.civilian || enemy.wasCivilian) && !enemy.fledShout) {
        // Shooting a bystander: no reward and a points penalty (which comes off your experience too; money is
        // untouched).
        civiliansKilled++;
        addPoints(-bal::PENALTY_CIVILIAN_SCORE);
        saveProfile();
        civilianNoticeT = 5.0;   // the only thing said: a note in the bottom corner
        enemy.bodyFound = true;  // its own reaction below (suspicion), not the alert bar's body discovery
        // A soldier who sees the body gets suspicious: a dead bystander is a reason to look around, so there
        // is a stealth cost on top of the score. Other bystanders who see it run.
        for (Enemy& o : enemies) {
            if (o.dead || &o == &enemy) {
                continue;
            }
            const double od = std::hypot(o.x - enemy.x, o.y - enemy.y);
            if (od >= 900 || !sightLos(o.x, o.y, enemy.x, enemy.y)) {
                continue;
            }
            if (o.civilian && od < 900) {
                scareCivilian(o, 6.0);
                o.waitT = 0;
            } else if (!o.civilian && !dormant(o) && od < 900) {
                const AwareState before = o.aw.state;
                o.aw.hear(20, false);
                o.hasHeard = true;
                o.heardPos = {enemy.x, enemy.y};
                o.heardAge = 0;
                if (o.aw.state > before) {
                    onEnemyStateRaised(o, before);
                }
            }
        }
        audio.playTone(180, 220, 0.2);
        enemyCry(enemy, sfx.death, true, 0.9, 1400, 1.12);
        return;
    }
    kills++;
    if (!enemy.civilian && !enemy.fledShout && rand.nextDouble() < bal::GUN_DROP_CHANCE) {   // a bystander who ran had no gun
        gunDrops.push_back({enemy.x, enemy.y});   // a loose gun on the floor: a bystander nearby may take it
    }
    // Money: a base reward, a headshot bonus, and a bonus if the enemy
    // never saw the player.
    const bool undetected = enemy.aw.sinceSeen > 1e8;
    int reward = bal::REWARD_KILL;
    if (headshot) {
        reward += bal::REWARD_HEADSHOT;
    }
    if (undetected) {
        reward += bal::REWARD_UNDETECTED;
    }
    profile_.money += reward;
    lastReward = reward;
    saveProfile();
    // Kill feed under the minimap (top-right corner).
    killFeed.push_back({headshot ? "ENEMY KILLED  -  HEADSHOT" : "ENEMY KILLED", 4.0});
    if (killFeed.size() > 4) {
        killFeed.erase(killFeed.begin());
    }
    enemyCry(enemy, sfx.death, true, 0.9, 1400, 0.95 + rand.nextDouble() * 0.1);
    emitSound(enemy.x, enemy.y, bal::NOISE_ENEMY_DEATH, sound::Category::Voice, enemy.id);

    // Anyone right next to the victim (whatever killed him, seen or not) is alerted at once to the spot; bystanders run.
    for (Enemy& o : enemies) {
        if (o.dead || &o == &enemy || std::hypot(o.x - enemy.x, o.y - enemy.y) >= bal::DEATH_ALERT_RADIUS) {
            continue;
        }
        if (o.civilian) {
            scareCivilian(o, 6.0);
            o.waitT = 0;
        } else if (!dormant(o)) {
            const AwareState before = o.aw.state;
            o.aw.alarm();
            o.hasHeard = true;
            o.heardPos = {enemy.x, enemy.y};
            o.heardAge = 0;
            if (o.aw.state > before) {
                onEnemyStateRaised(o, before);
            }
        }
    }
    // A squad mate who sees the body calls it out: spotBodies, next frame (view cone, range, line of sight).
}
