#pragma once

#include <algorithm>
#include <cmath>

#include "core/Balance.h"

// Player suppression: enemy rounds that crack past you (near misses) raise a value 0..1 that decays over a few
// seconds. It softens and darkens the lens (shared with the injury look), muffles the world's sounds, and
// loosens your aim. Pure functions, platform independent and tested; Game keeps the value.
namespace suppression {

// How much one round adds when it passes `dist` units from you (it came within bal::BULLET_WHIZ_RANGE, or adds
// nothing). `weight` is 1 for an ordinary round, more for a sniper's.
inline double fromMiss(double dist, double weight = 1.0) {
    if (dist >= bal::BULLET_WHIZ_RANGE || weight <= 0) {
        return 0.0;
    }
    const double near = 1.0 - std::max(0.0, dist) / bal::BULLET_WHIZ_RANGE;
    return bal::SUPPRESS_PER_ROUND * weight * std::pow(near, bal::SUPPRESS_FALLOFF);
}

inline double add(double value, double amount) { return std::max(0.0, std::min(1.0, value + amount)); }

inline double decay(double value, double dt) {
    return std::max(0.0, value - dt / bal::SUPPRESS_DECAY_TIME);
}

// Multiplier on the spread of your shots.
inline double spreadScale(double value) { return 1.0 + bal::SUPPRESS_SPREAD * std::max(0.0, std::min(1.0, value)); }

struct Look {
    float blur = 0, tunnel = 0, desat = 0;
};
inline Look look(double value) {
    const double v = std::max(0.0, std::min(1.0, value));
    Look l;
    l.blur = static_cast<float>(bal::SUPPRESS_BLUR * v);
    l.tunnel = static_cast<float>(bal::SUPPRESS_TUNNEL * v);
    l.desat = static_cast<float>(bal::SUPPRESS_DESAT * v);
    return l;
}

inline bool muffles(double value) { return value >= bal::SUPPRESS_MUFFLE_AT; }

// ---- the same on a soldier: your rounds cracking past him (his value lives on Enemy::underFire) ----

// How much a soldier's nerve holds: >1 rattles easily, <1 is steadier. The sentry is the steadiest.
inline double enemyRattle(bal::Personality p) {
    switch (p) {
        case bal::Personality::Sentry: return 0.5;
        case bal::Personality::Aggressive: return 0.85;
        case bal::Personality::Cautious: return 1.25;
        case bal::Personality::Flanker: return 1.0;
    }
    return 1.0;
}

// What one of your rounds adds to a soldier it passes `dist` units from.
inline double enemyFromMiss(double dist, bal::Personality p) { return fromMiss(dist) * enemyRattle(p); }

// Multiplier on his spread, on the pause between his bursts, and on his reaction to a fresh sighting.
inline double enemySpreadScale(double value) { return 1.0 + bal::ENEMY_SUPPRESS_SPREAD * std::max(0.0, std::min(1.0, value)); }
inline double enemyPauseScale(double value) { return 1.0 + bal::ENEMY_SUPPRESS_PAUSE * std::max(0.0, std::min(1.0, value)); }
inline double enemyReactionScale(double value) { return 1.0 + bal::ENEMY_SUPPRESS_REACTION * std::max(0.0, std::min(1.0, value)); }

// Pinned down: he takes cover (or holds still) instead of advancing.
inline bool pinned(double value) { return value >= bal::ENEMY_SUPPRESS_COVER_AT; }

} // namespace suppression
