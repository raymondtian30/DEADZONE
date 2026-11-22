#pragma once

// C06: the gun in hand as triangles for the GPU, and where the viewmodel's view space lands in game and OGRE space.
// Plain C++ (no OGRE, no raylib) so the headless suite tests it.
//
// The legacy viewmodel (GameViewmodel.cpp) lives in its own view space: x right, y up, z forward, in metres, seen
// through a fixed pinhole (viewmodelCamera). That space is left-handed. OGRE is right-handed, so the mesh is stored
// with z negated (mirror()) and the gun's pose is conjugated by the same mirror; the pair cancels and the OGRE node
// carries a proper rotation, no negative scale.

#include "gfx/Model3D.h"
#include "gfx/WorldProjection.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace heldgun {

struct Vert {
    float x, y, z, nx, ny, nz;   // gun model space, z mirrored (see the header comment)
    uint8_t r, g, b, a;
};

struct Mesh {
    std::vector<Vert> v;   // a plain triangle list
    uint64_t key = 0;      // content hash: an unchanged gun is not uploaded again
};

inline uint64_t hashBytes(const void* data, size_t n, uint64_t h = 1469598103934665603ull) {
    const auto* b = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    return h;
}

// Every polygon as a fan of triangles, wound counter-clockwise seen from outside (its face normal) in the mirrored,
// right-handed space, so the GPU can cull back faces as the legacy rasteriser does (Raster3D skips a polygon facing
// away unless it is twoSided). A twoSided polygon is emitted with both windings. Smooth parts keep their corner
// normals; the rest take the face normal.
inline Mesh build(const m3::Model& model) {
    Mesh m;
    m.v.reserve(model.polys.size() * 6);
    for (const m3::Poly3& p : model.polys) {
        auto vert = [&](int k) {
            const m3::V3& q = p.p[k];
            const m3::V3& n = p.smooth ? p.vn[k] : p.normal;
            return Vert{float(q.x), float(q.y), float(-q.z), float(n.x), float(n.y), float(-n.z),
                        p.color.r, p.color.g, p.color.b, 255};
        };
        const double fn[3] = {p.normal.x, p.normal.y, -p.normal.z};
        for (int i = 1; i + 1 < p.n; ++i) {
            Vert a = vert(0), b = vert(i), c = vert(i + 1);
            const double e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, e2[3] = {c.x - a.x, c.y - a.y, c.z - a.z};
            const double cx = e1[1] * e2[2] - e1[2] * e2[1], cy = e1[2] * e2[0] - e1[0] * e2[2],
                         cz = e1[0] * e2[1] - e1[1] * e2[0];
            if (cx * fn[0] + cy * fn[1] + cz * fn[2] < 0) std::swap(b, c);
            m.v.insert(m.v.end(), {a, b, c});
            if (p.twoSided) {
                auto flip = [](Vert v) { v.nx = -v.nx; v.ny = -v.ny; v.nz = -v.nz; return v; };
                m.v.insert(m.v.end(), {flip(a), flip(c), flip(b)});
            }
        }
    }
    m.key = hashBytes(m.v.data(), m.v.size() * sizeof(Vert));
    return m;
}

// Whether the triangle starting at mesh index i faces the eye under the pose xf (the legacy rasteriser's back-face
// test, for CPU references): its outward normal, from the winding, against the direction to the eye.
inline bool facesEye(const Mesh& m, size_t i, const m3::Xform& xf) {
    const Vert &a = m.v[i], &b = m.v[i + 1], &c = m.v[i + 2];
    const double e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, e2[3] = {c.x - a.x, c.y - a.y, c.z - a.z};
    const m3::V3 nMirrored{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
    const m3::V3 n = xf.r.mul({nMirrored.x, nMirrored.y, -nMirrored.z});
    const m3::V3 centre = xf.apply({(a.x + b.x + c.x) / 3.0, (a.y + b.y + c.y) / 3.0, -(a.z + b.z + c.z) / 3.0});
    return m3::dot(n, centre * -1.0) > 0;
}

// The camera's screen axes and view direction in game space (the same axes as w3d::project, roll included).
struct Axes {
    double right[3], up[3], fwd[3];
};

inline Axes axes(const w3d::View& v) {
    const double ca = std::cos(v.yaw), sa = std::sin(v.yaw), cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    const double c = std::cos(v.roll), s = std::sin(v.roll);
    const double r[3] = {-sa, ca, 0}, u[3] = {-ca * sp, -sa * sp, cp};
    Axes a{};
    for (int i = 0; i < 3; ++i) {
        a.right[i] = c * r[i] + s * u[i];
        a.up[i] = c * u[i] - s * r[i];
    }
    a.fwd[0] = ca * cp;
    a.fwd[1] = sa * cp;
    a.fwd[2] = sp;
    return a;
}

// A viewmodel view-space point (metres) in game space, unitsPerMetre map units to the metre, measured from the eye.
inline void viewToGame(const w3d::View& v, const m3::V3& p, double unitsPerMetre, double out[3]) {
    const Axes a = axes(v);
    const double e[3] = {v.ex, v.ey, v.ez};
    for (int i = 0; i < 3; ++i)
        out[i] = e[i] + unitsPerMetre * (p.x * a.right[i] + p.y * a.up[i] + p.z * a.fwd[i]);
}

// The gun's OGRE scene node: orientation as a row-major 3x3 rotation, position and uniform scale in OGRE space
// (game (x, y, z) is OGRE (x, z, y), OgreSpace.h). Applied to a vertex of build() it gives the same point as
// viewToGame(xf.apply(original vertex)) mapped to OGRE.
struct NodePose {
    double rot[9];
    double pos[3];
    double scale;
};

inline NodePose nodePose(const w3d::View& v, const m3::Xform& xf, double unitsPerMetre) {
    // View space to OGRE: columns are the camera's right, up and forward in OGRE axes. Forward = -back, so this
    // matrix has determinant -1; with the mirror M = diag(1, 1, -1) on both sides it becomes C * M (a rotation)
    // times M * R * M (a rotation).
    const Axes a = axes(v);
    auto og = [](const double g[3], double o[3]) { o[0] = g[0]; o[1] = g[2]; o[2] = g[1]; };
    double right[3], up[3], fwd[3];
    og(a.right, right);
    og(a.up, up);
    og(a.fwd, fwd);
    double cm[9];   // C * M: columns right, up, -fwd (= back)
    for (int i = 0; i < 3; ++i) {
        cm[i * 3 + 0] = right[i];
        cm[i * 3 + 1] = up[i];
        cm[i * 3 + 2] = -fwd[i];
    }
    const double* r = xf.r.m;
    double mrm[9];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            mrm[i * 3 + j] = r[i * 3 + j] * ((i == 2) != (j == 2) ? -1.0 : 1.0);
    NodePose n{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            double s = 0;
            for (int k = 0; k < 3; ++k) s += cm[i * 3 + k] * mrm[k * 3 + j];
            n.rot[i * 3 + j] = s;
        }
    double t[3];
    viewToGame(v, xf.t, unitsPerMetre, t);
    n.pos[0] = t[0];
    n.pos[1] = t[2];
    n.pos[2] = t[1];
    n.scale = unitsPerMetre;
    return n;
}

} // namespace heldgun
