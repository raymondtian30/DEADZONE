#pragma once

// W02: the static world split into one vertex/index set per future OGRE datablock. Plain C++ so the headless
// suite checks that counts and bounds survive the split.
//
// A triangle's group comes from its first vertex, as in w3d::Renderer::setStatic: glass, foliage, a scanned
// model's cutout or opaque texture (by texturePaths()[layer], never the raw layer number, R12d), or a world
// material. Vertices are compacted per group and converted to OGRE space; triangles are oriented (W01).

#include "OgreSpace.h"
#include "core/Parallel.h"
#include "gfx/WorldMaterialTable.h"
#include "gfx/WorldModel.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace worldgroups {

// One uploaded vertex (OGRE space): position, normal, colour, the material's UV (W04), the tangent with the
// bitangent's sign in w (W04), then material, emission, texture layer and de-tiling weight. 68 bytes.
struct GpuVert {
    float px, py, pz, nx, ny, nz;
    uint8_t r, g, b, a;
    float u, v;
    float tx, ty, tz, tw;
    float mat, glow, modelTex, detile;
};
static_assert(sizeof(GpuVert) == 68, "packed vertex");

inline int projection(double x, double y, double z) {
    x = std::abs(x), y = std::abs(y), z = std::abs(z);
    return z >= x && z >= y ? 2 : x >= y ? 0 : 1;
}

// Project accumulated UV derivatives into the smooth normal's tangent plane.
// A collapsed UV chart still needs a finite orthogonal frame.
inline void setFrame(GpuVert& o, ogrespace::V3 t, ogrespace::V3 b) {
    const ogrespace::V3 n{o.nx, o.ny, o.nz};
    const double d = dot(n, t) / std::max(1e-20, dot(n, n));
    t = {t.x - d*n.x, t.y - d*n.y, t.z - d*n.z};
    if (dot(t, t) < 1e-18)
        t = std::abs(n.x) < 0.8 ? cross(n, {1,0,0}) : cross(n, {0,1,0});
    const double len = std::sqrt(dot(t, t));
    o.tx = len ? float(t.x / len) : 1;
    o.ty = len ? float(t.y / len) : 0;
    o.tz = len ? float(t.z / len) : 0;
    o.tw = dot(cross(n, t), b) < 0 ? -1.0f : 1.0f;
}

// W04: choose a single projection for all three corners in split().
// - Colour: a photo material the game does not paint keeps the photo's own colour (legacy: tex.a = 0), so the
//   vertex colour is white there; painted photos (grey detail) and untextured materials keep the game's colour.
inline GpuVert gpuVert(const w3d::Vert& v, int axis = -1) {
    const int mat = static_cast<int>(v.mat + 0.5f) & 63;
    const bool scanned = v.modelTex > -0.5f || v.modelTex < -1.5f;
    GpuVert o{v.x, v.z, v.y, v.nx, v.nz, v.ny, v.r, v.g, v.b, v.a, 0, 0, 1, 0, 0, 1, v.mat, v.glow, v.modelTex, 0};
    // One flat GPU word carries the material, adjacent-floor bit (64) and paint receiver (bits 7-8).
    o.mat += 128 * static_cast<int>(v.paintSurface);
    if (mat == w3d::kEffect || mat == w3d::kParticle) o.glow = 0;   // E06a: an effect's glow is its behind-glass flag (its group), not emission
    o.detile = scanned || mat >= w3d::kMatCount ? -1.0f : w3d::kDetile[mat];
    float T[3] = {1, 0, 0}, B[3] = {0, 1, 0};
    if (scanned) {
        o.u = v.u;
        o.v = v.v;
        if (v.modelTex < -1.5f) o.glow = 0;   // Legacy suppresses emission on scanned cutouts too.
        o.r = o.g = o.b = 255;   // legacy draws a scanned model's texture as it is
    } else if (mat == w3d::kFoliage) {
        o.u = v.glow;
        o.v = v.a / 255.0f;
        o.glow = 0;   // UVs are now explicit. The packed inputs carry neither emission nor opacity.
        o.a = 255;
    } else {
        if (axis < 0) axis = projection(v.nx, v.ny, v.nz);
        const float scale = mat < w3d::kMatCount ? (w3d::kPhotoScale[mat] > 0 ? w3d::kPhotoScale[mat] : w3d::kScale[mat]) : 256;
        if (axis == 2) {
            o.u = v.x / scale, o.v = v.y / scale;   // T (1, 0, 0), B (0, 1, 0)
        } else if (axis == 0) {
            o.u = v.y / scale, o.v = -v.z / scale;
            T[0] = 0, T[1] = 1, T[2] = 0, B[0] = 0, B[1] = 0, B[2] = -1;
        } else {
            o.u = v.x / scale, o.v = -v.z / scale;
            B[0] = 0, B[1] = 0, B[2] = -1;
        }
        if (mat < w3d::kMatCount && w3d::kPhotoScale[mat] > 0 && !w3d::kPhotoPainted[mat]) o.r = o.g = o.b = 255;
    }
    setFrame(o, ogrespace::toOgre(T[0], T[1], T[2]), ogrespace::toOgre(B[0], B[1], B[2]));
    return o;
}

