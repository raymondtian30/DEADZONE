#pragma once

#include "gfx/World3D.h"
#include <cmath>

namespace w3d {
// Upright world sprite. Coordinates are in map units and bottom is the owning floor plus any lift.
inline void billboard(MeshData& mesh, float x, float y, float bottom, float width, float height,
                      double cameraYaw, uint32_t colour, float glow = 0) {
    const float nx = -std::cos(cameraYaw), ny = -std::sin(cameraYaw);
    const float dx = ny * width * 0.5f, dy = -nx * width * 0.5f;
    const float a[] = {x - dx, y - dy, bottom}, b[] = {x - dx, y - dy, bottom + height};
    const float c[] = {x + dx, y + dy, bottom + height}, d[] = {x + dx, y + dy, bottom};
    const float normal[] = {nx, ny, 0};
    mesh.quad(a, b, c, d, normal, colour, kPlastic, glow);
}
}
