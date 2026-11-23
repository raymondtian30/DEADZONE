#pragma once

// F01: the game's height fog in the OGRE world (assets/ogre/hlms, custom_ps_posExecution), from w3d::View. Plain C++
// for the headless suite: `amount` and `colour` are the shader's formulas, kept here so a test can hold them to
// legacy's (World3D.cpp kMainFs) and to env::Look::fogAmount.
//
// Legacy fogs in display space: col = mix(col, fogC, fogA), with
//   fogA = min(fogMax, dist * fogPerUnit * heightK / exp(-max(eyeZ, -50) / 260))
//   heightK = 260 * (exp(-zE / 260) - exp(-zP / 260)) / (zP - zE)   (exp(-zE / 260) when |zP - zE| <= 1)
//   fogC = fog + sunCol * 0.45 * max(dot(ray, sun), 0)^6
// where zE, zP are the eye's and the point's heights, floored at -50. PBS writes linear light to an sRGB target, so the
// piece encodes its colour to display values (exact sRGB), mixes, and decodes again.

#include "OgreSpace.h"

#include <algorithm>
#include <cmath>

namespace worldfog {

constexpr float kScaleHeight = 260.0f;   // legacy Hf
constexpr float kFloor = -50.0f;         // heights below this count as -50

// What the piece reads from the pass buffer, besides the view-space position.
struct Params {
    float fog[3];          // display colour
    float perUnit;         // fraction per unit of distance at eye height
    float max;             // the cap
    float eyeZ;            // game z of the eye
    ogrespace::V3 sun;     // OGRE space, towards the sun, unit length
    float sunCol[3];       // display colour
};

inline Params fromView(const w3d::View& v) {
    Params p{};
    std::copy_n(v.fog, 3, p.fog);
    p.perUnit = v.fogPerUnit;
    p.max = v.fogMax;
    p.eyeZ = float(v.ez);
    const double len = std::sqrt(double(v.sunDir[0]) * v.sunDir[0] + double(v.sunDir[1]) * v.sunDir[1] +
                                 double(v.sunDir[2]) * v.sunDir[2]);
    p.sun = len > 0 ? ogrespace::toOgre(v.sunDir[0] / len, v.sunDir[1] / len, v.sunDir[2] / len)
                    : ogrespace::V3{0, 1, 0};
    std::copy_n(v.sunCol, 3, p.sunCol);
    return p;
}

// How much fog covers a point `rise` game units above the eye and `dist` units away (0..max).
inline float amount(const Params& p, float dist, float rise) {
    const float zE = std::max(p.eyeZ, kFloor), zP = std::max(p.eyeZ + rise, kFloor);
    const float dz = zP - zE;
    const float eyeDensity = std::exp(-zE / kScaleHeight);
    const float heightK = std::abs(dz) > 1.0f ? kScaleHeight * (eyeDensity - std::exp(-zP / kScaleHeight)) / dz
                                              : eyeDensity;
    return std::min(p.max, dist * p.perUnit * heightK / eyeDensity);
}

// The fog's display colour along a unit ray (OGRE space): brighter toward the sun.
inline void colour(const Params& p, const ogrespace::V3& ray, float out[3]) {
    const double toward = std::max(0.0, ray.x * p.sun.x + ray.y * p.sun.y + ray.z * p.sun.z);
    const float glow = float(0.45 * std::pow(toward, 6.0));
    for (int c = 0; c < 3; ++c) out[c] = p.fog[c] + p.sunCol[c] * glow;
}

// Exact sRGB, as the piece converts PBS's linear output for legacy's display-space mix.
inline float encode(float linear) {
    linear = std::max(0.0f, linear);
    return linear <= 0.0031308f ? 12.92f * linear : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
}
inline float decode(float display) {
    return display <= 0.04045f ? display / 12.92f : std::pow(std::max(0.0f, (display + 0.055f) / 1.055f), 2.4f);
}

// The fogged linear colour the piece writes for linear colour `in` at a point `dist` away along unit ray `ray`.
inline void apply(const Params& p, const ogrespace::V3& ray, float dist, const float in[3], float out[3]) {
    const float a = amount(p, dist, float(ray.y) * dist);   // OGRE y is game z
    float c[3];
    colour(p, ray, c);
    for (int k = 0; k < 3; ++k) out[k] = decode(encode(in[k]) + (c[k] - encode(in[k])) * a);
}

// The pass-buffer block the piece reads (dzFog, dzSun, dzSunCol; see DeadzoneWorld_piece_all.metal), after the
// existing W06 fields. `enabled` 0 leaves the world unfogged (W08's fog-off timing).
constexpr int kFloats = 12;
inline float* pack(const Params& p, bool enabled, float* out) {
    *out++ = p.fog[0], *out++ = p.fog[1], *out++ = p.fog[2], *out++ = p.perUnit;
    *out++ = float(p.sun.x), *out++ = float(p.sun.y), *out++ = float(p.sun.z), *out++ = p.eyeZ;
    *out++ = p.sunCol[0], *out++ = p.sunCol[1], *out++ = p.sunCol[2], *out++ = enabled ? 1.0f : 0.0f;
    return out;
}

} // namespace worldfog