struct Derivatives {
    ogrespace::V3 u, v;
    void add(const Derivatives& d) {
        u.x += d.u.x, u.y += d.u.y, u.z += d.u.z;
        v.x += d.v.x, v.y += d.v.y, v.z += d.v.z;
    }
};

struct Group {
    std::vector<GpuVert> verts;
    std::vector<uint32_t> idx;
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};   // OGRE space
};

struct Stats {
    size_t sourceTriangles = 0, triangles = 0, flipped = 0, degenerate = 0, mixedMaterial = 0, undecided = 0;
};

inline std::string key(const w3d::Vert& v) {
    const int mat = static_cast<int>(v.mat + 0.5f) & 63;
    if (mat == w3d::kEffect || mat == w3d::kParticle) return v.glow > 0.5f ? "world/effects-behind-glass" : "world/effects";   // E06a
    if (mat == w3d::kGlass) return "world/glass";
    if (mat == 62) return "world/sky";
    if (mat == w3d::kVeil) return "world/veil";   // F02f   // F02a (WorldSky.h kSky): never in the level's mesh
    if (mat == w3d::kFoliage) return "world/foliage";
    auto path = [](float layerF) {
        const auto& paths = worldmodel::texturePaths();
        const size_t layer = static_cast<size_t>(layerF + 0.5f);
        return layer < paths.size() ? (worldmodel::hasPackedSurface(layer) ? "packed/" : "") + paths[layer] : "unregistered-layer-" + std::to_string(layer);
    };
    if (v.modelTex < -1.5f) return "world/model-cutout/" + path(-(v.modelTex + 2));
    if (v.modelTex > -0.5f) return "world/model/" + path(v.modelTex);
    // Lamp heads and light panels light themselves: their own group, with an emissive datablock (W04).
    return "world/mat/" + std::to_string(mat) + (v.glow > 0 ? "+glow" : "");
}

// W13b: the corner whose flat inputs (material, glow flag, texture layer) a triangle takes. Legacy reads them through
// flat varyings, and OpenGL's default provoking vertex is a triangle's last. Metal's [[flat]] would take the first, so
// split() hands every corner of a group the same values instead. A wheel's side cap fans a plastic hub centre (first)
// to a rubber rim (last): legacy draws it rubber.
inline uint32_t provoking(const w3d::MeshData& m, size_t triangle) { return m.idx[3 * triangle + 2]; }

