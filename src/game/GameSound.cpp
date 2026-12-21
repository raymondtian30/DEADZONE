#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

// ============================================================
// SOUND EVENTS
// ============================================================
//
// Every noise is a SoundEvent. When it is processed, enemies outside its
// free-field radius are skipped outright. For the rest, loudness at the
// listener is the better of two routes:
//   * around:  open-air path distance (Dijkstra flood over the nav grid,
//              computed once per event and shared by all listeners), with
//              closed doors counting as extra distance;
//   * through: straight-line distance minus transmission loss for every
//              wall and closed door in between.
// So a shot in a closed room is heard through the doorway down the hall,
// faintly through one wall, and not at all three rooms away.

void Game::emitSound(double x, double y, double db, sound::Category cat, int source, double life) {
    // Cross-floor shortcuts treat the source as a threat and can alarm guards outright.
    if (cat != sound::Category::DeathCry) {
        hearAcrossFloors(x, y, db);
        hearThroughWindows(x, y, db);
    }
    if (static_cast<int>(soundEvents.size()) >= bal::MAX_SOUND_EVENTS) {
        auto oldest = std::find_if(soundEvents.begin(), soundEvents.end(),
                                   [](const SoundEvent& e) { return e.processed; });
        if (oldest == soundEvents.end()) {
            return;
        }
        soundEvents.erase(oldest);
    }
    SoundEvent ev;
    ev.x = x;
    ev.y = y;
    ev.db = db;
    ev.cat = cat;
    ev.source = source;
    ev.life = life;
    ev.radius = sound::audibleRadius(db, bal::HEARING_FLOOR_DB);
    soundEvents.push_back(ev);
}

// A noise the player made: feeds the HUD meter and the event system.
void Game::playerNoise(double db, sound::Category cat, const char* label) {
    emitSound(player.x, player.y, db, cat, -1, cat == sound::Category::Footstep ? 0.3 : 0.6);
    meterNoise(db, label);
}

// Show a noise the player caused on the meter (also ones made elsewhere,
// like their grenade going off).
void Game::meterNoise(double db, const char* label) {
    if (db >= meterPeak - 3 || meterLabelT <= 0) {
        meterLabel = label;
        meterLabelT = db >= 90 ? 1.6 : 0.9;
    }
    meterPeak = std::max(meterPeak, db);
    if (db >= 85) {
        meterPulse = 1.0;
    }
}

void Game::processSoundEvents(double dt) {
    for (size_t i = 0; i < soundEvents.size(); i++) {
        if (!soundEvents[i].processed) {
            soundEvents[i].processed = true;
            SoundEvent ev = soundEvents[i];  // deliverSound may emit more events
            deliverSound(ev);
        }
    }
    for (SoundEvent& ev : soundEvents) {
        ev.age += dt;
    }
    soundEvents.erase(std::remove_if(soundEvents.begin(), soundEvents.end(),
                                     [](const SoundEvent& e) { return e.processed && e.age > e.life; }),
                      soundEvents.end());
}

double Game::carMaskDb(double x, double y) const {
    double mask = 0;
    for (const Car& c : cars) {
        if (c.wrecked || c.speed <= 1) {
            continue;
        }
        const double d = std::hypot(c.x - x, c.y - y);
        const double near = std::clamp(1.0 - (d - bal::CAR_MASK_NEAR) / (bal::CAR_MASK_FAR - bal::CAR_MASK_NEAR), 0.0, 1.0);
        mask = std::max(mask, bal::CAR_MASK_DB * near * std::min(1.0, c.speed / bal::CAR_SPEED));
    }
    return mask;
}

