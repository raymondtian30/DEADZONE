#pragma once

// W12c: the dirt track's floor-paint colour, RGBA. Game::syncFloorGrids writes it into the paint grid, and both
// renderers' isPath tests (World3D.cpp's main program, assets/ogre/hlms/DeadzoneWorld_piece_ps.metal dzIsPath)
// recognise a path cell by exactly these values to soften its edge. The shaders spell the numbers out; the headless
// suite checks that they match this table. Plain data: no raylib, no OGRE.

#include "world/MapLayout.h"
#include <cstdint>

namespace w3d {

inline constexpr uint8_t kPathPaint[4] = {110, 95, 72, 85};

// #186: the soft paints (stains, scuffs, cracks, grass, gravel, puddles, the dirt track, scorch) are the translucent
// ones: alpha above 0 and at most this. The main program's isSoft test spells the number out (the headless suite
// checks it) and draws them like blood, blended from the four nearest cells with a ragged edge, so they never show
// the grid's 16-unit squares. Road lines, hazard stripes, carpets, stairs, manholes, drains and blood are opaque
// enough to stay crisp.
inline constexpr int kSoftPaintMaxAlpha = 215;

inline uint32_t paintTexel(uint8_t code, int cx, int cy) {
    auto rgba = [](int r, int g, int b, int a) {
        return static_cast<uint32_t>(a) << 24 | static_cast<uint32_t>(b) << 16 | static_cast<uint32_t>(g) << 8 |
               static_cast<uint32_t>(r);
    };
    switch (code) {
    case kPaintWhite:
        return rgba(230, 230, 222, 235);
    case kPaintYellow:
        return rgba(236, 196, 52, 235);
    case kPaintCarpetBlue:
        return rgba(64, 80, 120, 255);
    case kPaintCarpetSand:
        return rgba(150, 128, 98, 255);
    case kPaintStain:
        return rgba(10, 10, 12, 90);
    case kPaintHazard:
        return ((cx + cy) & 1) ? rgba(236, 190, 40, 255) : rgba(30, 30, 30, 255);
    case kPaintStairUp:
        return rgba(214, 208, 196, 255);
    case kPaintStairDown:
        return rgba(60, 60, 58, 255);
    case kPaintCrack:
        return rgba(20, 20, 20, 110);
    case kPaintManhole:
        return rgba(76, 76, 82, 255);
    case kPaintDrain:
        return rgba(36, 36, 40, 255);
    case kPaintScuff:
        return rgba(10, 10, 10, 40);
    case kPaintBlood:
        return rgba(120, 10, 14, 225);
    case kPaintGrass:
        return rgba(72, 85, 52, 50);   // (one colour: the shader's noise varies it, not a per-cell checkerboard)
    case kPaintGravel:
        return rgba(132, 128, 120, 160);
    case kPaintPuddle:
        return rgba(40, 52, 62, 170);
    case kPaintPath:
        return rgba(w3d::kPathPaint[0], w3d::kPathPaint[1], w3d::kPathPaint[2], w3d::kPathPaint[3]);
    case kPaintScorch:
        return rgba(16, 14, 11, 190);
    default:
        return 0;
    }
}

inline bool isSoftPaint(uint32_t texel) {
    const uint32_t a = texel >> 24;
    return a > 0 && a <= static_cast<uint32_t>(kSoftPaintMaxAlpha);
}

} // namespace w3d
