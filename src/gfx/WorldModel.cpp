#include "gfx/WorldModel.h"
#include "gfx/World3D.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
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
std::vector<std::string> paths;
std::vector<bool> packedLayers;
std::map<std::pair<std::string, bool>, int> pathIndex;

template<class T> bool read(std::ifstream& f, T& out) {
    return static_cast<bool>(f.read(reinterpret_cast<char*>(&out), sizeof(out)));
}

bool load(const std::string& path, Model& out) {
    std::ifstream f(path, std::ios::binary);
    char magic[4];
    uint32_t version = 0, count = 0;
    if (!f.read(magic, 4) || std::string(magic, 4) != "FPSM" || !read(f, version) || !read(f, count)
            || version != 1 || count == 0 || count > 64 || !f.read(reinterpret_cast<char*>(out.size), 12)) return false;
    if (!std::all_of(out.size, out.size + 3, [](float v) { return std::isfinite(v) && v > 0; })) return false;
    std::string base = path.substr(0, path.size() - 4);
    if (base.size() >= 4 && base.compare(base.size() - 4, 4, "_lod") == 0) base.resize(base.size() - 4);
    for (uint32_t k = 0; k < count; ++k) {
        uint8_t flags[4];
        uint32_t nv = 0, ni = 0;
        if (!f.read(reinterpret_cast<char*>(flags), 4) || !read(f, nv) || !read(f, ni)
                || nv > 2'000'000 || ni > 6'000'000 || ni % 3 || flags[0] > 1 || flags[1] > 1 || flags[2] > 1) return false;
        Part part;
        part.cut = flags[0] != 0;
        part.packed = flags[1] != 0;
        part.color = base + "_" + std::to_string(k) + "_c." + (flags[2] ? "png" : "jpg");
        part.verts.resize(nv);
        part.idx.resize(ni);
        if (!f.read(reinterpret_cast<char*>(part.verts.data()), static_cast<std::streamsize>(nv) * 32)
                || !f.read(reinterpret_cast<char*>(part.idx.data()), static_cast<std::streamsize>(ni) * 4)) return false;
        if (std::any_of(part.idx.begin(), part.idx.end(), [nv](uint32_t i) { return i >= nv; })) return false;
        out.parts.push_back(std::move(part));
    }
    if (f.peek() != std::ifstream::traits_type::eof()) return false;
    const auto name = base.substr(base.find_last_of("/\\") + 1);
    if (name == "jacaranda_tree" || name == "island_tree_02") supportCrown(out);
    return true;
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
    auto it = cache.find(file);
    if (it == cache.end()) {
        Model loaded;
        if (!load(file, loaded)) return false;
        it = cache.emplace(file, std::move(loaded)).first;
    }
    for (int i = 0; i < 3; ++i) out[i] = it->second.size[i];
    return true;
}

bool append(w3d::MeshData& dst, const std::string& path, float x0, float y0, float z0,
            float x1, float y1, float z1, bool lod, bool solidOnly, int turns) {
    const std::string file = lod ? path.substr(0, path.size() - 4) + "_lod.mdl" : path;
    auto it = cache.find(file);
    if (it == cache.end()) {
        Model loaded;
        if (!load(file, loaded)) return false;
        it = cache.emplace(file, std::move(loaded)).first;
    }
    const Model& model = it->second;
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
