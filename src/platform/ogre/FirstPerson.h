#pragma once

// C05: how the first-person view (the gun and hands, later C06) is drawn on OGRE. Plain C++ (no OGRE include) so the
// headless suite tests it.
//
// Legacy draws the viewmodel after the world into its own buffer and paints it over the picture: a fixed 75 degree
// lens (viewmodelCamera), whatever the world's (zooming) field of view, and never cut by a wall the player stands
// against. OGRE keeps those rules with its own pass:
// - Queue: viewmodel items are in render queue kQueue. The world pass draws queues [0, kQueue), the first-person pass
//   only [kQueue, kQueue + 1). Front effects (E06a, sub-group 3 of the blended queue 12, F07e) are therefore always under
//   the gun: a sub-group alone could not do that.
// - Depth: the first-person pass clears depth first, so world depth never hides or cuts the viewmodel.
// - Camera: its own camera (kCamera) at the world camera's eye and orientation, with the viewmodel lens's extents.
//   The held items hang from a node with the same axes, so the lean roll cancels out on screen: legacy draws them
//   after taking its lean roll, roll zoom and shake back off the picture (renderScene, then drawHeldItems), upright
//   and unscaled. The roll zoom is not applied.
// - Space: viewmodel meshes are in m3 view space (x right, y up, z ahead, as m3::project) and hang from a node that
//   follows the camera. OGRE cameras look down local -z, so a view-space point is (x, y, -z) in that node.

#include "OgreSpace.h"
#include "gfx/Model3D.h"
#include "gfx/World3D.h"

#include <cstdint>

namespace firstperson {

constexpr uint8_t kQueue = 200;            // a v2 (FAST) queue in OGRE-Next's default layout
// F07a: the order inside kQueue (sub-groups sort before anything else): the smoke veil, then the screen vignette
// (legacy paints the veil in drawSmoke, the vignette after it), then the held item, its glass, its effects.
constexpr uint8_t kVeilSubGroup = 0, kVignetteSubGroup = 1, kHeldSubGroup = 2, kHeldGlassSubGroup = 3,
                  kHeldEffectsSubGroup = 4;
constexpr const char* kCamera = "viewmodel";
constexpr double kFar = 100;   // the held items are well inside it; the near plane is the lens's nearZ

// The viewmodel lens as OGRE tangent extents, for a picture of the world view's size.
inline ogrespace::Extents extents(const m3::Camera& lens, const w3d::View& world) {
    const double f = lens.f;
    return {-lens.cx / f, (world.w - lens.cx) / f, lens.cy / f, -(world.h - lens.cy) / f};
}

// A view-space vertex as the game-space position whose ogrespace::toOgre is the camera-local (x, y, -z), so the
// world's grouping and vertex packing (WorldGroups.h) serve the viewmodel too. Normals map the same way.
inline void toGroupSpace(double x, double y, double z, float& gx, float& gy, float& gz) {
    gx = float(x);
    gy = float(-z);
    gz = float(y);
}

inline w3d::MeshData toGroupSpace(const w3d::MeshData& view) {
    w3d::MeshData out = view;
    for (w3d::Vert& v : out.v) {
        toGroupSpace(v.x, v.y, v.z, v.x, v.y, v.z);
        toGroupSpace(v.nx, v.ny, v.nz, v.nx, v.ny, v.nz);
    }
    return out;
}

// Where a view-space point lands on the picture through the OGRE first-person camera (pixels from the top-left).
inline bool ogrePixel(const m3::Camera& lens, const w3d::View& world, double x, double y, double z, double& px,
                      double& py) {
    if (z <= lens.nearZ) return false;
    const ogrespace::Extents e = extents(lens, world);
    // Camera-local (x, y, -z): depth z along -local z, tangents x / z and y / z.
    px = (x / z - e.left) / (e.right - e.left) * world.w;
    py = (e.top - y / z) / (e.top - e.bottom) * world.h;
    return true;
}

// A pose (model space to view space: legacy viewmodelPose) as the transform of the node the meshes hang from: with
// C = diag(1, 1, -1), the node maps camera-local points by C r C and offsets them by C t. Meshes are uploaded once in
// model space (toGroupSpace) and only this changes from frame to frame.
inline void poseToNode(const m3::Xform& xf, double m[9], double t[3]) {
    const double c[3] = {1, 1, -1};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) m[3 * i + j] = c[i] * xf.r.m[3 * i + j] * c[j];
    t[0] = xf.t.x;
    t[1] = xf.t.y;
    t[2] = -xf.t.z;
}

} // namespace firstperson
