#pragma once

#include <string>
#include <vector>

#include "core/Rgba.h"
#include "gfx/Model3D.h"

// A small reader for glTF 2.0 models (.gltf with embedded or external buffers, and binary .glb): triangle meshes
// with their node transforms applied, per-corner normals when the file has them, and each material's base colour.
// Textures, skins and animations are ignored. No raylib or GPU needed, so the same code runs in the tests.
namespace gltf {

struct Tri {
    m3::V3 p[3];
    m3::V3 n[3];
    bool hasNormals = false;
    RGBA color{230, 230, 230};
};

// Reads every triangle of the default scene, in the file's own units and axes. False (with a reason) on failure.
bool load(const std::string& path, std::vector<Tri>& out, std::string* error = nullptr);

} // namespace gltf
