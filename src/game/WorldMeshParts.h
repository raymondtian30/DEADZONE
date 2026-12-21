#pragma once

// Geometry helpers shared by the world-mesh passes (GameWorld3D.cpp and GameWallMesh.cpp). Defined in
// GameWorld3D.cpp; only the game's mesh builders include this.

#include <cstdint>

#include "core/Config.h"
#include "gfx/World3D.h"

namespace worldmesh {

inline constexpr float kH = static_cast<float>(cfg::WALL_WORLD_HEIGHT);   // one storey, in map units
inline constexpr float kDoorH = kH * static_cast<float>(cfg::DOOR_HEIGHT_FRAC);

// A stable hash of two integers (a wall's index and position, a seed and a step).
uint32_t hash2(int a, int b);
// A six-sided solid from its eight corners (bottom four then top four, both counter-clockwise from above).
void hexa(w3d::MeshData& m, const float c[8][3], uint32_t rgb, w3d::Mat mat, float glow = 0);
// A colour scaled toward black (k < 1) or white-ish (k > 1), channels clamped.
uint32_t shade32(uint32_t c, float k);
// A car's body along +x, centred on the origin (glassOut: its windows broken; style: 0 saloon, 1 hatchback, 2 estate).
void carBody(w3d::MeshData& m, float len, float wid, float top, uint32_t paint, bool glassOut = false,
             int style = 0, bool wrecked = false);
// Appends src to m turned by angle (about z) and moved to (x, y).
void placeMesh(w3d::MeshData& m, const w3d::MeshData& src, float x, float y, float angle);
// A compact pleated/ribbed columnar cactus with curved arms (used in planters and interior pots).
void ribbedCactus(w3d::MeshData& m, float cx, float cy, float z0, float radius, float height, uint32_t seed);

} // namespace worldmesh
