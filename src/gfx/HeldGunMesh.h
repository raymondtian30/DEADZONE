#pragma once

// C06: the gun in hand as triangles for the GPU, and where the viewmodel's view space lands in game and OGRE space.
// Plain C++ (no OGRE, no raylib) so the headless suite tests it.
//
// The legacy viewmodel (GameViewmodel.cpp) lives in its own view space: x right, y up, z forward, in metres, seen
// through a fixed pinhole (viewmodelCamera). That space is left-handed. OGRE is right-handed, so the mesh is stored
// with z negated (mirror()) and the gun's pose is conjugated by the same mirror; the pair cancels and the OGRE node
// carries a proper rotation, no negative scale.

#include "core/Parallel.h"
#include "gfx/Model3D.h"
#include "gfx/Raster3D.h"
#include "gfx/WorldProjection.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace heldgun {

struct Vert {
    float x, y, z, nx, ny, nz;   // gun model space, z mirrored (see the header comment)
    uint8_t r, g, b, a;          // the part's colour (a camouflaged part: the pattern's colour at this corner)
    float gloss;                 // Poly3::gloss
    uint8_t flags;               // kEmissive, kTwoSided
    uint8_t pad[3] = {0, 0, 0};  // zeroed, so the bytes hashed for `key` are all defined
};
static_assert(sizeof(Vert) == 36, "held item vertex layout changed");
constexpr uint8_t kEmissive = 1, kTwoSided = 2;

struct Mesh {
    std::vector<Vert> v;       // opaque triangles
    std::vector<Vert> glass;   // translucent triangles (sight glass, alpha below 255): blended over what is behind
    uint64_t key = 0;          // content hash (build(model, true): tests and fixtures; the game does not need it)
};

inline uint64_t hashBytes(const void* data, size_t n, uint64_t h = 1469598103934665603ull) {
    const auto* b = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    return h;
}

// Camouflaged parts are cut into triangles about this size (metres) so the pattern, which legacy picks per pixel
// (Raster3D camoBand, cells of 1 cm), can be carried in the vertex colours. 12 mm keeps an all-camouflage kit near
// 200k corners (6 mm: 870k, 12 ms of shading a frame); blotch edges are softer than legacy's.
constexpr double kCamoStep = 0.012;

