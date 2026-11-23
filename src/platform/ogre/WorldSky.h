#pragma once

// F02a/b, F07e: the game's sky and clouds in the OGRE world, from w3d::View. OGRE draws a sphere round the eye just
// inside the far plane (material kSky) in queue kQueue, after the opaque level and depth tested, so only pixels the
// level left empty shade it; the world piece (DeadzoneWorld_piece_ps.metal) colours them with legacy's sky
// (World3D.cpp kSkyFs) along the pixel's ray, unfogged. Plain C++ for the headless suite; `colour` is the piece's
// formula, to hold it to legacy's.

#include "OgreSpace.h"

#include <algorithm>
#include <cmath>

namespace worldsky {

constexpr int kSky = 62;          // the sky's material: outside the world texture table, beside w3d::kEffect (63)
// F07e: the world queue order. The opaque level (OGRE's default queue 10), then the sky only where nothing was drawn
// (a sphere just inside the far plane, depth tested: covered pixels skip its shading), then everything blended
// (glass, effects, mist, fading bodies) over both, in its E06/F07a sub-groups.
constexpr unsigned kLevelQueue = 10, kQueue = 11, kBlendQueue = 12;
constexpr float kRadius = 0.98f;   // of the far plane
constexpr int kSegments = 64, kRings = 32;   // the sphere: its flat faces sag 0.1 % of the radius between corners

struct Params {
    float top[3], horizon[3], fog[3];   // display colours
    float stars;                         // 0 or 1
    float sunDisc;                       // 0 or 1
    float clouds;                        // 0 clear .. 1 overcast
    float time;                          // seconds (rain)
    float cloudTime;                     // seconds, wrapped at 20,000 as legacy wraps it
    float rainSheet;                     // 0..1 (F02c)
    ogrespace::V3 sun;                   // OGRE space, unit
    float sunCol[3];
};

inline Params fromView(const w3d::View& v) {
    Params p{};
    std::copy_n(v.skyTop, 3, p.top);
    std::copy_n(v.skyHorizon, 3, p.horizon);
    std::copy_n(v.fog, 3, p.fog);
    p.stars = v.stars ? 1.0f : 0.0f;
    p.sunDisc = v.sunDisc ? 1.0f : 0.0f;
    p.clouds = v.clouds;
    p.time = v.time;
    p.cloudTime = std::fmod(v.time, 20000.0f);
    p.rainSheet = v.rainSheet;
    const double len = std::sqrt(double(v.sunDir[0]) * v.sunDir[0] + double(v.sunDir[1]) * v.sunDir[1] +
                                 double(v.sunDir[2]) * v.sunDir[2]);
    p.sun = len > 0 ? ogrespace::toOgre(v.sunDir[0] / len, v.sunDir[1] / len, v.sunDir[2] / len)
                    : ogrespace::V3{0, 1, 0};
    std::copy_n(v.sunCol, 3, p.sunCol);
    return p;
}

// The pass-buffer block after WorldFog's (dzSkyTop, dzSkyHorizon, dzSkyMisc). Sun and fog colour come from WorldFog.
constexpr int kFloats = 12;
inline float* pack(const Params& p, float* out) {
    *out++ = p.top[0], *out++ = p.top[1], *out++ = p.top[2], *out++ = p.stars;
    *out++ = p.horizon[0], *out++ = p.horizon[1], *out++ = p.horizon[2], *out++ = p.sunDisc;
    *out++ = p.clouds, *out++ = p.time, *out++ = p.cloudTime, *out++ = p.rainSheet;
    return out;
}

inline float fract(float x) { return x - std::floor(x); }
inline float smoothstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline float hash(float x, float y) { return fract(std::sin(x * 127.1f + y * 311.7f) * 43758.5453f); }
inline float noise(float x, float y) {
    const float ix = std::floor(x), iy = std::floor(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    const float a = hash(ix, iy), b = hash(ix + 1, iy), c = hash(ix, iy + 1), d = hash(ix + 1, iy + 1);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
inline float fbm(float x, float y) {
    float s = 0, a = 0.5f;
    for (int i = 0; i < 5; ++i) {
        s += a * noise(x, y);
        x *= 2.03f, y *= 2.03f, a *= 0.5f;
    }
    return s;
}

// Legacy's sky (display colour) along a unit ray in OGRE space, with its clouds (F02b), without rain (F02c).
inline void colour(const Params& p, const ogrespace::V3& ray, float out[3]) {
    const float dx = float(ray.x), dy = float(ray.z), dz = float(ray.y);   // game axes
    const float t = std::sqrt(std::clamp(dz, 0.0f, 1.0f));
    float col[3];
    for (int c = 0; c < 3; ++c) col[c] = p.horizon[c] + (p.top[c] - p.horizon[c]) * t;
    if (dz < 0) {
        const float k = std::clamp(-dz * 6, 0.0f, 1.0f);
        for (int c = 0; c < 3; ++c) col[c] = p.horizon[c] + (p.fog[c] - p.horizon[c]) * k;
    }
    const float s = float(std::max(0.0, ray.x * p.sun.x + ray.y * p.sun.y + ray.z * p.sun.z));
    const float disc = p.sunDisc * (smoothstep(0.9993f, 0.9997f, s) * 3 + std::pow(s, 64.0f) * 0.35f +
                                    std::pow(s, 8.0f) * 0.08f);
    for (int c = 0; c < 3; ++c) col[c] += p.sunCol[c] * disc;
    if (p.stars > 0 && dz > 0) {
        const float h = hash(std::floor(std::atan2(dy, dx) * 380), std::floor(dz * 380));
        if (h > 0.9965f)
            for (int c = 0; c < 3; ++c) col[c] += (0.75f + 0.25f * fract(h * 91)) * p.stars * smoothstep(0, 0.08f, dz);
    }
    if (dz > 0.01f) {   // F02b: clouds
        const float px = dx / (dz + 0.08f) * 0.9f + p.cloudTime * 0.006f, py = dy / (dz + 0.08f) * 0.9f + p.cloudTime * 0.002f;
        const float n = fbm(px * 1.4f, py * 1.4f);
        const float cover = smoothstep(0.62f - p.clouds * 0.32f, 0.92f - p.clouds * 0.2f, n);
        const float sunLen = std::sqrt(p.sunCol[0] * p.sunCol[0] + p.sunCol[1] * p.sunCol[1] + p.sunCol[2] * p.sunCol[2]);
        const float bright = 0.85f + 0.25f * fbm(px * 3 + 7, py * 3 + 7);
        const float k = cover * smoothstep(0.01f, 0.18f, dz) * 0.9f;
        for (int c = 0; c < 3; ++c) {
            const float lit = (p.horizon[c] * 1.05f + (1 - p.horizon[c] * 1.05f) * 0.55f) * (0.55f + 0.45f * sunLen);
            col[c] += (lit * bright - col[c]) * k;
        }
    }
    std::copy_n(col, 3, out);
}

} // namespace worldsky
