#pragma once

// What a blast looks like at an age (#143): a split-second white flash, a fireball of many soft puffs that each drift
// out, roll upward and cool from white-yellow through orange to a dark red, grey smoke puffs climbing above it and a
// ring of dust running out along the ground; plus the short orange-white light the flash throws on its surroundings.
// Platform independent: both renderers (the canvas sprites and the 3D effects mesh) draw the same puffs.

#include "core/Balance.h"
#include "core/Config.h"
#include "core/Rgba.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace blastfx {

// One soft round puff: world offset from the blast point (dx, dy), height above the ground (z, world units),
// radius (world units), colour and opacity 0..1. A puff is opaque in the middle and fades to nothing at its rim.
struct Puff {
    double dx, dy, z, radius;
    RGBA color;
    double alpha;
    bool airborneDebris = false;   // smoke and dust receive distance fog, fire and flash stay emissive
};

inline constexpr double LIFE = 1.6;   // seconds a blast is drawn for (Game drops its Fireball then)

// A number 0..1 from the blast's seed, a puff index and a channel.
inline double rnd(uint32_t seed, int i, int k) {
    uint32_t h = seed * 0x9E3779B1u ^ static_cast<uint32_t>(i) * 0x85EBCA77u ^ static_cast<uint32_t>(k) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return (h & 0xFFFFFFu) / static_cast<double>(0x1000000);
}

inline RGBA mix(RGBA a, RGBA b, double k) {
    k = std::clamp(k, 0.0, 1.0);
    auto ch = [k](int x, int y) { return static_cast<int>(x + (y - x) * k + 0.5); };
    return RGBA(ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b));
}

// The puffs of a blast of `size` (1 = grenade) at age `t`, back to front within the blast: smoke, dust, fire, flash.
// Nothing has any size at t = 0 and nothing is left at LIFE.
inline void puffs(double size, double t, uint32_t seed, std::vector<Puff>& out) {
    out.clear();
    if (t <= 0 || t >= LIFE) {
        return;
    }
    const double S = cfg::WALL_WORLD_HEIGHT * size;   // the blast's scale in world units
    const double z0 = 0.22 * cfg::WALL_WORLD_HEIGHT;   // the heart of the fireball
    constexpr double kPi = 3.14159265358979323846;

    // Smoke: puffs that start a little after the flash, climb, swell and thin out over the blast's whole life.
    for (int i = 0; i < bal::BLAST_SMOKE_PUFFS; i++) {
        const double a = t - 0.08 - 0.03 * i;
        if (a <= 0) continue;
        const double ang = rnd(seed, i, 0) * 2 * kPi;
        const double out_ = S * (0.12 + 0.3 * rnd(seed, i, 1)) * (0.5 + a);
        const double rise = S * (0.3 + 0.35 * rnd(seed, i, 2));
        const double fadeIn = std::min(1.0, a / 0.3);
        const double alpha = 0.55 * fadeIn * (1 - t / LIFE);
        const int grey = 58 + static_cast<int>(30 * rnd(seed, i, 3));
        out.push_back({std::cos(ang) * out_, std::sin(ang) * out_, z0 + S * 0.2 + rise * a,
                       S * (0.28 + 0.16 * rnd(seed, i, 4)) * (0.6 + 0.9 * a), RGBA(grey, grey - 2, grey - 4), alpha, true});
    }
    // Dust: a ring of low puffs running out along the ground in the first moments.
    if (t < bal::BLAST_DUST_TIME) {
        const double k = t / bal::BLAST_DUST_TIME;
        const double ringR = S * (0.25 + 1.35 * std::sqrt(k));
        for (int i = 0; i < bal::BLAST_DUST_PUFFS; i++) {
            const double ang = (i + 0.5 * rnd(seed, i, 5)) * 2 * kPi / bal::BLAST_DUST_PUFFS;
            const double r = ringR * (0.85 + 0.3 * rnd(seed, i, 6));
            out.push_back({std::cos(ang) * r, std::sin(ang) * r, S * 0.06, S * (0.14 + 0.08 * rnd(seed, i, 7)) * (0.6 + k),
                           RGBA(150, 134, 110), 0.5 * (1 - k), true});
        }
    }
    // Fire: puffs born one after another, each pushed out from the middle, rolling up and cooling as it ages.
    for (int i = 0; i < bal::BLAST_FIRE_PUFFS; i++) {
        const double a = t - 0.015 * i;
        const double life = bal::BLAST_FIRE_TIME * (0.7 + 0.4 * rnd(seed, i, 8));
        if (a <= 0 || a >= life) continue;
        const double c = a / life;                          // 0 hot .. 1 burnt out
        const double grow = std::sqrt(std::min(1.0, a / 0.18));
        const double ang = rnd(seed, i, 9) * 2 * kPi;
        const double out_ = S * (0.05 + 0.4 * rnd(seed, i, 10)) * (0.5 + grow);
        const double rise = S * (0.2 + 0.5 * rnd(seed, i, 11)) * a;
        const RGBA hot(255, 242, 190), orange(255, 132, 38), ember(140, 46, 20);
        const RGBA col = c < 0.3 ? mix(hot, orange, c / 0.3) : mix(orange, ember, (c - 0.3) / 0.7);
        out.push_back({std::cos(ang) * out_, std::sin(ang) * out_, z0 + rise + S * 0.15 * (rnd(seed, i, 12) - 0.3),
                       S * (0.22 + 0.2 * rnd(seed, i, 13)) * grow * (1 + 0.6 * a), col,
                       0.95 * std::pow(1 - c, 0.7)});
    }
    // Flash: one bright white ball that swells in a few hundredths of a second and is gone in a tenth.
    if (t < bal::BLAST_FLASH_TIME) {
        const double k = t / bal::BLAST_FLASH_TIME;
        out.push_back({0, 0, z0, S * 0.85 * std::sqrt(std::min(1.0, t / 0.03)), RGBA(255, 250, 228), 1 - k});
    }
}

// The light a blast of `size` throws at age `t`: radius (world units, 0 once it has died) and colour times strength.
struct Light {
    double radius = 0;
    double r = 0, g = 0, b = 0;
    double z = 0;
};

inline Light light(double size, double t) {
    Light l;
    if (t < 0 || t >= bal::BLAST_LIGHT_TIME) {
        return l;
    }
    const double k = 1 - t / bal::BLAST_LIGHT_TIME;
    const double s = bal::BLAST_LIGHT_STRENGTH * k * k * std::min(1.5, std::sqrt(size));
    l.radius = bal::BLAST_LIGHT_RADIUS * std::sqrt(size) * (0.7 + 0.3 * k);
    l.r = s * 1.0;
    l.g = s * 0.72;
    l.b = s * 0.42;
    l.z = 0.4 * cfg::WALL_WORLD_HEIGHT;
    return l;
}

} // namespace blastfx
