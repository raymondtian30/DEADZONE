#pragma once

// W12c: the dirt track's floor-paint colour, RGBA. Game::syncFloorGrids writes it into the paint grid, and both
// renderers' isPath tests (World3D.cpp's main program, assets/ogre/hlms/DeadzoneWorld_piece_ps.metal dzIsPath)
// recognise a path cell by exactly these values to soften its edge. The shaders spell the numbers out; the headless
// suite checks that they match this table. Plain data: no raylib, no OGRE.

#include <cstdint>

namespace w3d {

inline constexpr uint8_t kPathPaint[4] = {110, 95, 72, 85};

} // namespace w3d
