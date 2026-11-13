#pragma once

#include "gfx/Model3D.h"
#include "gfx/World3D.h"

struct SoldierPose;
struct SoldierLook;

namespace soldiergpu {

// Turn an animated soldier model (model axes: right/up/forward) into world-space GPU triangles.
void append(w3d::MeshData& dst, const m3::Model& model, float x, float y, float floorZ,
            float facing, float height);

// Populate a bind-to-pose palette for the MPFB body. Geometry stays in a persistent GPU buffer.
w3d::SkinActor actor(const SoldierPose& pose, const SoldierLook& look, float x, float y,
                     float floorZ, float facing, float height);

} // namespace soldiergpu
