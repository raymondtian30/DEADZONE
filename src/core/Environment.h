#pragma once

#include <algorithm>
#include <cmath>

#include "core/Rgba.h"

// ============================================================
// TIME OF DAY AND WEATHER
// ============================================================
//
// One Setting (what the player picked) expands into a Look: how the world
// is lit and coloured, and how it changes what enemies can see and hear.
// All the numbers are here so the mood and the balance can be tuned in one
// place.

namespace env {

enum Time { DAY = 0, DUSK, NIGHT, TIME_COUNT };
enum Weather { CLEAR = 0, RAIN, STORM, FOG, WEATHER_COUNT };

// -1 means "pick one at random" when a level is built.
struct Setting {
    int time = DAY;
    int weather = CLEAR;
};

struct Look {
    // ---- rendering ----
    double ambient = 1.0;                  // lighting multiplier for walls, floors, ceilings
    double tintR = 1, tintG = 1, tintB = 1;
    RGBA skyTop{96, 138, 200};
    RGBA skyHorizon{196, 210, 228};
    RGBA fog{150, 165, 182};
    double fogScale = 1.0;                 // multiplies the fog distance (smaller = thicker)
    bool wet = false;                      // darker, glossier surfaces and puddles
    bool stars = false;
    bool lampsOn = false;                  // lit windows and street lamps glow
    bool rain = false;
    bool lightning = false;
    double rainDensity = 0;                // 0..1

    // ---- the sun (or moon): where shadows fall ----
    double sunAz = 2.3;                    // direction TOWARD the light in the map plane (radians)
    double sunElev = 0.95;                 // height above the horizon (radians): low = long shadows
    double sunStrength = 1.0;              // 0 = no cast shadows, 1 = hard sunlight

    // ---- gameplay ----
    double sight = 1.0;                    // multiplies how far enemies see
    double detect = 1.0;                   // multiplies how fast they spot the player
    double hearingDb = 0.0;                // added to every enemy's hearing threshold

    // How much of the fog colour covers something `dist` world units from the eye (0..1). The world renderers and
    // the soldiers all use this, so a figure fades into the haze exactly like the wall behind it.
    double fogMaxAmount() const { return (fogScale < 0.4 ? 235.0 : 190.0) / 255.0; }
    double fogPerUnit() const { return 0.038 / fogScale / 255.0; }
    double fogAmount(double dist) const { return std::min(fogMaxAmount(), std::max(0.0, dist) * fogPerUnit()); }
};

inline const char* timeName(int t) {
    static const char* const k[TIME_COUNT] = {"DAY", "DUSK", "NIGHT"};
    return k[t];
}

inline const char* weatherName(int w) {
    static const char* const k[WEATHER_COUNT] = {"CLEAR", "RAIN", "STORM", "FOG"};
    return k[w];
}

inline RGBA blend(RGBA a, RGBA b, double t) {
    return RGBA(static_cast<int>(a.r + (b.r - a.r) * t), static_cast<int>(a.g + (b.g - a.g) * t),
                static_cast<int>(a.b + (b.b - a.b) * t));
}

inline Look look(const Setting& s) {
    Look l;
    switch (s.time) {
        case DUSK:
            l.ambient = 0.72;
            l.tintR = 1.12; l.tintG = 0.94; l.tintB = 0.8;
            l.skyTop = RGBA(62, 66, 124);
            l.skyHorizon = RGBA(238, 148, 86);
            l.fog = RGBA(120, 96, 96);
            l.sight = 0.8;
            l.detect = 0.85;
            l.lampsOn = true;
            l.sunElev = 0.2;
            l.sunStrength = 0.85;
            break;
        case NIGHT:
            l.ambient = 0.4;
            l.tintR = 0.82; l.tintG = 0.92; l.tintB = 1.2;
            l.skyTop = RGBA(4, 7, 18);
            l.skyHorizon = RGBA(22, 30, 52);
            l.fog = RGBA(10, 14, 24);
            l.stars = true;
            l.sunElev = 0.9;       // moonlight: faint, soft shadows
            l.sunStrength = 0.18;
            l.sight = 0.5;
            l.detect = 0.6;
            l.lampsOn = true;
            break;
        default:
            break;
    }
    switch (s.weather) {
        case RAIN:
            l.ambient *= 0.85;
            l.skyTop = blend(l.skyTop, RGBA(70, 78, 90), 0.55);
            l.skyHorizon = blend(l.skyHorizon, RGBA(104, 112, 124), 0.55);
            l.fog = blend(l.fog, RGBA(96, 104, 114), 0.4);
            l.fogScale = 0.8;
            l.wet = true;
            l.rain = true;
            l.rainDensity = 0.55;
            l.sunStrength *= 0.3;   // overcast: soft and weak
            l.stars = false;
            l.sight *= 0.92;
            l.hearingDb = 6.0;
            break;
        case STORM:
            l.ambient *= 0.68;
            l.skyTop = blend(l.skyTop, RGBA(30, 34, 44), 0.7);
            l.skyHorizon = blend(l.skyHorizon, RGBA(66, 72, 84), 0.65);
            l.fog = blend(l.fog, RGBA(60, 66, 76), 0.5);
            l.fogScale = 0.62;
            l.sunStrength *= 0.12;
            l.wet = true;
            l.rain = true;
            l.lightning = true;
            l.rainDensity = 1.0;
            l.stars = false;
            l.sight *= 0.78;
            l.hearingDb = 12.0;
            break;
        case FOG:
            l.ambient *= 0.9;
            l.skyTop = blend(l.skyTop, RGBA(150, 158, 168), 0.55);
            l.skyHorizon = blend(l.skyHorizon, RGBA(176, 182, 190), 0.7);
            l.fog = blend(l.fog, RGBA(170, 176, 184), 0.6);
            l.fogScale = 0.26;
            l.stars = false;
            l.sight *= 0.55;
            l.detect *= 0.8;
            l.hearingDb = 2.0;
            break;
        default:
            break;
    }
    return l;
}

// How much of its normal range a sound keeps after raising the hearing
// threshold by dB (the radius falls with the 64 dB/decade falloff).
inline double hearingRadiusFactor(double thresholdRaiseDb) {
    return std::pow(10.0, -thresholdRaiseDb / 64.0);
}

} // namespace env
