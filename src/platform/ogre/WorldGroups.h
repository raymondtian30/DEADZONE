#pragma once

// W02: the static world split into one vertex/index set per future OGRE datablock. Plain C++ so the headless
// suite checks that counts and bounds survive the split.
//
// A triangle's group comes from its first vertex, as in w3d::Renderer::setStatic: glass, foliage, a scanned
// model's cutout or opaque texture (by texturePaths()[layer], never the raw layer number, R12d), or a world
// material. Vertices are compacted per group and converted to OGRE space; triangles are oriented (W01).

#include "OgreSpace.h"
#include "gfx/WorldModel.h"

#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace worldgroups {

// One uploaded vertex: position, normal, colour, model UV, then the W04/W05 inputs (material, glow, texture
// layer) kept verbatim. 52 bytes.
struct GpuVert {
    float px, py, pz, nx, ny, nz;
    uint8_t r, g, b, a;
    float u, v;
    float mat, glow, modelTex, pad;
};
static_assert(sizeof(GpuVert) == 52, "packed vertex");

struct Group {
    std::vector<GpuVert> verts;
    std::vector<uint32_t> idx;
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};   // OGRE space
};

struct Stats {
    size_t sourceTriangles = 0, triangles = 0, flipped = 0, degenerate = 0, mixedMaterial = 0;
};

inline std::string key(const w3d::Vert& v) {
    const int mat = static_cast<int>(v.mat + 0.5f) & 63;
    if (mat == w3d::kGlass) return "world/glass";
    if (mat == w3d::kFoliage) return "world/foliage";
    auto path = [](float layerF) {
        const auto& paths = worldmodel::texturePaths();
        const size_t layer = static_cast<size_t>(layerF + 0.5f);
        return layer < paths.size() ? paths[layer] : "unregistered-layer-" + std::to_string(layer);
    };
    if (v.modelTex < -1.5f) return "world/model-cutout/" + path(-(v.modelTex + 2));
    if (v.modelTex > -0.5f) return "world/model/" + path(v.modelTex);
    return "world/mat/" + std::to_string(mat);
}

inline std::map<std::string, Group> split(const w3d::MeshData& m, Stats& stats) {
    stats = {};
    stats.sourceTriangles = m.idx.size() / 3;
    // Pass 1: orient each triangle and give it a group (keys cached per material/texture-layer pair).
    std::vector<std::string> names;
    std::map<std::pair<int, int>, int> ids;
    std::vector<int> triGroup(stats.sourceTriangles, -1);
    std::vector<uint32_t> oriented(m.idx.size());
    for (size_t t = 0; t < stats.sourceTriangles; ++t) {
        uint32_t a = m.idx[3 * t], b = m.idx[3 * t + 1], c = m.idx[3 * t + 2];
        bool flipped = false;
        if (!ogrespace::orientTriangle(m, a, b, c, flipped)) {
            ++stats.degenerate;
            continue;
        }
        stats.flipped += flipped;
        ++stats.triangles;
        oriented[3 * t] = a;
        oriented[3 * t + 1] = b;
        oriented[3 * t + 2] = c;
        const w3d::Vert& first = m.v[m.idx[3 * t]];
        if (m.v[m.idx[3 * t + 1]].mat != first.mat || m.v[m.idx[3 * t + 2]].mat != first.mat) ++stats.mixedMaterial;
        const std::pair<int, int> cacheKey{static_cast<int>(first.mat + 0.5f), static_cast<int>(std::floor(first.modelTex + 0.5f))};
        auto it = ids.find(cacheKey);
        if (it == ids.end()) {
            const std::string k = key(first);
            int id = -1;
            for (size_t n = 0; n < names.size(); ++n)
                if (names[n] == k) id = static_cast<int>(n);
            if (id < 0) {
                id = static_cast<int>(names.size());
                names.push_back(k);
            }
            it = ids.emplace(cacheKey, id).first;
        }
        triGroup[t] = it->second;
    }
    // Pass 2: per group, compact the vertices it uses (one shared remap, stamped per group).
    std::vector<std::vector<uint32_t>> members(names.size());
    for (size_t t = 0; t < triGroup.size(); ++t)
        if (triGroup[t] >= 0) members[static_cast<size_t>(triGroup[t])].push_back(static_cast<uint32_t>(t));
    std::vector<uint32_t> remap(m.v.size()), stamp(m.v.size(), 0);
    std::map<std::string, Group> groups;
    for (size_t gid = 0; gid < names.size(); ++gid) {
        Group& g = groups[names[gid]];
        const uint32_t mark = static_cast<uint32_t>(gid + 1);
        g.idx.reserve(members[gid].size() * 3);
        for (uint32_t t : members[gid])
            for (int k = 0; k < 3; ++k) {
                const uint32_t i = oriented[3 * t + k];
                if (stamp[i] != mark) {
                    stamp[i] = mark;
                    remap[i] = static_cast<uint32_t>(g.verts.size());
                    const w3d::Vert& s = m.v[i];
                    const ogrespace::V3 p = ogrespace::toOgre(s.x, s.y, s.z), n = ogrespace::toOgre(s.nx, s.ny, s.nz);
                    g.verts.push_back({float(p.x), float(p.y), float(p.z), float(n.x), float(n.y), float(n.z), s.r, s.g,
                                       s.b, s.a, s.u, s.v, s.mat, s.glow, s.modelTex, 0});
                    const float pos[3] = {float(p.x), float(p.y), float(p.z)};
                    for (int c = 0; c < 3; ++c) {
                        g.lo[c] = std::min(g.lo[c], pos[c]);
                        g.hi[c] = std::max(g.hi[c], pos[c]);
                    }
                }
                g.idx.push_back(remap[i]);
            }
    }
    return groups;
}

} // namespace worldgroups
