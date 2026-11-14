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
    bool painted = false;   // COLOR_0 carries baked per-face colour; do not replace it with the part default
    float gloss = 0;   // from the material's metallic / roughness factors (0: the file gives none)
    uint8_t surface = 0;   // m3::Poly3::surface, from the material's name (steel brushed, polymer stippled...)
};

// Reads every triangle of the default scene, in the file's own units and axes. False (with a reason) on failure.
bool load(const std::string& path, std::vector<Tri>& out, std::string* error = nullptr);

// Cuts a heavy model down to at most `budget` triangles by vertex clustering: corners that fall in the same cell of a
// grid over the model's box are merged, and the grid is made coarser until few enough triangles are left. Faces are
// wound to match their stored normals first, and smooth normals are rebuilt from the merged faces (creases over about
// 45 degrees stay sharp; a model that came without normals still reports none, as its winding is unknown). A model already under budget is left alone. Returns the number of triangles kept.
size_t simplify(std::vector<Tri>& tris, size_t budget);

} // namespace gltf
