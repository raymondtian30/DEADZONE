#pragma once

#include <string>

#include "core/Weapons.h"

// The ammo check's report (T) in HUD REALISTIC: a word for the magazine in the gun and for the spares, never a
// number. CLASSIC keeps exact counts. Pure functions, platform independent and tested.
namespace magwords {

// The magazine in the gun, `rounds` left of `cap`. Boundaries on the fraction left: full at 100%, nearly full from
// 75%, about half from 40%, low from 15%, below that the last rounds, and none is empty.
inline const char* gun(int rounds, int cap) {
    if (rounds <= 0) {
        return "EMPTY";
    }
    if (cap < 1) {
        cap = 1;
    }
    if (rounds >= cap) {
        return "FULL";
    }
    const double f = static_cast<double>(rounds) / cap;
    return f >= 0.75 ? "NEARLY FULL" : f >= 0.40 ? "ABOUT HALF" : f >= 0.15 ? "LOW" : "LAST ROUNDS";
}

// The spare magazines on the rig.
inline const char* spares(int mags) {
    return mags <= 0 ? "NO SPARES" : mags == 1 ? "ONE SPARE" : mags <= 3 ? "A FEW SPARES" : "PLENTY OF SPARES";
}

inline const char* feedName(int weapon, bool fittedDrum) {
    if (fittedDrum || weapon == loadout::RPK) {
        return "DRUM";
    }
    if (weapon == loadout::SNIPER) {
        return "INTERNAL MAG";
    }
    const auto style = loadout::def(weapon).style;
    if (style == loadout::GunStyle::Lmg) {
        return "BELT BOX";
    }
    if (style == loadout::GunStyle::Shotgun && loadout::traits(weapon).shellFed) {
        return "TUBE";
    }
    return "MAG";
}

// What the check says. REALISTIC: words only. CLASSIC: exact numbers.
inline std::string report(bool classic, int rounds, int cap, int mags, const char* feed, int mode) {
    const std::string status = classic ? std::to_string(rounds) + "/" + std::to_string(cap) : gun(rounds, cap);
    const std::string spareStatus = classic ? "SPARES " + std::to_string(mags) : spares(mags);
    return std::string(feed) + " " + status + "  -  " + spareStatus + "  -  " + cfg::FIRE_MODE_NAMES[mode];
}

} // namespace magwords
