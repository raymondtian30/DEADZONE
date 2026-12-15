#pragma once

// W12c: the dirt track's floor-paint colour, RGBA. Game::syncFloorGrids writes it into the paint grid, and both
// renderers' isPath tests (World3D.cpp's main program, assets/ogre/hlms/DeadzoneWorld_piece_ps.metal dzIsPath)
// recognise a path cell by exactly these values to soften its edge. The shaders spell the numbers out; the headless
// suite checks that they match this table. Plain data: no raylib, no OGRE.

#include "world/MapLayout.h"
#include <cstdint>
#include <vector>

namespace w3d {

inline constexpr uint8_t kPathPaint[4] = {110, 95, 72, 85};

// Carpets and rugs are not tinted through the paint grid: the world mesh lays them as their own floor of the carpet
// material (Game::appendCarpets), coloured by carpetRgb, so their paint texel is empty.
inline bool isCarpetPaint(uint8_t code) { return code == kPaintCarpetBlue || code == kPaintCarpetSand; }
inline uint32_t carpetRgb(uint8_t code) { return code == kPaintCarpetBlue ? 0x405078u : 0x968062u; }   // 0xRRGGBB

// One rectangle of carpet, in paint cells (x1, y1 exclusive), and the runs of its edge that need a binding strip
// (where the cell beyond is not the same carpet). side: 0 -y, 1 +x, 2 +y, 3 -x; a..b is the run along that side.
struct CarpetEdge { int side, a, b; };
struct CarpetRect {
    int x0, y0, x1, y1;
    uint8_t code;
    std::vector<CarpetEdge> edges;
};

// The carpet cells of a paint grid (pw x ph codes) as few rectangles: each grows along x, then down while every
// cell of the next row matches.
inline std::vector<CarpetRect> carpetRects(const std::vector<uint8_t>& paint, int pw, int ph) {
    std::vector<CarpetRect> out;
    if (pw <= 0 || ph <= 0 || paint.size() < static_cast<size_t>(pw) * ph) return out;
    std::vector<uint8_t> used(static_cast<size_t>(pw) * ph, 0);
    auto at = [&](int x, int y) { return paint[static_cast<size_t>(y) * pw + x]; };
    auto free = [&](int x, int y, uint8_t c) { return at(x, y) == c && !used[static_cast<size_t>(y) * pw + x]; };
    for (int y = 0; y < ph; ++y) {
        for (int x = 0; x < pw; ++x) {
            const uint8_t c = at(x, y);
            if (!isCarpetPaint(c) || used[static_cast<size_t>(y) * pw + x]) continue;
            int x1 = x + 1;
            while (x1 < pw && free(x1, y, c)) ++x1;
            int y1 = y + 1;
            for (bool grow = true; grow && y1 < ph; ) {
                for (int k = x; k < x1 && grow; ++k) grow = free(k, y1, c);
                if (grow) ++y1;
            }
            for (int yy = y; yy < y1; ++yy)
                for (int xx = x; xx < x1; ++xx) used[static_cast<size_t>(yy) * pw + xx] = 1;
            CarpetRect r{x, y, x1, y1, c, {}};
            auto bound = [&](int nx, int ny) { return nx < 0 || ny < 0 || nx >= pw || ny >= ph || at(nx, ny) != c; };
            auto runs = [&](int side, int from, int to, auto&& outside) {
                for (int k = from; k < to; ) {
                    if (!outside(k)) { ++k; continue; }
                    int e = k + 1;
                    while (e < to && outside(e)) ++e;
                    r.edges.push_back({side, k, e});
                    k = e;
                }
            };
            runs(0, x, x1, [&](int k) { return bound(k, y - 1); });
            runs(1, y, y1, [&](int k) { return bound(x1, k); });
            runs(2, x, x1, [&](int k) { return bound(k, y1); });
            runs(3, y, y1, [&](int k) { return bound(x - 1, k); });
            out.push_back(std::move(r));
        }
    }
    return out;
}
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
    case kPaintBlood: {
        // #895: deep, varied red, not one flat bright red: each cell its own shade (some drier and browner) and its
        // own opacity, all above kSoftPaintMaxAlpha so blood stays crisp.
        uint32_t h = static_cast<uint32_t>(cx) * 0x9E3779B1u ^ static_cast<uint32_t>(cy) * 0x85EBCA77u;
        h ^= h >> 15;
        h *= 0x2C1B3C6Du;
        h ^= h >> 12;
        const int v = static_cast<int>(h & 31);           // 0..31: darker to lighter
        const int brown = static_cast<int>((h >> 5) & 7);  // a drier, browner cell now and then
        return rgba(64 + v + brown * 2, 6 + brown * 2 + v / 8, 9 + brown, 220 + static_cast<int>((h >> 8) & 15));
    }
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