double Game::hearingThreshold(const Enemy& enemy) const {
    double t = bal::HEARING_THRESHOLD_DB + enemy.prof().hearingDb + diff().hearingDb;   // (#106)
    if (enemy.aw.atLeast(AwareState::Alert)) {
        t -= bal::ALERT_HEARING_BONUS_DB;
    }
    t -= enemy.aw.edge * bal::EDGE_HEARING_BONUS_DB;
    if (enemy.aw.fought && !enemy.aw.atLeast(AwareState::Alert)) {
        t -= bal::WARY_HEARING_BONUS_DB;   // (#858)
    }
    // Rain hisses over small sounds, and thunder drowns out nearly everything.
    t += envLook.hearingDb + (thunderMaskT > 0 ? bal::THUNDER_MASK_DB : 0.0);
    // The ever-moving background: gusts, aircraft and traffic cover small sounds, a lull uncovers them.
    t += ambientDb * (outdoor(zoneAt(enemy.x, enemy.y)) ? 1.0 : 0.35);
    return t;
}

// Loudness of an event at a listener, using the flood field that
// deliverSound() prepared in soundField.
double Game::perceivedDb(const SoundEvent& ev, double lx, double ly) {
    double direct = std::hypot(lx - ev.x, ly - ev.y);
    int wallsCrossed = 0;
    int doorsCrossed = 0;
    occluders(ev.x, ev.y, lx, ly, wallsCrossed, doorsCrossed);
    double through = sound::directDb(ev.db, direct, wallsCrossed, doorsCrossed);
    if (wallsCrossed == 0 && doorsCrossed == 0) {
        return through;
    }
    float pathDist = soundField.empty() ? NavGrid::INF : nav.fieldAt(soundField, lx, ly);
    double around = pathDist >= NavGrid::INF ? -1e9 : sound::freeFieldDb(ev.db, std::max<double>(direct, pathDist));
    return std::max(through, around);
}

void Game::deliverSound(const SoundEvent& ev) {
    // Spatial filter: only enemies that could possibly hear it.
    std::vector<Enemy*> listeners;
    for (Enemy& enemy : enemies) {
        if (enemy.dead || enemy.surrendered || enemy.id == ev.source || dormant(enemy)) {
            continue;
        }
        if (std::hypot(enemy.x - ev.x, enemy.y - ev.y) <= ev.radius) {
            listeners.push_back(&enemy);
        }
    }
    if (listeners.empty()) {
        return;
    }
    nav.flood({ev.x, ev.y}, ev.radius,
              [this](int door) { return door >= 0 && door < static_cast<int>(doors.size()) && doors[door].closed(); },
              bal::CLOSED_DOOR_EXTRA_DIST, soundField);
    for (Enemy* enemy : listeners) {
        double margin = perceivedDb(ev, enemy->x, enemy->y) - hearingThreshold(*enemy);
        if (ev.cat == sound::Category::Footstep) {
            margin -= carMaskDb(enemy->x, enemy->y);   // a passing engine covers footsteps (not shots or voices)
        }
        if (margin > 0) {
            enemyHears(*enemy, ev, margin);
        }
    }
}

