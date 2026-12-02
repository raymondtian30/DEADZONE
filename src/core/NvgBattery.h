#pragma once

#include <algorithm>
#include <cmath>

#include "core/Balance.h"

// Night-vision battery: a charge 0..1 that drains while the goggles are down, recharges slowly while they are
// up, makes the picture flicker when low and shuts the goggles off at empty. Pure functions, platform
// independent and tested; Game keeps the charge (reset every mission).
namespace nvgbat {

// One step of `dt` seconds; `on` = goggles down.
inline double step(double charge, bool on, double dt) {
    const double rate = on ? -1.0 / bal::NVG_DRAIN_SECONDS : 1.0 / bal::NVG_RECHARGE_SECONDS;
    return std::max(0.0, std::min(1.0, charge + rate * dt));
}

inline bool canTurnOn(double charge) { return charge >= bal::NVG_MIN_ON; }
inline bool isLow(double charge) { return charge < bal::NVG_LOW; }

// Multiplier on the tube's gain 0..1: steady above the low mark, then stuttering and dimming toward empty.
inline double flicker(double charge, double time) {
    if (!isLow(charge)) {
        return 1.0;
    }
    const double k = std::max(0.0, std::min(1.0, charge / bal::NVG_LOW));   // 1 just under the mark, 0 empty
    const double s = std::sin(time * 37.0) * std::sin(time * 23.0 + 1.3) + std::sin(time * 11.0);
    const double dip = std::max(0.0, s - (0.6 + 0.8 * k));   // deeper and more often as it dies
    return std::max(0.15, (0.55 + 0.45 * k) * (1.0 - std::min(0.85, dip * (1.5 - k))));
}

}  // namespace nvgbat
