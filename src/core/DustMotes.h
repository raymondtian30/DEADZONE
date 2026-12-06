#pragma once

// Dust motes in a ceiling lamp's beam (#187): where a mote may hang and how much of it shows. Plain math, no
// rendering: Game::addAtmosphere places the motes and draws them as soft dots in the veil pass.

#include <algorithm>

#include "core/Balance.h"

namespace dust {

// The beam's radius `below` units under the fixture.
inline double coneRadius(double below) {
    return bal::DUST_CONE_TOP + std::max(0.0, below) * bal::DUST_CONE_SPREAD;
}

inline double smooth(double e0, double e1, double x) {
    const double t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// How much of a mote shows (0..1): it lights up only inside the beam, brightest on its axis and near the lamp
// (`reach` is the lamp's radius), and only a few metres from the eye, never right in front of it.
inline double cover(double below, double sideways, double reach, double eyeDist) {
    if (below <= 0 || reach <= 0) return 0;
    const double r = coneRadius(below);
    if (sideways >= r) return 0;
    const double across = 1.0 - sideways / r;
    const double down = std::max(0.0, 1.0 - below / reach);
    const double eye = smooth(bal::DUST_NEAR_FADE, bal::DUST_NEAR_FULL, eyeDist)
                       * (1.0 - smooth(bal::DUST_FAR_FULL, bal::DUST_FAR_FADE, eyeDist));
    return across * across * down * eye;
}

} // namespace dust
