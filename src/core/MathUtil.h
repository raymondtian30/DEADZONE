#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "core/Config.h"
#include "core/Rgba.h"

// Small integer / colour helpers shared by the simulation and the
// software renderer. Packed colours are 0x00RRGGBB, as in the Java build.

struct Vec2 {
    double x = 0;
    double y = 0;
};

inline double dist(Vec2 a, Vec2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

inline int clamp255(int value) {
    return value < 0 ? 0 : (value > 255 ? 255 : value);
}

inline double normAng(double angle) {
    while (angle > cfg::kPi) {
        angle -= cfg::kPi * 2;
    }
    while (angle < -cfg::kPi) {
        angle += cfg::kPi * 2;
    }
    return angle;
}

// Java Math.floorMod semantics for possibly-negative dividends.
inline int floorMod(int a, int m) {
    int r = a % m;
    return r < 0 ? r + m : r;
}

inline int shadeRgb(RGBA c, int brightness) {
    int r = clamp255(static_cast<int>(c.r * brightness / 255.0));
    int g = clamp255(static_cast<int>(c.g * brightness / 255.0));
    int b = clamp255(static_cast<int>(c.b * brightness / 255.0));
    return (r << 16) | (g << 8) | b;
}

inline RGBA shade(RGBA c, int brightness) {
    return RGBA(clamp255(static_cast<int>(c.r * brightness / 255.0)),
                clamp255(static_cast<int>(c.g * brightness / 255.0)),
                clamp255(static_cast<int>(c.b * brightness / 255.0)));
}

inline int mixRgb(int r, int g, int b, int tr, int tg, int tb, int a) {
    int rr = r + (tr - r) * a / 255;
    int gg = g + (tg - g) * a / 255;
    int bb = b + (tb - b) * a / 255;
    return (rr << 16) | (gg << 8) | bb;
}

inline int mixPacked(int c, int tr, int tg, int tb, int a) {
    return mixRgb((c >> 16) & 255, (c >> 8) & 255, c & 255, tr, tg, tb, a);
}

// Stable, cheap material grain. Deliberately deterministic: it anchors
// scuffs and aggregate to the world instead of making them swim. Unsigned
// arithmetic reproduces Java's wrapping int maths without UB.
inline uint32_t materialNoise(int x, int y) {
    uint32_t n = static_cast<uint32_t>(x) * 0x1f1f1f1fu
            + static_cast<uint32_t>(y) * 0x5f356495u;
    n ^= n >> 16;
    n *= 0x45d9f3bu;
    n ^= n >> 16;
    return n;
}

// Fraction of the way to a target to move this frame, the same at any frame rate: `k` is the fraction per second
// times 60, as in the old `std::min(1.0, dt * k)`, so at 60 FPS it eases exactly as that did (#168).
inline double ease60(double dt, double k) {
    const double perFrame = std::min(k / 60.0, 0.999999);
    return 1.0 - std::pow(1.0 - perFrame, dt * 60.0);
}