void Game::enemyHears(Enemy& enemy, const SoundEvent& ev, double marginDb) {
    const AwareState before = enemy.aw.state;
    const double dist = std::hypot(ev.x - enemy.x, ev.y - enemy.y);
    const bool fromPlayer = ev.source == -1;
    bool alarming = sound::alarming(ev.cat);

    // Alerts do not travel across the whole map: a listener far from the source with no line to it only
    // gets suspicious and goes to look, instead of being alerted and charging the player.
    const double spread = fromPlayer ? bal::ALERT_SPREAD_PLAYER : bal::ALERT_SPREAD_ALLY;
    const bool clear = los(enemy.x, enemy.y, ev.x, ev.y);
    if (dist > spread && !clear) {
        alarming = false;
        marginDb = std::min(marginDb, bal::FAR_SOUND_MARGIN_CAP_DB);
    }

    // How precisely the source can be placed: far sounds are never pinpointed, faint ones are vaguer still, and a
    // sound that came through or round walls only gives its general direction (#109).
    double vague = std::max(0.0, 1.0 - marginDb / 30.0);
    double err = bal::HEAR_ERR_BASE + dist * (bal::HEAR_ERR_MIN + bal::HEAR_ERR_VAGUE * vague);
    if (!clear) {
        err *= bal::HEAR_ERR_OCCLUDED;
    }
    double a = rand.nextDouble() * kPi * 2;
    const Vec2 guess = guessSpot(enemy, {ev.x + std::cos(a) * err * rand.nextDouble(), ev.y + std::sin(a) * err * rand.nextDouble()},
                                 {ev.x, ev.y});

    if (fromPlayer) {
        enemy.prevHeardPos = enemy.heardPos;
        enemy.heardPos = guess;
        enemy.hasHeard = true;
        enemy.heardAge = 0;
        enemy.aw.hear(marginDb, alarming);
        heardT = 2.5;
        // A clearly heard gunshot or explosion is credible evidence of
        // where the player is, but only approximately.
        if (alarming && marginDb >= bal::ALARM_MARGIN_DB) {
            enemy.hasLkp = true;
            enemy.lkp = guess;
            enemy.lkpVel = {0, 0};
            enemy.lkpAge = 0;
        }
        if (enemy.aw.atLeast(AwareState::Alert) && before < AwareState::Alert) {
            alertedT = 3.0;
        }
    } else {
        // Allies: gunfire, shouts and death cries say "something is
        // happening over there", not where the player is.
        if (ev.cat == sound::Category::Voice && dist <= spread) {
            alarming = true;
        }
        enemy.heardPos = guess;
        enemy.hasHeard = true;
        enemy.heardAge = 0;
        enemy.prevHeardPos = guess;
        // The direct witness check handles visible deaths. A cry alone can prompt investigation.
        enemy.aw.hear(marginDb, alarming, ev.cat == sound::Category::DeathCry);
    }

    if (enemy.aw.state > before) {
        onEnemyStateRaised(enemy, before);
    } else if (enemy.aw.state == AwareState::Suspicious && enemy.tactic == Tactic::Investigate) {
        enemy.thinkT = 0;  // retarget the investigation
    }
}

// ============================================================
// NOISE METER
// ============================================================

void Game::updateNoiseMeter(double dt) {
    // Peak decays; the displayed level chases it quickly up, slowly down.
    meterPeak = std::max(bal::NOISE_IDLE, meterPeak - dt * 60.0);
    double k = meterPeak > meterDb ? std::min(1.0, dt * 22.0) : std::min(1.0, dt * 4.5);
    meterDb += (meterPeak - meterDb) * k;
    meterPulse = std::max(0.0, meterPulse - dt * 2.4);
    heardT = std::max(0.0, heardT - dt);
    alertedT = std::max(0.0, alertedT - dt);
    meterLabelT -= dt;
    if (meterLabelT <= 0) {
        bool moving = std::hypot(velX, velY) > 25;
        meterLabel = !moving ? "STILL" : player.crouched ? "CROUCH WALK" : player.sprinting ? "SPRINTING" : "WALKING";
    }
}

// ---- the mission score (#174; core/Music.h) ----

void Game::updateMusic(double dt) {
    if (player.health <= 0) {
        if (!musicDeathPlayed_) {
            musicDeathPlayed_ = true;
            audio.playStinger(music::STING_DEATH, static_cast<float>(bal::MUSIC_STING_VOL));
        }
        return;
    }
    musicDeathPlayed_ = false;
    int searching = 0, engaging = 0;
    if (!missionDone) {
        for (const Enemy& e : enemies) {
            if (e.dead || e.surrendered) {
                continue;
            }
            if (e.aw.state == AwareState::Combat) {
                engaging++;
            } else if (e.aw.state == AwareState::Alert) {
                searching++;
            }
        }
    }
    if (music_.update(searching, engaging, sinceShot, dt)) {
        audio.playStinger(music::STING_SPOTTED, static_cast<float>(bal::MUSIC_STING_VOL));
    }
}

void Game::applyMusic(music::Mode mode) {
    const std::array<float, music::LAYER_COUNT> g = music::layerGains(mode, music_.level, player.health <= 0);
    for (int l = 0; l < music::LAYER_COUNT; l++) {
        audio.setMusic(l, g[static_cast<size_t>(l)]);
    }
}
