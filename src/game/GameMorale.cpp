#include <algorithm>
#include <cmath>

#include "core/Morale.h"
#include "game/Game.h"

using namespace cfg;

// ============================================================
// MORALE, FALLING BACK, SURRENDER, ARREST
// ============================================================
//
// Every soldier carries a morale (Enemy::morale, 0..1). Scares lower it (a mate killed or giving up in his sight, a
// grenade, a flashbang, being hit; being alone and running low on ammo wear it down in a fight) by an amount his
// personality scales (bal::moraleProfile). Below his personality's line he falls back (Tactic::Retreat) toward a
// squad mate or away from you; once things are quiet it creeps back and he returns to the fight. A broken man
// (bal::MORALE_BREAK) who is cornered, alone or blinded, with you close, gives up. Your shout (shoutKey) makes a
// soldier in front of you give up with a chance that grows as his morale falls. A kneeling man is restrained with
// the held interact key (arrest): that pays more than a kill; shooting him pays nothing and costs grade points.

bool Game::freeSoldier(const Enemy& e) const {
    return !e.dead && !e.surrendered && !dormant(e);
}

bool Game::aloneInFight(const Enemy& e) const {
    for (const Enemy& o : enemies) {
        if (&o != &e && freeSoldier(o) && std::hypot(o.x - e.x, o.y - e.y) <= bal::MORALE_ALONE_RADIUS) {
            return false;
        }
    }
    return true;
}

void Game::moraleHit(Enemy& e, double base) {
    if (e.dead || e.surrendered) {
        return;
    }
    e.morale = morale::after(e.morale, e.personality, base);
    e.moraleQuietT = 0;
}

// Mates who see (or, close by, hear) `victim` fall or give up lose heart.
void Game::scareWitnesses(const Enemy& victim, double seen, double heard) {
    for (Enemy& o : enemies) {
        if (&o == &victim || !freeSoldier(o)) {
            continue;
        }
        const double d = std::hypot(o.x - victim.x, o.y - victim.y);
        if (d <= bal::MORALE_DEATH_RADIUS && o.blindT <= 0 && sightLos(o.x, o.y, victim.x, victim.y)) {
            moraleHit(o, seen);
        } else if (d <= bal::MORALE_DEATH_NEAR) {
            moraleHit(o, heard);
        }
    }
}

void Game::updateMorale(Enemy& e, double dt) {
    e.moraleQuietT += dt;
    const bal::Personality p = e.personality;
    const bool fight = e.aw.state == AwareState::Combat;
    bool draining = false;
    if (fight) {
        if (e.morale > bal::MORALE_ALONE_FLOOR && aloneInFight(e)) {
            e.morale = std::max(bal::MORALE_ALONE_FLOOR, morale::after(e.morale, p, bal::MORALE_ALONE_DRAIN * dt));
            draining = true;
        }
        if (e.ammo <= e.stats().mag * bal::MORALE_LOW_AMMO) {
            e.morale = morale::after(e.morale, p, bal::MORALE_LOW_AMMO_DRAIN * dt);
            draining = true;
        }
    }
    if (e.moraleQuietT >= bal::MORALE_QUIET_TIME && !e.canSee && !draining && e.morale < 1.0) {
        double rally = 0;
        for (const Enemy& o : enemies) {
            if (&o != &e && freeSoldier(o) && o.tactic != Tactic::Retreat && !o.canSee
                    && !morale::shouldRetreat(o.morale, o.personality)
                    && std::hypot(o.x - e.x, o.y - e.y) <= bal::MORALE_RALLY_RADIUS) {
                rally = bal::MORALE_RALLY_RATE;   // beside a steady mate out of the fight
                break;
            }
        }
        e.morale = morale::recovered(e.morale, p, dt, rally);
    }

    if (e.tactic == Tactic::Retreat) {
        if (!morale::stillRetreating(e.morale, p) || e.aw.state == AwareState::Unaware) {
            setTactic(e, Tactic::Guard);   // steady again: the next think picks the stance for what he knows
            clearGoal(e);
            e.thinkT = 0;
        }
    } else if (e.aw.atLeast(AwareState::Alert) && morale::shouldRetreat(e.morale, p)   // gunners and snipers too (#507)
               && (e.tactic != Tactic::Flee || e.tacticT >= 2.6)) {
        setTactic(e, Tactic::Retreat);
        clearGoal(e);
        e.burstLeft = 0;
        e.thinkT = 0;
        e.duty = 0;
        enemyVoice(e, Voice::CallForBackup);
    }
}

