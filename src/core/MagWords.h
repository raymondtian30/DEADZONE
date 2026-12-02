#pragma once

#include <string>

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

// What the check says. REALISTIC: words only. CLASSIC: exact numbers.
inline std::string report(bool classic, int rounds, int cap, int mags) {
    if (classic) {
        return "MAG " + std::to_string(rounds) + "/" + std::to_string(cap) + "  SPARE MAGS " + std::to_string(mags);
    }
    return std::string(gun(rounds, cap)) + "  -  " + spares(mags);
}

} // namespace magwords
