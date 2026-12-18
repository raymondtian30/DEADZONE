#pragma once

// W04 material board: one 60-unit box per world material family, plus a glowing box, a scanned model and a
// scanned cutout, under W04's fixed light, labelled. The capture is the per-family evidence for W04 (albedo,
// normal and roughness maps, the game's tint, alpha and glow); the headless suite checks its layout.

#include "OgreSpace.h"
#include "WorldGroups.h"
#include "gfx/WorldMaterialTable.h"
#include "gfx/WorldModel.h"

#include <string>
#include <vector>

namespace materialboard {

struct Entry {
    std::string label;
    double cx, cy, cz;   // game-space centre of its 60-unit cell
};

constexpr int kColumns = 7;
constexpr double kCell = 110, kHalf = 30;

// Painted photos and untextured families get a representative game colour; unpainted photos ignore it.
inline uint32_t tint(int mat) {
    switch (mat) {
    case w3d::kPlastic: return 0x4a6fa5;
    case w3d::kStuds: return 0x8a8a8a;
    case w3d::kLeaves: return 0x3f6b2f;
    case w3d::kGlass: return 0x9fc8d8;
    case w3d::kWater: return 0x2f5f7f;
    case w3d::kFoliage: return 0x4f7f3f;
    case w3d::kCarPaint: return 0xb02a2a;
    default: return 0xb8b2a8;
    }
}

inline w3d::View view() {
    w3d::View v;
    v.w = 1200;
    v.h = 800;
    v.ex = 1000;
    v.ey = 0;
    v.ez = 330;
    v.yaw = 3.14159265358979;   // looking along game -x, at the boxes' lit +x faces and their tops
    v.pitch = -0.32;
    v.focal = 781.935;
    v.cx = 600;
    v.cy = 400;
    v.farZ = 4000;
    return v;
}

// Row r, column c: rows go up the screen in z, columns across it in y (legacy screen right is +y at yaw 0, so
// -y at yaw pi).
inline Entry cell(const std::string& label, int index) {
    const int row = index / kColumns, col = index % kColumns;
    return {label, 300.0, (col - (kColumns - 1) / 2.0) * -kCell, 40 + (3 - row) * kCell};
}

// Everything on the board, and the mesh for it. Scanned models are skipped if their .mdl is missing.
inline std::vector<Entry> build(w3d::MeshData& m, const std::string& assets) {
    std::vector<Entry> entries;
    auto add = [&](const std::string& label, int mat, float glow, uint32_t rgb) {
        const Entry e = cell(label, static_cast<int>(entries.size()));
        if (mat == w3d::kFoliage) {
            const float center[] = {float(e.cx), float(e.cy), float(e.cz)};
            const float u[] = {0, kHalf, 0}, v[] = {0, 0, kHalf};
            m.card(center, u, v, rgb);
        } else {
            m.box(float(e.cx - kHalf), float(e.cy - kHalf), float(e.cz - kHalf), float(e.cx + kHalf),
                  float(e.cy + kHalf), float(e.cz + kHalf), rgb, static_cast<w3d::Mat>(mat), glow, false);
        }
        entries.push_back(e);
    };
    for (int mat = 0; mat < w3d::kMatCount; ++mat) add(w3d::kMatName[mat], mat, 0, tint(mat));
    // Ground-height swatch exercises the grass/gravel blend, which the raised boxes cannot show.
    m.box(430, -280, -4, 560, 280, 0, 0xffffff, w3d::kGrass, 0, false);
    add("glow", w3d::kPlastic, 1, 0xffb060);
    auto model = [&](const std::string& label, const std::string& file) {
        const Entry e = cell(label, static_cast<int>(entries.size()));
        if (worldmodel::append(m, assets + "/models/world/" + file + ".mdl", float(e.cx - kHalf), float(e.cy - kHalf),
                               float(e.cz - kHalf), float(e.cx + kHalf), float(e.cy + kHalf), float(e.cz + kHalf)))
            entries.push_back(e);
    };
    model("model", "barrel_01");
    model("cutout", "chainlink_panel");
    return entries;
}

// F05a: the `--lens-check` lamp, a 12-unit white effect square a little right of the middle of view `v`, for the
// glare and the dirt to catch.
inline void addLensLamp(w3d::MeshData& m, const w3d::View& v) {
    const ogrespace::Basis b = ogrespace::cameraBasis(v);
    const double cx = v.ex - b.back.x * 400 + b.right.x * 60, cy = v.ey - b.back.z * 400 + b.right.z * 60,
                 cz = v.ez - b.back.y * 400 + b.right.y * 60;
    const float n[3] = {float(b.back.x), float(b.back.z), float(b.back.y)};
    auto corner = [&](double sr, double su, float* out) {
        out[0] = float(cx + b.right.x * sr + b.up.x * su), out[1] = float(cy + b.right.z * sr + b.up.z * su);
        out[2] = float(cz + b.right.y * sr + b.up.y * su);
    };
    float c0[3], c1[3], c2[3], c3[3];
    corner(-6, -6, c0), corner(6, -6, c1), corner(6, 6, c2), corner(-6, 6, c3);
    m.quad(c0, c1, c2, c3, n, 0xffffff, w3d::kEffect);
}

} // namespace materialboard
