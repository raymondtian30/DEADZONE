#pragma once

#include "WorldGroups.h"
#include "../../../third_party/meshoptimizer/meshoptimizer.h"
#include <tuple>

namespace modeldetail {
inline auto key(const w3d::ModelPlacement& p) {
    return std::make_tuple(p.file, p.solidOnly, p.turns, p.x0, p.y0, p.z0, p.x1, p.y1, p.z1);
}

// Start at the nominal thresholds. Allow a little camera motion before reversing a transition.
inline int band(float distance2, int previous) {
    const float nearLimit = previous < 0 ? 350 : previous == 0 ? 370 : 330;
    const float farLimit = previous < 0 ? 1000 : previous == 2 ? 950 : 1050;
    return distance2 > farLimit * farLimit ? 2 : distance2 > nearLimit * nearLimit ? 1 : 0;
}

inline void weld(worldgroups::Group& g) {
    auto& v = g.verts;
    auto& i = g.idx;
    std::vector<unsigned> remap(v.size());
    const size_t count = meshopt_generateVertexRemap(remap.data(), i.data(), i.size(), v.data(), v.size(), sizeof(v[0]));
    meshopt_remapIndexBuffer(i.data(), i.data(), i.size(), remap.data());
    meshopt_remapVertexBuffer(v.data(), v.data(), v.size(), sizeof(v[0]), remap.data());
    v.resize(count);
}

// Work per material. Prefer preserving UV seams and stop early when the error budget is exhausted.
inline bool optimize(worldgroups::Group& g, int level) {
    auto& v = g.verts;
    auto& i = g.idx;
    if (i.empty()) return false;
    const size_t stride = sizeof(v[0]);
    if (level) {
        if (i.size() < 96) return false;
        const float weights[] = {0.1f, 0.1f};
        std::vector<unsigned> reduced(i.size());
        size_t count = meshopt_simplifyWithAttributes(reduced.data(), i.data(), i.size(), &v[0].px, v.size(),
            stride, &v[0].u, stride, weights, 2, nullptr, i.size() / (level == 1 ? 6 : 12) * 3,
            level == 1 ? 0.006f : 0.02f, 0, nullptr);
        // Hard normals can isolate every face of a crate. At far range allow those edges to
        // collapse, still charging UV distortion against the error budget.
        if (level == 2 && count >= i.size() * 0.9 && i.size() >= 600)
            count = meshopt_simplifyWithAttributes(reduced.data(), i.data(), i.size(), &v[0].px, v.size(),
                stride, &v[0].u, stride, weights, 2, nullptr, i.size() / 12 * 3, 0.035f,
                meshopt_SimplifyPermissive, nullptr);
        if (!count || count >= i.size() * 0.9) return false;
        reduced.resize(count);
        i.swap(reduced);
    }
    meshopt_optimizeVertexCache(i.data(), i.data(), i.size(), v.size());
    meshopt_optimizeOverdraw(i.data(), i.data(), i.size(), &v[0].px, v.size(), stride, 1.05f);
    v.resize(meshopt_optimizeVertexFetch(v.data(), i.data(), i.size(), v.data(), v.size(), stride));
    return true;
}
} // namespace modeldetail
