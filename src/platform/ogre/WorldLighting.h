#pragma once

// W07: the game's sun and sky light (w3d::View, from Game::fillWorldView: time of day, weather, lamps) as OGRE's
// directional light and hemisphere ambient. Plain C++ for the headless suite.
//
// Game::fillWorldView already decodes sRGB. Blast RGB is linear intensity (blastfx::light scales
// fixed channel ratios by power and lifetime). Neither needs another transfer function.
// OGRE blends lower and upper by 0.5 + 0.5 * N.up, so lower = 0.24 * upper gives 0.62 + 0.38 * N.up.

#include "OgreSpace.h"

#include <cmath>

namespace worldlighting {

constexpr size_t kMaxLamps = w3d::kMaxLights;
constexpr unsigned kClusterWidth = 16, kClusterHeight = 8, kClusterSlices = 24;

struct Lamp {
    ogrespace::V3 position;
    float reach;
    bool indoor;
    float floorZ;

    // Forward+ stores attenuation.y as float32. Embed half-unit slab heights exactly, keeping
    // the coefficient near 1 for stock PBS variants that still use it for distance attenuation.
    float roomCode() const { return indoor ? 1.0f + floorZ / 65536.0f : 0.0f; }
};

inline Lamp lamp(const w3d::PointLight& p) {
    return {ogrespace::toOgre(p.x, p.y, p.z), std::abs(p.radius), p.radius < 0, p.floorZ};
}

struct Light {
    ogrespace::V3 direction;          // OGRE space, the way the light travels (away from the sun)
    float sun[3], upper[3], lower[3];  // linear colours
    float shadow;                      // View::sunShadow (W09)
};

inline Light fromView(const w3d::View& v) {
    Light l{};
    const double len = std::sqrt(double(v.sunDir[0]) * v.sunDir[0] + double(v.sunDir[1]) * v.sunDir[1] +
                                 double(v.sunDir[2]) * v.sunDir[2]);
    const ogrespace::V3 towards = ogrespace::toOgre(v.sunDir[0] / len, v.sunDir[1] / len, v.sunDir[2] / len);
    l.direction = {-towards.x, -towards.y, -towards.z};
    for (int c = 0; c < 3; ++c) {
        l.sun[c] = v.sunCol[c];
        l.upper[c] = v.ambOut[c];
        l.lower[c] = 0.24f * v.ambOut[c];
    }
    l.shadow = v.sunShadow;
    return l;
}

} // namespace worldlighting