// Every polygon as a fan of triangles, wound counter-clockwise seen from outside (its face normal) in the mirrored,
// right-handed space, so the GPU can cull back faces as the legacy rasteriser does (Raster3D skips a polygon facing
// away unless it is twoSided). A twoSided polygon is emitted with both windings. Smooth parts keep their corner
// normals; the rest take the face normal. Translucent polygons go to `glass`.
inline Mesh build(const m3::Model& model, bool withKey = true) {
    Mesh m;
    m.v.reserve(model.polys.size() * 6);
    for (const m3::Poly3& p : model.polys) {
        std::vector<Vert>& out = p.color.a < 250 ? m.glass : m.v;   // Raster3D's translucency threshold
        const uint8_t flags = uint8_t((p.emissive ? kEmissive : 0) | (p.twoSided ? kTwoSided : 0));
        struct Corner {
            m3::V3 q, n, uv;
        };
        auto corner = [&](int k) { return Corner{p.p[k], p.smooth ? p.vn[k] : p.normal, p.uv[k]}; };
        auto vert = [&](const Corner& c) {
            RGBA col = p.color;
            if (p.pattern == 1) {
                const int band = m3::camoBand(c.uv);
                col = band == 1 ? p.color2 : band == 2 ? p.color3 : p.color;
                col.a = p.color.a;
            }
            return Vert{float(c.q.x), float(c.q.y), float(-c.q.z), float(c.n.x), float(c.n.y), float(-c.n.z),
                        col.r, col.g, col.b, col.a, p.gloss, flags};
        };
        const double fn[3] = {p.normal.x, p.normal.y, -p.normal.z};
        auto emit = [&](Vert a, Vert b, Vert c) {
            const double e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, e2[3] = {c.x - a.x, c.y - a.y, c.z - a.z};
            const double cx = e1[1] * e2[2] - e1[2] * e2[1], cy = e1[2] * e2[0] - e1[0] * e2[2],
                         cz = e1[0] * e2[1] - e1[1] * e2[0];
            if (cx * fn[0] + cy * fn[1] + cz * fn[2] < 0) std::swap(b, c);
            out.insert(out.end(), {a, b, c});
            if (p.twoSided) {
                auto flip = [](Vert v) { v.nx = -v.nx; v.ny = -v.ny; v.nz = -v.nz; return v; };
                out.insert(out.end(), {flip(a), flip(c), flip(b)});
            }
        };
        auto lerp = [](const Corner& a, const Corner& b, const Corner& c, double u, double v) {
            const double w = 1 - u - v;
            return Corner{a.q * w + b.q * u + c.q * v, m3::normalized(a.n * w + b.n * u + c.n * v),
                          a.uv * w + b.uv * u + c.uv * v};
        };
        // One step count for the whole polygon (its longest edge), so its fan triangles split their shared edges
        // alike (no T-junctions inside a part; neighbouring polygons can still differ).
        int k = 1;
        if (p.pattern == 1) {
            double e = 0;
            for (int i = 0; i < p.n; ++i) e = std::max(e, m3::length(p.p[(i + 1) % p.n] - p.p[i]));
            k = std::max(1, std::min(32, int(std::ceil(e / kCamoStep))));
        }
        for (int i = 1; i + 1 < p.n; ++i) {
            const Corner A = corner(0), B = corner(i), C = corner(i + 1);
            if (k == 1) {
                emit(vert(A), vert(B), vert(C));
                continue;
            }
            // k x k sub-triangles over the barycentric grid.
            for (int r = 0; r < k; ++r)
                for (int q = 0; q + r < k; ++q) {
                    const double u0 = double(q) / k, v0 = double(r) / k, d = 1.0 / k;
                    emit(vert(lerp(A, B, C, u0, v0)), vert(lerp(A, B, C, u0 + d, v0)), vert(lerp(A, B, C, u0, v0 + d)));
                    if (q + r + 1 < k)
                        emit(vert(lerp(A, B, C, u0 + d, v0)), vert(lerp(A, B, C, u0 + d, v0 + d)),
                             vert(lerp(A, B, C, u0, v0 + d)));
                }
        }
    }
    if (withKey)
        m.key = hashBytes(m.v.data(), m.v.size() * sizeof(Vert), hashBytes(m.glass.data(), m.glass.size() * sizeof(Vert)));
    return m;
}

