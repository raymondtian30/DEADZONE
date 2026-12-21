#pragma once

// F02d/e: what the world piece needs for wet ground and lamp glow in the haze (World3D.cpp kMainFs), from w3d::View:
// the wet flag, how hard it rains, and the lamps (position and reach, negative for a room light; colour). OGRE's
// clustered light list only holds the lamps of a pixel's own cluster, but a puddle mirrors a lamp three reaches away
// and the haze glows along the whole ray, so the piece reads all of them from the pass buffer. Plain C++ for the
// headless suite.

#include "ShaderMath.h"
#include "gfx/World3D.h"

#include <algorithm>
#include <cmath>

namespace worldwet {

constexpr int kLamps = w3d::kMaxLights;   // legacy's 32
constexpr int kFloats = 4 + 8 * kLamps;

inline float* pack(const w3d::View& v, float* out) {
    const int n = std::min<int>(kLamps, int(v.lights.size()));
    *out++ = v.wet ? 1.0f : 0.0f, *out++ = v.rain, *out++ = float(n), *out++ = v.fogGlow;
    for (int i = 0; i < kLamps; ++i) {
        const w3d::PointLight l = i < n ? v.lights[size_t(i)] : w3d::PointLight{0, 0, 0, 0, 0, 0, 0};
        *out++ = l.x, *out++ = l.y, *out++ = l.z, *out++ = l.radius;
    }
    for (int i = 0; i < kLamps; ++i) {
        const w3d::PointLight l = i < n ? v.lights[size_t(i)] : w3d::PointLight{0, 0, 0, 0, 0, 0, 0};
        *out++ = l.r, *out++ = l.g, *out++ = l.b, *out++ = 0;
    }
    return out;
}

// Legacy's value noise for the puddles (pNoise: the hash wraps its argument at 289, so it stays exact in float).
inline float hash(float x, float y) {
    x -= std::floor(x / 289.0f) * 289.0f, y -= std::floor(y / 289.0f) * 289.0f;
    const float s = std::sin(x * 127.1f + y * 311.7f) * 43758.5453f;
    return s - std::floor(s);
}
inline float noise(float x, float y) { return shadermath::valueNoise(x, y, hash); }
using shadermath::smoothstep;
// How much standing water lies at a ground point (0 dry .. 1 puddle); none off the ground (car roofs, crates).
inline float puddle(float x, float y, float z) {
    if (!(z < 2.0f && z > -0.1f)) return 0;
    const float low = noise(x * 0.0035f, y * 0.0035f) * 0.7f + noise(x * 0.017f, y * 0.017f) * 0.3f;
    return smoothstep(0.52f, 0.68f, low);
}

// #1141: how strongly the far rain sheets draw. They no longer fade with the camera's shelter: the shader skips every
// sheet segment that lies inside a building (the zone grid's indoor flag), so rain keeps falling outside a window or
// doorway while the room itself stays dry. Shelter still drives the drops near the eye, the audio and the lens. An
// upper floor or a basement keeps the old fade: the zone test there covers only the ground floor.
inline float rainSheet(float rain, int levelKind, double indoor) {
    if (!(rain > 0.0f)) return 0.0f;
    if (levelKind != 0) return static_cast<float>(rain * std::max(0.0, 1.0 - 2.0 * indoor));
    return rain;
}

} // namespace worldwet
