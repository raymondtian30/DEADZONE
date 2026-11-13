#include "gfx/AttachModels.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "core/Attachments.h"
#include "gfx/GltfLoader.h"

namespace attachmodel {
namespace {

constexpr double kCm = 0.01;
constexpr double kDeg = 3.14159265358979 / 180.0;
constexpr size_t kTriangleBudget = 3000;   // per attachment: the viewmodel is drawn in software every frame

// Roughly how long each attachment is, cm: picks the units the file was made in.
double expectedLength(int id) {
    switch (id) {
        case attach::RED_DOT: return 7;
        case attach::HOLO: return 10;
        case attach::ACOG: return 15;
        case attach::SCOPE4: return 30;
        case attach::SCOPE6: return 34;
        case attach::SCOPE8: return 30;
        case attach::COMPENSATOR:
        case attach::FLASH_HIDER: return 6;
        case attach::MUZZLE_BRAKE: return 7;
        case attach::SUPPRESSOR: return 18;
        case attach::FLASHLIGHT: return 12;
        case attach::BIPOD: return 16;
        default: return 9;
    }
}

std::string baseDir() {
    if (const char* env = std::getenv("FPS_MODELS")) {
        if (std::string(env) == "off") {
            return std::string();
        }
    }
    return "assets/models/attachments";
}

} // namespace

const char* folder(int id) {
    switch (id) {
        case attach::RED_DOT: return "red_dot";
        case attach::HOLO: return "holo";
        case attach::ACOG: return "acog";
        case attach::SCOPE4: return "scope_4x";
        case attach::SCOPE6: return "scope_6x";
        case attach::SCOPE8: return "scope_8x";
        case attach::COMPENSATOR: return "compensator";
        case attach::FLASH_HIDER: return "flash_hider";
        case attach::MUZZLE_BRAKE: return "muzzle_brake";
        case attach::SUPPRESSOR: return "suppressor";
        case attach::VERTICAL_GRIP: return "vertical_grip";
        case attach::ANGLED_GRIP: return "angled_grip";
        case attach::BIPOD: return "bipod";
        case attach::LASER_RED:
        case attach::LASER_GREEN:
        case attach::LASER_IR: return "laser";
        case attach::FLASHLIGHT: return "flashlight";
        case attach::MICRO_DOT: return "micro_dot";
        case attach::LPVO: return "lpvo";
        case attach::PEQ15: return "peq";
        case attach::HANDSTOP: return "handstop";
        case attach::STUBBY_GRIP: return "stubby_grip";
        case attach::LINEAR_COMP: return "linear_comp";
        case attach::DRUM_MAG: return "drum";
        case attach::REFLEX: return "reflex";
        case attach::PRISM_2X: return "prism";
        case attach::FOLDING_GRIP: return "folding_grip";
        case attach::TRIPLE_BRAKE: return "triple_brake";
        case attach::LIGHT_XL: return "light_xl";
        case attach::LAM: return "lam";
        default: return "";
    }
}

bool loadFrom(const std::string& dir, int id, Part& out) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) {
        return false;
    }
    // The first model file in the folder (by name), whatever it is called.
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        std::string ext = entry.path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext == ".gltf" || ext == ".glb") {
            files.push_back(entry.path().string());
        }
    }
    std::sort(files.begin(), files.end());
    std::vector<gltf::Tri> tris;
    for (const std::string& f : files) {
        if (gltf::load(f, tris)) {
            break;
        }
        tris.clear();
    }
    if (tris.empty()) {
        return false;
    }
    std::map<std::string, double> over;
    {
        std::ifstream in(dir + "/align.txt");
        std::string key;
        double v;
        while (in >> key >> v) {
            over[key] = v;
        }
    }
    out = Part{};
    out.fileTriangles = tris.size();
    if (gltf::simplify(tris, kTriangleBudget) == 0) {
        return false;   // nothing left (a broken file)
    }

    // Turn the file so +Y is up and +Z forward, then mirror x (the file's +X is the gun's left, as for the guns).
    const m3::Mat3 rot = m3::Mat3::rotZ(over["rotate_z"] * kDeg) * m3::Mat3::rotY(over["rotate_y"] * kDeg)
            * m3::Mat3::rotX(over["rotate_x"] * kDeg);
    auto turn = [&](m3::V3 q) {
        const m3::V3 r = rot.mul(q);
        return m3::V3{-r.x, r.y, r.z};
    };
    for (gltf::Tri& t : tris) {
        for (int c = 0; c < 3; c++) {
            t.p[c] = turn(t.p[c]);
            t.n[c] = turn(t.n[c]);
        }
        std::swap(t.p[1], t.p[2]);   // the mirror turns the winding round
        std::swap(t.n[1], t.n[2]);
    }
    m3::V3 lo = tris[0].p[0], hi = lo;
    for (const gltf::Tri& t : tris) {
        for (const m3::V3& q : t.p) {
            lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
            hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
        }
    }
    // Units: whichever of metres, centimetres, millimetres or inches gives the attachment its usual length.
    double scale = 1;
    if (over.count("scale_cm")) {
        scale = over["scale_cm"];
    } else {
        const double len = std::max(1e-9, hi.z - lo.z), units[4] = {100.0, 1.0, 0.1, 2.54};
        double best = 1e18;
        for (double u : units) {
            const double err = std::fabs(std::log(len * u / expectedLength(id)));
            if (err < best) {
                best = err;
                scale = u;
            }
        }
    }
    // The origin, by group (file units, after turning).
    const attach::Slot slot = attach::def(id).slot;
    m3::V3 origin{(lo.x + hi.x) / 2, lo.y, (lo.z + hi.z) / 2};
    if (slot == attach::MUZZLE) {
        origin = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z};
    } else if (slot == attach::LASER || slot == attach::LIGHT) {
        origin = {(lo.x + hi.x) / 2, lo.y, lo.z};
    } else if (slot == attach::GRIP) {
        origin = {(lo.x + hi.x) / 2, hi.y, (lo.z + hi.z) / 2};
    } else if (slot == attach::MAG) {
        origin = {(lo.x + hi.x) / 2, hi.y, (lo.z + hi.z) / 2};   // a drum hangs from the top of its feed tower
    }
    if (slot == attach::OPTIC) {
        // The sight line is the middle of the rear lens, not the middle of everything: a turret or a clamp on one side
        // must not pull the tube off the line the reticle sits on.
        double sx0 = 1e18, sx1 = -1e18;
        for (const gltf::Tri& t : tris) {
            for (const m3::V3& q : t.p) {
                if (q.z < lo.z + 0.04 * (hi.z - lo.z)) {
                    sx0 = std::min(sx0, q.x);
                    sx1 = std::max(sx1, q.x);
                }
            }
        }
        if (sx1 > sx0) {
            origin.x = (sx0 + sx1) / 2;
        }
    }
    auto toCm = [&](m3::V3 q) { return (q - origin) * scale; };
    const double lenCm = (hi.z - lo.z) * scale;
    out.length = lenCm;

    // Optics: the sight line runs through the middle of the rear lens. The back end of a sight is its round tube,
    // so the axis is one half-width below the top of the rear-most slice.
    double rx0 = 1e18, rx1 = -1e18, ry1 = -1e18;
    double fx0 = 1e18, fx1 = -1e18, fy0 = 1e18, fy1 = -1e18;
    for (const gltf::Tri& t : tris) {
        for (const m3::V3& q0 : t.p) {
            const m3::V3 q = toCm(q0);
            if (q.z < toCm(lo).z + 0.04 * lenCm) {
                rx0 = std::min(rx0, q.x);
                rx1 = std::max(rx1, q.x);
                ry1 = std::max(ry1, q.y);
            }
            if (q.z > toCm(hi).z - 0.03 * lenCm) {
                fx0 = std::min(fx0, q.x);
                fx1 = std::max(fx1, q.x);
                fy0 = std::min(fy0, q.y);
                fy1 = std::max(fy1, q.y);
            }
        }
    }
    out.sightY = over.count("sight_y") ? over["sight_y"] * scale : ry1 - (rx1 - rx0) / 2;
    const m3::V3 lensCm{(fx0 + fx1) / 2, (fy0 + fy1) / 2, toCm(hi).z};
    out.lens = lensCm * kCm;

    bool oneColour = true;
    for (const gltf::Tri& t : tris) {
        oneColour = oneColour && t.color == tris.front().color;
    }
    for (const gltf::Tri& t : tris) {
        m3::Poly3 q;
        q.n = 3;
        for (int c = 0; c < 3; c++) {
            q.p[c] = toCm(t.p[c]) * kCm;
            q.uv[c] = q.p[c];
        }
        const m3::V3 face = m3::cross(q.p[1] - q.p[0], q.p[2] - q.p[0]);
        if (m3::length(face) < 1e-14) {
            continue;
        }
        q.normal = m3::normalized(face);
        if (t.hasNormals) {
            q.smooth = true;
            for (int c = 0; c < 3; c++) {
                q.vn[c] = m3::normalized(t.n[c]);
            }
        } else {
            q.twoSided = true;
        }
        // A file with no colours of its own (the loader's light grey) is drawn in dark gun metal.
        q.color = oneColour && t.color == RGBA(230, 230, 230) ? RGBA(44, 46, 52) : t.color;
        q.gloss = t.gloss > 0 ? t.gloss : 0.25f;   // the material's own shine, where the file has one
        q.surface = t.surface;
        out.model.polys.push_back(q);
    }
    return !out.model.polys.empty();
}

