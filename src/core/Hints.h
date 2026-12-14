#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "core/Settings.h"

// First-run tips (#94): short context hints shown once each, the first time the moment for them comes up in a
// mission, and remembered in the profile (Profile::hintsSeen, one bit per Hint) so they never come back.
namespace hints {

enum Hint : int {
    START = 0,   // the first seconds of the first mission: moving quietly
    GPS,         // ...then where the objective is
    HUD,         // ...and, on the REALISTIC HUD, that CLASSIC shows more
    GATE,        // next to a sealed gate for the first time
    EMPTY,       // the magazine in the gun runs dry
    SPOTTED,     // a soldier sees you for the first time
    HURT,        // hurt badly with a medkit on the rig
    UTILITY,     // a grenade or other utility on the belt
    COUNT
};

inline uint32_t bit(Hint h) { return uint32_t{1} << static_cast<int>(h); }
inline uint32_t allBits() { return (uint32_t{1} << COUNT) - 1u; }

// The tip's text; key(action) names the key bound to a settings::ACT_* action ("UNBOUND" when none).
inline std::string text(Hint h, const std::function<std::string(int)>& key) {
    switch (h) {
        case START:
            return "TIP: " + key(settings::ACT_CROUCH) + " CROUCHES. EVERY STEP AND SHOT IS A NOISE IN dB: SLOWER AND LOWER IS QUIETER";
        case GPS:
            return "TIP: " + key(settings::ACT_BIG_MAP) + " BRINGS UP THE GPS: THE MAP AROUND YOU, THE OBJECTIVE ON ITS TOP LINE";
        case HUD:
            return "TIP: " + key(settings::ACT_CHECK_AMMO) + " CHECKS AMMO AND FIRE MODE. "
                   + key(settings::ACT_COMPASS) + " RAISES THE WRIST COMPASS";
        case GATE:
            return "TIP: A SEALED GATE OPENS WHEN ITS SECTION IS DONE. WHILE NO ALARM IS UP, HOLD " + key(settings::ACT_INTERACT)
                   + " AT IT FROM INSIDE TO OVERRIDE ITS LOCK";
        case EMPTY:
            return "TIP: " + key(settings::ACT_RELOAD) + " RELOADS, " + key(settings::ACT_CHECK_AMMO) + " CHECKS THE MAGAZINE, "
                   + key(settings::ACT_LOAD_MAGS) + " LOADS LOOSE ROUNDS INTO AN EMPTY ONE";
        case SPOTTED:
            return "TIP: YOU HAVE BEEN SEEN. BREAK THEIR LINE OF SIGHT AND MOVE: THEY SEARCH WHERE THEY LAST SAW YOU";
        case HURT:
            return "TIP: " + key(settings::ACT_MEDKIT) + " TAKES OUT A MEDKIT, CLICK TO USE IT";
        case UTILITY:
            return "TIP: " + key(settings::ACT_UTIL1) + " TAKES OUT A UTILITY. HOLD CLICK TO AIM THE THROW, RELEASE TO THROW";
        default:
            return {};
    }
}

} // namespace hints
