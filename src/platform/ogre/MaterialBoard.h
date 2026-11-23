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

} // namespace materialboard