const Part* get(int id) {
    if (id <= attach::NONE || id >= attach::COUNT || folder(id)[0] == '\0') {
        return nullptr;
    }
    if (id == attach::LASER_GREEN || id == attach::LASER_IR) {
        id = attach::LASER_RED;   // the three lasers share one model
    }
    static std::once_flag once[attach::COUNT];
    static Part* parts[attach::COUNT] = {};   // never freed: the preload thread may still be writing at exit
    std::call_once(once[id], [&]() {
        const std::string base = baseDir();
        if (base.empty()) {
            return;
        }
        auto p = std::make_unique<Part>();
        if (loadFrom(base + "/" + folder(id), id, *p)) {
            parts[id] = p.release();
        }
    });
    return parts[id];
}

const Part* micro() {
    static std::once_flag once;
    static Part* part = nullptr;   // never freed, as above
    std::call_once(once, [&]() {
        const std::string base = baseDir();
        if (base.empty()) {
            return;
        }
        auto p = std::make_unique<Part>();
        if (loadFrom(base + "/micro_dot", attach::RED_DOT, *p)) {
            part = p.release();
        }
    });
    return part;
}

void preload() {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    return;   // no threads in the browser build: each model is built on first use instead
#endif
    std::thread([] {
        micro();
        for (int id = 1; id < attach::COUNT; id++) {
            get(id);
        }
    }).detach();
}

} // namespace attachmodel