// Where a man who has lost heart goes: the nearest squad mate who is farther from you than he is, else back away from you.
bool Game::retreatPoint(const Enemy& e, Vec2& out) {
    const Vec2 p{player.x, player.y};
    const double mine = std::hypot(e.x - p.x, e.y - p.y);
    const Enemy* best = nullptr;
    double bestD = 1e18;
    for (const Enemy& o : enemies) {
        if (&o == &e || !freeSoldier(o) || std::hypot(o.x - p.x, o.y - p.y) < mine + 150) {
            continue;
        }
        const double d = std::hypot(o.x - e.x, o.y - e.y);
        if (d < bestD) {
            bestD = d;
            best = &o;
        }
    }
    if (best != nullptr && randomReachableNear({best->x, best->y}, 40, 220, out, 10)) {
        return true;
    }
    const double away = std::atan2(e.y - p.y, e.x - p.x);
    static const double kTurn[] = {0.0, 0.7, -0.7, 1.4, -1.4};
    for (double t : kTurn) {
        const double a = away + t;
        if (randomReachableNear({e.x + std::cos(a) * (bal::RETREAT_MIN_DIST + 200), e.y + std::sin(a) * (bal::RETREAT_MIN_DIST + 200)},
                                0, 250, out, 16)
                && std::hypot(out.x - p.x, out.y - p.y) > mine + 100) {
            return true;
        }
    }
    return false;
}

void Game::thinkRetreat(Enemy& e) {
    if (offFloorSim) {
        return;   // the player is on another floor: nothing to fall back from, nobody to give up to
    }
    const Vec2 p{player.x, player.y};
    const double d = std::hypot(e.x - p.x, e.y - p.y);
    bool cornered = false;
    if (!e.hasGoal || arrived(e, 60)) {
        Vec2 pt;
        if (retreatPoint(e, pt) && std::hypot(pt.x - e.x, pt.y - e.y) > 80) {
            setGoal(e, pt, 4);
        } else {
            clearGoal(e);
            cornered = d < 400;   // nowhere better to go, and you are close
        }
    }
    if (e.morale <= bal::MORALE_BREAK && d <= bal::MORALE_BREAK_RANGE && (cornered || e.blindT > 0 || aloneInFight(e))) {
        surrender(e);
    }
}

void Game::surrender(Enemy& e) {
    if (e.dead || e.surrendered) {
        return;
    }
    e.surrendered = true;
    if (e.canSee || sightLos(player.x, player.y, e.x, e.y)) {   // where he last saw you, kept for if he gets up (#862)
        e.hasLkp = true;
        e.lkp = {player.x, player.y};
        e.lkpVel = {0, 0};
        e.lkpAge = 0;
    }
    e.stairTo = -1;
    setTactic(e, Tactic::Guard);
    clearGoal(e);
    e.vx = e.vy = 0;
    e.moveSpeed = 0;
    e.gait = 0;
    e.burstLeft = 0;
    e.aimT = 0;
    e.raise = 0;
    e.duty = 0;
    e.canSee = false;
    e.facing = std::atan2(player.y - e.y, player.x - e.x);
    killFeed.push_back({"ENEMY SURRENDERED", 4.0});
    if (killFeed.size() > 4) {
        killFeed.erase(killFeed.begin());
    }
    scareWitnesses(e, bal::MORALE_MATE_SURRENDERED, 0);
}

// A surrendered man left alone gets up with his rifle (#507): still shaken (just under his line, so he falls back
// toward his mates rather than charging), alert, and expecting you where he last saw you.
void Game::standDown(Enemy& e) {
    if (e.dead || !e.surrendered) {
        return;
    }
    e.surrendered = false;
    e.unwatchedT = 0;
    e.morale = bal::moraleProfile(e.personality).retreatBelow - 0.02;
    e.moraleQuietT = 0;
    const AwareState before = e.aw.state;
    e.aw.alarm();
    if (e.aw.state > before) {
        onEnemyStateRaised(e, before);
    }
    // (#862) He says so as he gets up, and knows only where he last saw you, not where you are now.
    enemyVoice(e, Voice::WatchMyBack, true);
    setTactic(e, Tactic::Retreat);
    clearGoal(e);
    e.thinkT = 0;
}

