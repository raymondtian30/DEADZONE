#pragma once

// The world materials' texture table, shared by the legacy GPU renderer (World3D.cpp) and the Metal build
// (platform/ogre). Plain data: no raylib, no OGRE. Indexed by w3d::Mat.

#include "gfx/World3D.h"

namespace w3d {

// Weathered bare plate retains a diffuse contribution from surface dirt.
// Corrugated sheet and vehicle finishes are coated dielectrics.
inline constexpr float metalness(int mat) { return mat == kDiamond ? 0.85f : 0.0f; }

// World units covered by one repeat of each material's texture (the procedural ones).
inline constexpr float kScale[kMatCount] = {256, 128, 112, 300, 160, 200, 260, 64, 96, 48, 160,
                                     120, 120, 90, 128, 256, 128, 300, 100, 256, 1, 60, 140, 256};
// The photo texture files (assets/textures/<name>_color/_normal/_rough.png) and the world units one of them covers:
// their real sizes (about 43 units to a metre). 0: no photo for that material.
inline const char* const kMatName[kMatCount] = {"plastic", "studs", "brick", "concrete", "planks", "grass", "asphalt",
                                         "diamond", "corrugated", "fabric", "tiles", "carpet", "gravel", "leaves",
                                         "ceiling", "glass", "pavers", "water", "rubber", "plaster", "foliage", "bark", "rocksoil", "carpaint"};
inline constexpr float kPhotoScale[kMatCount] = {0, 0, 62, 90, 90, 90, 100, 50, 70, 30, 80, 100, 50, 0, 155, 0, 60, 0, 60, 120, 0, 45, 140, 0};
// 1: the game colours this material itself (painted plaster, concrete, carpet, sheet metal): the photo becomes grey
// detail under that colour. 0: the photo keeps its own colour (brick, wood, grass, asphalt ...).
inline constexpr int kPhotoPainted[kMatCount] = {0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0};
// 1: random-looking, so a second, larger sample may be mixed in to hide the repeat; 0: a pattern (bricks, tiles,
// planks ...) whose second sample would draw a ghost grid over the first.
inline constexpr float kDetile[kMatCount] = {0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0};

} // namespace w3d
