#include "gfx/WorldModel.h"
#include "gfx/World3D.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace worldmodel {
namespace {

struct Part {
    bool cut = false, packed = false;
    std::string color;
    std::vector<std::array<float, 8>> verts;
    std::vector<uint32_t> idx;
};
using Point = std::array<float, 3>;
struct Twig { Point start, end; };
struct Model {
    std::vector<Twig> twigs;
    float size[3] = {};
    std::vector<Part> parts;
};

// The tree converter keeps leaf cards but decimates their twigs separately.
// Join each outlying clump to surviving wood once per cached model, before
// either renderer scales it. Nearby cards share a support.
void supportCrown(Model& model) {
    const auto distance2 = [](const auto& a, const auto& b) {
        const float x = a[0]-b[0], y = a[1]-b[1], z = a[2]-b[2];
        return x*x + y*y + z*z;
    };
    std::vector<Point> anchors;
    for (const auto& cards : model.parts) {
        if (!cards.cut || cards.verts.size() % 4 || cards.idx.size() != cards.verts.size()/4*6) continue;
        for (size_t i = 0; i < cards.verts.size(); i += 4) {
            const auto& a = cards.verts[i];
            const auto& c = cards.verts[i+2];
            const Point centre{(a[0]+c[0])*.5f, (a[1]+c[1])*.5f, (a[2]+c[2])*.5f};
            const float overlap2 = distance2(a,c)*.10f;
            if (std::any_of(anchors.begin(), anchors.end(), [&](const Point& p) {
                    return distance2(centre,p) < overlap2;
                })) continue;
            anchors.push_back(centre);
            Point root{};
            float best = model.size[2]*model.size[2];
            for (const auto& part : model.parts) {
                if (part.cut) continue;
                for (const auto& v : part.verts) {
                    const float d = distance2(centre,v);
                    if (d < best) {
                        best = d;
                        root = {v[0],v[1],v[2]};
                    }
                }
            }
            if (best > overlap2*.25f && best < model.size[2]*model.size[2])
                model.twigs.push_back({root,centre});
        }
    }
}

std::map<std::string, Model> cache;
std::set<std::string> failed;
std::vector<std::string> paths;
std::vector<bool> packedLayers;
std::map<std::pair<std::string, bool>, int> pathIndex;

template<class T> bool read(std::ifstream& f, T& out) {
    return static_cast<bool>(f.read(reinterpret_cast<char*>(&out), sizeof(out)));
}

bool load(const std::string& path, Model& out, const char*& why) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { why = "cannot open the file"; return false; }
    char magic[4];
    uint32_t version = 0, count = 0;
    if (!f.read(magic, 4) || std::string(magic, 4) != "FPSM") { why = "not an FPSM model"; return false; }
    if (!read(f, version) || !read(f, count)) { why = "truncated header"; return false; }
    if (version != 1) { why = "unsupported version"; return false; }
    if (count == 0 || count > 64) { why = "bad part count"; return false; }
    if (!f.read(reinterpret_cast<char*>(out.size), 12)) { why = "truncated size"; return false; }
    if (!std::all_of(out.size, out.size + 3, [](float v) { return std::isfinite(v) && v > 0; })) { why = "bad size"; return false; }
    std::string base = path.substr(0, path.size() - 4);
    if (base.size() >= 4 && base.compare(base.size() - 4, 4, "_lod") == 0) base.resize(base.size() - 4);
    for (uint32_t k = 0; k < count; ++k) {
        uint8_t flags[4];
        uint32_t nv = 0, ni = 0;
        if (!f.read(reinterpret_cast<char*>(flags), 4) || !read(f, nv) || !read(f, ni)) { why = "truncated part header"; return false; }
        if (nv > 2'000'000 || ni > 6'000'000 || ni % 3 || flags[0] > 1 || flags[1] > 1 || flags[2] > 1) { why = "bad part header"; return false; }
        Part part;
        part.cut = flags[0] != 0;
        part.packed = flags[1] != 0;
        part.color = base + "_" + std::to_string(k) + "_c." + (flags[2] ? "png" : "jpg");
        part.verts.resize(nv);
        part.idx.resize(ni);
        if (!f.read(reinterpret_cast<char*>(part.verts.data()), static_cast<std::streamsize>(nv) * 32)
                || !f.read(reinterpret_cast<char*>(part.idx.data()), static_cast<std::streamsize>(ni) * 4)) { why = "truncated part data"; return false; }
        if (std::any_of(part.idx.begin(), part.idx.end(), [nv](uint32_t i) { return i >= nv; })) { why = "index out of range"; return false; }
        out.parts.push_back(std::move(part));
    }
    if (f.peek() != std::ifstream::traits_type::eof()) { why = "trailing bytes after the last part"; return false; }
    const auto name = base.substr(base.find_last_of("/\\") + 1);
    if (name == "jacaranda_tree" || name == "island_tree_02") supportCrown(out);
    return true;
}