// Z: a shout. Soldiers in front of you, in sight and in range, may drop their guns and kneel (the chance is
// morale::yieldChance); the rest hear it, and one who was calm turns on you.
void Game::shoutKey() {
    if (player.health <= 0 || shoutCd_ > 0) {
        return;
    }
    shoutCd_ = bal::SHOUT_COOLDOWN;
    std::vector<Enemy*> failed;
    std::vector<Enemy*> yielded;
    for (Enemy& e : enemies) {
        if (!freeSoldier(e)) {
            continue;
        }
        const double d = std::hypot(e.x - player.x, e.y - player.y);
        if (d > bal::SHOUT_RANGE
                || std::fabs(normAng(std::atan2(e.y - player.y, e.x - player.x) - player.angle)) > toRadians(bal::SHOUT_CONE_DEG)
                || !sightLos(player.x, player.y, e.x, e.y)) {
            continue;
        }
        morale::YieldCase c;
        c.dist = d;
        c.unaware = e.aw.state < AwareState::Alert;
        c.blind = e.blindT > 0;
        c.alone = aloneInFight(e);
        c.posted = e.posted();
        if (rand.nextDouble() < morale::yieldChance(e.morale, e.personality, c)) {
            yielded.push_back(&e);
        } else {
            failed.push_back(&e);
        }
    }
    for (Enemy* e : yielded) {
        surrender(*e);   // before the noise: a man with his hands up is not listening for the alarm
    }
    for (Enemy* e : failed) {
        const AwareState before = e->aw.state;
        e->aw.alarm();
        e->hasHeard = true;
        e->heardPos = {player.x, player.y};
        e->heardAge = 0;
        if (e->aw.state > before) {
            onEnemyStateRaised(*e, before);
        }
        e->thinkT = 0;
    }
    playerNoise(bal::NOISE_SHOUT, sound::Category::Voice, "SHOUTING");
}

int Game::arrestTarget() const {
    if (player.health <= 0) {
        return -1;
    }
    int best = -1;
    double bestD = bal::ARREST_RANGE;
    for (size_t i = 0; i < enemies.size(); i++) {
        const Enemy& e = enemies[i];
        if (e.dead || !e.surrendered) {
            continue;
        }
        const double d = std::hypot(e.x - player.x, e.y - player.y);
        if (d > bestD) {
            continue;
        }
        if (d > 30 && std::cos(normAng(std::atan2(e.y - player.y, e.x - player.x) - player.angle)) < 0.5) {
            continue;   // not in front of you
        }
        if (!sightLos(player.x, player.y, e.x, e.y)) {
            continue;   // not through a wall
        }
        best = static_cast<int>(i);
        bestD = d;
    }
    return best;
}

void Game::updateArrest(double dt) {
    shoutCd_ = std::max(0.0, shoutCd_ - dt);
    if (!input.interact || player.health <= 0 || doorInFront() >= 0) {
        arrestId_ = -1;
        arrestT_ = 0;
        return;
    }
    const int idx = arrestTarget();
    if (idx < 0) {
        arrestId_ = -1;
        arrestT_ = 0;
        return;
    }
    Enemy& e = enemies[static_cast<size_t>(idx)];
    if (arrestId_ != e.id) {
        arrestId_ = e.id;
        arrestT_ = 0;
    }
    arrestT_ += dt;
    if (arrestT_ >= bal::ARREST_TIME) {
        arrest(e);
        arrestId_ = -1;
        arrestT_ = 0;
    }
}

// Restrained and led off: paid more than a kill, and gone (cleared with the bodies, but never counted as one).
void Game::arrest(Enemy& e) {
    if (e.dead || !e.surrendered) {
        return;
    }
    addPoints(bal::XP_ARREST);
    earn(prog::MONEY_ARRESTS, bal::REWARD_ARREST);
    mission_.arrests++;
    requestProfileSave();
    killFeed.push_back({"ENEMY ARRESTED", 4.0});
    if (killFeed.size() > 4) {
        killFeed.erase(killFeed.begin());
    }
    e.dead = true;            // off the roster: the section counts him cleared, nothing finds a body
    e.bodyFound = true;
    e.surrendered = false;
    e.deathT = e.bodyLife + 1.0;
    e.vx = e.vy = 0;
}
