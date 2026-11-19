#pragma once

#include "gfx/World3D.h"
#include "gfx/WorldModel.h"
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

// FNV-1a over counts and scalar fields in little-endian order. Preserve float bit patterns.
// A scanned-model texture layer is hashed as its path and cutout flag, not its slot number: slots are handed out
// in first-use order (worldmodel::texturePaths), so the same mesh would otherwise hash differently depending on
// which meshes were built before it in the process.
inline uint64_t meshHash(const w3d::MeshData& mesh, const std::vector<std::string>& texturePaths) {
    uint64_t hash = 14695981039346656037ull;
    auto byte = [&](uint8_t value) { hash = (hash ^ value) * 1099511628211ull; };
    auto integer = [&](uint64_t value, int width) {
        for (int i = 0; i < width; ++i) {
            byte(static_cast<uint8_t>(value));
            value >>= 8;
        }
    };
    auto scalar = [&](float value) {
        uint32_t bits;
        static_assert(sizeof(bits) == sizeof(value) && std::numeric_limits<float>::is_iec559);
        std::memcpy(&bits, &value, sizeof(bits));
        integer(bits, 4);
    };

    integer(mesh.v.size(), 8);
    for (const auto& v : mesh.v) {
        scalar(v.x); scalar(v.y); scalar(v.z);
        scalar(v.nx); scalar(v.ny); scalar(v.nz);
        byte(v.r); byte(v.g); byte(v.b); byte(v.a);
        scalar(v.mat); scalar(v.glow);
        scalar(v.u); scalar(v.v);
        // modelTex: layer >= 0, a cutout layer as -(layer + 2), -1 for the world material.
        const bool cut = v.modelTex <= -2.0f;
        const float layer = cut ? -v.modelTex - 2.0f : v.modelTex;
        if (layer >= 0.0f && layer == std::floor(layer) && layer < static_cast<float>(texturePaths.size())) {
            const std::string& path = texturePaths[static_cast<size_t>(layer)];
            byte(cut ? 2 : 1);
            integer(path.size(), 8);
            for (char c : path) byte(static_cast<uint8_t>(c));
        } else {
            byte(0);
            scalar(v.modelTex);
        }
    }
    integer(mesh.idx.size(), 8);
    for (auto index : mesh.idx) integer(index, 4);
    return hash;
}

inline uint64_t meshHash(const w3d::MeshData& mesh) { return meshHash(mesh, worldmodel::texturePaths()); }
