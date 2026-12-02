#pragma once

#include <algorithm>

#include "core/Balance.h"
#include "world/Geometry.h"

struct Door {
    double x, y, w, h;
    double slideX, slideY;
    double open01 = 0;
    bool opening = false;
    bool locked = false;
    bool sealed = false;   // a stage gate: shut until its section is cleared; cannot be picked or kicked
    bool manual = false;   // a stage gate once cleared: unlocked, but only the player opens it (soldiers will not)
    float damage = 0;      // hit points lost (gunfire, melee, blasts); at kHitPoints it breaks
    bool broken = false;
    static constexpr float kHitPoints = 150;   // any damage counts: rounds by their damage, melee, explosions
    bool barricaded = false;   // planks nailed across: more hit points, cannot be picked, only kicked, shot or blown
    bool kicked = false;  // bangs against its stop when fully open  // needs a lockpick (quiet, slow) or a kick (loud, fast)

    Door(double x_, double y_, double w_, double h_, double slideX_, double slideY_)
        : x(x_), y(y_), w(w_), h(h_), slideX(slideX_), slideY(slideY_) {}

    float hitPoints() const { return barricaded ? bal::BARRICADE_HIT_POINTS : kHitPoints; }
    double centerX() const { return x + w / 2.0; }
    double centerY() const { return y + h / 2.0; }

    bool closed() const { return open01 < 0.85; }

    // Collision box stays full-size and only slides open, so physics and
    // rendering agree while the door animates.
    IRect rect() const {
        double open = std::max(0.0, std::min(1.0, open01));
        return IRect{
                static_cast<int>(x + slideX * open),
                static_cast<int>(y + slideY * open),
                std::max(4, static_cast<int>(w)),
                std::max(4, static_cast<int>(h))};
    }
};
