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
        case Tactic::Retreat: return "RETREAT";
    }
    return "";
}

namespace {

double angleTo(const Enemy& e, Vec2 p) {
    return std::atan2(p.y - e.y, p.x - e.x);
}

} // namespace

// ============================================================
// SETUP
// ============================================================

void Game::spawnEnemyPatrols() {
    for (Enemy& e : enemies) {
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
            if (randomReachableNear(e.post, 250, 800, p, 24, e.stage)) {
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
    if (subStep_ == 0) {
        pathBudget = bal::PATHS_PER_FRAME;   // per rendered frame, however many sub-steps it runs
        // The long search goes to whoever has waited longest for it, not to the first in the list every frame
        // (#32). If last frame's went unused (its man could not move), anyone waiting may take this one.
        longGate_ = 0;
        if (longPathBudget <= 0) {
            for (const Enemy& e : enemies) {
                if (!e.dead && e.hasGoal && e.needLong && e.stun <= 0) {
                    longGate_ = std::max(longGate_, e.longWait);
                }
            }
        }
        longPathBudget = 1;
    }
    spawnGraceT = std::max(0.0, spawnGraceT - dt);
    enemyGrenadeCd = std::max(0.0, enemyGrenadeCd - dt);
    voiceGlobalCd = std::max(0.0, voiceGlobalCd - dt);
    voiceLimiter.update(dt);
    stepWindowT -= dt;
    if (stepWindowT <= 0) {
        stepWindowT = bal::STEP_WINDOW;
        stepsInWindow = 0;
    }
    impactWindowT -= dt;
    if (impactWindowT <= 0) {
        impactWindowT = bal::IMPACT_WINDOW;
        impactsInWindow = 0;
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
        e.hitT = std::max(0.0, e.hitT - dt);
        updateEnemyCrouch(e, dt);
        e.muzzleT = std::max(0.0, e.muzzleT - dt);
        e.voiceCd -= dt;
        e.radioCd -= dt;
        e.stunCd = std::max(0.0, e.stunCd - dt);
        e.heardAge += dt;
        e.lkpAge += dt;
        e.tacticT += dt;
        e.roleT += dt;
        e.markerT += dt;
        e.lostSightT += dt;
        e.waitT -= dt;
        e.repositionT -= dt;
        e.blindT = std::max(0.0, e.blindT - dt);
        e.underFire = suppression::decay(e.underFire, dt);

        if (e.surrendered) {
            // Kneeling with his hands up, his rifle on the ground in front of him: out of the fight until he is arrested
            // or shot. He keeps still (facing where he gave up, over his rifle). Left alone long enough, out of your
            // sight, he picks it up and falls back (#507).
            e.vx = e.vy = 0;
            e.moveSpeed = 0;
            e.gait = 0;
            e.raise = 0;
            e.canSee = false;
            e.burstLeft = 0;
            const bool watched = std::hypot(player.x - e.x, player.y - e.y) <= bal::SURRENDER_WATCH_DIST
                                 && player.health > 0 && !offFloorSim && sightLos(player.x, player.y, e.x, e.y);
            e.unwatchedT = watched ? 0.0 : e.unwatchedT + dt;
            if (e.unwatchedT >= bal::SURRENDER_STAND_DOWN) {
                standDown(e);
            }
            continue;
        }
        updateMorale(e, dt);
        if (e.aw.state == AwareState::Combat) {
            mission_.lastCombatT = timeNow;   // the fight goes on: no new detection (#859)
        }

        const AwareState before = e.aw.state;
        perceive(e, dt);
        e.aw.floor = raid_ ? AwareState::Alert : AwareState::Unaware;   // in a raid nobody calms below Alert (#129)
        e.aw.update(dt);
        if (e.aw.state > before) {
            onEnemyStateRaised(e, before);
        } else if (e.aw.state < before) {
            e.thinkT = 0;
            e.markerT = 0;
        }

        if (e.stairTo >= 0 && (e.canSee || !e.hasGoal)) {
            e.stairTo = -1;   // you showed up on his own floor (or the way to the flight failed): back to fighting here
            e.thinkT = 0;
        }
        e.thinkT -= dt;
        if (e.thinkT <= 0 && e.stairTo < 0) {   // (on his way to the stairs he just goes)
            think(e);
            e.thinkT = bal::THINK_INTERVAL * (0.8 + rand.nextDouble() * 0.4);
        }
        if (e.throwT > 0) {
            updateEnemyThrow(e, dt);
        }
        const double px = e.x, py = e.y;
        moveEnemy(e, dt);
        if (settings_.gore && !offFloorSim && !dormant(e) && e.maxHealth > 0) {
            const double drip = bal::bleedInterval(e.health / e.maxHealth);
            if (std::isfinite(drip)) {
                e.bleedDist += std::hypot(e.x - px, e.y - py);
                if (e.bleedDist >= drip) {
                    e.bleedDist = 0;
                    stainBlood(e.x + (fxRand.nextDouble() - 0.5) * 2 * bal::BLEED_DRIP_JITTER,
                               e.y + (fxRand.nextDouble() - 0.5) * 2 * bal::BLEED_DRIP_JITTER, 0);
                }
            } else {
                e.bleedDist = 0;
            }
        } else {
            e.bleedDist = 0;
        }
        updateFacing(e, dt);
        enemyWeapon(e, dt);
        enemyAudio(e, dt);
        e.raise = e.aw.atLeast(AwareState::Alert) ? 1 : 0;
    }
    spotBodies();
    stairArrivals();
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
    stageDetect0_ = mission_.detections;   // (a new section: how it is passed starts over too, #99)
    mission_.lastCombatT = -1e9;            // (and so does the engagement, #859)
    stageBodies_ = 0;
}

void Game::addAlert(double amount) {
    if (amount <= 0) {
        return;
    }
    alertQuietT_ = 0;
    alertBar_ = std::min(1.0, alertBar_ + amount);
    if (alertBar_ >= 1.0) {
        raid_ = true;
        mission_.raid = true;
    }
}

void Game::alertNoise(double x, double y, double amount, double radius) {
    double nearest = 1e18;
    for (Enemy& e : enemies) {
        if (e.dead || e.surrendered || dormant(e)) {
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
        if (!e.dead && !e.surrendered && !dormant(e) && e.aw.state == AwareState::Combat) {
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
            if (o.dead || o.surrendered || dormant(o) || o.blindT > 0) {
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
            if ((rel >= toRadians(fovDeg) / 2 && d >= bal::NEAR_SENSE) || !sightLos(o.x, o.y, body.x, body.y, std::max(std::max(0.2, supportAt(body.x, body.y, 4) + 0.05),
                                                                                                         standZ(o) > 0 ? std::min(0.95, standZ(o) + 0.45) : 0.0))) {
                continue;
            }
            body.bodyFound = true;
            stageBodies_++;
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

// ============================================================
// PERCEPTION
// ============================================================

void Game::perceive(Enemy& e, double dt) {
    e.canSee = false;
    e.seesHeadOnly = false;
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
    if (player.health <= 0) {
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
            * (lit ? bal::LIGHTNING_SIGHT_BOOST : 1.0) * (1.0 - bal::SHADOW_RANGE * shadow) * diff().sightRange;   // (#841)
    const double fovDeg = e.aw.state == AwareState::Unaware && !e.aw.fought ? bal::FOV_UNAWARE_DEG   // (#858: wary)
            : e.aw.state == AwareState::Unaware ? bal::FOV_SUSPICIOUS_DEG
            : e.aw.state == AwareState::Suspicious ? bal::FOV_SUSPICIOUS_DEG
            : bal::FOV_ALERT_DEG;
    const double fov = toRadians(fovDeg);
    const double rel = std::fabs(normAng(std::atan2(dy, dx) - e.facing));
    const bool inCone = rel < fov / 2 || d < bal::NEAR_SENSE;

    // From a hilltop he looks over low things between (not over a full-height wall).
    // From a hilltop his line runs down from his eye to your head: judged in four pieces, each at the lower of its
    // two end heights (cover next to you still hides you; low things near him do not).
    const double ez = standZ(e);
    bool seen = true;
    bool headOnly = false;
    if (offFloorSim) {
        // On another floor than you: only through windows (out of his building, into yours: crossFloorLine).
        const int kp = playerLevel_ >= 0 && playerLevel_ < static_cast<int>(levels.size()) ? levels[static_cast<size_t>(playerLevel_)].kind : 0;
        seen = d < range && inCone && crossFloorLine(curLevel, e.x, e.y, levelKind + ez + 0.8, playerLevel_, player.x, player.y,
                                           kp + playerHeadHeight(), nullptr);
    } else if (ez > 0) {
        const double h0 = std::min(0.95, ez + 0.45), h1 = playerHeadHeight();
        for (int k = 0; k < 4 && seen; k++) {
            const double a = k / 4.0, b = (k + 1) / 4.0;
            const double ha = h0 + (h1 - h0) * a, hb = h0 + (h1 - h0) * b;
            seen = sightLos(e.x + dx * a, e.y + dy * a, e.x + dx * b, e.y + dy * b, std::min(ha, hb));
        }
    } else {
        // Ducked behind cover his eye is below its top: he cannot see over it (#120).
        const double eye = 0.45 + ez - bal::DUCK_DROP * e.crouch;
        const Vec2 peek = e.peekFrom(e.coverLean);
        const double toH = e.crouch > 0.3 ? std::min(playerHeadHeight(), eye) : playerHeadHeight();
        seen = sightLos(peek.x, peek.y, player.x, player.y, toH);
        if (!seen && headLeansOut()) {
            // The body is behind the corner, the head leaning out past it is not (#73).
            const Vec2 h = leanHead();
            seen = sightLos(peek.x, peek.y, h.x, h.y, toH);
            headOnly = seen;
        }
    }
    if (d >= range || !inCone || !seen) {
        e.visibleFor = 0;
        e.aw.notSeeing(dt);
        return;
    }

    e.canSee = true;
    e.seesHeadOnly = headOnly;
    if (e.visibleFor == 0) {
        double base = e.tactic == Tactic::Ambush ? bal::REACTION_AMBUSH
                : alert ? bal::REACTION_ALERT
                : bal::REACTION_UNAWARE;
        e.reaction = base * e.prof().reaction * (0.85 + rand.nextDouble() * 0.3) * suppression::enemyReactionScale(e.underFire)
                * diff().reaction   // (#106)
                * reactionNotice(d / range, d < bal::NEAR_SENSE ? 0.0 : rel / (fov / 2), flashlightOn() ? 0.0 : shadow,
                                 envLook.detect);
        e.reaction = std::max(e.reaction, bal::REACTION_FLOOR * diff().reaction);
    }
    e.visibleFor += dt;
    e.reaction -= dt;

    double vis = (1.0 - 0.75 * d / range) * e.prof().sight * envLook.detect * (lit ? 1.3 : 1.0)
            * (1.0 - bal::SHADOW_DETECT * shadow) * (1.0 - (player.jumpH > bal::MIST_TOP ? 0.0 : mistCover(e.x, e.y, player.x, player.y)));
    if (flashlightOn()) {
        vis *= 1.4;   // a torch beam shows them where you are
    }
    if (headOnly) {
        vis *= bal::VIS_LEAN_ONLY;   // only a head round the corner: harder to make out than a whole body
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
    e.aw.see(vis / (detect * diff().detect), dt);   // (#841)

    if (e.aw.state == AwareState::Combat) {
        e.hasLkp = true;
        e.lkp = headOnly ? leanHead() : Vec2{player.x, player.y};   // a head round a corner: that corner (#73)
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

// One detection per engagement, however many soldiers (or cameras) spot you in it or how often you duck away (#859).
void Game::countDetection() {
    if (timeNow - mission_.lastCombatT > bal::ENGAGEMENT_QUIET) {
        mission_.detections++;
    }
    mission_.lastCombatT = timeNow;
}

void Game::onEnemyStateRaised(Enemy& e, AwareState from) {
    e.thinkT = 0;
    e.markerT = 0;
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
            countDetection();   // (only ever raised into combat from below it)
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
    if (e.throwT > 0) {
        return;   // winding up a grenade: he stands and throws (updateEnemyThrow)
    }
    if (e.tactic == Tactic::Retreat) {
        thinkRetreat(e);   // (updateMorale ends it once he is steady again or has lost you)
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
    if (e.patrol.empty()) {
        e.patrol.push_back({e.x, e.y});   // (a soldier with no round to walk keeps to where he is)
    }
    e.patrolIdx = (e.patrolIdx + 1) % static_cast<int>(e.patrol.size());
    setGoal(e, e.patrol[static_cast<size_t>(e.patrolIdx)], 3);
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
    if (e.searchIdx >= 3 && (e.aw.fought || raid_) && randomReachableNear({e.x, e.y}, 250, 700, p, 10, e.stage)) {
        // Wary after a fight (or in a raid): he does not stand down, he moves on and checks somewhere else (#129).
        e.heardPos = p;
        e.searchIdx = 0;
        return;
    }
    if (e.searchIdx < 3 && randomReachableNear(e.heardPos, 100, 300, p, 10, e.stage)) {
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
    // (#857) With neither a sighting nor a sound to go on, he works from where he stands, not the map origin.
    const Vec2 target = e.hasLkp && e.lkpAge < 45 ? e.lkp : e.hasHeard ? e.heardPos : e.hasLkp ? e.lkp : self;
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
    if (planEnemyThrow(e)) {
        return;   // you went to ground where he lost you: a frag to flush you out (#95)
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
        if (e.searchIdx > 0 && !e.searchPts.empty()) {   // (its last spot is checked too)
            clearedSearchSpots.push_back({e.searchPts.back(), timeNow});
        }
        Vec2 p;
        if (randomReachableNear(target, 300, 900, p, 12, e.stage)) {
            buildSearch(e, p);
        } else {
            return;
        }
    }
    if (e.searchIdx > 0) {   // the spot he has just been to is checked: the squad need not look there again (#180)
        clearedSearchSpots.push_back({e.searchPts[static_cast<size_t>(e.searchIdx - 1)], timeNow});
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
    // Pinned by your rounds cracking past him: he stops advancing, ducks into cover (or, with none near, holds
    // still) and fights from there until it fades.
    if (suppression::pinned(e.underFire) && (e.canSee || e.hasLkp)) {
        const Vec2 threat = e.canSee ? Vec2{player.x, player.y} : e.lkp;
        if (e.tactic != Tactic::Cover) {
            setTactic(e, Tactic::Cover);
            Vec2 spot;
            const double want = e.prof().preferredRange;
            if (coverSpot(e, threat, want * 0.4, want * 1.5, spot)) {
                setGoal(e, spot, 4);
            } else {
                clearGoal(e);
            }
        }
        if (!e.hasGoal) {
            e.gait = 0;
        }
        e.focus = threat;
        e.hasFocus = !e.canSee;
        return;
    }
    if (!e.canSee) {
        if (planEnemyThrow(e)) {
            return;   // flushing you out of where you went to ground with a frag (#95)
        }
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

// A rifleman who has lost you behind something his rounds cannot pass for a while throws a frag at where he last
// saw you (#95): an arc (the same flight the live grenade takes) that comes to rest near that spot and well clear of
// his squad mates and himself. One soldier at a time across the squad; he shouts first and takes a moment to wind up.
bool Game::planEnemyThrow(Enemy& e) {
    if (offFloorSim || e.posted() || e.grenades <= 0 || enemyGrenadeCd > 0 || e.grenadeTryT > timeNow || !e.hasLkp
            || e.lostSightT < bal::ENEMY_GRENADE_MIN_HIDDEN || e.lostSightT > bal::ENEMY_GRENADE_FRESH
            || e.lkpAge > bal::ENEMY_GRENADE_FRESH || e.stun > 0
            || e.blindT > 0 || e.tactic == Tactic::Flee || e.tactic == Tactic::Retreat) {
        return false;
    }
    const double d = dist({e.x, e.y}, e.lkp);
    if (d < bal::ENEMY_GRENADE_MIN_RANGE || d > bal::ENEMY_GRENADE_MAX_RANGE || los(e.x, e.y, e.lkp.x, e.lkp.y)) {
        return false;   // too near, too far, or he could just shoot at it
    }
    e.grenadeTryT = timeNow + bal::ENEMY_GRENADE_RETRY;
    // Clear of every soldier (and where those walking somewhere are going), unless a wall shields him from it.
    auto clearOfSquad = [&](double x, double y) {
        for (const Enemy& o : enemies) {
            if (o.dead || o.surrendered) {
                continue;
            }
            const bool near = std::hypot(o.x - x, o.y - y) < bal::GRENADE_RADIUS && los(x, y, o.x, o.y);
            const bool going = o.hasGoal && &o != &e && std::hypot(o.goal.x - x, o.goal.y - y) < bal::GRENADE_RADIUS;
            if (near || going) {
                return false;
            }
        }
        return true;
    };
    const double bearing = std::atan2(e.lkp.y - e.y, e.lkp.x - e.x);
    static const double kTurn[] = {0, 0.12, -0.12, 0.25, -0.25, 0.4, -0.4, 0.6, -0.6};   // (wide ones: a bank shot)
    static const double kPower[] = {350, 550, 750, 1000, 1300, 1650};
    static const double kLoft[] = {1.0, 1.8, 2.6};
    std::vector<TrajPt> path, bounces;
    for (double turn : kTurn) {
        const double a = bearing + turn;
        double sx = e.x + std::cos(a) * 30, sy = e.y + std::sin(a) * 30;
        if (!isFree(sx, sy, 6)) {
            sx = e.x;
            sy = e.y;
        }
        for (double power : kPower) {
            for (double loft : kLoft) {
                Grenade g(sx, sy, std::cos(a) * power, std::sin(a) * power, bal::GRENADE_FUSE);
                g.kind = loadout::UTIL_FRAG;
                g.vh = loft;
                TrajPt end{};
                simulateThrow(g, path, bounces, end);
                if (std::hypot(end.x - e.lkp.x, end.y - e.lkp.y) > bal::ENEMY_GRENADE_LAND_TOL || !clearOfSquad(end.x, end.y)) {
                    continue;
                }
                e.throwT = bal::ENEMY_GRENADE_WINDUP;
                e.throwFrom = {sx, sy};
                e.throwVel = {g.vx, g.vy};
                e.throwVh = g.vh;
                enemyGrenadeCd = bal::ENEMY_GRENADE_COOLDOWN;
                clearGoal(e);
                e.gait = 0;
                e.focus = e.lkp;
                e.hasFocus = true;
                enemyVoice(e, Voice::GetDown, true);   // the warning shout: it is coming
                return true;
            }
        }
    }
    return false;
}

void Game::updateEnemyThrow(Enemy& e, double dt) {
    if (e.stun > 0 || e.blindT > 0 || e.tactic == Tactic::Flee || e.tactic == Tactic::Retreat || offFloorSim) {
        e.throwT = 0;   // hit, blinded or running: the throw is off (he keeps the grenade)
        return;
    }
    e.throwT -= dt;
    if (e.throwT > 0) {
        return;
    }
    e.throwT = 0;
    e.grenades--;
    Grenade gr(e.throwFrom.x, e.throwFrom.y, e.throwVel.x, e.throwVel.y, bal::GRENADE_FUSE);
    gr.kind = loadout::UTIL_FRAG;
    gr.vh = e.throwVh;
    gr.enemy = true;
    gr.warned = true;   // (he has shouted it already)
    grenades.push_back(gr);
    if (audio.valid(sfx.whoosh)) {
        playAt(sfx.whoosh, e.x, e.y, 0.6, 900, 1.1);
    }
    e.thinkT = 0;
}

// ============================================================
// SQUAD
// ============================================================

// A soldier told to hold (by radio, or a sentry) keeps an angle rather than going to look.
// Is anyone else in the alarm actually going after it (not holding a lane, not a sentry)?
bool Game::squadActive(const Enemy& self) const {
    for (const Enemy& o : enemies) {
        if (&o != &self && !o.dead && !o.surrendered && !dormant(o) && o.aw.atLeast(AwareState::Alert)
                && o.tactic != Tactic::Retreat && !holdsPosition(o)) {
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
        if (&o == &self || o.dead || o.surrendered || dormant(o) || !o.aw.atLeast(AwareState::Alert)
                || o.aw.state == AwareState::Combat || holdsPosition(o) || o.tactic == Tactic::Flee || o.tactic == Tactic::Retreat || o.stun > 0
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
        if (&o != &self && !o.dead && o.aw.state == AwareState::Combat && !o.canSee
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
        if (&o != &self && !o.dead && o.canSee && o.tactic == Tactic::Assault) {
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
        if (!e.dead && !e.surrendered && e.tactic != Tactic::Retreat && e.aw.atLeast(AwareState::Alert) && e.hasLkp && e.lkpAge < 15) {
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
                || e->tactic == Tactic::Ambush || e->tactic == Tactic::Flee || e->tactic == Tactic::Retreat || e->posted()) {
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
    radioCall({reporter.x, reporter.y}, reporter.hasLkp ? reporter.lkp : Vec2{reporter.x, reporter.y}, reporter.id, &reporter);
}

// A call from `from` (a soldier, or a security camera: fromId -1, which nobody can silence) about something at
// `around`: the nearest few soldiers in range that are not already fighting hear it.
void Game::radioCall(Vec2 from, Vec2 around, int fromId, const Enemy* exclude) {
    std::vector<Enemy*> allies;
    for (Enemy& e : enemies) {
        if (&e != exclude && !e.dead && !e.surrendered && !dormant(e) && !e.aw.atLeast(AwareState::Combat)
                && e.personality != bal::Personality::Sentry   // a sentry holds his post anyway: he must not take a slot
                && std::hypot(e.x - from.x, e.y - from.y) < bal::RADIO_RANGE) {
            allies.push_back(&e);
        }
    }
    std::sort(allies.begin(), allies.end(), [&](const Enemy* a, const Enemy* b) {
        return std::hypot(a->x - from.x, a->y - from.y) < std::hypot(b->x - from.x, b->y - from.y);
    });
    int checkers = 0;
    for (size_t i = 0; i < allies.size() && static_cast<int>(i) < bal::RADIO_MAX_RECIPIENTS; i++) {
        double a = rand.nextDouble() * kPi * 2;
        double r = rand.nextDouble() * bal::RADIO_ERROR;
        RadioMsg msg;
        msg.from = fromId;
        msg.to = allies[i]->id;
        msg.delay = bal::RADIO_DELAY_MIN + rand.nextDouble() * (bal::RADIO_DELAY_MAX - bal::RADIO_DELAY_MIN) + i * 0.25;
        msg.pos = {around.x + std::cos(a) * r, around.y + std::sin(a) * r};
        // The nearest pair (not sentries, not too far) go and look; everyone else holds and covers a lane.
        const bool near = std::hypot(allies[i]->x - from.x, allies[i]->y - from.y) < bal::RADIO_CHECK_RANGE;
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
    // #771: by index over the calls queued before this step, each copied out. Delivering one can raise a soldier,
    // whose report (onEnemyStateRaised -> radioReport -> radioCall) appends to radioQueue: that reallocated the
    // vector under the range-for. New calls wait for the next step, and are not swept out unheard below.
    const size_t pending = radioQueue.size();
    std::vector<char> delivered(pending, 0);
    for (size_t i = 0; i < pending; i++) {
        radioQueue[i].delay -= dt;
        radioQueue[i].age += dt;
        if (radioQueue[i].delay > 0) {
            continue;
        }
        delivered[i] = 1;
        const RadioMsg m = radioQueue[i];
        Enemy* e = enemyById(m.to);
        // (#856) Nobody stops fighting, or takes in a call while down or reeling.
        if (e == nullptr || e->dead || e->surrendered || e->stun > 0 || e->aw.atLeast(AwareState::Combat) || dormant(*e)) {
            continue;
        }
        // A reporter who was killed, stunned or blinded before the call lands never got it out.
        if (m.from >= 0) {   // (a camera's call has no one to silence)
            const Enemy* from = enemyById(m.from);
            if (from == nullptr || from->dead || from->stun > 0 || from->blindT > 0) {
                continue;
            }
        }
        const AwareState before = e->aw.state;
        e->aw.alarm();
        if (before < AwareState::Alert) {
            e->duty = m.duty;   // roles are given to those just woken; someone already busy keeps theirs
        }
        // The call only replaces what he knows if that is older than the call (#856).
        if (!e->hasLkp || e->lkpAge > m.age) {
            e->hasLkp = true;
            e->lkp = m.pos;
            e->lkpVel = {0, 0};
            e->lkpAge = m.age;
        }
        if (!e->hasHeard || e->heardAge > m.age) {
            e->hasHeard = true;
            e->heardPos = m.pos;
            e->heardAge = m.age;
        }
        radioChatter(*e, m.line);
        if (e->aw.state > before) {
            onEnemyStateRaised(*e, before);
        } else {
            e->thinkT = 0;
        }
    }
    // Drop the calls handled this step (only among those that were queued before it).
    size_t keep = 0;
    for (size_t i = 0; i < radioQueue.size(); i++) {
        if (i < pending && delivered[i]) {
            continue;
        }
        if (keep != i) {
            radioQueue[keep] = std::move(radioQueue[i]);
        }
        keep++;
    }
    radioQueue.resize(keep);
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

// Where to aim at the player at `p` so a round of `speed` meets him (#67): his velocity times the flight time, times
// `share` of it. Standing still: p.
Vec2 Game::leadPoint(const Enemy& e, Vec2 p, double speed, double share) const {
    const double vx = velX, vy = velY;
    if (std::hypot(vx, vy) < 1.0) {
        return p;
    }
    const double t = std::hypot(p.x - e.x, p.y - e.y) / speed;
    return {p.x + vx * t * share, p.y + vy * t * share};
}

// A soldier's rough judgement of the lead, drawn per shot (AIM_LEAD_MIN..MAX).
double Game::leadShare() {
    return bal::AIM_LEAD_MIN + rand.nextDouble() * (bal::AIM_LEAD_MAX - bal::AIM_LEAD_MIN);
}

void Game::fireEnemyShot(Enemy& e, Vec2 target, double spread) {
    // Sum of uniforms: most rounds near the aim point, a few wide.
    double err = (rand.nextDouble() + rand.nextDouble() + rand.nextDouble() - 1.5) / 1.5 * spread * diff().aimSpread;
    double angle = angleTo(e, target) + err;
    const Vec2 peek = e.peekFrom(e.coverLean);
    Bullet b = Bullet::enemyShot(peek.x + std::cos(angle) * 25, peek.y + std::sin(angle) * 25, angle);
    b.shooter = e.id;
    b.tracer = e.nextRoundIsTracer();
    b.damage = (bal::ENEMY_DAMAGE_MIN + rand.nextDouble() * (bal::ENEMY_DAMAGE_MAX - bal::ENEMY_DAMAGE_MIN)) * e.stats().damage
            * diff().enemyDamage;   // (#106)
    if (e.type == EnemyType::Sniper) {
        // A full-power rifle round: fast enough to reach across the map, and through more cover.
        b.speed = bal::SNIPER_ROUND_SPEED;
        b.life = 1.4;
        b.power = 110;
    }
    // Aimed at the chest: waist-high cover stops it if the player crouches. The round leaves his gun (up a hill, up
    // there) and runs straight to the chest (on a crate or a hill the player's chest is up with him). (After the
    // speed is set: the slope per second depends on it.)
    double chest = (player.crouched ? 0.22 : 0.38) + player.jumpH;
    double up = 0;   // his floor over yours, in storeys
    if (offFloorSim) {
        // Fired from another floor than yours (through a window: perceive found the line): the round flies in your
        // floor's frame, so his height is put over (or under) yours; aimed at your head, which shows in the window.
        // Glass on his floor along the way breaks now (yours breaks as the round flies through it).
        const int kp = playerLevel_ >= 0 && playerLevel_ < static_cast<int>(levels.size()) ? levels[static_cast<size_t>(playerLevel_)].kind : 0;
        up = levelKind - kp;
        chest = playerHeadHeight();   // (the very line perceive saw you by: eye to head)
        b.height01 = standZ(e) + 0.8 + up;   // along the line he sees you by (from his gun at 0.38 it clips the sill)
        b.groundH = -kp;
        std::vector<CrossPane> panes;
        crossFloorLine(curLevel, e.x, e.y, levelKind + standZ(e) + 0.8, playerLevel_, target.x, target.y, kp + chest, &panes);
        for (const CrossPane& p : panes) {
            if (p.level == curLevel) {
                breakPane(p.key, p.x, p.y);
            }
        }
    }
    if (!offFloorSim) {
        b.height01 = standZ(e) + 0.38 - bal::DUCK_DROP * e.crouch;   // (from a crouch the muzzle is lower, #120)
    }
    const double reach = std::max(1.0, std::hypot(target.x - e.x, target.y - e.y));
    b.vVel = (chest - b.height01) / reach * b.speed;
    enemyBullets.push_back(b);
    e.ammo--;
    e.muzzleT = 0.08;
    enemyShotSound(e);
    // A grey puff at the muzzle and a spent case thrown out to his right, so a firing position reads from a distance.
    // Only on the floor you are on and near enough to see; cosmetic randomness comes from fxRand, never rand.
    if (!offFloorSim && std::hypot(e.x - player.x, e.y - player.y) < 2500 && particles.size() <= 600u) {
        const double mx = peek.x + std::cos(angle) * 25, my = peek.y + std::sin(angle) * 25;
        const double drift = angle + (fxRand.nextDouble() - 0.5) * 1.2;
        const double driftSpeed = 6 + fxRand.nextDouble() * 8;
        Particle puff(mx, my, std::cos(drift) * driftSpeed, std::sin(drift) * driftSpeed,
                      0.8 + fxRand.nextDouble() * 0.4, RGBA(150, 150, 155, 60), 5 + fxRand.nextInt(3));
        puff.vz = 0.05 + fxRand.nextDouble() * 0.1;
        puff.height01 = b.height01;
        puff.dust = true;
        particles.push_back(puff);
        const double throwA = angle + kPi * 0.5 + (fxRand.nextDouble() - 0.5) * 0.5;
        const double throwSpeed = 60 + fxRand.nextDouble() * 50;
        Particle casing(mx, my, std::cos(throwA) * throwSpeed, std::sin(throwA) * throwSpeed, 1.0,
                        RGBA(196, 148, 58), 1 + fxRand.nextInt(2));
        casing.vz = 0.6 + fxRand.nextDouble() * 0.3;
        casing.gravity = 3.0;
        casing.height01 = b.height01;
        // Lives just long enough to drop the height of his muzzle to the floor under him.
        const double drop = std::max(0.0, b.height01 - standZ(e));
        casing.life = (casing.vz + std::sqrt(casing.vz * casing.vz + 2 * casing.gravity * drop)) / casing.gravity;
        particles.push_back(casing);
    }
    emitSound(e.x, e.y, bal::NOISE_ENEMY_GUNFIRE, sound::Category::Gunfire, e.id, 0.6);
    pings.emplace_back(e.x, e.y);
}

// A guessed position put somewhere the soldier could walk to: the nearest open cell he can reach, or the true spot
// when there is none near (a guess inside a wall or beyond the compound wall sends nobody on a hopeless path).
Vec2 Game::guessSpot(const Enemy& e, Vec2 guess, Vec2 truth) const {
    const int comp = nav.componentAt(e.x, e.y);
    int cx = 0, cy = 0;
    if (nav.nearestWalkable(guess.x, guess.y, 3, cx, cy) && (comp < 0 || nav.component(cx, cy) == comp)) {
        return nav.center(cx, cy);
    }
    return truth;
}

// Behind low cover a soldier ducks (#120): while he reloads, between bursts and with rounds cracking past him, and
// rises to fire. Low cover: something waist-high (not a full wall) just ahead of him toward you.
void Game::updateEnemyCrouch(Enemy& e, double dt) {
    double crouch = 0, lean = 0;
    if (!e.surrendered && e.stun <= 0 && (e.tactic == Tactic::Cover || (e.posted() && e.tactic != Tactic::Retreat)) && e.aw.atLeast(AwareState::Alert)) {
        const double a = std::atan2(player.y - e.y, player.x - e.x);
        const RayHit h = raycast(e.x, e.y, a, bal::DUCK_COVER_REACH, 0.0);
        const bool low = h.idx >= 0 && wallHeight[static_cast<size_t>(h.idx)] >= bal::DUCK_COVER_MIN
                && wallHeight[static_cast<size_t>(h.idx)] <= bal::PERCH_MAX;
        // (Not 'and he can see you': ducked he cannot, and he has to come up to look.)
        const bool aboutToFire = e.burstLeft > 0 || (e.shotT < bal::DUCK_RISE_LEAD && e.ammo > 0 && e.aw.state == AwareState::Combat);
        const bool peeking = aboutToFire || (e.aw.state == AwareState::Alert && std::fmod(timeNow + e.id * 0.37, 2.0) < 0.8);
        const bool hiding = e.reloadT > 0 || e.underFire > 0.4 || !peeking;
        if (low) {
            if (hiding) crouch = 1;
            else if (e.type == EnemyType::MachineGunner) {
                // Brace as low as the nest wall permits while keeping the muzzle clear.
                crouch = std::clamp((0.38 - wallHeight[h.idx] - 0.02) / bal::DUCK_DROP, 0.0, 0.75);
            }
        } else if (!hiding && h.idx >= 0) {
            for (double side : {-1.0, 1.0}) {
                const Vec2 peek = e.peekFrom(side);
                if (isFree(peek.x, peek.y, 3) && sightLos(peek.x, peek.y, player.x, player.y)) {
                    lean = side;
                    break;
                }
            }
        }
    }
    e.coverLean += (lean - e.coverLean) * ease60(dt, 8);
    e.crouch += (crouch - e.crouch) * ease60(dt, 8);
}

bool Game::allyInLine(const Enemy& e, Vec2 target) const {
    const double dx = target.x - e.x, dy = target.y - e.y, l2 = dx * dx + dy * dy;
    if (l2 < 1) {
        return false;
    }
    for (const Enemy& o : enemies) {
        if (&o == &e || o.dead || o.surrendered || dormant(o)) {
            continue;
        }
        const double t = ((o.x - e.x) * dx + (o.y - e.y) * dy) / l2;
        if (t <= 0 || t >= 1) {
            continue;   // behind him, or beyond the target
        }
        if (std::hypot(o.x - (e.x + t * dx), o.y - (e.y + t * dy)) < bal::ALLY_LINE_RADIUS
                && std::fabs(standZ(o) - standZ(e)) < 0.6) {
            return true;
        }
    }
    return false;
}

bool Game::holdFireForAlly(Enemy& e, Vec2 target, double dt) {
    if (!allyInLine(e, target)) {
        e.blockedT = 0;
        return false;
    }
    e.blockedT += dt;
    e.shotT = std::max(e.shotT, 0.15);
    if (e.blockedT >= bal::ALLY_BLOCK_STEP) {
        // Step off the line: to whichever side is free.
        const double a = angleTo(e, target);
        const double side = (e.id % 2) ? 1.0 : -1.0;
        for (double s : {side, -side}) {
            const Vec2 to{e.x + std::cos(a + s * kPi / 2) * bal::ALLY_STEP_DIST, e.y + std::sin(a + s * kPi / 2) * bal::ALLY_STEP_DIST};
            if (isFree(to.x, to.y, 18)) {
                setGoal(e, to, 2);
                break;
            }
        }
        e.blockedT = 0;
    }
    return true;
}

void Game::enemyWeapon(Enemy& e, double dt) {
    const bal::TypeStats& st = e.stats();
    e.shotT -= dt;
    e.aimSettle = e.canSee ? std::min(bal::AIM_WARMUP_TIME, e.aimSettle + dt)
                           : std::max(0.0, e.aimSettle - dt * bal::AIM_WARMUP_DECAY);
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
    const Vec2 p = e.seesHeadOnly ? leanHead() : Vec2{player.x, player.y};   // a head leaning out: aim at it (#73)
    const double d = std::hypot(p.x - e.x, p.y - e.y);
    const bool onTarget = e.aw.state == AwareState::Combat && e.canSee && e.reaction <= 0 && d < st.range && facingOk(p);

    if (e.type == EnemyType::Sniper) {
        // One aimed shot at a time: the aim builds while he holds the target in his scope (the glint and the laser
        // show it), then a single heavy round; losing sight lets the aim fade.
        if (e.flash > 0) {
            e.aimT = 0;   // any hit, stunning or not, throws him off his aim
        } else if (onTarget && e.shotT <= 0 && !holdFireForAlly(e, p, dt)) {
            e.aimT += dt;
            if (e.aimT >= bal::SNIPER_AIM_TIME) {
                const double spread = bal::AIM_SPREAD * e.prof().aim * st.aim
                        * (1.0 + std::hypot(velX, velY) * bal::AIM_SPREAD_TARGET_SPEED)
                        * (e.flash > 0 ? 2.2 : 1.0) * suppression::enemySpreadScale(e.underFire);
                fireEnemyShot(e, leadPoint(e, p, bal::SNIPER_ROUND_SPEED, leadShare()), spread);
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
        // (a squad mate is judged against the line the rounds will fly, the led one)
        const Vec2 led = leadPoint(e, p, bal::ENEMY_ROUND_SPEED, 0.5 * (bal::AIM_LEAD_MIN + bal::AIM_LEAD_MAX));
        if (e.burstLeft > 0 && e.shotT <= 0 && !holdFireForAlly(e, led, dt)) {
            // Up close the aim tightens: rushing a soldier gets you shot.
            const double close = d < bal::AIM_CLOSE_RANGE ? bal::AIM_CLOSE_MULT + (1.0 - bal::AIM_CLOSE_MULT) * d / bal::AIM_CLOSE_RANGE : 1.0;
            double spread = bal::AIM_SPREAD * e.prof().aim * st.aim * close
                    * (e.moveSpeed > 10 ? bal::AIM_SPREAD_MOVING : 1.0)
                    * (1.0 + std::hypot(velX, velY) * bal::AIM_SPREAD_TARGET_SPEED)
                    * (d > 900 ? 1.3 : 1.0)
                    * (1.0 + std::min(d, 2400.0) / 4800.0)                             // accuracy fades smoothly with range
                    * (e.flash > 0 || e.stun > 0 ? 2.2 : 1.0)    // flinching from a hit
                    * suppression::enemySpreadScale(e.underFire)   // head down under your fire
                    * aimWarmup(e);   // just got you in view: the first rounds go wide (#80)
            fireEnemyShot(e, leadPoint(e, p, bal::ENEMY_ROUND_SPEED, leadShare()), spread);
            e.burstLeft--;
            e.shotT = e.burstLeft > 0 ? bal::SHOT_INTERVAL * st.shotInterval * (0.9 + rand.nextDouble() * 0.3)
                    : (st.pauseMin + rand.nextDouble() * (st.pauseMax - st.pauseMin)) * suppression::enemyPauseScale(e.underFire);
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
            && std::hypot(e.lkp.x - e.x, e.lkp.y - e.y) < (mg ? 1600 : 1000) && facingOk(e.lkp) && sightLos(e.x, e.y, e.lkp.x, e.lkp.y)
            && !holdFireForAlly(e, e.lkp, dt)) {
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

void Game::flinchEnemy(Enemy& e, double damage, double dx, double dy) {
    const double rel = normAng(std::atan2(dy, dx) - e.facing);
    e.hitSide = std::clamp(-std::sin(rel) * 1.5, -1.0, 1.0);
    e.hitDip = std::clamp(damage / bal::HIT_FLINCH_HEAVY, 0.25, 1.0);
    e.hitT = bal::HIT_FLINCH_TIME;
}

bool Game::damageEnemy(Enemy& e, double damage, double fromX, double fromY, bool headshot) {
    const double hpBefore = e.health;
    if (e.surrendered && !e.shotSurrendered && !enemyBlast_ && !enemyRound_) {
        e.shotSurrendered = true;
        mission_.executions++;   // shooting a man with his hands up costs grade points (and pays nothing: see killEnemy)
    }
    e.health -= damage;
    e.flash = 0.12;
    flinchEnemy(e, damage, fromX - e.x, fromY - e.y);
    // (#839) Only a heavy hit staggers him, and not again for a moment: light automatic fire no longer keeps him
    // from shooting back. Every hit still flinches him (above).
    constexpr double kStunDamage = 30, kStunHeavy = 100, kStunMin = 0.05, kStunMax = 0.25, kStunCooldown = 0.5;
    if (damage >= kStunDamage && e.stunCd <= 0) {
        const double heavy = std::min(1.0, (damage - kStunDamage) / (kStunHeavy - kStunDamage));
        e.stun = std::max(e.stun, kStunMin + (kStunMax - kStunMin) * heavy);
        e.stunCd = kStunCooldown;
    }
    spillBlood(e.x, e.y, fromX, fromY, headshot ? 1.7 : 1.0, false);
    if (e.health <= 0) {
        killEnemy(e, headshot);
        return true;
    }
    if (e.surrendered) {
        return false;   // wounded on his knees: no alarm, no radio call
    }
    moraleHit(e, bal::MORALE_HIT + bal::MORALE_HIT_PER_HP * std::min(damage, std::max(0.0, hpBefore)) / std::max(1.0, e.maxHealth));
    if (e.voiceCd <= 0.5 && rand.nextDouble() < 0.75) {
        enemyCry(e, sfx.pain, false, 0.85, 1200, 0.95 + fxRand.nextDouble() * 0.1);
        e.voiceCd = std::max(e.voiceCd, 0.8);
    }
    // Being shot is credible evidence: they know the rough direction.
    const AwareState before = e.aw.state;
    e.aw.alarm();
    // (Hurt by a soldier's own frag, or a car or barrel a soldier's round set off: nothing about the player to learn,
    // #739.)
    if (!e.canSee && !enemyBlast_ && !enemyRound_) {
        // Shot by someone he cannot see: he knows the rough direction, vaguer the farther the shot came from (#109).
        double a = rand.nextDouble() * kPi * 2;
        const double err = bal::HIT_ERR_BASE + std::hypot(fromX - e.x, fromY - e.y) * bal::HIT_ERR_PER_DIST;
        e.hasLkp = true;
        const double r = err * rand.nextDouble();   // anywhere within the error, not on a ring at it
        e.lkp = guessSpot(e, {fromX + std::cos(a) * r, fromY + std::sin(a) * r}, {fromX, fromY});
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
    return false;
}

void Game::killEnemy(Enemy& enemy, bool headshot, bool byCar) {
    if (enemy.dead) {
        return;
    }
    const bool ownFrag = enemyBlast_;   // killed by a soldier's grenade (#95): nobody's kill, like a car's
    const bool theirBlast = enemyRound_ && !ownFrag;   // a car or barrel their round blew up (#32): nobody's kill too
    byCar = byCar || ownFrag || theirBlast;
    enemy.dead = true;
    enemy.vx = 0;
    enemy.vy = 0;
    enemy.health = 0;
    enemy.deathT = 0;
    enemy.bodyLife = bal::BODY_DESPAWN_MIN + rand.nextDouble() * (bal::BODY_DESPAWN_MAX - bal::BODY_DESPAWN_MIN);
    enemy.bodyFound = false;
    // They crumple where they stand: the knees give and the body folds down, the round only nudging it away
    // from you (a blast throws it harder: see blast()).
    enemy.rag.start(enemy.x, enemy.y, supportAt(enemy.x, enemy.y, 10) * WALL_WORLD_HEIGHT, enemy.facing,
                    0.52 * WALL_WORLD_HEIGHT, 0);
    // Pushed away from what killed him: you, or (run over) back along the way the car threw him.
    const double kv = std::hypot(enemy.knockVX, enemy.knockVY);
    const Vec2 from = byCar && kv > 1 ? Vec2{enemy.x - enemy.knockVX / kv * 100, enemy.y - enemy.knockVY / kv * 100} : Vec2{player.x, player.y};
    {
        const double d = std::max(1.0, std::hypot(enemy.x - from.x, enemy.y - from.y));
        const double k = 40 + rand.nextDouble() * 50;
        enemy.rag.push(headshot ? rag::HEAD : rag::CHEST, (enemy.x - from.x) / d * k, (enemy.y - from.y) / d * k, 0);
    }
    spillBlood(enemy.x, enemy.y, from.x, from.y, headshot ? 1.6 : 1.0, true);
    // Money and experience: a base reward, a headshot bonus, and a bonus if the enemy never saw the player.
    const bool undetected = enemy.aw.sinceSeen > 1e8;
    const bool executed = enemy.surrendered;   // hands up: nothing paid
    if (executed) {
        if (!enemy.shotSurrendered && !byCar) {
            enemy.shotSurrendered = true;
            mission_.executions++;   // (a kill that did not come through damageEnemy: a blast fall)
        }
        enemy.surrendered = false;
    }
    if (!byCar && !executed) {
        kills++;   // (yours: a car's kill is nobody's)
        addPoints(bal::XP_KILL + (headshot ? bal::XP_HEADSHOT : 0) + (undetected ? bal::XP_UNDETECTED : 0));
        mission_.headshots += headshot ? 1 : 0;
        mission_.undetectedKills += undetected ? 1 : 0;
    }
    int reward = bal::REWARD_KILL;
    if (headshot) {
        reward += bal::REWARD_HEADSHOT;
    }
    if (undetected) {
        reward += bal::REWARD_UNDETECTED;
    }
    if (byCar || executed) {
        reward = 0;   // run over by traffic: nobody's kill; a man with his hands up: nothing paid
    }
    earn(prog::MONEY_KILLS, reward);   // (into the mission's pot: paid when it is settled, #103)
    requestProfileSave();
    // Kill feed under the minimap (top-right corner).
    killFeed.push_back({executed ? "SURRENDERED MAN SHOT" : ownFrag ? "ENEMY KILLED  -  HIS SIDE'S GRENADE" : theirBlast ? "ENEMY KILLED  -  HIS SIDE'S FIRE" : byCar ? "ENEMY KILLED  -  HIT BY A CAR" : headshot ? "ENEMY KILLED  -  HEADSHOT" : "ENEMY KILLED", 4.0});
    if (killFeed.size() > 4) {
        killFeed.erase(killFeed.begin());
    }
    enemyCry(enemy, sfx.death, true, 0.9, 1400, 0.95 + fxRand.nextDouble() * 0.1);
    emitSound(enemy.x, enemy.y, bal::NOISE_ENEMY_DEATH, sound::Category::DeathCry, enemy.id);

    // Only nearby witnesses get the exact location. Others may hear the cry through the sound model.
    for (Enemy& o : enemies) {
        if (o.dead || o.surrendered || &o == &enemy || std::hypot(o.x - enemy.x, o.y - enemy.y) >= bal::DEATH_ALERT_RADIUS) {
            continue;
        }
        if (!dormant(o) && o.blindT <= 0 && sightLos(o.x, o.y, enemy.x, enemy.y)) {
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
    scareWitnesses(enemy, bal::MORALE_MATE_DIED_SEEN, bal::MORALE_MATE_DIED_HEARD);
    // A squad mate who sees the body calls it out: spotBodies, next frame (view cone, range, line of sight).
}