// Whether the triangle starting at index i of `list` faces the eye under the pose xf (the legacy rasteriser's back-face
// test, for CPU references): its outward normal, from the winding, against the direction to the eye.
inline bool facesEye(const std::vector<Vert>& list, size_t i, const m3::Xform& xf) {
    const Vert &a = list[i], &b = list[i + 1], &c = list[i + 2];
    const double e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, e2[3] = {c.x - a.x, c.y - a.y, c.z - a.z};
    const m3::V3 nMirrored{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
    const m3::V3 n = xf.r.mul({nMirrored.x, nMirrored.y, -nMirrored.z});
    const m3::V3 centre = xf.apply({(a.x + b.x + c.x) / 3.0, (a.y + b.y + c.y) / 3.0, -(a.z + b.z + c.z) / 3.0});
    return m3::dot(n, centre * -1.0) > 0;
}
inline bool facesEye(const Mesh& m, size_t i, const m3::Xform& xf) { return facesEye(m.v, i, xf); }

// The legacy viewmodel light (m3::Light as viewmodelSetup fills it): a key light fixed in view space, ambient and the
// scene's brightness.
struct Light {
    m3::V3 dir{-0.35, 0.8, -0.45};
    double ambient = 0.62;
    double brightness = 1.0;
    double key[3] = {1, 1, 1};     // key-light colour (sun, lamp), multiplies the diffuse and highlight terms
    double ambCol[3] = {1, 1, 1};  // ambient/sky colour, multiplies the ambient and sky-from-above terms
};

// What the GPU draws: a position (camera-local: the mirrored model space, posed by the node) and a lit colour.
struct GpuVert {
    float x, y, z;
    uint8_t r, g, b, a;
};
static_assert(sizeof(GpuVert) == 16, "held item GPU vertex layout changed");

// Legacy's per-pixel viewmodel shading (Raster3D, light.perPixel) evaluated at each corner for the pose xf: key light
// plus ambient plus a little sky from above, Blinn highlight and rim from the part's gloss. Emissive parts keep their
// colour. Flat parts (most of a gun) shade the same at every corner as legacy does at every pixel; the highlight is
// interpolated across a face.
inline void shade(const std::vector<Vert>& in, const m3::Xform& xf, const Light& light, std::vector<GpuVert>& out) {
    out.resize(in.size());
    const m3::V3 L = m3::normalized(light.dir);
    auto clamp255 = [](double v) { return uint8_t(std::max(0.0, std::min(255.0, v))); };
    auto range = [&](size_t begin, size_t end) {
    for (size_t i = begin; i < end; ++i) {
        const Vert& v = in[i];
        GpuVert& g = out[i];
        g.x = v.x;
        g.y = v.y;
        g.z = v.z;
        g.a = v.a;
        if (v.flags & kEmissive) {
            g.r = v.r;
            g.g = v.g;
            g.b = v.b;
            continue;
        }
        m3::V3 n = m3::normalized(xf.r.mul({v.nx, v.ny, -double(v.nz)}));
        const m3::V3 view = m3::normalized(xf.apply({v.x, v.y, -double(v.z)}) * -1.0);
        if ((v.flags & kTwoSided) && m3::dot(n, view) < 0) n = n * -1.0;
        const double nv = std::max(0.0, m3::dot(n, view));
        const double diff = std::max(0.0, m3::dot(n, L));
        double spec = 0, fres = 0;
        if (v.gloss > 0) {
            const double nh = diff > 0 ? m3::dot(n, m3::normalized(L + view)) : 0.0;
            if (nh > 0.6) {
                const double e = 10.0 + v.gloss * 70.0;
                spec = v.gloss * std::pow(nh, e) * (0.6 + 0.6 * v.gloss) * diff * light.brightness * 255.0;
            }
            const double rim = 1.0 - nv;
            fres = v.gloss * rim * rim * rim * 0.45 * light.brightness * (0.5 + 0.5 * std::max(0.0, n.y + 0.4));
        }
        auto sc = [&](int c) {
            return std::max(0.0, (light.ambient + 0.10 * n.y) * light.ambCol[c] +
                                     (1.15 - light.ambient) * diff * light.key[c]) * light.brightness;
        };
        const double sr = sc(0), sg = sc(1), sb = sc(2);
        g.r = clamp255(v.r * sr + spec * light.key[0] + fres * 175 * light.ambCol[0]);
        g.g = clamp255(v.g * sg + spec * light.key[1] + fres * 190 * light.ambCol[1]);
        g.b = clamp255(v.b * sb + spec * light.key[2] + fres * 210 * light.ambCol[2]);
    }
    };
    // Camouflaged kits run to a few hundred thousand corners: spread them over the worker threads.
    constexpr size_t kChunk = 16384;
    if (in.size() <= kChunk) {
        range(0, in.size());
    } else {
        parallelFor(0, int((in.size() + kChunk - 1) / kChunk), [&](int a, int b) {
            range(size_t(a) * kChunk, std::min(in.size(), size_t(b) * kChunk));
        });
    }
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