// The cached model for `file`. A failed load is remembered too and its reason is
// logged once, so a missing or broken file is not reopened on every placement.
const Model* findModel(const std::string& file) {
    if (auto it = cache.find(file); it != cache.end()) return &it->second;
    if (failed.count(file)) return nullptr;
    Model loaded;
    const char* why = "";
    if (!load(file, loaded, why)) {
        failed.insert(file);
        std::fprintf(stderr, "WorldModel: cannot load %s (%s)\n", file.c_str(), why);
        return nullptr;
    }
    return &cache.emplace(file, std::move(loaded)).first->second;
}

int textureIndex(const std::string& path, bool packed) {
    const auto key = std::make_pair(path, packed);
    auto it = pathIndex.find(key);
    if (it != pathIndex.end()) return it->second;
    const int index = static_cast<int>(paths.size());
    paths.push_back(path);
    packedLayers.push_back(packed);
    pathIndex[key] = index;
    return index;
}

} // namespace

const std::vector<std::string>& texturePaths() { return paths; }
bool hasPackedSurface(size_t layer) { return layer < packedLayers.size() && packedLayers[layer]; }

namespace {
thread_local bool placementMode = false;
thread_local std::vector<w3d::ModelPlacement>* recording = nullptr;
} // namespace

Recorder::Recorder(std::vector<w3d::ModelPlacement>* out) { placementMode = true; recording = out; }
Recorder::~Recorder() { placementMode = false; recording = nullptr; }
bool recordingPlacements() { return placementMode; }

bool modelSize(const std::string& file, float out[3]) {
    const Model* model = findModel(file);
    if (!model) return false;
    for (int i = 0; i < 3; ++i) out[i] = model->size[i];
    return true;
}

bool append(w3d::MeshData& dst, const std::string& path, float x0, float y0, float z0,
            float x1, float y1, float z1, bool lod, bool solidOnly, int turns) {
    std::string file = path;
    const Model* found = nullptr;
    if (lod) {
        const std::string low = path.substr(0, path.size() - 4) + "_lod.mdl";
        found = findModel(low);
        if (found) file = low;
    }
    // A prop whose LOD file is missing or unreadable keeps the full model instead of vanishing.
    if (!found) found = findModel(path);
    if (!found) return false;
    const Model& model = *found;
    const float sx = (x1 - x0) / model.size[turns & 1], sy = (y1 - y0) / model.size[1 - (turns & 1)];
    const float sz = (z1 - z0) / model.size[2];
    if (sx <= 0 || sy <= 0 || sz <= 0) return false;
    if (recording) {
        recording->push_back({file, x0, y0, z0, x1, y1, z1, solidOnly, turns});
        return true;
    }
    if (!solidOnly && !model.twigs.empty()) {
        const auto position = [&](Point p) {
            for (int j = 0; j < (turns & 3); ++j) p = {-p[1], p[0], p[2]};
            return Point{(x0+x1)*.5f+p[0]*sx, (y0+y1)*.5f+p[1]*sy, z0+p[2]*sz};
        };
        const float radius = (z1-z0)*.004f;
        for (const Twig& twig : model.twigs) {
            const Point a = position(twig.start), b = position(twig.end);
            dst.limb(a.data(), b.data(), radius, radius*.56f, 4, 0x746454, w3d::kBark);
        }
    }
    for (const Part& part : model.parts) {
        if (solidOnly && part.cut) continue;
        const int layer = textureIndex(part.color, part.packed);
        const uint32_t base = static_cast<uint32_t>(dst.v.size());
        dst.v.reserve(dst.v.size() + part.verts.size());
        for (auto p : part.verts) {
            for (int j = 0; j < (turns & 3); ++j) {
                std::swap(p[0], p[1]);
                std::swap(p[3], p[4]);
                p[0] = -p[0];
                p[3] = -p[3];
            }
            w3d::Vert v{};
            v.x = (x0 + x1) * 0.5f + p[0] * sx;
            v.y = (y0 + y1) * 0.5f + p[1] * sy;
            v.z = z0 + p[2] * sz;
            const float nx = p[3] / sx, ny = p[4] / sy, nz = p[5] / sz;
            const float n = std::sqrt(nx * nx + ny * ny + nz * nz);
            v.nx = n > 1e-8f ? nx / n : 0;
            v.ny = n > 1e-8f ? ny / n : 0;
            v.nz = n > 1e-8f ? nz / n : 1;
            v.r = v.g = v.b = v.a = 255;
            v.mat = static_cast<float>(w3d::kPlastic);
            v.glow = 0;
            v.u = p[6]; v.v = p[7];
            v.modelTex = part.cut ? -static_cast<float>(layer + 2) : static_cast<float>(layer);
            dst.v.push_back(v);
        }
        for (uint32_t i : part.idx) dst.idx.push_back(base + i);
    }
    return true;
}

} // namespace worldmodel