inline std::map<std::string, Group> split(const w3d::MeshData& m, Stats& stats) {
    stats = {};
    stats.sourceTriangles = m.idx.size() / 3;
    // Pass 1, in parallel: orient each triangle and pack its group's cache key (material, texture layer).
    // W03a: this runs on every 400-unit cell the player enters, so it is split over the worker pool.
    constexpr int32_t kDegenerate = INT32_MIN;
    std::vector<int32_t> triKey(stats.sourceTriangles);
    std::vector<uint32_t> oriented(m.idx.size());
    std::atomic<size_t> flippedCount{0}, degenerateCount{0}, mixedCount{0}, undecidedCount{0};
    parallelFor(0, static_cast<int>(stats.sourceTriangles), [&](int begin, int end) {
        size_t flippedHere = 0, degenerateHere = 0, mixedHere = 0, undecidedHere = 0;
        for (int t = begin; t < end; ++t) {
            uint32_t a = m.idx[3 * size_t(t)], b = m.idx[3 * size_t(t) + 1], c = m.idx[3 * size_t(t) + 2];
            bool flipped = false, undecided = false;
            if (!ogrespace::orientTriangle(m, a, b, c, flipped, undecided)) {
                ++degenerateHere;
                triKey[size_t(t)] = kDegenerate;
                continue;
            }
            flippedHere += flipped;
            undecidedHere += undecided;
            oriented[3 * size_t(t)] = a;
            oriented[3 * size_t(t) + 1] = b;
            oriented[3 * size_t(t) + 2] = c;
            const w3d::Vert& lead = m.v[provoking(m, size_t(t))];
            mixedHere += m.v[m.idx[3 * size_t(t)]].mat != lead.mat || m.v[m.idx[3 * size_t(t) + 1]].mat != lead.mat;
            // mat is 0..63 (bits 21+), glow > 0 (bit 20); modelTex is -1 (world material), a layer >= 0, or -(layer + 2) for a cutout.
            triKey[size_t(t)] = static_cast<int32_t>(lead.mat + 0.5f) << 21 | (lead.glow > 0 ? 1 << 20 : 0) |
                                ((static_cast<int32_t>(std::floor(lead.modelTex + 0.5f)) + 0x80000) & 0xfffff);
        }
        flippedCount += flippedHere;
        degenerateCount += degenerateHere;
        mixedCount += mixedHere;
        undecidedCount += undecidedHere;
    });
    stats.flipped = flippedCount;
    stats.degenerate = degenerateCount;
    stats.mixedMaterial = mixedCount;
    stats.undecided = undecidedCount;
    stats.triangles = stats.sourceTriangles - stats.degenerate;
    // Name each distinct key once (a few dozen), then map triangles to group ids.
    std::vector<std::string> names;
    std::map<int32_t, uint16_t> ids;
    constexpr uint16_t kDropped = UINT16_MAX;
    std::vector<uint16_t> triGroup(stats.sourceTriangles, kDropped);
    int32_t lastKey = kDegenerate;
    uint16_t lastId = kDropped;
    for (size_t t = 0; t < stats.sourceTriangles; ++t) {
        const int32_t k = triKey[t];
        if (k == kDegenerate) continue;
        if (k != lastKey) {
            auto it = ids.find(k);
            if (it == ids.end()) {
                const std::string name = key(m.v[provoking(m, t)]);
                size_t id = 0;
                while (id < names.size() && names[id] != name) ++id;
                if (id == names.size()) names.push_back(name);
                it = ids.emplace(k, static_cast<uint16_t>(id)).first;
            }
            lastKey = k;
            lastId = it->second;
        }
        triGroup[t] = lastId;
    }
    // Pass 2: triangles in group order (a counting sort), then each group compacts the vertices it uses with one
    // shared remap, stamped per group.
    std::vector<uint32_t> start(names.size() + 1, 0);
    for (uint16_t g : triGroup)
        if (g != kDropped) ++start[g + 1u];
    for (size_t g = 0; g < names.size(); ++g) start[g + 1] += start[g];
    std::vector<uint32_t> order(stats.triangles);
    {
        std::vector<uint32_t> next(start.begin(), start.end() - 1);
        for (size_t t = 0; t < triGroup.size(); ++t)
            if (triGroup[t] != kDropped) order[next[triGroup[t]]++] = static_cast<uint32_t>(t);
    }
    // In parallel, one group per task. Each worker keeps its own stamp/remap tables between calls (stamps are unique
    // per group per call, so the tables never need clearing).
    static std::atomic<uint32_t> generation{0};
    std::vector<Group> built(names.size());
    parallelFor(0, static_cast<int>(names.size()), [&](int gBegin, int gEnd) {
        thread_local std::vector<uint32_t> remap, stamp;
        thread_local std::vector<uint8_t> chart;
        if (stamp.size() < m.v.size()) {
            chart.resize(m.v.size());
            remap.resize(m.v.size());
            stamp.resize(m.v.size(), 0);
        }
        for (int gid = gBegin; gid < gEnd; ++gid) {
            Group& g = built[size_t(gid)];
            uint32_t mark = ++generation;
            if (mark == 0) {   // wrapped: start this table over
                std::fill(stamp.begin(), stamp.end(), 0);
                mark = ++generation;
            }
            const size_t count = start[size_t(gid) + 1] - start[size_t(gid)];
            // W13b: every corner takes the group's flat inputs (material, texture layer), as legacy's flat varyings do.
            const w3d::Vert& lead = m.v[provoking(m, order[start[size_t(gid)]])];
            const bool scan = lead.modelTex > -0.5f || lead.modelTex < -1.5f;
            const bool project = !scan && (int(lead.mat) & 63) != w3d::kFoliage;
            std::vector<Derivatives> sums;
            if (scan) sums.reserve(count * 2);
            g.idx.resize(count * 3);
            g.verts.reserve(count * 2);   // closed meshes share vertices: about one new vertex per triangle or two
            uint32_t* out = g.idx.data();
            float lo0 = g.lo[0], lo1 = g.lo[1], lo2 = g.lo[2], hi0 = g.hi[0], hi1 = g.hi[1], hi2 = g.hi[2];
            for (size_t n = start[size_t(gid)]; n < start[size_t(gid) + 1]; ++n) {
                const size_t t = order[n];
                const auto& a = m.v[oriented[3*t]];
                const auto& b = m.v[oriented[3*t+1]];
                const auto& c = m.v[oriented[3*t+2]];
                const auto e = ogrespace::toOgre(b.x-a.x, b.y-a.y, b.z-a.z);
                const auto f = ogrespace::toOgre(c.x-a.x, c.y-a.y, c.z-a.z);
                int axis = 0;
                Derivatives derivatives;
                if (project) {
                    const auto face = cross(e, f);
                    axis = projection(face.x, face.z, face.y);
                } else if (scan) {
                    const double du = b.u-a.u, dv = b.v-a.v, su = c.u-a.u, sv = c.v-a.v;
                    const double det = du*sv - dv*su;
                    // Separate opposite UV orientations before averaging at shared corners.
                    axis = std::abs(det) < 1e-12 ? 2 : int(det < 0);
                    if (axis != 2) {
                        auto derivative = [&](double x, double y) {
                            return ogrespace::V3{(x*e.x+y*f.x)/det, (x*e.y+y*f.y)/det, (x*e.z+y*f.z)/det};
                        };
                        derivatives = {derivative(sv, -dv), derivative(-su, du)};
                    }
                }
                for (int k = 0; k < 3; ++k) {
                    const uint32_t i = oriented[3 * t + k];
                    if (stamp[i] != mark || chart[i] != axis) {
                        chart[i] = uint8_t(axis);
                        if (scan) sums.emplace_back();
                        stamp[i] = mark;
                        remap[i] = static_cast<uint32_t>(g.verts.size());
                        const w3d::Vert& v = m.v[i];
                        if (v.mat == lead.mat && v.modelTex == lead.modelTex) {
                            g.verts.push_back(gpuVert(v, axis));
                        } else {
                            w3d::Vert flat = v;
                            // Datablocks span floors. Flatten the base material while keeping this corner's storey.
                            flat.mat = float((int(lead.mat) & 63) | (int(v.mat) & 64));
                            flat.modelTex = lead.modelTex;
                            g.verts.push_back(gpuVert(flat, axis));
                        }
                        lo0 = std::min(lo0, v.x);
                        hi0 = std::max(hi0, v.x);
                        lo1 = std::min(lo1, v.z);
                        hi1 = std::max(hi1, v.z);
                        lo2 = std::min(lo2, v.y);
                        hi2 = std::max(hi2, v.y);
                    }
                    if (scan) sums[remap[i]].add(derivatives);
                    *out++ = remap[i];
                }
            }
            for (size_t i = 0; i < sums.size(); ++i) setFrame(g.verts[i], sums[i].u, sums[i].v);
            g.lo[0] = lo0, g.lo[1] = lo1, g.lo[2] = lo2, g.hi[0] = hi0, g.hi[1] = hi1, g.hi[2] = hi2;
        }
    });
    std::map<std::string, Group> groups;
    for (size_t gid = 0; gid < names.size(); ++gid) groups.emplace(std::move(names[gid]), std::move(built[gid]));
    return groups;
}

