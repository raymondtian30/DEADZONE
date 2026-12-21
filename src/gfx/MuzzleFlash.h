#pragma once

// The muzzle flash of the gun in hand (#162), built in the viewmodel's view space (metres, x right, y up, z forward)
// at the muzzle, so it is the right size at the hip and down the sights. Its shape comes from the muzzle device: a
// flash hider gives a small broken star, a brake throws two jets out to the sides, a compensator vents up, a linear
// comp pushes it all forward, a bare muzzle is a big round ball, a machine gun's a long forward tongue, and a
// suppressor almost nothing but a faint grey puff. Every shot is turned and sized a little differently (the turn and
// scale are picked when the round is fired). Both the canvas and the GPU first-person pass draw these triangles.
// Platform independent.

#include "core/Attachments.h"
#include "core/Rgba.h"
#include "core/Weapons.h"
#include "gfx/Model3D.h"
#include <cmath>
#include <vector>

namespace muzzleflash {

enum class Shape { Puff, Star, SideJets, Vented, Forward, Round, Long };

// The device on the muzzle: the fitted one, else the one the gun comes with (as gunmodel's specFor builds it:
// carbines a hider, AKs a brake, SMGs a shroud, shotguns and handguns bare, LMGs a heavy hider, snipers a big brake).
inline Shape shapeFor(int weapon, int fittedMuzzle, bool suppressed) {
    using loadout::GunStyle;
    if (suppressed) return Shape::Puff;
    switch (fittedMuzzle) {
        case attach::FLASH_HIDER: return Shape::Star;
        case attach::MUZZLE_BRAKE:
        case attach::TRIPLE_BRAKE: return Shape::SideJets;
        case attach::COMPENSATOR: return Shape::Vented;
        case attach::LINEAR_COMP: return Shape::Forward;
        default: break;
    }
    switch (loadout::def(weapon).style) {
        case GunStyle::Carbine: return Shape::Star;
        case GunStyle::Ak:
        case GunStyle::Sniper: return Shape::SideJets;
        case GunStyle::Lmg: return Shape::Long;
        default: return Shape::Round;   // shotguns, SMG shrouds, pistols, revolvers
    }
}

// How much the flash lights the hands and gun for its frame (added to the held-gun key light).
inline double lightBoost(Shape s) {
    switch (s) {
        case Shape::Puff: return 0;
        case Shape::Star: return 0.35;
        case Shape::Forward: return 0.3;
        case Shape::SideJets:
        case Shape::Vented: return 0.5;
        default: return 0.65;
    }
}

inline constexpr double smokeLife = 0.48;

struct Vert {
    m3::V3 p;
    RGBA c;
};

// Triangles (three Verts each) of a flash at view point `tip`, the bore pointing along `fwd`, the gun's up `up`
// (both unit, view space). `rot` (radians) and `scale` (about 0.8..1.2) are the shot's own; `big` scales the whole
// flash (shotguns and big rifles flash more).
inline void build(Shape shape, m3::V3 tip, m3::V3 fwd, m3::V3 up, double rot, double scale, double big,
                  std::vector<Vert>& out, double age = 0, bool firing = true) {
    out.clear();
    const double k = scale * big;
    const m3::V3 right = m3::normalized(m3::cross(up, fwd));
    // A disc facing the eye: opaque middle, fading to its rim.
    auto disc = [&](m3::V3 c, double r, RGBA col) {
        const int n = 14;
        RGBA rim = col;
        rim.a = 0;
        for (int i = 0; i < n; i++) {
            const double a0 = rot + i * 2 * 3.14159265358979 / n, a1 = rot + (i + 1) * 2 * 3.14159265358979 / n;
            // Ragged: every other rim point is pulled in.
            const double r0 = r * (i % 2 ? 0.72 : 1.0), r1 = r * ((i + 1) % 2 ? 0.72 : 1.0);
            out.push_back({c, col});
            out.push_back({{c.x + std::cos(a0) * r0, c.y + std::sin(a0) * r0, c.z}, rim});
            out.push_back({{c.x + std::cos(a1) * r1, c.y + std::sin(a1) * r1, c.z}, rim});
        }
    };
    // A tapering jet from `from` along unit `dir`: bright and wide at the root, gone at the tip.
    auto jet = [&](m3::V3 from, m3::V3 dir, double len, double width, RGBA col) {
        m3::V3 eyeTo = m3::normalized(from);
        m3::V3 side = m3::cross(dir, eyeTo);
        if (m3::length(side) < 1e-6) side = right;
        side = m3::normalized(side) * (width * 0.5);
        RGBA tipC = col;
        tipC.a = 0;
        RGBA mid = col;
        mid.a = static_cast<uint8_t>(col.a * 0.6);
        const m3::V3 m = from + dir * (len * 0.45), end = from + dir * len;
        out.push_back({from - side, col});
        out.push_back({from + side, col});
        out.push_back({m + side * 0.8, mid});
        out.push_back({from - side, col});
        out.push_back({m + side * 0.8, mid});
        out.push_back({m - side * 0.8, mid});
        out.push_back({m - side * 0.8, mid});
        out.push_back({m + side * 0.8, mid});
        out.push_back({end, tipC});
    };
    const RGBA hot(255, 244, 205, 255), orange(255, 168, 52, 190), gas(200, 196, 188, 70);
    const m3::V3 ahead = tip + fwd * (0.008 * k);
    // The pressure pulse is brief. Cooler gas expands, slows and lifts above the sight line.
    if (age >= 0 && age < smokeLife) {
        const double t = age / smokeLife, drift = 1 - std::exp(-4 * t);
        for (int i = 0; i < 3; ++i) {
            const double phase = rot + i * 2.4;
            const auto center = ahead + fwd * ((0.035 + i * 0.052) * drift * k)
                + up * (0.068 * t + 0.012 * drift * std::sin(phase))
                + right * (0.022 * drift * std::cos(phase));
            disc(center, (0.009 + drift * (0.022 + i * 0.007)) * k,
                 gas.withAlpha(int((shape == Shape::Puff ? 23 : 38) * (1 - t) * (1 - t))));
        }
    }
    if (!firing) return;
    if (shape != Shape::Puff) {
        disc(ahead, (shape == Shape::Star ? 0.032 : 0.054) * k, {255, 115, 28, 63});
        disc(ahead, 0.022 * k, {255, 204, 105, 135});
    }
    switch (shape) {
        case Shape::Puff:
            disc(ahead, 0.016 * k, gas);
            break;
        case Shape::Star:   // birdcage hider: a small core and short broken prongs through its slots
            disc(ahead, 0.018 * k, orange);
            disc(ahead, 0.008 * k, hot);
            for (int i = 0; i < 4; i++) {
                const double a = rot + i * 3.14159265358979 / 2;
                const m3::V3 d = m3::normalized(right * std::cos(a) + up * std::sin(a) + fwd * 0.6);
                jet(ahead, d, 0.032 * k * (i % 2 ? 0.7 : 1.0), 0.008 * k, orange);
            }
            jet(tip, fwd, 0.04 * k, 0.012 * k, hot);
            break;
        case Shape::SideJets:   // a brake throws it out of its side ports
            disc(ahead, 0.012 * k, hot);
            jet(tip, m3::normalized(right + fwd * 0.25), 0.07 * k, 0.022 * k, orange);
            jet(tip, m3::normalized(right * -1.0 + fwd * 0.25), 0.07 * k, 0.022 * k, orange);
            jet(tip, fwd, 0.03 * k, 0.012 * k, hot);
            break;
        case Shape::Vented:   // a compensator vents up and out
            disc(ahead, 0.013 * k, hot);
            jet(tip, m3::normalized(up + right * 0.5 + fwd * 0.2), 0.05 * k, 0.016 * k, orange);
            jet(tip, m3::normalized(up - right * 0.5 + fwd * 0.2), 0.05 * k, 0.016 * k, orange);
            jet(tip, fwd, 0.04 * k, 0.014 * k, hot);
            break;
        case Shape::Forward:   // a linear comp pushes it all ahead of the gun
            disc(ahead, 0.009 * k, hot);
            jet(tip, fwd, 0.11 * k, 0.026 * k, orange);
            jet(tip, fwd, 0.06 * k, 0.012 * k, hot);
            break;
        case Shape::Round:   // a bare muzzle: a big round ball of fire
            disc(ahead + fwd * (0.02 * k), 0.034 * k, orange);
            disc(ahead + fwd * (0.01 * k), 0.016 * k, hot);
            jet(tip, fwd, 0.07 * k, 0.04 * k, orange);
            break;
        case Shape::Long:   // a machine gun's heavy hider: a long tongue
            disc(ahead, 0.024 * k, orange);
            disc(ahead, 0.011 * k, hot);
            jet(tip, fwd, 0.13 * k, 0.04 * k, orange);
            jet(tip, fwd, 0.07 * k, 0.016 * k, hot);
            break;
    }
    if (shape != Shape::Puff) disc(ahead, 0.008 * k, {255, 252, 234, 255});
}

} // namespace muzzleflash
