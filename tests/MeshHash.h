#pragma once

#include "gfx/World3D.h"
#include <cstring>
#include <limits>

// FNV-1a over counts and scalar fields in little-endian order. Preserve float bit patterns.
inline uint64_t meshHash(const w3d::MeshData& mesh) {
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
        scalar(v.u); scalar(v.v); scalar(v.modelTex);
    }
    integer(mesh.idx.size(), 8);
    for (auto index : mesh.idx) integer(index, 4);
    return hash;
}
