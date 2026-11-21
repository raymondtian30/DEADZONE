#pragma once

// W07: the game's sun and sky light (w3d::View, from Game::fillWorldView: time of day, weather, lamps) as OGRE's
// directional light and hemisphere ambient. Plain C++ for the headless suite.
//
// Legacy lights in display space: colour = albedo * (ambOut * hemi + sunCol * N.L) with hemi = 0.62 + 0.38 * N.z.
// PBS lights in linear space, so each legacy light value is linearised (^2.2) on its own: exact for a surface lit
// by one term, an approximation where both add (F04 settles exposure and output conversion). The hemisphere is
// linear in N.z in both: OGRE blends lower and upper by 0.5 + 0.5 * N.up, so upper = ambOut, lower = 0.24 * ambOut.

#include "OgreSpace.h"

#include <cmath>

namespace worldlighting {

constexpr size_t kMaxLamps = w3d::kMaxLights;
constexpr unsigned kClusterWidth = 16, kClusterHeight = 8, kClusterSlices = 24;

struct Lamp {
    ogrespace::V3 position;
    float reach;
    bool indoor;
};

inline Lamp lamp(const w3d::PointLight& p) {
    return {ogrespace::toOgre(p.x, p.y, p.z), std::abs(p.radius), p.radius < 0};
}

struct Light {
    ogrespace::V3 direction;          // OGRE space, the way the light travels (away from the sun)
    float sun[3], upper[3], lower[3];  // linear colours
    float shadow;                      // View::sunShadow (W09)
};

inline float linear(float c) { return std::pow(std::max(0.0f, c), 2.2f); }

inline Light fromView(const w3d::View& v) {
    Light l{};
    const double len = std::sqrt(double(v.sunDir[0]) * v.sunDir[0] + double(v.sunDir[1]) * v.sunDir[1] +
                                 double(v.sunDir[2]) * v.sunDir[2]);
    const ogrespace::V3 towards = ogrespace::toOgre(v.sunDir[0] / len, v.sunDir[1] / len, v.sunDir[2] / len);
    l.direction = {-towards.x, -towards.y, -towards.z};
    for (int c = 0; c < 3; ++c) {
        l.sun[c] = linear(v.sunCol[c]);
        l.upper[c] = linear(v.ambOut[c]);
        l.lower[c] = linear(0.24f * v.ambOut[c]);
    }
    l.shadow = v.sunShadow;
    return l;
}

} // namespace worldlighting