// W03b: an independent, serial pass over the source triangles, for checks. Per group key: how many triangles of
// non-zero area it has and a weighted sum of their corner positions in game space; and how many triangles have
// exactly zero area. It shares only key() with split(), so a wrong orientation threshold, a lost or misgrouped
// triangle, a bad remap or a wrong axis mapping all change the result.
struct Checksum {
    size_t triangles = 0;
    double sum = 0, magnitude = 0;   // magnitude: sum of |terms|, the scale for a rounding tolerance
};
struct Reference {
    std::map<std::string, Checksum> keys;
    size_t zeroArea = 0;
};

inline double weigh(double x, double y, double z) { return x + 3.0 * y + 7.0 * z; }   // game space

inline Reference reference(const w3d::MeshData& m) {
    Reference r;
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const w3d::Vert &a = m.v[m.idx[t]], &b = m.v[m.idx[t + 1]], &c = m.v[m.idx[t + 2]];
        const double ux = double(b.x) - a.x, uy = double(b.y) - a.y, uz = double(b.z) - a.z;
        const double vx = double(c.x) - a.x, vy = double(c.y) - a.y, vz = double(c.z) - a.z;
        if (uy * vz - uz * vy == 0 && uz * vx - ux * vz == 0 && ux * vy - uy * vx == 0) {
            ++r.zeroArea;
            continue;
        }
        Checksum& k = r.keys[key(c)];   // the provoking (last) corner, as legacy
        ++k.triangles;
        for (const w3d::Vert* p : {&a, &b, &c}) {
            const double w = weigh(p->x, p->y, p->z);
            k.sum += w;
            k.magnitude += std::abs(w);
        }
    }
    return r;
}

// The same sum over a group's (or an uploaded buffer's) triangles, mapping OGRE space back to game space.
inline Checksum checksum(const GpuVert* v, size_t vertexCount, const uint32_t* idx, size_t indexCount) {
    Checksum c;
    c.triangles = indexCount / 3;
    for (size_t n = 0; n < indexCount; ++n) {
        if (idx[n] >= vertexCount) return {SIZE_MAX, 0, 0};   // an index out of range can never match
        const GpuVert& p = v[idx[n]];
        const double w = weigh(p.px, p.pz, p.py);   // OGRE (x, y, z) is game (x, z, y)
        c.sum += w;
        c.magnitude += std::abs(w);
    }
    return c;
}
inline Checksum checksum(const std::vector<GpuVert>& v, const std::vector<uint32_t>& idx) {
    return checksum(v.data(), v.size(), idx.data(), idx.size());
}

} // namespace worldgroups
