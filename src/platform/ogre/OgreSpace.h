#pragma once

// W01: how game space becomes OGRE space. Plain C++ (no OGRE include) so the headless suite tests it.
//
// Units: one OGRE unit is one map unit.
// Axes: the game is Z-up and its map y runs "down" the minimap, so its space is mirrored compared with a
// right-handed Z-up world: the legacy camera's screen right at yaw 0 is game +y. OGRE is right-handed Y-up.
// toOgre maps (x, y, z) to (x, z, y). That is a reflection, so it keeps the legacy picture (screen right stays
// screen right) and reverses every triangle's winding. The S07 spike rule (x, z, -y) is a rotation that keeps
// winding but mirrors the picture left-right (S15 had to flip its captures).
// Winding: the game's mesh builders do not keep one winding (the legacy renderer never culls), so orient()
// orders each triangle counter-clockwise as seen from the side its vertex normals point to, and drops
// zero-area triangles. Culling stays off (as in legacy) until a later block proves it hides nothing.
// Projection: the legacy pinhole has focal length `focal` in pixels and its axis meets the screen at (cx, cy),
// measured from the top-left. OGRE gets the same frustum as tangent extents (FET_TAN_HALF_ANGLES).

#include "gfx/WorldProjection.h"

#include <cmath>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace ogrespace {

struct V3 {
    double x = 0, y = 0, z = 0;
};

inline V3 toOgre(double x, double y, double z) { return {x, z, y}; }

// The view's direction towards the sun in OGRE space, unit length (straight up when the view has none).
inline V3 sunDirection(const w3d::View& v) {
    const double len = std::sqrt(double(v.sunDir[0]) * v.sunDir[0] + double(v.sunDir[1]) * v.sunDir[1] +
                                 double(v.sunDir[2]) * v.sunDir[2]);
    return len > 0 ? toOgre(v.sunDir[0] / len, v.sunDir[1] / len, v.sunDir[2] / len) : V3{0, 1, 0};
}
inline V3 cross(const V3& a, const V3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The camera's local axes in OGRE space: OGRE cameras look down local -Z with +Y up and +X right.
struct Basis {
    V3 right, up, back;
};

inline Basis cameraBasis(const w3d::View& v) {
    // Same axes as w3d::Renderer::submit: forward, right and up in game space.
    const double ca = std::cos(v.yaw), sa = std::sin(v.yaw), cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    const V3 fwd = toOgre(ca * cp, sa * cp, sp);
    const double c = std::cos(v.roll), s = std::sin(v.roll);
    return {toOgre(-sa*c - ca*sp*s, ca*c - sa*sp*s, cp*s),
            toOgre(sa*s - ca*sp*c, -ca*s - sa*sp*c, cp*c), {-fwd.x, -fwd.y, -fwd.z}};
}

// The frustum as tangents at distance 1 along the view axis (left and bottom negative).
struct Extents {
    double left, right, top, bottom;
};

inline Extents extents(const w3d::View& v) {
    const double f = v.focal * v.rollZoom;
    return {-v.cx / f, (v.w - v.cx) / f, v.cy / f, -(v.h - v.cy) / f};
}

// Vertical field of view of a centred view of the same height (OGRE's camera FOV, for logs and for culling).
inline double fovY(const w3d::View& v) { return 2 * std::atan(v.h * 0.5 / (v.focal * v.rollZoom)); }

// Where a game-space point lands on the legacy screen (pixels from the top-left). False behind the eye.
inline bool legacyPixel(const w3d::View& v, double x, double y, double z, double& px, double& py) {
    return w3d::project(v, x, y, z, px, py);
}

// The same point through the OGRE camera this header describes (basis + tangent extents).
inline bool ogrePixel(const w3d::View& v, double x, double y, double z, double& px, double& py) {
    const Basis b = cameraBasis(v);
    const V3 p = toOgre(x, y, z), e = toOgre(v.ex, v.ey, v.ez);
    const V3 d{p.x - e.x, p.y - e.y, p.z - e.z};
    const double depth = -dot(d, b.back);
    if (depth <= 0) return false;
    const double tx = dot(d, b.right) / depth, ty = dot(d, b.up) / depth;
    const Extents ex = extents(v);
    px = (tx - ex.left) / (ex.right - ex.left) * v.w;
    py = (ex.top - ty) / (ex.top - ex.bottom) * v.h;
    return true;
}

struct OrientStats {
    size_t flipped = 0, degenerate = 0;
    size_t undecided = 0;   // kept in source order: the vertex normals cancel out or lie in the face's plane
};

// One triangle (three indices into m.v), returned in OGRE front-face order; false if it has no area. When the summed
// vertex normal is (nearly) zero or (nearly) in the face's plane it cannot decide the winding: the source order is
// kept and `undecided` is set. That is harmless while culling is off (W01); a block that turns culling on must look
// at these first.
inline bool orientTriangle(const w3d::MeshData& m, uint32_t& i0, uint32_t& i1, uint32_t& i2, bool& flipped,
                           bool& undecided) {
    const w3d::Vert &a = m.v[i0], &b = m.v[i1], &c = m.v[i2];
    const V3 g = cross(toOgre(b.x - a.x, b.y - a.y, b.z - a.z), toOgre(c.x - a.x, c.y - a.y, c.z - a.z));
    const double area2 = dot(g, g);
    const double scale = std::max({std::abs(b.x - a.x), std::abs(b.y - a.y), std::abs(b.z - a.z),
                                   std::abs(c.x - a.x), std::abs(c.y - a.y), std::abs(c.z - a.z)});
    if (area2 <= 1e-12 * scale * scale * scale * scale) return false;
    const V3 n = toOgre(double(a.nx) + b.nx + c.nx, double(a.ny) + b.ny + c.ny, double(a.nz) + b.nz + c.nz);
    const double along = dot(g, n);
    undecided = along * along <= 1e-6 * area2 * dot(n, n);   // |cos| <= 0.001, or no normal at all
    flipped = !undecided && along < 0;
    if (flipped) std::swap(i1, i2);
    return true;
}

// All of m's triangles, oriented; zero-area ones are left out.
inline std::vector<uint32_t> orient(const w3d::MeshData& m, OrientStats& stats) {
    std::vector<uint32_t> out;
    out.reserve(m.idx.size());
    for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
        uint32_t a = m.idx[i], b = m.idx[i + 1], c = m.idx[i + 2];
        bool flipped = false, undecided = false;
        if (!orientTriangle(m, a, b, c, flipped, undecided)) {
            ++stats.degenerate;
            continue;
        }
        stats.flipped += flipped;
        stats.undecided += undecided;
        out.insert(out.end(), {a, b, c});
    }
    return out;
}

} // namespace ogrespace
