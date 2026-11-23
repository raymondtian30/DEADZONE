#pragma once

// The soldier viewer's sheet (tools/soldierview.cpp on the CPU raster, `fpsgame-ogre --soldierview` on OGRE, V08):
// eight columns through a gait cycle, five rows: patrol walk, running with the rifle carried, running with it
// shouldered, running unarmed, and 24 seconds of standing still. Both renderers share the poses, look and layout.

#include "game/Game.h"

namespace soldiersheet {

constexpr int kCols = 8, kRows = 5, kCellW = 180, kCellH = 250;
constexpr int kWidth = kCols * kCellW, kHeight = kRows * kCellH;
constexpr int kGround = kCellH - 22;          // the ground line, from a cell's top
constexpr double kDistance = 3.0;             // metres from the camera to the soldier
constexpr double kFocal = 200 * kDistance;    // pixels

inline SoldierLook look() {
    return SoldierLook{RGBA(120, 112, 84), RGBA(84, 78, 58), RGBA(110, 104, 80), RGBA(96, 90, 66), RGBA(104, 98, 74),
                       RGBA(52, 50, 44), RGBA(198, 150, 112)};
}

inline SoldierPose pose(int r, int c) {
    SoldierPose p;
    const double t = static_cast<double>(c) / kCols;   // fraction of a gait cycle
    switch (r) {
        case 0:   // patrol walk, rifle at low ready
            p.walk = t * 2 * 3.14159265;
            p.speed01 = 82 / 120.0;
            p.run = runBlend(82);
            p.idle = 3.0;
            break;
        case 1:   // running, rifle carried
            p.walk = t * 2 * 3.14159265;
            p.speed01 = 1;
            p.run = runBlend(178);
            p.idle = 3.0;
            break;
        case 2:   // running with the rifle shouldered
            p.walk = t * 2 * 3.14159265;
            p.speed01 = 1;
            p.run = runBlend(178);
            p.raise = 1;
            p.idle = 3.0;
            break;
        case 3:   // running unarmed
            p.walk = t * 2 * 3.14159265;
            p.speed01 = 1;
            p.run = runBlend(178);
            p.armed = false;
            break;
        default:   // standing still for 24 seconds: breathing, sway, weight shifting from leg to leg
            p.idle = c * 3.0;
            p.raise = c >= 4 ? 1 : 0;
            break;
    }
    return p;
}

// The sheet's background (alternate rows a shade lighter), 0xAABBGGRR.
inline uint32_t background(int y) {
    const int g = 150 + ((y / kCellH) & 1) * 12;
    return 0xFF000000u | static_cast<uint32_t>(g + 10) << 16 | static_cast<uint32_t>(g + 4) << 8 | static_cast<uint32_t>(g);
}

// The ground line under each cell, so lifted feet and sinking hips show.
inline void groundLines(std::vector<uint32_t>& img) {
    for (int r = 0; r < kRows; r++)
        for (int c = 0; c < kCols; c++)
            for (int x = c * kCellW + 10; x < (c + 1) * kCellW - 10; x++)
                img[static_cast<size_t>(r * kCellH + kGround) * kWidth + x] = 0xFF303030u;
}

} // namespace soldiersheet
