#pragma once

// GLSL and Metal built-ins the plain C++ copies of the shaders need (WorldSky.h, WorldWet.h, LensReference.h), so
// the headless suite can hold each piece to its shader formula.

#include <algorithm>
#include <cmath>

namespace shadermath {

inline float fract(float x) { return x - std::floor(x); }

inline float smoothstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Value noise: `hash` at the four corners of the unit cell round (x, y), blended with a smoothstep curve.
template <class Hash> inline float valueNoise(float x, float y, Hash hash) {
    const float ix = std::floor(x), iy = std::floor(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    const float a = hash(ix, iy), b = hash(ix + 1, iy), c = hash(ix, iy + 1), d = hash(ix + 1, iy + 1);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

} // namespace shadermath
