#pragma once

#include <map>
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

// The first .glb / .gltf file in `dir` (by name) that reads, into `out`. False (and `out` empty) when none does.
bool loadFirstInFolder(const std::string& dir, std::vector<Tri>& out);

// A model folder's align.txt at `path`: one `key value` pair per line. Empty when the file is missing.
std::map<std::string, double> readAlign(const std::string& path);

// A file triangle as a game polygon. The game mirrors the file's x axis, so the corners are taken in reverse (and
// `toGame` maps each into the game's frame) to keep the face pointing out; the file's normals are kept, mirrored,
// and decide which way the face looks. False for a sliver whose face is shorter than `minArea`. The caller sets
// the colour and finish.
template <class ToGame> bool toGamePoly(const Tri& t, ToGame toGame, double minArea, m3::Poly3& q) {
    q.n = 3;
    for (int c = 0; c < 3; c++) {
        q.p[c] = toGame(t.p[2 - c]);
        q.uv[c] = q.p[c];
    }
    const m3::V3 face = m3::cross(q.p[1] - q.p[0], q.p[2] - q.p[0]);
    if (m3::length(face) < minArea) {
        return false;
    }
    if (t.hasNormals) {
        m3::V3 avg{0, 0, 0};
        for (int c = 0; c < 3; c++) {
            const m3::V3 nn = t.n[2 - c];
            q.vn[c] = m3::normalized({-nn.x, nn.y, nn.z});
            avg = avg + q.vn[c];
        }
        q.smooth = true;
        q.normal = m3::dot(avg, face) >= 0 ? m3::normalized(face) : m3::normalized(face) * -1.0;
    } else {
        q.normal = m3::normalized(face);
        q.twoSided = true;
    }
    return true;
}

} // namespace gltf
