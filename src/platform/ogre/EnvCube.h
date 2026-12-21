#pragma once

// What metal mirrors: a small cube of the game's sky (WorldSky.h: time of day, weather, clouds) over a plain ground,
// given to PBS as the reflection map of the metallic datablocks. No render passes: 6 faces of kSize^2 RGBA8 sRGB with
// mips, about 33 KB, made on the CPU only when the sky changes. Without it a metal's ambient is black: the world's
// ambient piece gives no ambient specular (W13c). Plain C++ for the headless suite.

#include "WorldSky.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace envcube {

constexpr int kSize = 32, kMips = 6;   // 32 .. 1; PBS picks a mip by roughness
constexpr float kStrength = 0.7f;      // indoor metal mirrors this sky too, so hold it down

constexpr size_t bytes() {
    size_t n = 0;
    for (int m = 0; m < kMips; ++m) n += size_t(kSize >> m) * size_t(kSize >> m) * 6 * 4;
    return n;
}

// The world direction (OGRE axes) of face +X,-X,+Y,-Y,+Z,-Z at (u, v) in 0..1. OGRE samples the cube with z flipped.
inline ogrespace::V3 direction(int face, float u, float v) {
    const float a = 2 * u - 1, b = 2 * v - 1;
    float x, y, z;
    switch (face) {
    case 0: x = 1, y = -b, z = -a; break;
    case 1: x = -1, y = -b, z = a; break;
    case 2: x = a, y = 1, z = b; break;
    case 3: x = a, y = -1, z = -b; break;
    case 4: x = a, y = -b, z = 1; break;
    default: x = -a, y = -b, z = -1; break;
    }
    const float len = std::sqrt(x * x + y * y + z * z);
    return {x / len, y / len, -z / len};
}

// The sky's colours, coarsely: the cube is remade only when this changes (not as the clouds drift).
using Key = std::array<int, 20>;
inline Key key(const w3d::View& v) {
    Key k{};
    size_t i = 0;
    auto add = [&](float x) { k[i++] = int(std::lround(x * 32)); };
    for (int c = 0; c < 3; ++c) add(v.skyTop[c]), add(v.skyHorizon[c]), add(v.fog[c]), add(v.sunCol[c]), add(v.ambOut[c]);
    add(v.sunDir[0]), add(v.sunDir[1]), add(v.sunDir[2]), add(v.clouds), add(v.fogPerUnit * 1000);
    return k;
}

inline uint8_t srgb(float linear) {
    const float c = std::clamp(linear, 0.0f, 1.0f);
    const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f;
    return uint8_t(std::lround(s * 255));
}

// All mips, largest first; each mip holds its six faces in turn (Ogre::Image2's layout).
inline std::vector<uint8_t> build(const w3d::View& view) {
    worldsky::Params sky = worldsky::fromView(view);
    sky.sunDisc = 0;   // the sun light already makes the highlight
    sky.stars = 0;
    sky.cloudTime = 0;
    std::vector<float> texels(size_t(kSize) * kSize * 6 * 3);
    for (int face = 0; face < 6; ++face)
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x) {
                const ogrespace::V3 d = direction(face, (x + 0.5f) / kSize, (y + 0.5f) / kSize);
                float col[3];
                worldsky::colour(sky, d, col);
                const float down = std::clamp(float(-d.y) * 4, 0.0f, 1.0f);
                for (int c = 0; c < 3; ++c) {
                    const float ground = 0.24f * view.ambOut[c] + 0.04f * view.sunCol[c];
                    texels[size_t((face * kSize + y) * kSize + x) * 3 + c] = kStrength * (col[c] + (ground - col[c]) * down);
                }
            }
    std::vector<uint8_t> out;
    out.reserve(bytes());
    for (int mip = 0, n = kSize; mip < kMips; ++mip, n /= 2) {
        for (size_t i = 0; i < texels.size(); i += 3) {
            for (int c = 0; c < 3; ++c) out.push_back(srgb(texels[i + c]));
            out.push_back(255);
        }
        if (n == 1) break;
        const int half = n / 2;   // box filter, in linear light
        std::vector<float> next(size_t(half) * half * 6 * 3);
        for (int face = 0; face < 6; ++face)
            for (int y = 0; y < half; ++y)
                for (int x = 0; x < half; ++x)
                    for (int c = 0; c < 3; ++c) {
                        auto at = [&](int px, int py) { return texels[size_t((face * n + py) * n + px) * 3 + c]; };
                        next[size_t((face * half + y) * half + x) * 3 + c] =
                            0.25f * (at(2 * x, 2 * y) + at(2 * x + 1, 2 * y) + at(2 * x, 2 * y + 1) + at(2 * x + 1, 2 * y + 1));
                    }
        texels = std::move(next);
    }
    return out;
}

} // namespace envcube
