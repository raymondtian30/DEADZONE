#pragma once

#include "gfx/Model3D.h"
#include "gfx/World3D.h"

struct SoldierPose;
struct SoldierLook;
namespace rag { struct P3; }

namespace soldiergpu {

// The same animated attachment frame drives the prop and both wrists.
m3::Xform carryFrame(const SoldierPose& pose);

// Turn an animated soldier model (model axes: right/up/forward) into world-space GPU triangles.
void append(w3d::MeshData& dst, const m3::Model& model, float x, float y, float floorZ,
            float facing, float height);

// Populate a bind-to-pose palette for the MPFB body. Geometry stays in a persistent GPU buffer.
w3d::SkinActor actor(const SoldierPose& pose, const SoldierLook& look, float x, float y,
                     float floorZ, float facing, float height);

w3d::SkinStyle style(const SoldierLook& look);

// The six region colours (uniform, pants, vest, helmet, gear, skin; RGB 0..1) as SkinActor::colors holds them.
std::array<float, 18> colors(const SoldierLook& look);

// C04: the palette that lays the bind body along a ragdoll (rag::POINT_COUNT world points, as rag::Ragdoll::p). The
// actor stands at (x, y, floorZ) facing 0 with the given height (as actor()). Each bone is rigid (OGRE bones cannot
// stretch along a segment). The torso is centred on its ragdoll segment; each limb starts where its parent puts its
// joint and points at its ragdoll segment's far end. The physics joints are only read.
w3d::SkinActor ragdoll(const rag::P3* joints, const SoldierLook& look, float x, float y, float floorZ, float height);

// Segment i of the ragdoll mapping (false past the last), parents first: the bind joints p0 -> p1 (model space,
// metres), the bone slot that carries them, its parent's slot (-1 for the torso) and the ragdoll points j0 -> j1.
bool ragdollSegment(int i, float p0[3], float p1[3], int& slot, int& parent, int& j0, int& j1);

} // namespace soldiergpu
