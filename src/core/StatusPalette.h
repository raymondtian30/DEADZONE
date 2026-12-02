#pragma once

#include "core/Rgba.h"
#include "core/Settings.h"

// Colours of the stealth HUD (noise meter, HEARD / ALERTED chip, minimap pings and player dot) for each colour
// blind mode (#112). OFF keeps the original green to red ramp; the other modes use hues that group can tell apart
// AND differ in lightness, so no state relies on hue alone. Platform independent.
namespace statuspal {

constexpr int kNoiseBands = 4;

// Quiet (< 42 dB), steady (< 65), loud (< 100), very loud.
inline int noiseBand(double db) {
    return db < 42 ? 0 : db < 65 ? 1 : db < 100 ? 2 : 3;
}

inline RGBA noise(int mode, int band) {
    static const RGBA off[kNoiseBands] = {RGBA(40, 220, 110), RGBA(255, 214, 60), RGBA(255, 140, 40), RGBA(255, 62, 50)};
    // Protanopia / deuteranopia: blue, teal, amber, near white (dark to light).
    static const RGBA redGreen[kNoiseBands] = {RGBA(30, 90, 220), RGBA(90, 170, 200), RGBA(255, 200, 60), RGBA(255, 255, 235)};
    // Tritanopia: green, pink, orange, dark crimson.
    static const RGBA blueYellow[kNoiseBands] = {RGBA(10, 170, 100), RGBA(255, 170, 200), RGBA(250, 140, 50), RGBA(200, 20, 60)};
    const int b = band < 0 ? 0 : band >= kNoiseBands ? kNoiseBands - 1 : band;
    switch (mode) {
        case settings::CB_PROTANOPIA:
        case settings::CB_DEUTERANOPIA: return redGreen[b];
        case settings::CB_TRITANOPIA: return blueYellow[b];
        default: return off[b];
    }
}

inline RGBA noise(int mode, double db) { return noise(mode, noiseBand(db)); }

// The HEARD (an enemy caught a sound) and ALERTED (an enemy knows where you are) chip.
inline RGBA chip(int mode, bool alerted) {
    return alerted ? noise(mode, 3) : noise(mode, 2);
}

// Gunfire pings on the minimap and the player's own dot.
inline RGBA ping(int mode) {
    return mode == settings::CB_OFF ? RGBA(255, 80, 60) : noise(mode, 2);
}
inline RGBA playerDot(int mode) {
    return mode == settings::CB_OFF ? RGBA(40, 220, 110) : mode == settings::CB_TRITANOPIA ? RGBA(10, 170, 100) : RGBA(30, 90, 220);
}

// 0.299 R + 0.587 G + 0.114 B.
inline double lightness(const RGBA& c) { return 0.299 * c.r + 0.587 * c.g + 0.114 * c.b; }

}  // namespace statuspal
