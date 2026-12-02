#pragma once

#include <algorithm>

#include "core/Balance.h"

// Soldier morale maths, pure so it is testable without a Game. Morale is 0..1 (1 steady, 0 broken); the numbers are
// in core/Balance.h (bal::moraleProfile and the MORALE_ / SHOUT_ constants).
namespace morale {

// `base` is the unscaled size of a scare (a bal::MORALE_ constant); the personality's fragility scales it.
inline double after(double m, bal::Personality p, double base) {
    return std::max(0.0, std::min(1.0, m - base * bal::moraleProfile(p).fragility));
}

// Quiet time: slow recovery per second.
inline double recovered(double m, bal::Personality p, double dt, double extraRate = 0.0) {
    return std::max(0.0, std::min(1.0, m + (bal::moraleProfile(p).recover + extraRate) * dt));
}

inline bool shouldRetreat(double m, bal::Personality p) { return m < bal::moraleProfile(p).retreatBelow; }
inline bool stillRetreating(double m, bal::Personality p) {
    return m < bal::moraleProfile(p).retreatBelow + bal::MORALE_RETREAT_HYST;
}

struct YieldCase {
    double dist = 0;          // from the player
    bool unaware = false;     // has not noticed the player (not in combat)
    bool blind = false;       // flashed
    bool alone = false;       // no free squad mate close
    bool posted = false;      // a gunner or a sniper
};

// The chance one shout makes this soldier throw his hands up.
inline double yieldChance(double m, bal::Personality p, const YieldCase& c) {
    double ch = bal::SHOUT_BASE + bal::SHOUT_LOW_MORALE * (1.0 - std::max(0.0, std::min(1.0, m)));
    ch += (c.unaware ? bal::SHOUT_UNAWARE : 0.0) + (c.blind ? bal::SHOUT_BLIND : 0.0) + (c.alone ? bal::SHOUT_ALONE : 0.0);
    const double span = bal::SHOUT_RANGE - bal::SHOUT_NEAR;
    const double t = std::max(0.0, std::min(1.0, (c.dist - bal::SHOUT_NEAR) / span));
    ch *= 1.0 - t * (1.0 - bal::SHOUT_FAR_FACTOR);
    ch *= bal::moraleProfile(p).yield * (c.posted ? bal::SHOUT_POSTED_FACTOR : 1.0);
    return std::max(0.0, std::min(bal::SHOUT_MAX, ch));
}

}  // namespace morale
