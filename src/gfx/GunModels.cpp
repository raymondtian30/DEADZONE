#include "gfx/GunModels.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "core/Weapons.h"
#include "gfx/AttachModels.h"
#include "gfx/GltfLoader.h"
#include "gfx/Raster3D.h"

namespace gunmodel {

using m3::Mat3;
using m3::V3;

double reloadRack(double t) {
    // After the fresh magazine is home (~0.84) the action is worked: back, then forward.
    auto sm = [](double x) {
        x = std::max(0.0, std::min(1.0, x));
        return x * x * (3 - 2 * x);
    };
    if (t < 0.86) {
        return 0;
    }
    return t < 0.92 ? sm((t - 0.86) / 0.06) : 1.0 - sm((t - 0.92) / 0.06);
}

namespace {

// A picatinny rail is hard-anodised: matte. Its teeth are many small flat faces, so at the default polymer shine
// (finish(): 0.42) every face turned to the sun lit up whole and the rail read as white (#41).
template <class Builder>
void matteRail(Builder& b, size_t from) {
    for (size_t i = from; i < b.M.polys.size(); i++) {
        b.M.polys[i].gloss = 0.14f;
    }
}


constexpr double kCm = 0.01;
constexpr double kDeg = 3.14159265358979 / 180.0;

// Builder with centimetre coordinates. Boxes come out with small bevelled edges (machined parts, not blocks).
struct B {
    m3::Model M;
    size_t bodyEnd = SIZE_MAX;   // a model-file long gun: its body's polygons are M.polys[0, bodyEnd)
    B() { M.bevel = 0.0032; }

    static V3 v(double x, double y, double z) { return {x * kCm, y * kCm, z * kCm}; }
    static RGBA tone(RGBA c, double k) {
        return RGBA(static_cast<int>(c.r * k), static_cast<int>(c.g * k), static_cast<int>(c.b * k), c.a);
    }

    void box(double x0, double y0, double z0, double x1, double y1, double z1, RGBA c, int layer = 0) {
        M.box(v(x0, y0, z0), v(x1, y1, z1), c, layer);
    }
    // Rotated box (angles in degrees about its own centre, applied X then Y then Z).
    void boxR(double cx, double cy, double cz, double hx, double hy, double hz, double rx, double ry, double rz, RGBA c,
              int layer = 0) {
        Mat3 r = Mat3::rotZ(rz * kDeg) * Mat3::rotY(ry * kDeg) * Mat3::rotX(rx * kDeg);
        M.boxRot(v(cx, cy, cz), v(hx, hy, hz), r, c, layer);
    }
    // A box laid along the line from (y0, z0) to (y1, z1) in the side plane (cm), hx wide each side of x and hd deep
    // each side of the line: a grip or a magazine leg that follows its own slope.
    void strip(double x, double y0, double z0, double y1, double z1, double hx, double hd, RGBA c, int layer = 0) {
        const double len = std::hypot(y1 - y0, z1 - z0);
        if (len < 1e-6) {
            return;
        }
        boxR(x, (y0 + y1) / 2, (z0 + z1) / 2, hx, len / 2, hd, std::atan2(-(z1 - z0), y1 - y0) / kDeg, 0, 0, c, layer);
    }
    // A thin plate closing the end of a path (a floorplate), square to its last leg.
    void cap(double x, const std::vector<std::pair<double, double>>& pts, double hx, double hd, double thick, RGBA c) {
        if (pts.size() < 2) {
            return;
        }
        const auto& a = pts[pts.size() - 2];
        const auto& e = pts.back();
        const double len = std::hypot(e.first - a.first, e.second - a.second);
        const double ny = (e.first - a.first) / len, nz = (e.second - a.second) / len;
        boxR(x, e.first + ny * thick * 0.5, e.second + nz * thick * 0.5, hx, thick * 0.5, hd,
             std::atan2(-(e.second - a.second), e.first - a.first) / kDeg, 0, 0, c);
    }
    // A magazine or grip through the points (y, z), one strip per leg (each runs a little long so the joints close),
    // with a thin rib across it every `pitch` cm (0 = none), starting `ribFrom` cm in.
    void tube(double x, const std::vector<std::pair<double, double>>& pts, double hx, double hd, RGBA c, RGBA rib,
              double pitch, double ribFrom = 1.2) {
        // The body: one smooth slab following the path (its outline offset hd each side of the centre line).
        if (pts.size() >= 2) {
            std::vector<std::pair<double, double>> fwd, back;
            for (size_t i = 0; i < pts.size(); i++) {
                const auto& a = pts[i == 0 ? 0 : i - 1];
                const auto& e = pts[i + 1 < pts.size() ? i + 1 : i];
                const double dy = e.first - a.first, dz = e.second - a.second;
                const double len = std::max(1e-6, std::hypot(dy, dz));
                const double ny = -dz / len, nz = dy / len;   // square to the path in (y, z)
                fwd.push_back({pts[i].first + ny * hd, pts[i].second + nz * hd});
                back.push_back({pts[i].first - ny * hd, pts[i].second - nz * hd});
            }
            std::vector<std::pair<double, double>> outline(fwd);
            outline.insert(outline.end(), back.rbegin(), back.rend());
            prism(x - hx, x + hx, outline, c);
        }
        double run = 0, nextRib = ribFrom;
        for (size_t i = 0; i + 1 < pts.size(); i++) {
            const double dy = pts[i + 1].first - pts[i].first, dz = pts[i + 1].second - pts[i].second;
            const double len = std::hypot(dy, dz);
            if (len < 1e-6) {
                continue;
            }
            while (pitch > 0 && nextRib < run + len - 0.3) {
                const double t = (nextRib - run) / len;
                const double ry = pts[i].first + dy * t, rz = pts[i].second + dz * t;
                strip(x, ry - dy / len * 0.28, rz - dz / len * 0.28, ry + dy / len * 0.28, rz + dz / len * 0.28, hx + 0.08, hd + 0.08, rib);
                nextRib += pitch;
            }
            run += len;
        }
    }
    // An outline (y, z) in cm extruded across x0..x1: stocks, grips, receivers with real silhouettes.
    void prism(double x0, double x1, std::vector<std::pair<double, double>> pts, RGBA c, int layer = 0) {
        for (auto& q : pts) {
            q.first *= kCm;
            q.second *= kCm;
        }
        M.prism(pts, x0 * kCm, x1 * kCm, c, layer);
    }
    void cyl(double ax, double ay, double az, double bx, double by, double bz, double ra, double rb, int n, RGBA c,
             int layer = 0, bool caps = true) {
        // Round parts are drawn round: enough sides for smooth shading to hide the facets.
        const double r = std::max(ra, rb);
        n = std::max(n, r > 2.5 ? 20 : r > 0.9 ? 16 : r > 0.4 ? 10 : n);
        M.cylinder(v(ax, ay, az), v(bx, by, bz), ra * kCm, rb * kCm, n, c, layer, caps);
    }
    void oval(double x, double y, double z, double rx, double ry, double rz, RGBA c, int layer = 0) {
        M.ellipsoid(v(x, y, z), v(rx, ry, rz), 14, 10, c, -1.5707963267948966, 1.5707963267948966, layer);
    }
    void emissive(double x0, double y0, double z0, double x1, double y1, double z1, double x2, double y2, double z2,
                  double x3, double y3, double z3, RGBA c, int layer = 0) {
        M.quad(v(x0, y0, z0), v(x1, y1, z1), v(x2, y2, z2), v(x3, y3, z3), c, layer, true, true);
    }
};

const RGBA kMetal(48, 50, 56);
const RGBA kMetalLight(128, 133, 144);

// Attachment models from assets/models/attachments (see AttachModels.h). Off while building the soldiers' rifle,
// which is drawn small and many times over.
thread_local bool tFileAttachments = true;
thread_local bool tFileModels = true;   // Params::fileModels of the build in progress

const attachmodel::Part* fileAttach(int id) { return tFileAttachments ? attachmodel::get(id) : nullptr; }

// Adds an attachment model turned by r and moved to (x, y, z) cm.
void addPart(B& b, const attachmodel::Part& part, const Mat3& r, double x, double y, double z) {
    const V3 at = B::v(x, y, z);
    for (m3::Poly3 q : part.model.polys) {
        for (int c = 0; c < q.n; c++) {
            q.p[c] = r.mul(q.p[c]) + at;
            q.uv[c] = q.p[c];
            q.vn[c] = r.mul(q.vn[c]);
        }
        q.normal = r.mul(q.normal);
        b.M.polys.push_back(q);
    }
}
// Gives every solid polygon made while it lives the finish chosen for that slot (Fit::skin): a plain one recolours the
// part and keeps its light and dark, a camouflage one paints blotches over it. Lenses and glowing dots are left alone.
void applySkin(B& b, const Params& p, int slot, size_t from) {
    const int idx = p.fit.skin[slot];
    if (idx <= 0 || idx >= attach::kSkinCount) {
        return;
    }
    const attach::Skin& k = attach::skinDef(idx);
    auto rgb = [](unsigned c, double f) {
        auto ch = [&](unsigned v) { return static_cast<int>(std::max(0.0, std::min(255.0, v * f))); };
        return RGBA(ch((c >> 16) & 255), ch((c >> 8) & 255), ch(c & 255));
    };
    for (size_t i = from; i < b.M.polys.size(); i++) {
        m3::Poly3& q = b.M.polys[i];
        if (q.emissive) {
            continue;
        }
        const double lum = (q.color.r + q.color.g + q.color.b) / 3.0;
        const double f = std::max(0.55, std::min(1.25, 0.55 + lum / 120.0));   // the part's own light and dark
        q.color = rgb(k.base, f);
        if (k.camo) {
            q.pattern = 1;
            q.color2 = rgb(k.a, f);
            q.color3 = rgb(k.b, f);
        } else {
            q.pattern = 0;
        }
    }
}
struct SkinScope {
    B& b;
    const Params& p;
    int slot;
    size_t from;
    SkinScope(B& bb, const Params& pp, int sl) : b(bb), p(pp), slot(sl), from(bb.M.polys.size()) {}
    SkinScope(const SkinScope&) = delete;
    SkinScope& operator=(const SkinScope&) = delete;
    ~SkinScope() { applySkin(b, p, slot, from); }
};

// Aimed, the eye is this much closer to the sights than the model's nominal sight distance (see adsPose).
constexpr double kEyeCloser = 0.80;

// A scope or combat sight seen from the eye when aimed. The tube is hollow only at the ocular end, so everything that
// would sit in the picture (tube, rings, bell, glass) is left out: you look through the eyepiece at the world, and only
// what stands outside the picture (the ocular's own rim, turrets, mount, the gun) is drawn. zOc: the model's rear (cm).
void addScopeThrough(B& b, const attachmodel::Part& part, int optic, double y, double zc, double aimCm, double relief,
                     double boreR, double boreLen) {
    const V3 at = B::v(0, y, zc);
    const double zOc = zc - part.length * 0.5;
    const double zb = zOc + boreLen - 0.2;
    const double tanCut = 2.0 * boreR / (relief + boreLen);
    (void)optic;
    for (m3::Poly3 q : part.model.polys) {
        double zmin = 1e9, ratio = 0;
        for (int c = 0; c < q.n; c++) {
            const V3 w = q.p[c] + at;
            const double cx = w.x / kCm, cy = w.y / kCm, cz = w.z / kCm;
            zmin = std::min(zmin, cz);
            ratio = std::max(ratio, std::hypot(cx, cy - aimCm) / std::max(0.5, cz - (zOc - relief)));
        }
        if (zmin >= zb && ratio <= tanCut) {
            continue;
        }
        for (int c = 0; c < q.n; c++) {
            q.p[c] = q.p[c] + at;
            q.uv[c] = q.p[c];
        }
        b.M.polys.push_back(q);
    }
}

// Aimed through a scope, nothing of the gun itself stands in the picture: a front sight post, a folded sight or a
// gas block ahead of the ocular lies inside the cone the eye looks down, and through a real scope it is a blur you
// do not see. Every polygon already built that reaches into that cone, ahead of the ocular bore, is left out (the
// rest of it would be hidden behind the scope's own body anyway).
void clearScopePicture(B& b, double aimCm, double zOc, double relief, double boreR, double boreLen) {
    const double zb = zOc + boreLen - 0.2;
    const double tanCut = boreR / (relief + boreLen);
    auto inPicture = [&](const m3::Poly3& q) {
        bool inside = false;
        for (int c = 0; c < q.n; c++) {
            const double cx = q.p[c].x / kCm, cy = q.p[c].y / kCm, cz = q.p[c].z / kCm;
            if (cz < zb) {
                return false;   // beside or behind the ocular: outside the picture
            }
            inside = inside || std::hypot(cx, cy - aimCm) <= tanCut * (cz - (zOc - relief));
        }
        return inside;
    };
    b.M.polys.erase(std::remove_if(b.M.polys.begin(), b.M.polys.end(), inPicture), b.M.polys.end());
}

// Aimed through a dot sight, the gun's own iron sights are folded out of the way: every polygon already built that
// comes within `radius` cm of the optic's sight line, or stands above it over the middle of the gun (a rear ring,
// its ears, a fixed front sight tower taller than a low dot sight) is left out. The sight line of an optic is well
// above the rail, so nothing else of the gun is there.
void clearSightLine(B& b, double aimCm, double radius) {
    auto onLine = [&](const m3::Poly3& q) {
        for (int c = 0; c < q.n; c++) {
            const double x = q.p[c].x / kCm, up = q.p[c].y / kCm - aimCm;
            if (std::hypot(x, up) <= radius || (std::fabs(x) <= radius && up > 0)) {
                return true;
            }
        }
        return false;
    };
    b.M.polys.erase(std::remove_if(b.M.polys.begin(), b.M.polys.end(), onLine), b.M.polys.end());
}

// The reticle, drawn on the glass at the front of the ocular bore: flat dark lines (style 0: heavy posts, a fine centre
// and mil dots; style 1: a red chevron with a fine cross). Sized to the bore, so it scales with the picture.
void addReticle(B& b, int style, double zr, double aim, double R) {
    const RGBA ink(8, 8, 10);
    auto bar = [&](double x0, double x1, double y0, double y1, RGBA c) {
        b.emissive(x0, aim + y0, zr, x1, aim + y0, zr, x1, aim + y1, zr, x0, aim + y1, zr, c);
    };
    const double fine = 0.016, heavy = 0.05;
    if (style == 1) {
        bar(-R, R, -fine, fine, ink);
        bar(-fine, fine, -R, R, ink);
        const RGBA red(255, 60, 50);
        for (int k = 0; k < 12; k++) {   // the chevron: two arms stepping down and out from the tip
            const double d = 0.035 * k;
            bar(-d - 0.04, -d + 0.02, -0.04 - d, -0.04 - d + 0.045, red);
            bar(d - 0.02, d + 0.04, -0.04 - d, -0.04 - d + 0.045, red);
        }
        return;
    }
    const double gap = 0.2, fineEnd = R * 0.62;
    bar(-R, -fineEnd, -heavy, heavy, ink);
    bar(fineEnd, R, -heavy, heavy, ink);
    bar(-heavy, heavy, fineEnd, R, ink);
    bar(-heavy, heavy, -R, -fineEnd, ink);
    bar(-fineEnd, -gap, -fine, fine, ink);
    bar(gap, fineEnd, -fine, fine, ink);
    bar(-fine, fine, gap, fineEnd, ink);
    bar(-fine, fine, -fineEnd, -gap, ink);
    for (int i = 1; i <= 3; i++) {   // mil dots
        const double d = gap + i * 0.2;
        if (d > fineEnd - 0.05) {
            break;
        }
        for (double s : {-1.0, 1.0}) {
            bar(s * d - 0.03, s * d + 0.03, -0.03, 0.03, ink);
            bar(-0.03, 0.03, s * d - 0.03, s * d + 0.03, ink);
        }
    }
    bar(-0.025, 0.025, -0.025, 0.025, RGBA(255, 60, 50));
}
const RGBA kBlack(30, 31, 36);
const RGBA kPoly(70, 73, 82);
const RGBA kWood(150, 96, 52);
const RGBA kWoodDark(104, 64, 34);

// The attachment of a slot that actually fits this gun, or NONE.
int fitted(const Params& p, int slot) {
    const int id = p.fit[slot];
    return id != attach::NONE && attach::fits(p.weapon, id) && attach::def(id).slot == slot ? id : attach::NONE;
}

// An optic on top of the gun. (x: centred; baseY: top of the rail it clamps to; z0: where it starts.)
// Returns the height above the bore of its sight picture, and the eye distance it wants.
struct OpticFit {
    double aimH;
    double adsDepth;
    double shift = 0;   // cm the optic was moved along the bore to stand on a rail (callers move the eye with it)
};

// A model-file gun's top rail: the stretches (cm along the bore) where an optic's mount can stand. A gap between them
// (the HK416's receiver rail and handguard rail) or the end of a short rail (the AUG's) is no place for its feet.
using RailRuns = std::vector<std::pair<double, double>>;

// How far (cm) to move a mount whose feet run from f0 to f1 so they stand wholly on one of the rails: the least move
// to the nearest stretch they fit on, or 0 when they already stand on one (or fit on none).
double shiftOntoRail(const RailRuns& rails, double f0, double f1) {
    double best = 0;
    bool found = false;
    for (const auto& [r0, r1] : rails) {
        if (f1 - f0 > r1 - r0 + 1e-6) continue;   // too long for this stretch
        const double s = f0 < r0 ? r0 - f0 : f1 > r1 ? r1 - f1 : 0.0;
        if (!found || std::fabs(s) < std::fabs(best)) {
            best = s;
            found = true;
        }
    }
    return best;
}

OpticFit fitOptic(B& b, int optic, double baseY, double z0, bool sniperLong, bool mini = false, bool aimed = false,
                  const RailRuns* rails = nullptr) {
    const RGBA fr(52, 54, 62);
    // A handgun's red dot is the small slide-mounted model (micro_dot); any other optic on a handgun keeps the built-in one.
    // (The open reflex sight too: it has no built-in handgun model, and fell through to a scope's.)
    const attachmodel::Part* filePart = mini ? ((optic == attach::RED_DOT || optic == attach::MICRO_DOT || optic == attach::REFLEX) && tFileAttachments ? attachmodel::micro() : nullptr)
                                             : fileAttach(optic);
    if (const attachmodel::Part* part = filePart) {
        // A model file: its mount on the rail, its middle where the built-in sight's middle is.
        const bool scope = optic == attach::SCOPE4 || optic == attach::SCOPE6 || optic == attach::SCOPE8 || optic == attach::LPVO;
        // A scope keeps its eyepiece where it always was (about z0 - 1), whatever its length; a sight is centred.
        double zc = scope ? z0 - 1.0 + part->length * 0.5 : z0 + 6.0;
        // Its feet (the lowest 4 mm of the model: the mount, or a scope's rings) on the gun's top rail (#410).
        double shift = 0;
        if (rails != nullptr && !rails->empty()) {
            double yMin = 1e9, f0 = 1e9, f1 = -1e9;
            for (const m3::Poly3& q : part->model.polys) for (int i = 0; i < q.n; i++) yMin = std::min(yMin, q.p[i].y);
            for (const m3::Poly3& q : part->model.polys)
                for (int i = 0; i < q.n; i++)
                    if (q.p[i].y <= yMin + 0.004) { f0 = std::min(f0, q.p[i].z); f1 = std::max(f1, q.p[i].z); }
            if (f1 > f0) {
                shift = shiftOntoRail(*rails, zc + f0 / kCm, zc + f1 / kCm);
                zc += shift;
            }
        }
        const double aim = baseY + part->sightY;
        const bool looksThrough = scope || optic == attach::ACOG || optic == attach::PRISM_2X;
        if (looksThrough) {
            // Aimed, the eye sits a fixed distance behind the ocular, so the gun is placed to put it there.
            const bool combat = optic == attach::ACOG || optic == attach::PRISM_2X;
            const double relief = combat ? 10.0 : 11.0;   // cm
            const double boreR = combat ? 1.2 : 1.7, boreLen = combat ? 3.3 : 4.0;
            const double zOc = zc - part->length * 0.5;
            if (aimed) {
                clearScopePicture(b, aim, zOc, relief, boreR, boreLen);
                addScopeThrough(b, *part, optic, baseY, zc, aim, relief, boreR, boreLen);
                addReticle(b, attach::def(optic).scopeStyle, zOc + boreLen - 0.1, aim, boreR * 0.96);
            } else {
                addPart(b, *part, Mat3{}, 0, baseY, zc);
            }
            return {aim, (relief - zOc) * 0.01 / kEyeCloser, shift};
        }
        addPart(b, *part, Mat3{}, 0, baseY, zc);
        if (optic == attach::RED_DOT || optic == attach::HOLO || optic == attach::MICRO_DOT || optic == attach::REFLEX) {
            const double zd = zc + part->length * 0.3;   // the dot, seen down the tube
            const double dr = optic == attach::HOLO ? 0.25 : 0.11;   // a red dot's dot is small (about 2 MOA of glass)
            b.emissive(-dr, aim - dr, zd, dr, aim - dr, zd, dr, aim + dr, zd, -dr, aim + dr, zd, RGBA(255, 70, 60));
        }
        const double depth = optic == attach::RED_DOT || optic == attach::MICRO_DOT || optic == attach::REFLEX ? 0.30 : optic == attach::HOLO ? 0.29 : optic == attach::ACOG ? 0.34
                : sniperLong ? 0.40 : optic == attach::SCOPE4 ? 0.35 : 0.37;
        return {aim, depth - shift * 0.01, shift};
    }
    switch (optic) {
        case attach::MICRO_DOT:
        case attach::RED_DOT: {
            if (mini) {
                // A slide-mounted micro red dot: a small open frame.
                b.box(-1.2, baseY, z0 + 0.5, 1.2, baseY + 0.8, z0 + 6.5, kBlack);
                const double my = baseY + 0.8;
                b.box(-1.5, my, z0, 1.5, my + 0.5, z0 + 7.0, fr);
                b.box(-1.5, my + 2.6, z0, 1.5, my + 3.2, z0 + 7.0, fr);
                b.box(-1.5, my + 0.5, z0, -1.1, my + 2.6, z0 + 7.0, fr);
                b.box(1.1, my + 0.5, z0, 1.5, my + 2.6, z0 + 7.0, fr);
                b.emissive(-1.1, my + 0.5, z0 + 7.2, 1.1, my + 0.5, z0 + 7.2, 1.1, my + 2.6, z0 + 7.2, -1.1, my + 2.6,
                           z0 + 7.2, RGBA(80, 150, 210, 44));
                const double aimMini = my + 1.55;
                b.emissive(-0.2, aimMini - 0.2, z0 + 7.25, 0.2, aimMini - 0.2, z0 + 7.25, 0.2, aimMini + 0.2, z0 + 7.25,
                           -0.2, aimMini + 0.2, z0 + 7.25, RGBA(255, 70, 60));
                return {aimMini, 0.30};
            }
            // A tube red dot on a riser: round body with rims, an elevation turret on top and a windage one on the
            // right, a lens at the front. The tube is open, so you look through it when aiming.
            const double y0 = baseY + 1.2;
            const double aim = y0 + 2.6;
            b.prism(-1.5, 1.5, {{baseY, z0 + 1.2}, {baseY, z0 + 10.8}, {y0 + 0.9, z0 + 9.6}, {y0 + 0.9, z0 + 2.4}}, kBlack);   // riser
            b.box(-2.2, baseY - 0.1, z0 + 4.4, 2.2, baseY + 0.7, z0 + 7.2, kBlack);                       // clamp
            b.cyl(2.2, baseY + 0.3, z0 + 5.8, 2.7, baseY + 0.3, z0 + 5.8, 0.55, 0.55, 10, kMetalLight);  // clamp knob
            const size_t tube0 = b.M.polys.size();
            b.cyl(0, aim, z0 + 1.0, 0, aim, z0 + 10.6, 2.05, 2.05, 24, fr, 0, false);                     // body
            b.cyl(0, aim, z0, 0, aim, z0 + 1.2, 2.35, 2.3, 24, kBlack, 0, false);                        // rear rim
            b.cyl(0, aim, z0 + 10.4, 0, aim, z0 + 11.8, 2.3, 2.4, 24, kBlack, 0, false);                 // front rim
            for (size_t i = tube0; i < b.M.polys.size(); i++) {
                b.M.polys[i].twoSided = true;   // the inside of the tube shows when you look down it
            }
            b.cyl(0, aim + 1.9, z0 + 5.8, 0, aim + 3.0, z0 + 5.8, 1.05, 1.05, 16, kBlack);               // turrets
            b.cyl(1.9, aim, z0 + 5.8, 3.0, aim, z0 + 5.8, 1.05, 1.05, 16, kBlack);
            b.cyl(-1.9, aim, z0 + 3.4, -2.7, aim, z0 + 3.4, 0.75, 0.75, 12, kBlack);                     // brightness dial
            b.emissive(-1.45, aim - 1.45, z0 + 11.0, 1.45, aim - 1.45, z0 + 11.0, 1.45, aim + 1.45, z0 + 11.0, -1.45,
                       aim + 1.45, z0 + 11.0, RGBA(80, 150, 210, 44));
            b.emissive(-0.11, aim - 0.11, z0 + 12.05, 0.11, aim - 0.11, z0 + 12.05, 0.11, aim + 0.11, z0 + 12.05, -0.11,
                       aim + 0.11, z0 + 12.05, RGBA(255, 70, 60));
            return {aim, 0.30};
        }
        case attach::HOLO: {
            b.box(-1.6, baseY, z0 + 1.0, 1.6, baseY + 1.2, z0 + 9.0, kBlack);
            const double y0 = baseY + 1.2;
            b.box(-2.9, y0, z0, 2.9, y0 + 0.9, z0 + 9.6, fr);
            b.box(-2.9, y0 + 4.9, z0, 2.9, y0 + 5.9, z0 + 9.6, fr);
            b.box(-2.9, y0 + 0.9, z0, -2.3, y0 + 4.9, z0 + 9.6, fr);
            b.box(2.3, y0 + 0.9, z0, 2.9, y0 + 4.9, z0 + 9.6, fr);
            b.emissive(-2.3, y0 + 0.9, z0 + 10.0, 2.3, y0 + 0.9, z0 + 10.0, 2.3, y0 + 4.9, z0 + 10.0, -2.3, y0 + 4.9,
                       z0 + 10.0, RGBA(120, 180, 220, 36));
            const double aim = y0 + 2.9;
            // Ring reticle with a centre dot.
            for (int k = 0; k < 4; k++) {
                const double a = k * 3.14159265 / 2;
                b.emissive(std::cos(a) * 0.9 - 0.12, aim + std::sin(a) * 0.9 - 0.12, z0 + 10.05,
                           std::cos(a) * 0.9 + 0.12, aim + std::sin(a) * 0.9 - 0.12, z0 + 10.05,
                           std::cos(a) * 0.9 + 0.12, aim + std::sin(a) * 0.9 + 0.12, z0 + 10.05,
                           std::cos(a) * 0.9 - 0.12, aim + std::sin(a) * 0.9 + 0.12, z0 + 10.05, RGBA(255, 70, 60));
            }
            b.emissive(-0.12, aim - 0.12, z0 + 10.05, 0.12, aim - 0.12, z0 + 10.05, 0.12, aim + 0.12, z0 + 10.05, -0.12,
                       aim + 0.12, z0 + 10.05, RGBA(255, 70, 60));
            return {aim, 0.29};
        }
        case attach::ACOG: {
            b.box(-1.3, baseY, z0 + 1, 1.3, baseY + 1.4, z0 + 9, kBlack);
            const double ay = baseY + 3.6;
            b.cyl(0, ay, z0 - 3, 0, ay, z0 + 10.5, 2.35, 2.35, 8, RGBA(26, 28, 32));            // body
            b.cyl(0, ay, z0 - 6, 0, ay, z0 - 3, 2.8, 2.35, 8, RGBA(18, 19, 22));                // eyepiece
            b.cyl(0, ay, z0 + 10.5, 0, ay, z0 + 15.5, 3.1, 3.0, 8, RGBA(18, 19, 22));           // objective bell
            b.box(-0.7, ay + 2.2, z0 + 2, 0.7, ay + 3.4, z0 + 8, kMetal);                        // turret cap
            b.emissive(-2.7, ay - 2.7, z0 + 15.6, 2.7, ay - 2.7, z0 + 15.6, 2.7, ay + 2.7, z0 + 15.6, -2.7, ay + 2.7,
                       z0 + 15.6, RGBA(90, 150, 200));
            return {ay, 0.34};
        }
        default: {   // SCOPE6 / SCOPE8: a long variable scope in rings
            // 6x and 8x are only a little longer than the 4x (they used to be 46 and 60 cm). The 8x tube is
            // 40 % shorter than the 6x: short, fat glass rather than a long pipe.
            const double len = optic == attach::SCOPE4 ? 34.0 : optic == attach::SCOPE6 ? 38.0 : 24.0;
            const double ay = baseY + 3.4;
            b.box(-1.2, baseY, z0 + 2, 1.2, baseY + 1.8, z0 + 5, kBlack);
            b.box(-1.2, baseY, z0 + len * 0.7, 1.2, baseY + 1.8, z0 + len * 0.7 + 3, kBlack);
            b.cyl(0, ay, z0 - 2, 0, ay, z0 + len, 2.3, 2.3, 8, RGBA(24, 26, 30));
            b.cyl(0, ay, z0 + len, 0, ay, z0 + len + 8, 3.6, 3.6, 8, RGBA(18, 19, 22));
            b.cyl(0, ay, z0 - 2, 0, ay, z0 - 6, 3.0, 2.4, 8, RGBA(18, 19, 22));
            b.box(-0.8, ay + 2.2, z0 + len * 0.45, 0.8, ay + 4.2, z0 + len * 0.45 + 3, kMetal);
            b.box(2.2, ay - 1.0, z0 + len * 0.45, 3.8, ay + 0.6, z0 + len * 0.45 + 3, kMetal);
            b.emissive(-2.8, ay - 2.8, z0 + len + 8.1, 2.8, ay - 2.8, z0 + len + 8.1, 2.8, ay + 2.8, z0 + len + 8.1,
                       -2.8, ay + 2.8, z0 + len + 8.1, RGBA(80, 150, 210));
            return {ay, sniperLong ? 0.40 : optic == attach::SCOPE4 ? 0.35 : 0.37};
        }
    }
}

// A laser module (or, laser 4, a flashlight): a boxy body with a coloured lens. (x, y, z) is the middle of the back
// of it. Returns the front of the lens, where the beam starts.
V3 addLaser(B& b, int laser, double x, double y, double z, int modelId = attach::LASER_RED) {
    const RGBA body(30, 31, 36);
    const RGBA lens = laser == 1 ? RGBA(255, 60, 50) : laser == 2 ? RGBA(70, 255, 110) : laser == 4 ? RGBA(255, 250, 225)
                                                                                           : RGBA(150, 80, 220);
    if (const attachmodel::Part* part = fileAttach(laser == 4 && modelId == attach::LASER_RED ? attach::FLASHLIGHT : modelId)) {
        // A model file, made as if clamped on top of a rail: turned so its top faces away from the rail it is on,
        // its clamp on the rail face (1.1 cm in from where the built-in body's middle is).
        const double ang = std::fabs(x) > 0.1 ? (x > 0 ? -90.0 : 90.0) : (y > 0 ? 0.0 : 180.0);
        const Mat3 r = Mat3::rotZ(ang * kDeg);
        const V3 out = r.mul(V3{0, 1, 0});
        const double fx = x - out.x * 1.1, fy = y - out.y * 1.1;
        addPart(b, *part, r, fx, fy, z);
        const V3 at = r.mul(part->lens) + B::v(fx, fy, z);
        const double lx = at.x / kCm, ly = at.y / kCm, lz = at.z / kCm + 0.05;   // a tinted lens on the front face
        b.emissive(lx - 0.35, ly - 0.35, lz, lx + 0.35, ly - 0.35, lz, lx + 0.35, ly + 0.35, lz, lx - 0.35, ly + 0.35,
                   lz, lens);
        return B::v(lx, ly, lz);
    }
    if (laser == 4) {
        // A tactical flashlight: a fatter, longer body with a reflector head and a pressure switch.
        const double sx4 = x < 0 ? -1.0 : 1.0;
        b.cyl(x, y, z, x, y, z + 7.2, 1.35, 1.35, 10, body);
        b.cyl(x, y, z + 7.2, x, y, z + 9.4, 1.75, 1.75, 10, kMetal);                      // head
        b.cyl(x, y, z + 9.3, x, y, z + 9.6, 1.45, 1.45, 10, lens);                        // lens
        b.box(sx4 > 0 ? x - 1.5 : x + 0.2, y - 1.0, z + 1.0, sx4 > 0 ? x - 0.2 : x + 1.5, y + 1.0, z + 5.6, kMetal);   // clamp
        b.box(x - 0.45, y + 1.3, z + 2.0, x + 0.45, y + 1.8, z + 3.2, RGBA(70, 72, 80));  // switch
        return B::v(x, y, z + 9.6);
    }
    const double sx = x < 0 ? -1.0 : 1.0;
    b.box(x - 1.0, y - 1.1, z, x + 1.0, y + 1.1, z + 6.2, body);
    b.box(sx > 0 ? x - 1.1 : x + 0.2, y - 1.4, z + 0.6, sx > 0 ? x - 0.2 : x + 1.1, y + 1.4, z + 5.4, kMetal);   // rail clamp
    b.box(x - 0.6, y - 0.6, z + 6.2, x + 0.6, y + 0.6, z + 6.5, lens);                                             // lens
    if (laser == 3) {
        b.box(x - 0.9, y + 1.1, z + 1.0, x + 0.9, y + 1.6, z + 3.4, RGBA(60, 40, 90));     // IR module has a hood
    } else {
        b.box(x - 0.5, y + 1.1, z + 1.2, x + 0.5, y + 1.5, z + 2.2, lens);                  // the switch glows
    }
    return B::v(x, y, z + 6.6);
}

// ---- hands ----

// Local centimetres: +Z runs from palm to fingertips, +Y faces out of the glove.
// A grip frame keeps the same reinforcements on the hand as it follows the magazine.
void gloveMesh(B& b, V3 centre, V3 across, V3 back, V3 reach, RGBA color, int layer, double curl = 1.0) {
    const RGBA leather = B::tone(color, 0.78), rubber = B::tone(color, 0.55), thread = B::tone(color, 1.28);
    auto point = [&](double x, double y, double z) {
        return (centre + across * x + back * y + reach * z) * kCm;
    };
    // The grip frames permute the model axes. Keep the small pads cheaper than the palm.
    auto pad = [&](V3 p, double x, double y, double z, RGBA c, float gloss, int n = 8) {
        const V3 r = across * x + back * y + reach * z;
        b.M.gloss = gloss;
        b.M.ellipsoid(p, B::v(std::abs(r.x), std::abs(r.y), std::abs(r.z)), n, n / 2, c,
                      -90 * kDeg, 90 * kDeg, layer);
    };
    auto link = [&](V3 a, V3 end, double ra, double rb, RGBA c, float gloss) {
        b.M.gloss = gloss;
        b.M.cylinder(a, end, ra * kCm, rb * kCm, 9, c, layer, false);
    };
    pad(point(0, 0, 0), 3.85, 1.83, 4.28, color, 0.07f, 16);
    pad(point(0, -1.27, 0.15), 3.25, 0.77, 3.32, leather, 0.21f, 12);
    pad(point(0, 1.26, 1.42), 3.4, 0.61, 1.42, rubber, 0.13f, 12);
    // Two rows of raised stitching follow the crown of the back panel.
    for (double side : {-1., 1.}) {
        V3 prev{};
        for (int j = 0; j <= 6; ++j) {
            const double z = -2.8 + j * 0.64, x = side * (1.28 + j * 0.13);
            const V3 p = point(x, 1.82 * std::sqrt(1 - x*x/14.82 - z*z/18.32), z);
            if (j) link(prev, p, 0.058, 0.058, thread, 0.06f);
            prev = p;
        }
    }
    constexpr double lengths[] = {0.78, 0.95, 1.0, 0.93};
    for (int i = 0; i < 4; ++i) {
        const double x = (i - 1.5) * 1.79, len = lengths[i], r = 0.88 * len;
        const V3 base = point(x, 0.12, 2.18);
        const V3 joint = point(x, 0.08 - 0.45 * curl, 2.18 + 2.6 * len);
        const V3 bend = point(x * 0.96, -2.2 * curl, 2.18 + (4.35 - 1.1 * curl) * len);
        const V3 tip = point(x * 0.91, -3.46 * curl, 2.18 + (6.0 - 3.42 * curl) * len);
        pad(base, r, 1.16, 1.25, color, 0.08f);
        pad(point(x, 1.12, 2.08), r * 0.95, 0.58, 1.04, rubber, 0.14f);
        link(base, joint, r, r * 0.89, color, 0.08f);
        pad(joint, r * 0.92, r * 0.94, r * 0.94, leather, 0.21f);
        link(joint, bend, r * 0.86, r * 0.78, leather, 0.21f);
        pad(bend, r * 0.8, r * 0.8, r * 0.8, leather, 0.21f);
        link(bend, tip, r * 0.78, r * 0.73, leather, 0.21f);
        pad(tip, r * 0.75, r * 0.76, r * 0.76, leather, 0.21f);
    }
    const V3 thumb = point(3.82, -1.06, 0.66), end = point(3.52, -2.02, 2.98);
    link(point(2.31, -0.43, -1.63), thumb, 1.34, 1.02, color, 0.08f);
    pad(thumb, 1.05, 1.07, 1.08, color, 0.08f);
    link(thumb, end, 1.02, 0.81, leather, 0.21f);
    pad(end, 0.82, 0.84, 0.86, leather, 0.21f);
    b.M.gloss = 0;
}

void forearm(B& b, V3 /*unused*/, double wx, double wy, double wz, double ex, double ey, double ez, double r0, double r1,
             RGBA sleeve, RGBA glove, int layer) {
    const V3 wrist = B::v(wx, wy, wz), arm = B::v(ex, ey, ez) - wrist;
    const V3 axis = normalized(arm);
    const V3 u = normalized(cross(axis, std::abs(axis.y) < .95 ? V3{0,1,0} : V3{1,0,0}));
    const V3 v = cross(axis, u);
    // Compressed cloth at the cuff opens into broader, oblique folds toward the elbow.
    struct Station { double t, ease, bias; };
    constexpr Station profile[] = {{.125, .13, 0}, {.16, .47, .004}, {.19, .10, .01}, {.22, .55, .017},
        {.255, .29, .021}, {.287, .04, .024}, {.32, .42, .018}, {.39, .54, -.016}, {.425, .08, -.026},
        {.47, .34, -.028}, {.56, .55, .012}, {.61, .16, .035}, {.66, .36, .032}, {.78, .41, -.025},
        {.84, .08, -.04}, {.91, .29, -.024}, {1, .04, 0}, {1.9, .52, 0}};
    constexpr int sides = 18, rows = sizeof profile / sizeof *profile;
    V3 p[rows][sides], n[rows][sides];
    for (int i = 0; i < sides; ++i) {
        const double a = i * 360.0 / sides * kDeg;
        for (int j = 0; j < rows; ++j) {
            const auto s = profile[j];
            const double t = s.t + s.bias * std::cos(a + s.t * 3);
            const double r = r0 + (r1 - r0) * std::min(t, 1.) + s.ease * (.87 + .44 * std::sin(2*a + 12*t))
                           + .09 * std::cos(3*a - 5*t);
            p[j][i] = wrist + arm * t + (u * std::cos(a) + v * (.94 * std::sin(a))) * (kCm * r);
            if (j == rows - 1) p[j][i].y -= .12;
        }
    }
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < sides; ++i) {
            const V3 along = normalized(p[j][i] - p[std::max(0,j-1)][i]) +
                             normalized(p[std::min(rows-1,j+1)][i] - p[j][i]);
            n[j][i] = normalized(cross(p[j][(i+1)%sides] - p[j][(i+sides-1)%sides], along));
        }
    }
    b.M.gloss = .035f;
    for (int j = 1; j < rows; ++j) {
        for (int i = 0; i < sides; ++i) {
            const int k = (i + 1) % sides;
            const V3 pos[] = {p[j-1][i], p[j-1][k], p[j][k], p[j][i]};
            const V3 normals[] = {n[j-1][i], n[j-1][k], n[j][k], n[j][i]};
            const RGBA cloth = B::tone(sleeve, .90 + .19 * (profile[j-1].ease + profile[j].ease));
            // The bias twists each quad. Cull each triangle by its plane while retaining
            // the shared smooth normals for shading on both sides of the diagonal.
            for (int h = 1; h <= 2; ++h) {
                const V3 tri[] = {pos[0], pos[h], pos[h+1]};
                const V3 vn[] = {normals[0], normals[h], normals[h+1]};
                b.M.face(3, tri, vn, cloth, layer);
                b.M.polys.back().normal = normalized(cross(tri[1] - tri[0], tri[2] - tri[0]));
            }
        }
    }
    // The gauntlet extends into the palm. A rubber closure cinches it above the rolled hem.
    auto band = [&](double a, double z, double ra, double rz, RGBA col, float gloss) {
        b.M.gloss = gloss;
        b.M.cylinder(wrist + arm*a, wrist + arm*z, (r0+ra)*kCm, (r0+rz)*kCm, sides, col, layer);
    };
    band(-.063, .151, -.42, .25, glove, .085f);
    band(.028, .096, .16, .31, B::tone(glove, .53), .15f);
    band(.083, .092, .32, .33, B::tone(glove, 1.18), .07f);
    band(.113, .149, .38, .46, B::tone(sleeve, .76), .04f);
    b.M.gloss = 0;
}

// ---- reload animation ----

double lerpStep(double t, double a, double b, double v0, double v1) {
    if (t <= a) return v0;
    if (t >= b) return v1;
    const double f = (t - a) / (b - a);
    return v0 + (v1 - v0) * f * f * (3 - 2 * f);
}

// Magazine-fed guns: the support hand reaches to the magazine, pulls it out, takes it down out of view, brings a
// fresh one up from the belt and seats it, then returns to the handguard. The magazine never leaves the hand: the old
// one is swapped for the fresh one at the bottom of the path, below the screen.
constexpr double kMagSwapDrop = 52.0;   // cm
struct MagReload {
    double drop = 0;   // how far the magazine (and the hand holding it) is below its seat, cm
    double hand = 0;   // 0 hand on the handguard .. 1 hand on the magazine
};

MagReload magReload(double t) {
    MagReload r;
    if (t < 0) {
        return r;
    }
    r.hand = lerpStep(t, 0.0, 0.18, 0, 1) * (1.0 - lerpStep(t, 0.84, 1.0, 0, 1));
    if (t < 0.38) {
        r.drop = lerpStep(t, 0.18, 0.38, 0, 10);
    } else if (t < 0.5) {
        r.drop = lerpStep(t, 0.38, 0.5, 10, kMagSwapDrop);
    } else if (t < 0.7) {
        r.drop = lerpStep(t, 0.5, 0.7, kMagSwapDrop, 14);
    } else {
        r.drop = lerpStep(t, 0.7, 0.84, 14, 0);
    }
    return r;
}

// Where a long gun's magazine has moved to, `drop` cm along its way out (cm, game axes). One that hangs under the
// gun comes straight down; one that lies on top of it (the P90's) lifts off and goes out to the left to get past.
V3 magPath(double drop, bool onTop) {
    if (!onTop) {
        return {0, -drop, 0};
    }
    return {-9.0 * std::min(1.0, drop / 6.0), drop < 6.0 ? drop * 0.6 : 3.6 - (drop - 6.0) * 1.2, 0};
}

// The bounds of the polygons added since `from`: what the reloading hand carries (Result::heldLo / heldHi).
void noteHeld(const m3::Model& m, size_t from, Result& out) {
    out.held = from < m.polys.size();
    out.heldLo = {1e9, 1e9, 1e9};
    out.heldHi = {-1e9, -1e9, -1e9};
    for (size_t i = from; i < m.polys.size(); i++) {
        for (int k = 0; k < m.polys[i].n; k++) {
            const V3& q = m.polys[i].p[k];
            out.heldLo = {std::min(out.heldLo.x, q.x), std::min(out.heldLo.y, q.y), std::min(out.heldLo.z, q.z)};
            out.heldHi = {std::max(out.heldHi.x, q.x), std::max(out.heldHi.y, q.y), std::max(out.heldHi.z, q.z)};
        }
    }
}

// The ammo check's marks on a magazine pulled part way out (Params::checkRounds): the top rounds at the feed lips
// (two staggered, one, or the bare orange follower), and witness holes down both sides, brass where the stack of
// rounds still reaches (rounds ride up to the lips, so the holes empty from the bottom up). at(t) gives the
// magazine's side at fraction t (0..1) of the witness run: {y, z, half width}, cm. lips: draw the top (false where
// it is still inside a pistol grip).
template <class At>
void magCheckMarks(B& b, const Params& p, bool lips, double topY, double zc, double caseLen, double r, At at) {
    const int cap = std::max(1, p.checkCap);
    const int rounds = std::max(0, std::min(cap, p.checkRounds));
    const RGBA brass(201, 158, 74), copper(178, 98, 58), dark(14, 14, 16), follower(196, 108, 40);
    if (lips) {
        if (rounds == 0) {
            b.box(-1.15, topY - 0.55, zc - caseLen * 0.6, 1.15, topY + 0.1, zc + caseLen * 0.5, follower);
        }
        for (int k = 0; k < std::min(2, rounds); k++) {
            const double x = k == 0 ? -0.45 : 0.45, y = topY - k * 0.75, z0 = zc - caseLen * 0.55 - k * 0.25;
            b.cyl(x, y, z0, x, y, z0 + caseLen, r, r, 12, brass);
            b.cyl(x, y, z0 + caseLen, x, y, z0 + caseLen * 1.42, r * 0.92, r * 0.25, 12, copper);
        }
    }
    const int holes = std::max(3, std::min(8, cap / 5));
    const double fill = static_cast<double>(rounds) / cap;
    for (int i = 0; i < holes; i++) {
        const double t = (i + 0.5) / holes;
        const auto s = at(t);
        const RGBA c = t < fill ? brass : dark;
        for (double side : {-1.0, 1.0}) {
            const double x0 = side * s[2], x1 = side * (s[2] + 0.08);
            b.box(std::min(x0, x1), s[0] - 0.33, s[1] - 0.33, std::max(x0, x1), s[0] + 0.33, s[1] + 0.33, c);
        }
    }
}

// Shotgun: three shells, one at a time, from the belt up into the loading port.
struct ShellReload {
    double hand = 0;      // 0 hand on the forend .. 1 hand working at the port / belt
    double px = 0, py = 0, pz = 0;   // palm offset from the port, cm (fraction along belt -> port)
    bool shell = false;
    double shellPush = 0; // shell pushed up into the port, cm
};

ShellReload shellReload(double t, int shells, double from, double to, double back) {
    ShellReload r;
    if (t < 0) {
        return r;
    }
    from = std::max(0.001, from);
    back = std::max(0.001, back);
    r.hand = lerpStep(t, 0.0, from, 0, 1) * (1.0 - lerpStep(t, to, std::min(1.0, to + back), 0, 1));
    double at = 0;   // 0 at the port, 1 at the belt
    if (shells > 0 && t >= from && t <= to && to > from) {
        const double u = std::max(0.0, std::min(0.9999, (t - from) / (to - from))) * shells;
        const double ph = u - std::floor(u);
        if (ph < 0.4) {
            at = lerpStep(ph, 0.0, 0.4, 0, 1);
        } else if (ph < 0.45) {
            at = 1;
            r.shell = true;
        } else if (ph < 0.8) {
            at = 1.0 - lerpStep(ph, 0.45, 0.8, 0, 1);
            r.shell = true;
        } else {
            at = 0;
            r.shell = ph < 0.97;
            r.shellPush = lerpStep(ph, 0.8, 0.95, 0, 3.2);
        }
    }
    // From the port (below the receiver) to the belt (low, back and to the left).
    r.px = -9.0 * at;
    // ... the hand going up with the shell as it pushes it home, and easing back down after.
    r.py = -24.0 * at + r.shellPush;
    if (shells > 0 && t >= from && t <= to && to > from) {
        const double u = std::max(0.0, std::min(0.9999, (t - from) / (to - from))) * shells;
        if (u >= 1.0 && u - std::floor(u) < 0.2) {
            r.py += 3.2 * (1.0 - lerpStep(u - std::floor(u), 0.0, 0.2, 0, 1));
        }
    }
    r.pz = -8.0 * at;
    return r;
}

// ---- long gun spec ----

struct Spec {
    double butt;          // stock end (negative z)
    int stock;            // 0 collapsible, 1 wood, 2 wire, 3 sniper, 4 heavy
    double recFront;      // end of upper receiver
    double guardStart;
    double guardEnd;
    double barrelEnd;     // start of the muzzle device
    double muzzleEnd;
    int mag;              // 0 STANAG, 1 AK, 2 straight (SMG), 3 box (LMG), 4 short box (sniper), 5 tube (shotgun)
    int optic;            // 0 red dot, 1 iron sights, 2 scope, 3 carry handle / lid
    bool wood;
    bool pump;
    bool bipod;
    bool bolt;
    int muzzle;           // 0 hider, 1 AK brake, 2 bare, 3 shroud, 4 heavy, 5 big brake
    double handZ;         // support hand centre
    double railTo;
    double sightH;        // sight picture height above the bore
};

Spec specFor(loadout::GunStyle st) {
    using loadout::GunStyle;
    switch (st) {
        case GunStyle::Ak: return {-37, 1, 24, 20, 55, 66, 71, 1, 1, true, false, false, false, 1, 38, 0, 9.8};
        case GunStyle::Smg: return {-34, 2, 18, 12, 36, 42, 48, 2, 1, false, false, false, false, 3, 24, 0, 8.2};
        case GunStyle::Shotgun: return {-38, 1, 20, 22, 60, 64, 69, 5, 1, true, true, false, false, 2, 44, 0, 5.4};
        case GunStyle::Sniper: return {-40, 3, 26, 18, 56, 64, 72, 4, 2, false, false, true, true, 5, 38, 0, 9.2};
        case GunStyle::Lmg: return {-38, 4, 26, 20, 58, 66, 72, 3, 3, false, false, true, false, 4, 40, 0, 10.4};
        default: return {-40, 0, 25, 25, 52, 66, 70, 0, 0, false, false, false, false, 0, 36, 51, 9.85};
    }
}

// The spec for one gun: its class's, with how it works and the sight it comes with taken from its own data.
Spec specFor(int weapon) {
    Spec s = specFor(loadout::def(weapon).style);
    const loadout::Traits& t = loadout::traits(weapon);
    s.pump = t.action == loadout::Action::Pump;
    s.bolt = t.action == loadout::Action::Bolt;
    if (t.stockOptic == 1) {
        s.optic = 0;
    } else if (t.stockOptic == 2) {
        s.optic = 2;
    } else if (s.optic == 0 || s.optic == 2) {
        s.optic = 1;   // open sights
    }
    if (!t.shellFed && s.mag == 5) {
        s.mag = 1;     // a shotgun with box magazines (the Saiga-12): reloaded like an AK, not shell by shell
    }
    return s;
}

// ---- guns made from model files (assets/models/guns/<gun>/) ----
//
// A folder of glTF files, one per part (see assets/models/README.md), replaces the built-in body of that gun. The
// parts are read once, mirrored into the game's axes (glTF's +X is the gun's left), scaled from whatever units they
// were made in to centimetres, and lined up: bore on the axis, trigger where the built-in trigger is. A file
// `align.txt` next to them can override what is worked out (raw model units): scale_cm, bore_y, trigger_z, sight_y,
// hand_z.

// Triangle budgets for a gun made from model files (CAD exports often come with a million or more).
constexpr size_t kGunBodyTriangles = 12000;
constexpr size_t kGunPartTriangles = 3000;

// Part slots of a model-file long gun (see partOfFile).
enum GunPart { kBody = 0, kMag, kHandle, kTrigger, kMagExt, kPump, kMuzzle, kSights, kGunPartCount };

struct CustomGun {
    m3::Model body, mag, handle, trigger, magExt, pump, muzzleDev, sights;
    bool hasMag = false, hasHandle = false, hasMagExt = false, hasPump = false, hasMuzzle = false, hasSights = false;
    double barrelEnd = 59;     // where the barrel ends and a muzzle device starts, cm (the start of the muzzle part)
    double underH = -2.4;      // the underside of the handguard below the bore, cm: where a foregrip clamps
    // The handguard rails (align.txt rail_z0, rail_z1, rail_side, rail_under): where the placement rules' rail
    // positions (attach::railGeom, in the built-in gun's centimetres) are carried over to. cm, game axes.
    bool hasRail = false;
    double railZ0 = 0, railZ1 = 0, railSide = 4.3, railUnder = -4.3;
    double magTopY = -6.6, magTopZ = 5.0;   // the magazine's feed lips (top, middle), cm: where fresh rounds show
    // The magazine's side seen from the side: per 1 cm step down from the top, the middle (z) and the half width
    // (x) of its body there, cm (the ammo check puts witness holes on it).
    std::vector<std::pair<double, double>> magProfile;
    attach::RailGeom rail{0, 0, 0, 0};      // the rules' rail on this model (attach::railHook), when hasRail
    double aimH = 5;           // sight line above the bore, cm
    double frontZ = 50;        // where the front sight's top is along the bore, cm (game axes)
    double frontBackZ = 50;    // the back face of the front sight's top, cm (the tritium dot sits against it)
    double butt = -37, muzzle = 60, handZ = 30;   // cm, game axes
    double topH = 6.0;         // top of the receiver above the bore, cm: where optics sit
    RailRuns topRail;          // the stretches of top rail along the bore, cm (fitOptic stands a mount's feet on one)
};

const char* modelFolder(int weapon) {
    return weapon >= 0 && weapon < loadout::WEAPON_COUNT ? loadout::traits(weapon).folder : "";
}

// A part file's name without its extension, lower case, letters and digits only ("Mag_Extended.glb" -> "magextended").
std::string partKey(const std::string& file) {
    std::string n;
    for (char c : file.substr(0, file.rfind('.'))) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            n += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return n;
}

// Which part a file is, from its name: "ak-Mag.gltf", "mag.glb" and "AK_mag.gltf" are all the magazine.
// 0 body, 1 magazine, 2 charging handle / bolt carrier, 3 trigger, 4 extended magazine, 5 pump forend, 6 the gun's own
// muzzle device (taken off when another device or a suppressor is fitted), -1 not a part.
int partOfFile(const std::string& file) {
    const std::string n = partKey(file);
    auto ends = [&](const char* t) {
        const size_t l = std::strlen(t);
        return n.size() >= l && n.compare(n.size() - l, l, t) == 0;
    };
    if (ends("body") || ends("frame")) return 0;
    if (ends("magextended") || ends("extendedmag")) return 4;
    if (ends("mag") || ends("magazine")) return 1;
    if (ends("pump") || ends("forend")) return 5;
    if (ends("muzzle")) return 6;
    if (ends("charginghandle") || ends("boltcarrier") || ends("handle") || ends("bolt") || ends("slide")) return 2;
    if (ends("trigger")) return 3;
    if (ends("sights")) return kSights;
    return -1;
}

std::string modelDir(int weapon) {
    if (const char* env = std::getenv("FPS_MODELS")) {
        if (std::string(env) == "off") {
            return std::string();
        }
        return std::string(env) + "/" + modelFolder(weapon);
    }
    return std::string("assets/models/guns/") + modelFolder(weapon);
}

// Readies the raw parts of a model-file gun, in place: turned by align.txt's rotate_x/y/z (degrees, applied x, then y,
// then z, as for attachments) so the muzzle is +Z and +Y up; a part that does not sit on the body (exported in its own
// frame rather than where it goes on the assembly) is left out with a note on stderr; heavy parts are cut down to a
// triangle budget. Values in align.txt other than the rotation are in the turned file's units.
void prepareParts(std::vector<gltf::Tri> (&parts)[kGunPartCount], std::map<std::string, double>& over, const std::string& dir) {
    constexpr double kDegree = 3.14159265358979323846 / 180.0;
    if (over["rotate_x"] != 0 || over["rotate_y"] != 0 || over["rotate_z"] != 0) {
        const Mat3 rot = Mat3::rotZ(over["rotate_z"] * kDegree) * Mat3::rotY(over["rotate_y"] * kDegree)
                * Mat3::rotX(over["rotate_x"] * kDegree);
        for (auto& part : parts) {
            for (gltf::Tri& t : part) {
                for (int c = 0; c < 3; c++) {
                    t.p[c] = rot.mul(t.p[c]);
                    t.n[c] = rot.mul(t.n[c]);
                }
            }
        }
    }
    auto box = [](const std::vector<gltf::Tri>& tris, V3& lo, V3& hi) {
        lo = {1e18, 1e18, 1e18};
        hi = {-1e18, -1e18, -1e18};
        for (const gltf::Tri& t : tris) {
            for (const V3& q : t.p) {
                lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
                hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
            }
        }
    };
    V3 blo, bhi;
    box(parts[0], blo, bhi);
    const double margin = 0.1 * std::max({bhi.x - blo.x, bhi.y - blo.y, bhi.z - blo.z});
    static const char* kPartName[kGunPartCount] = {"body", "magazine", "bolt / charging handle", "trigger",
                                                   "extended magazine", "pump", "muzzle device", "sights"};
    for (int k = 1; k < kGunPartCount; k++) {
        if (parts[k].empty()) {
            continue;
        }
        V3 lo, hi;
        box(parts[k], lo, hi);
        const V3 mid = (lo + hi) * 0.5;
        if (mid.x < blo.x - margin || mid.x > bhi.x + margin || mid.y < blo.y - margin || mid.y > bhi.y + margin
                || mid.z < blo.z - margin || mid.z > bhi.z + margin) {
            std::fprintf(stderr, "%s: the %s file is not where it goes on the body (export it from the assembly); left out\n",
                    dir.c_str(), kPartName[k]);
            parts[k].clear();
        }
    }
    // (align.txt body_tris: a lighter budget for a body whose detail costs more frame time than it shows)
    size_t bodyBudget = kGunBodyTriangles;
    if (over.count("body_tris")) {
        if (over["body_tris"] > 500) {
            bodyBudget = static_cast<size_t>(over["body_tris"]);
        } else {
            std::fprintf(stderr, "%s: body_tris %.0f is too low (over 500 wanted); kept %zu\n", dir.c_str(), over["body_tris"], kGunBodyTriangles);
        }
    }
    gltf::simplify(parts[0], bodyBudget);
    for (int k = 1; k < kGunPartCount; k++) {
        gltf::simplify(parts[k], kGunPartTriangles);
    }
}

// Model-file triangles (glTF axes, +X the gun's left) to game polygons: x mirrored, corners reversed so faces still
// point out, the file's normals kept, unpainted CAD grey taking the part's colour. toGame maps a file point to metres.
void trisToModel(const std::vector<gltf::Tri>& tris, RGBA partColor, const std::function<m3::V3(m3::V3)>& toGame, m3::Model& m) {
    bool oneColour = true;
    for (const gltf::Tri& t : tris) {
        oneColour = oneColour && t.color == tris.front().color;
    }
    // CAD programs give unpainted faces a light neutral grey (Onshape: 230, 230, 230): those take the part's colour.
    auto unpainted = [](RGBA c) {
        return c.r >= 200 && c.g >= 200 && c.b >= 200 && std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) < 12;
    };
    for (const gltf::Tri& t : tris) {
        m3::Poly3 q;
        if (!gltf::toGamePoly(t, toGame, 1e-14, q)) {
            continue;
        }
        // A file with no colours of its own (one CAD grey everywhere) takes the part's colour; a painted one keeps its own.
        q.color = !t.painted && (unpainted(t.color) || (oneColour && unpainted(tris.front().color))) ? partColor : t.color;
        q.gloss = t.gloss;   // the material's own shine (finish() guesses one where the file has none)
        q.surface = t.surface;
        m.polys.push_back(q);
    }
}

std::unique_ptr<CustomGun> loadCustomGun(int weapon, const Spec& s) {
    namespace fs = std::filesystem;
    const std::string dir = modelDir(weapon);
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) {
        return nullptr;
    }
    std::vector<gltf::Tri> parts[kGunPartCount];
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        std::string ext = entry.path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const int part = partOfFile(name);
        if (part < 0 || (ext != ".gltf" && ext != ".glb")) {
            continue;
        }
        gltf::load(entry.path().string(), parts[part]);   // a file that cannot be read is left out
    }
    if (parts[0].empty()) {
        return nullptr;   // no body: keep the built-in gun
    }
    std::map<std::string, double> over = gltf::readAlign(dir + "/align.txt");
    prepareParts(parts, over, dir);
    // Raw extents of the body.
    double zMin = 1e18, zMax = -1e18;
    for (const gltf::Tri& t : parts[0]) {
        for (const m3::V3& q : t.p) {
            zMin = std::min(zMin, q.z);
            zMax = std::max(zMax, q.z);
        }
    }
    const double len = std::max(1e-9, zMax - zMin);
    // Units: whichever of metres, centimetres, millimetres or inches makes the gun the length of the built-in one.
    double scale = 1;
    if (over.count("scale_cm")) {
        scale = over["scale_cm"];
    } else {
        const double want = s.muzzleEnd - s.butt, units[4] = {100.0, 1.0, 0.1, 2.54};
        double best = 1e18;
        for (double u : units) {
            const double err = std::fabs(std::log(len * u / want));
            if (err < best) {
                best = err;
                scale = u;
            }
        }
    }
    // The bore: at the muzzle the barrel is round, so its axis sits one half-width above its lowest point.
    double boreY = 0;
    if (over.count("bore_y")) {
        boreY = over["bore_y"];
    } else {
        double yLo = 1e18, xLo = 1e18, xHi = -1e18;
        for (const gltf::Tri& t : parts[0]) {
            for (const m3::V3& q : t.p) {
                if (q.z > zMax - 0.02 * len) {
                    yLo = std::min(yLo, q.y);
                    xLo = std::min(xLo, q.x);
                    xHi = std::max(xHi, q.x);
                }
            }
        }
        boreY = yLo + (xHi - xLo) / 2;
    }
    // Lengthwise: the trigger goes where the built-in trigger is; without one, the butt where the built-in butt is.
    double shiftZ = 0;   // added after scaling, cm
    if (over.count("trigger_z")) {
        shiftZ = -3.0 - over["trigger_z"] * scale;
    } else if (!parts[3].empty()) {
        double a = 1e18, b2 = -1e18;
        for (const gltf::Tri& t : parts[3]) {
            for (const m3::V3& q : t.p) {
                a = std::min(a, q.z);
                b2 = std::max(b2, q.z);
            }
        }
        shiftZ = -3.0 - (a + b2) / 2 * scale;
    } else {
        shiftZ = s.butt - zMin * scale;
    }
    // The sight line: the top of the front sight, near the muzzle and on the centre line.
    double sightY = boreY + 5.0 / scale;
    double frontRawZ = zMax - 0.05 * len;
    if (over.count("sight_y")) {
        sightY = over["sight_y"];
    } else {
        double top = -1e18;
        for (const gltf::Tri& t : parts[0]) {
            for (const m3::V3& q : t.p) {
                if (q.z > zMax - 0.2 * len && q.z < zMax - 0.02 * len && std::fabs(q.x) < 0.006 * len && q.y > top) {
                    top = q.y;
                    frontRawZ = q.z;
                }
            }
        }
        if (top > boreY) {
            sightY = top;
        }
    }
    // The front post itself (#410): the points on the centre line, up at the sight line, in the front half of the gun
    // (the body or the separate sights part). Its back face is where the tritium dot goes. With sight_y given the search
    // above is skipped, and the post used to be taken 5% of the gun's length back from the muzzle, wherever that fell:
    // the dot floated in front of the post (5 cm on the HK416).
    double postBackRawZ = frontRawZ;
    {
        double z0 = 1e18, z1 = -1e18;
        const double tol = 0.0015 * std::max(1.0, len / 0.8);   // (1.5 mm on a gun 80 cm long, in the file's units)
        // The post alone first. The protective ears beside it (AK-74, AKM, SAIGA-12) reach nearly as high and stand
        // further back: counted as the post, they put the dot in the gap between them. Wider only when nothing is there.
        for (const double half : {0.003 * len, 0.006 * len}) {
            auto onSightLine = [&](const m3::V3& q) { return std::fabs(q.x) < half && q.y >= sightY - tol; };
            for (const std::vector<gltf::Tri>* part : {&parts[0], &parts[kSights]}) {
                for (const gltf::Tri& t : *part) {
                    for (const m3::V3& q : t.p) {
                        if (q.z > zMax - 0.5 * len && onSightLine(q)) z1 = std::max(z1, q.z);
                    }
                }
            }
            if (z1 <= -1e17) continue;
            for (const std::vector<gltf::Tri>* part : {&parts[0], &parts[kSights]}) {
                for (const gltf::Tri& t : *part) {
                    for (const m3::V3& q : t.p) {
                        if (q.z >= z1 - 0.03 * len && onSightLine(q)) z0 = std::min(z0, q.z);
                    }
                }
            }
            break;
        }
        if (z1 >= z0) {
            frontRawZ = (z0 + z1) / 2;
            postBackRawZ = z0;
        }
    }
    auto toGame = [&](m3::V3 q) { return m3::V3{-q.x * scale * kCm, (q.y - boreY) * scale * kCm, (q.z * scale + shiftZ) * kCm}; };
    static const RGBA kPartColor[kGunPartCount] = {RGBA(46, 47, 52), RGBA(70, 52, 40), RGBA(120, 122, 128), RGBA(90, 92, 98),
                                                   RGBA(70, 52, 40), RGBA(46, 47, 52), RGBA(30, 31, 36), RGBA(46, 47, 52)};
    auto convert = [&](const std::vector<gltf::Tri>& tris, int part, m3::Model& m) {
        trisToModel(tris, kPartColor[part], toGame, m);
    };
    auto cg = std::make_unique<CustomGun>();
    convert(parts[0], 0, cg->body);
    convert(parts[1], 1, cg->mag);
    convert(parts[2], 2, cg->handle);
    convert(parts[3], 3, cg->trigger);
    convert(parts[kMagExt], kMagExt, cg->magExt);
    convert(parts[kPump], kPump, cg->pump);
    convert(parts[kMuzzle], kMuzzle, cg->muzzleDev);
    convert(parts[kSights], kSights, cg->sights);
    cg->hasMag = !parts[1].empty();
    cg->hasHandle = !parts[2].empty();
    cg->hasMagExt = !cg->magExt.polys.empty();
    cg->hasPump = !cg->pump.polys.empty();
    cg->hasMuzzle = !cg->muzzleDev.polys.empty();
    cg->hasSights = !cg->sights.polys.empty();
    cg->aimH = (sightY - boreY) * scale;
    cg->frontZ = frontRawZ * scale + shiftZ;
    cg->frontBackZ = postBackRawZ * scale + shiftZ;
    cg->butt = zMin * scale + shiftZ;
    cg->muzzle = zMax * scale + shiftZ;
    cg->handZ = over.count("hand_z") ? over["hand_z"] * scale + shiftZ : -3.0 + 0.53 * (cg->muzzle + 3.0);
    // The barrel's end: where the gun's own muzzle device starts (a fitted device or can goes there instead).
    cg->barrelEnd = cg->muzzle - 1.0;
    if (cg->hasMuzzle) {
        double zLo = 1e18, zHi = -1e18;
        for (const m3::Poly3& q : cg->muzzleDev.polys) {
            for (int c = 0; c < 3; c++) {
                zLo = std::min(zLo, q.p[c].z / kCm);
                zHi = std::max(zHi, q.p[c].z / kCm);
            }
        }
        cg->barrelEnd = zLo;
        cg->muzzle = std::max(cg->muzzle, zHi);   // the tip is the end of the device
    }
    if (over.count("rail_z0") && over.count("rail_z1") && over["rail_z1"] > over["rail_z0"]) {
        cg->hasRail = true;
        cg->railZ0 = over["rail_z0"] * scale + shiftZ;
        cg->railZ1 = over["rail_z1"] * scale + shiftZ;
        if (over.count("rail_side")) cg->railSide = over["rail_side"] * scale;
        if (over.count("rail_under")) cg->railUnder = (over["rail_under"] - boreY) * scale;
        // The placement rules (lasers, lights, grips and their slides) then run on this rail, in real centimetres,
        // so parts keep their own lengths and never overlap; a built-in folded bipod no longer takes the front of the
        // under rail (the model draws its own).
        // Lasers and lights keep the built-in reference spot, carried over in proportion (so saved slides stay
        // about where they were); a foregrip's is near the front of the rail, where the support hand goes.
        const attach::RailGeom bg = attach::builtinRailGeom(weapon);
        const double t = std::max(0.0, std::min(1.0, (bg.partRef - bg.r0) / std::max(1e-6, bg.r1 - bg.r0)));
        // (Whole centimetres from the rail's start: slides are whole centimetres, so a part can reach the very end.)
        cg->rail = {cg->railZ0, cg->railZ1, cg->railZ0 + std::round(t * (cg->railZ1 - cg->railZ0)),
                    std::max(cg->railZ0 + 2.6, cg->railZ1 - 3.0), 0};
    }
    if (cg->hasMag) {
        double top = -1e18;
        for (const m3::Poly3& q : cg->mag.polys) {
            for (int c = 0; c < 3; c++) {
                top = std::max(top, q.p[c].y / kCm);
            }
        }
        double zs = 0;
        int n = 0;
        for (const m3::Poly3& q : cg->mag.polys) {
            for (int c = 0; c < 3; c++) {
                if (q.p[c].y / kCm > top - 0.4) {
                    zs += q.p[c].z / kCm;
                    n++;
                }
            }
        }
        cg->magTopY = top;
        cg->magTopZ = n ? zs / n : cg->magTopZ;
        // (By polygons crossing each 1 cm slab: a low-poly magazine has corners only at its ends.)
        for (int step = 0; step < 40; step++) {
            const double y0 = top - step - 1, y1 = top - step;
            double z = 0, x = 0;
            int m = 0;
            for (const m3::Poly3& q : cg->mag.polys) {
                double lo = 1e18, hi = -1e18, zc = 0, xm = 0;
                for (int c = 0; c < q.n; c++) {
                    const double y = q.p[c].y / kCm;
                    lo = std::min(lo, y);
                    hi = std::max(hi, y);
                    zc += q.p[c].z / kCm;
                    xm = std::max(xm, std::fabs(q.p[c].x / kCm));
                }
                if (q.n > 0 && lo <= y1 && hi >= y0) {
                    z += zc / q.n;
                    x = std::max(x, xm);
                    m++;
                }
            }
            if (m == 0) {
                break;
            }
            cg->magProfile.push_back({z / m, x});
        }
    }
    // The handguard's underside around the support hand, on the centre line: a foregrip's clamp goes there.
    {
        double low = 1e18;
        for (const m3::Poly3& q : cg->body.polys) {
            for (int c = 0; c < 3; c++) {
                const V3 v = q.p[c] * (1.0 / kCm);
                if (std::fabs(v.x) < 1.0 && std::fabs(v.z - cg->handZ) < 6.0 && v.y < 0 && v.y > -8.0) {
                    low = std::min(low, v.y);
                }
            }
        }
        if (low < 0 && low > -8.0) {
            cg->underH = low;
        }
    }
    // The receiver's top, over the action (on the centre line, a hand either side of the trigger).
    double top = -1e18;
    for (const m3::Poly3& q : cg->body.polys) {
        for (int c = 0; c < 3; c++) {
            const V3 v = q.p[c] * (1.0 / kCm);
            if (std::fabs(v.x) < 2.0 && v.z > -12.0 && v.z < 12.0) {
                top = std::max(top, v.y);
            }
        }
    }
    if (top > 0) {
        cg->topH = top;
    }
    if (over.count("rail_top")) {
        cg->topH = (over["rail_top"] - boreY) * scale;   // the mount's top, when sights stand taller than it over the action
        // The top rail's stretches: the body's points on the centre line at that height, split where they break off
        // for more than a centimetre (only stretches 2 cm or longer count).
        std::vector<double> zs;
        for (const m3::Poly3& q : cg->body.polys) {
            for (int c = 0; c < q.n; c++) {
                const V3 v = q.p[c] * (1.0 / kCm);
                if (std::fabs(v.x) < 1.3 && std::fabs(v.y - cg->topH) < 0.08) zs.push_back(v.z);
            }
        }
        std::sort(zs.begin(), zs.end());
        for (size_t i = 0; i < zs.size();) {
            size_t j = i;
            while (j + 1 < zs.size() && zs[j + 1] - zs[j] <= 1.0) j++;
            if (zs[j] - zs[i] >= 2.0) cg->topRail.push_back({zs[i], zs[j]});
            i = j + 1;
        }
    }
    return cg;
}

// The model-file version of a gun, or nullptr when it has none. Read once per run.
const CustomGun* loadedGun(int weapon) {
    if (weapon < 0 || weapon >= loadout::WEAPON_COUNT) {
        return nullptr;
    }
    static std::once_flag once[loadout::WEAPON_COUNT];
    static CustomGun* guns[loadout::WEAPON_COUNT] = {};   // never freed: the preload thread may still be writing at exit
    std::call_once(once[weapon], [&]() { guns[weapon] = loadCustomGun(weapon, specFor(weapon)).release(); });
    return guns[weapon];
}

// The model-file gun for this build (none while drawing the built-in one: Params::fileModels false).
const CustomGun* customGun(int weapon) { return tFileModels ? loadedGun(weapon) : nullptr; }

bool isHandgun(int weapon) {
    const loadout::GunStyle st = loadout::def(weapon).style;
    return st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver || st == loadout::GunStyle::MachinePistol;
}

// attach::railHook: the rules use a model-file long gun's own handguard rail.
bool modelRailGeom(int weapon, attach::RailGeom& out) {
    if (isHandgun(weapon)) {
        return false;
    }
    const CustomGun* cg = loadedGun(weapon);
    if (cg == nullptr || !cg->hasRail) {
        return false;
    }
    out = cg->rail;
    return true;
}
const bool kRailHookInstalled = (attach::railHook() = &modelRailGeom, true);

// ---- handguns made from model files ----
//
// A handgun's files are made in the built-in pistol's own frame (metres, +Y up, +Z toward the muzzle, +X the gun's
// left; bore 9 mm up, slide back at -44 mm, grip where the hands hold it), so they are used as they are: no scaling or
// lining up. Parts: frame (fixed), slide (kicks back), mag and mag_extended (drop out down the grip), hammer (turns
// about align.txt hammer_y / hammer_z, metres), trigger, cylinder (a revolver's cylinder and crane: swing out left).

// rear_sight: taken off when an optic is fitted (on the slide of a pistol, so it moves with it).
enum HandPart { kFrame = 0, kSlide, kHMag, kHMagExt, kHammer, kHTrigger, kCylinder, kRearSight, kHandPartCount };

struct HandGun {
    m3::Model part[kHandPartCount];
    bool has[kHandPartCount] = {};
    double hammerY = 0, hammerZ = 0;   // hammer pivot, cm, game axes
    double cylY = 0.6, chamberR = 2.65;   // revolver: cylinder axis height and the chambers' circle radius, cm
    // Its own sights (#410), found in its parts, cm: the top of the front post and the back face of that top, and the
    // same for the rear sight. The night-sight dots go there (the built-in pistol's spots missed by up to 7.5 mm).
    bool sights = false;
    bool frontOnSlide = true;   // the front post rides with the slide (false: on the frame, over the barrel)
    double frontTop = 0, frontBack = 0, rearTop = 0, rearBack = 0;
    double rearHalf = 0.9;      // half the rear sight's width at its top, cm (its dots sit on its two ears)
};

int partOfHandFile(const std::string& file) {
    const std::string n = partKey(file);
    auto ends = [&](const char* t) {
        const size_t l = std::strlen(t);
        return n.size() >= l && n.compare(n.size() - l, l, t) == 0;
    };
    if (ends("rearsight")) return kRearSight;
    if (ends("frame") || ends("body")) return kFrame;
    if (ends("slide")) return kSlide;
    if (ends("magextended") || ends("extendedmag")) return kHMagExt;
    if (ends("mag") || ends("magazine")) return kHMag;
    if (ends("hammer")) return kHammer;
    if (ends("trigger")) return kHTrigger;
    if (ends("cylinder") || ends("crane")) return kCylinder;
    return -1;
}

std::unique_ptr<HandGun> loadHandGun(int weapon) {
    namespace fs = std::filesystem;
    const std::string dir = modelDir(weapon);
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) {
        return nullptr;
    }
    std::vector<gltf::Tri> parts[kHandPartCount];
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        std::string ext = entry.path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const int part = partOfHandFile(entry.path().filename().string());
        if (part >= 0 && (ext == ".gltf" || ext == ".glb")) {
            gltf::load(entry.path().string(), parts[part]);
        }
    }
    if (parts[kFrame].empty()) {
        return nullptr;
    }
    std::map<std::string, double> over = gltf::readAlign(dir + "/align.txt");
    auto hg = std::make_unique<HandGun>();
    static const RGBA kColor[kHandPartCount] = {RGBA(30, 31, 36), RGBA(44, 46, 52), RGBA(28, 29, 33), RGBA(28, 29, 33),
                                                RGBA(46, 48, 54), RGBA(90, 92, 98), RGBA(80, 82, 92), RGBA(30, 31, 36)};
    auto toGame = [](m3::V3 q) { return m3::V3{-q.x, q.y, q.z}; };   // already metres in the pistol's frame
    for (int k = 0; k < kHandPartCount; k++) {
        gltf::simplify(parts[k], k == kFrame ? kGunBodyTriangles / 2 : kGunPartTriangles);
        trisToModel(parts[k], kColor[k], toGame, hg->part[k]);
        hg->has[k] = !hg->part[k].polys.empty();
    }
    hg->hammerY = over["hammer_y"] * 100.0;
    hg->hammerZ = over["hammer_z"] * 100.0;
    if (over.count("cyl_y")) hg->cylY = over["cyl_y"] * 100.0;
    if (over.count("chamber_r")) hg->chamberR = over["chamber_r"] * 100.0;
    {
        // The sights: the highest point near the centre line in the front (or back) third of the slide (the frame on
        // a gun without one), and the back face of that top. The rear sight may be a part of its own.
        const m3::Model& top = hg->has[kSlide] ? hg->part[kSlide] : hg->part[kFrame];
        double z0 = 1e9, z1 = -1e9;
        for (const m3::Model* m : {&hg->part[kFrame], &hg->part[kSlide]})
            for (const m3::Poly3& q : m->polys) for (int i = 0; i < q.n; i++) { z0 = std::min(z0, q.p[i].z); z1 = std::max(z1, q.p[i].z); }
        const double third = (z1 - z0) / 3;
        auto find = [](const m3::Model& m, double zLo, double zHi, double halfW, double& yTop, double& zBack) {
            yTop = -1e9;
            for (const m3::Poly3& q : m.polys)
                for (int i = 0; i < q.n; i++)
                    if (q.p[i].z >= zLo && q.p[i].z <= zHi && std::fabs(q.p[i].x) <= halfW) yTop = std::max(yTop, q.p[i].y);
            if (yTop < -1e8) return false;
            zBack = 1e9;
            for (const m3::Poly3& q : m.polys)
                for (int i = 0; i < q.n; i++)
                    if (q.p[i].z >= zLo && q.p[i].z <= zHi && std::fabs(q.p[i].x) <= halfW && q.p[i].y >= yTop - 0.0015)
                        zBack = std::min(zBack, q.p[i].z);
            return true;
        };
        double fy = 0, fz = 0, ry = 0, rz = 0, fy2 = 0, fz2 = 0;
        // The front post: on the slide, or on the frame over the barrel (the Desert Eagle's): the higher of the two.
        bool front = z1 > z0 && hg->has[kSlide] && find(hg->part[kSlide], z1 - third, z1, 0.004, fy, fz);
        if (z1 > z0 && find(hg->part[kFrame], z1 - third, z1, 0.004, fy2, fz2) && (!front || fy2 > fy)) {
            front = true;
            fy = fy2;
            fz = fz2;
            hg->frontOnSlide = false;
        }
        const bool rear = z1 > z0 && (hg->has[kRearSight] ? find(hg->part[kRearSight], -1e9, 1e9, 0.012, ry, rz)
                                                         : find(top, z0, z0 + third, 0.012, ry, rz));
        if (rear) {
            // The rear sight's half-width at its top: where its two ears end.
            const m3::Model& rm = hg->has[kRearSight] ? hg->part[kRearSight] : top;
            double half = 0;
            for (const m3::Poly3& q : rm.polys)
                for (int i = 0; i < q.n; i++)
                    if (q.p[i].y >= ry - 0.0015 && std::fabs(q.p[i].x) <= 0.012 && std::fabs(q.p[i].z - rz) < 0.01)
                        half = std::max(half, std::fabs(q.p[i].x));
            if (half > 0.002) hg->rearHalf = half * 100.0;
        }
        if (front && rear) {
            hg->sights = true;
            hg->frontTop = fy * 100.0;
            hg->frontBack = fz * 100.0;
            hg->rearTop = ry * 100.0;
            hg->rearBack = rz * 100.0;
        }
    }
    return hg;
}

// The model-file version of a handgun, or nullptr. Read once per run.
const HandGun* handGun(int weapon) {
    if (weapon < 0 || weapon >= loadout::WEAPON_COUNT || !tFileModels) {
        return nullptr;
    }
    static std::once_flag once[loadout::WEAPON_COUNT];
    static HandGun* guns[loadout::WEAPON_COUNT] = {};   // never freed: the preload thread may still be writing at exit
    std::call_once(once[weapon], [&]() { guns[weapon] = loadHandGun(weapon).release(); });
    return guns[weapon];
}

void buildLong(B& b, const Params& p, const Spec& s, loadout::GunStyle st, Result& out) {
    // The open sights stand in for the stock red dot or scope: no optic is built, and `s.optic` is already 1 (build()).
    const bool iron = fitted(p, attach::OPTIC) == attach::IRON_SIGHTS;
    const int opticId = iron ? attach::NONE : fitted(p, attach::OPTIC);
    const int muzzleId = fitted(p, attach::MUZZLE);
    const int gripId = fitted(p, attach::GRIP);
    const bool extMag = fitted(p, attach::MAG) == attach::EXTENDED_MAG || fitted(p, attach::MAG) == attach::DRUM_MAG;
    const int laserId = fitted(p, attach::LASER);
    const int lightId = fitted(p, attach::LIGHT);
    const bool rails = true;   // every gun wears the rail kit
    const double opticSlide = p.fit.opticSlide;
    // The model's rail when this gun is drawn from model files, the built-in one otherwise (the soldiers' rifle).
    const attach::RailGeom rg = customGun(p.weapon) ? attach::railGeom(p.weapon) : attach::builtinRailGeom(p.weapon);
    double aimH = s.sightH;   // height of the sight picture above the bore
    const bool wood = s.wood;
    const RGBA body = st == loadout::GunStyle::Lmg ? RGBA(70, 76, 68) : kMetal;
    const RGBA upper = st == loadout::GunStyle::Sniper ? RGBA(70, 80, 70) : RGBA(56, 58, 64);

    // ---- stock ----
    switch (s.stock) {
        case 0:
            // Buffer tube, castle nut, and a collapsible stock with a cheek rest, a sloped toe and a rubber pad.
            b.cyl(0, -1.0, -30, 0, -1.0, -12, 1.55, 1.55, 16, kMetal);
            b.cyl(0, -1.0, -13.4, 0, -1.0, -11.8, 1.95, 1.95, 12, kBlack);
            b.prism(-2.15, 2.15, {{2.0, -25.6}, {3.0, -27.4}, {3.5, -33.0}, {4.1, -37.0}, {4.0, -40.4}, {-7.6, -40.4},
                                  {-7.9, -39.2}, {-6.9, -36.0}, {-3.6, -29.6}, {-2.7, -26.4}, {-1.9, -25.6}}, kPoly);
            b.prism(-1.55, 1.55, {{-2.7, -26.2}, {-3.5, -29.4}, {-6.4, -35.0}, {-6.4, -26.2}}, B::tone(kPoly, 0.75));   // hollow underside
            b.prism(-2.45, 2.45, {{4.3, -40.2}, {4.2, -41.6}, {-8.0, -41.6}, {-8.2, -40.2}}, RGBA(14, 15, 17));   // butt pad
            b.prism(-2.2, 2.2, {{3.6, -32.6}, {4.2, -36.6}, {4.15, -38.0}, {3.7, -38.0}, {3.3, -32.8}}, B::tone(kPoly, 1.15));
            b.box(-0.6, -4.9, -31.5, 0.6, -3.3, -28.0, kBlack);              // adjustment lever
            b.cyl(-2.2, -4.6, -38.5, 2.2, -4.6, -38.5, 0.55, 0.55, 10, kBlack);   // sling slot
            break;
        case 1:
            // A wooden stock: slim wrist behind the receiver, the comb dropping toward the butt, a deeper heel.
            b.prism(-2.1, 2.1, {{0.2, -12.4}, {2.4, -13.6}, {2.8, -18.0}, {2.4, -26.0}, {1.9, -35.6}, {-9.2, -35.6},
                                {-8.4, -30.0}, {-6.0, -21.0}, {-5.0, -16.0}, {-6.2, -12.4}}, kWood);
            b.prism(-2.3, 2.3, {{2.1, -35.4}, {2.0, -37.3}, {-9.4, -37.3}, {-9.4, -35.4}}, kWoodDark);   // butt plate
            for (int k = 0; k < 3; k++) {
                b.cyl(-2.35, 0.6 - k * 3.4, -36.36, 2.35, 0.6 - k * 3.4, -36.36, 0.32, 0.32, 8, kMetalLight);   // its screws
            }
            b.prism(-2.18, 2.18, {{-1.2, -13.4}, {-4.2, -13.8}, {-4.0, -15.8}, {-1.0, -15.6}}, kWoodDark);   // tang
            break;
        case 2:
            b.cyl(-1.7, -1.0, -11, -1.7, -1.5, -30, 0.38, 0.38, 6, kMetalLight);
            b.cyl(1.7, -1.0, -11, 1.7, -1.5, -30, 0.38, 0.38, 6, kMetalLight);
            b.box(-2.3, -5.2, -33, 2.3, 2.0, -31, kBlack);                   // butt plate
            b.cyl(-1.7, -1.5, -30, -1.7, 1.6, -31.5, 0.38, 0.38, 6, kMetalLight);
            b.cyl(1.7, -1.5, -30, 1.7, 1.6, -31.5, 0.38, 0.38, 6, kMetalLight);
            break;
        case 3:
            // A precision stock: straight comb with an adjustable cheek piece, a thumb hole behind the grip and a
            // monopod hook under the butt.
            b.prism(-2.4, 2.4, {{0.6, -12.0}, {2.6, -13.0}, {3.6, -24.0}, {3.6, -42.0}, {-9.0, -42.0}, {-9.2, -39.6},
                                {-7.4, -38.6}, {-7.6, -35.6}, {-9.0, -34.6}, {-8.6, -30.0}, {-5.4, -24.0},
                                {-1.6, -24.6}, {-1.0, -21.0}, {-4.6, -17.4}, {-6.0, -12.0}}, upper);
            b.prism(-1.8, 1.8, {{3.6, -24.4}, {6.6, -25.4}, {7.0, -35.2}, {3.6, -36.6}}, B::tone(upper, 1.25));   // cheek piece
            b.cyl(-1.9, 5.1, -27.0, -1.9, 3.4, -27.0, 0.35, 0.35, 8, kMetalLight);                 // its posts
            b.cyl(-1.9, 5.1, -34.0, -1.9, 3.4, -34.0, 0.35, 0.35, 8, kMetalLight);
            b.prism(-2.7, 2.7, {{4.0, -42.0}, {4.0, -43.5}, {-9.6, -43.5}, {-9.6, -42.0}}, RGBA(16, 17, 18));   // pad
            b.prism(-2.5, 2.5, {{3.2, -42.0}, {3.2, -42.6}, {-9.0, -42.6}, {-9.0, -42.0}}, RGBA(70, 74, 70));  // spacer
            break;
        default:
            // A machine-gun skeleton stock: a closed frame with an open middle, a sling loop and a thick pad.
            b.prism(-2.6, 2.6, {{1.6, -12.0}, {3.6, -18.0}, {3.6, -39.0}, {-10.0, -39.0}, {-10.0, -35.6}, {-3.4, -35.6},
                                {-3.4, -21.0}, {-6.4, -21.0}, {-6.6, -12.0}}, RGBA(38, 42, 38));
            b.prism(-2.0, 2.0, {{-3.4, -35.6}, {-3.4, -23.0}, {-7.2, -31.0}, {-10.0, -35.6}}, RGBA(30, 33, 30));   // web
            b.prism(-3.0, 3.0, {{4.2, -39.0}, {4.2, -40.6}, {-10.8, -40.6}, {-10.8, -39.0}}, RGBA(14, 15, 16));
            break;
    }

    // ---- lower receiver, trigger guard, grip ----
    // Lower receiver in one piece with a flared magwell (for box magazines that go into one).
    const bool magwell = s.mag == 0 || s.mag == 2 || s.mag == 4;
    if (magwell) {
        b.prism(-2.3, 2.3, {{0.2, -13}, {0.2, 13}, {-2.2, 13}, {-4.4, 11.6}, {-6.6, 10.4}, {-9.4, 10.2}, {-10.1, 10.8},
                            {-10.5, 10.4}, {-10.5, 0.0}, {-10.1, -0.5}, {-9.4, 0.4}, {-6.6, 0.4}, {-6.6, -10.4},
                            {-5.0, -12.6}, {-2.6, -13.0}}, body);
        b.box(-2.34, -9.9, 1.2, 2.34, -7.4, 9.6, B::tone(body, 0.86));   // magwell side panel
    } else {
        b.prism(-2.3, 2.3, {{0.2, -13}, {0.2, 13}, {-2.2, 13}, {-4.6, 11.4}, {-6.6, 10}, {-6.6, -10.4}, {-5.0, -12.6},
                            {-2.6, -13.0}}, body);
    }
    // Trigger guard: a loop from under the magwell back to the front of the grip, and a curved trigger in it.
    b.prism(-0.5, 0.5, {{-6.4, 0.6}, {-8.8, 0.3}, {-9.8, -0.8}, {-9.9, -5.4}, {-9.2, -6.6}, {-8.6, -6.2}, {-9.0, -5.3},
                        {-9.0, -1.2}, {-8.4, -0.4}, {-6.4, -0.3}}, kBlack);
    b.prism(-0.38, 0.38, {{-6.5, -2.3}, {-6.5, -3.4}, {-7.6, -3.6}, {-8.5, -3.3}, {-8.6, -2.8}, {-8.1, -3.0},
                          {-7.4, -2.9}, {-6.9, -2.5}}, kMetalLight);
    // The pistol grip leans back: a finger groove at the front, a hump at the backstrap, a flared base.
    {
        const RGBA gc = wood && st == loadout::GunStyle::Ak ? kWoodDark : kBlack;
        b.prism(-1.7, 1.7, {{-6.2, -5.6}, {-9.2, -6.7}, {-10.9, -6.5}, {-12.4, -7.5}, {-16.8, -9.2}, {-17.7, -9.6},
                            {-18.1, -10.8}, {-17.8, -13.9}, {-16.9, -14.4}, {-9.4, -12.4}, {-7.4, -11.9}, {-6.0, -11.0}},
                gc);
        // Stippled side panels (slightly proud, a shade lighter).
        b.prism(-1.78, 1.78, {{-8.6, -7.4}, {-15.8, -10.0}, {-16.2, -13.0}, {-9.4, -11.2}}, B::tone(gc, 1.35));
    }
    b.box(-2.34, -5.2, -12.4, 2.34, -4.2, -6, kMetalLight);              // selector plate
    b.box(2.3, -4.6, -4.2, 3.0, -3.2, -1.4, kBlack);                     // selector lever (right side)

    // ---- magazine ----
    const MagReload mr = s.mag == 5 ? MagReload{} : magReload(p.reload);
    const double md = mr.drop;   // the magazine rides down with the reloading hand
    const size_t mag0 = b.M.polys.size();
    switch (s.mag) {
        case 0: {
            // STANAG: a gentle curve forward; the extended one is the same curve carried on.
            std::vector<std::pair<double, double>> path{{-6.6, 5.4}, {-17.0, 5.8}, {-24.6, 7.6}};
            if (extMag) {
                path.push_back({-31.0, 10.0});
            }
            for (auto& pt : path) {
                pt.first -= md;
            }
            b.tube(0, path, 1.5, 2.3, extMag ? RGBA(34, 36, 42) : RGBA(46, 48, 56), RGBA(62, 64, 72), 2.4, 2.0);
            b.cap(0, path, 1.7, 2.45, 0.8, RGBA(20, 21, 24));   // floorplate
            break;
        }
        case 1: {
            // AK: the banana, one curved piece (longer when extended).
            std::vector<std::pair<double, double>> path{{-6.6, 4.6}, {-17.0, 6.4}, {-25.0, 10.2}, {-30.5, 15.2}};
            if (extMag) {
                path.push_back({-34.5, 19.0});
                path.push_back({-38.0, 22.5});
            }
            for (auto& pt : path) {
                pt.first -= md;
            }
            b.tube(0, path, 1.55, 2.4, extMag ? RGBA(54, 41, 32) : RGBA(66, 50, 38), RGBA(96, 76, 58), 3.4, 2.4);
            b.cap(0, path, 1.7, 2.55, 0.8, RGBA(30, 24, 20));   // floorplate
            break;
        }
        case 2: {
            const double bottom = extMag ? -33.0 : -22.5;   // the extended stick is one piece, floorplate at its end
            b.box(-1.5, bottom - md, 2.5, 1.5, -6.6 - md, 6.5, extMag ? RGBA(34, 36, 42) : RGBA(26, 27, 31));
            for (double y = -9.5; y > bottom + 1.0; y -= 2.0) {
                b.box(-1.56, y - 0.5 - md, 2.4, 1.56, y - md, 6.6, RGBA(64, 66, 74));
            }
            b.box(-1.7, bottom - 0.9 - md, 2.2, 1.7, bottom - md, 6.8, kBlack);
            break;
        }
        case 3:
            b.box(-4.0, -21 - md, -2, 4.0, -6.6 - md, 12, RGBA(42, 48, 40));
            b.box(-4.1, -21.8 - md, -2.2, 4.1, -20.6 - md, 12.2, RGBA(24, 27, 24));
            for (int k = 0; k < 4; k++) {
                b.box(-4.12, -19.5 - md, 0 + k * 3, 4.12, -8 - md, 0.8 + k * 3, RGBA(74, 82, 66));
            }
            break;
        case 4:
            b.box(-1.5, -12.2 - md, 2.6, 1.5, -6.6 - md, 7.0, RGBA(24, 26, 29));
            break;
        default:
            // Tube magazine under the barrel.
            b.cyl(0, -3.6, 18, 0, -3.6, s.guardEnd + 5, 1.15, 1.15, 8, kMetal);
            b.cyl(0, -3.6, s.guardEnd + 5, 0, -3.6, s.guardEnd + 6.6, 1.35, 1.35, 8, kBlack);
            break;
    }
    // The fresh magazine is full: the top rounds show at its feed lips (brass case, copper bullet pointing
    // forward) until it is seated in the well.
    if (p.reload >= 0.5 && md > 0.6 && s.mag != 3 && s.mag != 5) {
        const double topY = -6.6 - md + 0.35;
        const double zc = s.mag == 1 ? 4.6 : s.mag == 2 ? 4.5 : s.mag == 4 ? 4.8 : 5.4;
        const double caseLen = s.mag == 4 ? 5.2 : s.mag == 2 ? 2.0 : 4.0;
        const double r = s.mag == 2 ? 0.45 : s.mag == 4 ? 0.55 : 0.46;
        for (int k = 0; k < 2; k++) {
            const double x = k == 0 ? -0.5 : 0.5, y = topY - k * 0.75, z0 = zc - caseLen * 0.55 - k * 0.25;
            b.cyl(x, y, z0, x, y, z0 + caseLen, r, r, 12, RGBA(201, 158, 74));                        // case
            b.cyl(x, y, z0 + caseLen, x, y, z0 + caseLen + caseLen * 0.42, r * 0.92, r * 0.25, 12, RGBA(178, 98, 58));   // bullet
        }
    }
    // The ammo check (T): what is left shows on the magazine itself.
    if (p.checkRounds >= 0 && md > 0.6 && s.mag != 3 && s.mag != 5) {
        const double topY = -6.6 - md + 0.35;
        const double zc = s.mag == 1 ? 4.6 : s.mag == 2 ? 4.5 : s.mag == 4 ? 4.8 : 5.4;
        const double caseLen = s.mag == 4 ? 5.2 : s.mag == 2 ? 2.0 : 4.0;
        const double r = s.mag == 2 ? 0.45 : s.mag == 4 ? 0.55 : 0.46;
        auto at = [&](double t) -> std::array<double, 3> {
            const double yn = -9.0 - t * (s.mag == 4 ? 2.6 : 12.0);   // on the magazine as seated
            double z = zc;
            if (s.mag == 0 || s.mag == 1) {
                // Down its curve: the same paths as the bodies above.
                static const double c0[3][2] = {{-6.6, 5.4}, {-17.0, 5.8}, {-24.6, 7.6}};
                static const double c1[4][2] = {{-6.6, 4.6}, {-17.0, 6.4}, {-25.0, 10.2}, {-30.5, 15.2}};
                const double(*c)[2] = s.mag == 0 ? c0 : c1;
                const int n = s.mag == 0 ? 3 : 4;
                for (int i = 0; i + 1 < n; i++) {
                    if (yn <= c[i][0] && yn >= c[i + 1][0]) {
                        const double f = (c[i][0] - yn) / (c[i][0] - c[i + 1][0]);
                        z = c[i][1] + (c[i + 1][1] - c[i][1]) * f;
                    }
                }
            }
            return {yn - md, z, 1.52};
        };
        magCheckMarks(b, p, true, topY, zc, caseLen, r, at);
    }
    if (extMag) {
        const RGBA ext(34, 36, 42);
        switch (s.mag) {
            case 4: b.box(-1.55, -21.0 - md, 2.6, 1.55, -12.2 - md, 7.0, ext); break;                    // sniper box
            default: break;
        }
    }
    if (p.reload >= 0 && s.mag != 5) {
        noteHeld(b.M, mag0, out);
    }

    // ---- upper receiver ----
    const bool ak = st == loadout::GunStyle::Ak;
    if (ak) {
        // Stamped receiver with a ribbed, rounded dust cover; the bolt carrier handle and the long safety lever on
        // the right.
        const RGBA steel(40, 41, 45);
        b.box(-2.3, 0.2, -13, 2.3, 3.4, s.recFront, steel);
        b.cyl(0, 3.0, -12.0, 0, 3.0, s.recFront - 1.0, 2.25, 2.25, 24, B::tone(steel, 1.12));   // dust cover
        b.prism(-0.9, 0.9, {{4.6, -13.4}, {5.6, -13.4}, {5.4, -12.0}, {4.6, -12.0}}, steel);       // its rear tab
        for (double z = -9.0; z < s.recFront - 4; z += 6.0) {
            b.box(-1.0, 5.15, z, 1.0, 5.4, z + 2.2, B::tone(steel, 0.9));                           // stamped ribs
        }
        b.box(2.31, 1.4, 0.0, 2.37, 4.2, 9.0, kBlack);                                                // ejection port
        const double rack = reloadRack(p.reload) * 7.0;
        b.box(2.0, 2.0, 5.0 - rack, 2.5, 3.0, 13.0 - rack, kMetal);                                 // carrier
        b.cyl(2.4, 2.5, 6.0 - rack, 4.2, 2.5, 6.0 - rack, 0.55, 0.65, 12, kMetal);                   // handle
        b.prism(2.3, 2.6, {{1.0, -12.4}, {3.2, -12.4}, {3.0, 4.0}, {2.0, 8.6}, {1.4, 8.4}, {1.8, 3.6}}, kMetal);   // safety
    } else {
        // Upper receiver: slightly narrower over the top, a sloped back plate, then the body.
        b.prism(-2.3, 2.3, {{0.2, -13}, {4.4, -13}, {5.2, -12.2}, {5.2, s.recFront}, {0.2, s.recFront}}, upper);
        b.box(-2.34, 0.8, -12.8, 2.34, 4.6, -8.6, B::tone(upper, 0.82));
    }
    if (ak) {
    } else if (s.mag == 5) {
        // Shotgun: smooth receiver with a loading port and a red shell visible.
        b.box(2.31, 0.8, -2, 2.37, 4.4, 9, kBlack);
        b.box(2.375, 1.4, 1.2, 2.4, 2.6, 6.8, RGBA(150, 40, 36));
    } else {
        b.box(2.31, 1.0, 0.5, 2.37, 4.4, 10.5, kBlack);                  // ejection port
        b.box(2.2, 1.3, 1.1, 2.45, 4.1, 9.9, B::tone(upper, 0.7));       // bolt carrier seen in the port
        b.box(2.375, 1.0, -2.0, 2.4, 4.6, 0.3, B::tone(upper, 1.3));     // dust cover hinge
        b.prism(2.3, 3.4, {{1.6, -2.4}, {4.8, -2.4}, {4.8, -0.6}, {2.4, -0.4}}, upper);   // brass deflector
        b.prism(2.0, 3.2, {{1.4, -7.6}, {4.0, -7.6}, {3.6, -3.0}, {1.6, -3.0}}, B::tone(upper, 1.05));   // forward assist housing
        b.cyl(3.0, 2.6, -6.6, 4.1, 2.6, -6.6, 0.95, 0.95, 16, kMetal);  // forward assist plunger
    }
    if (s.bolt) {
        // The bolt handle: turned up and drawn back while the bolt is worked.
        const double bz = -p.boltBack, by = p.boltLift * 2.6, bx = -p.boltLift * 2.2;
        b.cyl(2.3, 3.0 + by * 0.4, 2 + bz, 6.6 + bx, 3.8 + by, 1 + bz, 0.45, 0.45, 6, kMetalLight);
        b.cyl(6.4 + bx, 3.8 + by, 0.4 + bz, 6.8 + bx, 3.8 + by, 1.6 + bz, 1.1, 1.1, 8, kMetal);
        if (p.checkRounds >= 0 && p.boltBack > 1.5) {
            // The ammo check (#23): with the bolt drawn back, the top round shows in the open action, or the bare
            // follower when the magazine is empty.
            if (p.checkRounds > 0) {
                b.cyl(0.6, 3.6, 2.0, 0.6, 3.6, 6.4, 0.42, 0.42, 10, RGBA(201, 158, 74));   // case
                b.cyl(0.6, 3.6, 6.4, 0.6, 3.6, 7.6, 0.42, 0.12, 8, RGBA(150, 100, 60));    // bullet
            } else {
                b.box(-0.2, 3.0, 2.0, 1.4, 3.2, 7.0, kBlack);   // the empty follower
            }
        }
    } else if (s.mag != 5 && !ak) {
        const double ch = -reloadRack(p.reload) * 5.5;                   // racked back at the end of a reload
        b.box(-1.5, 5.2, -13 + ch, 1.5, 6.5, -8.5 + ch, kBlack);         // charging handle
        b.box(-2.5, 5.6, -11 + ch, 2.5, 6.4, -9.4 + ch, kMetalLight);
    }

    // ---- top rail with teeth ----
    if (s.optic == 0 || s.optic == 2 || s.optic == 3 || (opticId != attach::NONE && s.optic == 1)) {
        double railEnd = (s.railTo > 0 ? s.railTo : s.recFront + 4) + (rails ? attach::Fit::kSlideMax : 0);   // fixed length: sliding the optic must not stretch the rail
        const size_t rail0 = b.M.polys.size();
        b.box(-1.15, 5.2, -13, 1.15, 6.0, railEnd, RGBA(28, 29, 33));
        for (double z = -12; z < railEnd - 1; z += 2.1) {
            b.box(-1.2, 5.9, z, 1.2, 6.5, z + 1.0, RGBA(20, 21, 24));
        }
        matteRail(b, rail0);
    }
    if (s.optic == 3 && opticId == attach::NONE) {
        b.box(-2.6, 5.2, -12, 2.6, 8.6, 14, RGBA(38, 44, 36));           // feed tray cover
        b.cyl(-1.2, 8.0, -9, -1.2, 12.6, -9, 0.7, 0.7, 6, kBlack);       // carry handle posts
        b.cyl(1.2, 8.0, -9, 1.2, 12.6, -9, 0.7, 0.7, 6, kBlack);
        b.box(-1.8, 12.4, -11, 1.8, 13.4, 1, kBlack);
    }

    // ---- handguard ----
    {
        const double gs = s.guardStart, ge = s.guardEnd;
        switch (st) {
            case loadout::GunStyle::Ak:
                b.cyl(0, 0.2, gs, 0, 0.2, ge, 3.6, 3.0, 8, kWood);
                b.box(-2.2, 3.0, gs, 2.2, 4.1, ge - 12, RGBA(70, 72, 78));            // heat shield
                for (int k = 0; k < 4; k++) {
                    b.box(-3.7, -1.6, gs + 6 + k * 6.5, 3.7, -1.2, gs + 7.6 + k * 6.5, kWoodDark);
                }
                break;
            case loadout::GunStyle::Smg:
                b.cyl(0, 0, gs, 0, 0, ge, 3.7, 3.7, 8, RGBA(28, 30, 34));
                for (int k = 0; k < 6; k++) {
                    b.box(-3.9, -0.6, gs + 2 + k * 3.5, 3.9, 0.7, gs + 4 + k * 3.5, kBlack);
                    b.box(-0.7, -3.9, gs + 2 + k * 3.5, 0.7, 3.9, gs + 4 + k * 3.5, kBlack);
                }
                break;
            case loadout::GunStyle::Shotgun: {
                double fe = ge - p.pump;
                b.box(-2.9, -4.0, fe - 22, 2.9, 2.6, fe, kWood);                       // pump forend
                for (int k = 0; k < 6; k++) {
                    b.box(-3.0, -3.4, fe - 20 + k * 3.1, 3.0, 1.9, fe - 19.2 + k * 3.1, kWoodDark);
                }
                b.cyl(0, 0, s.recFront, 0, 0, s.barrelEnd, 1.15, 1.15, 8, kMetal);   // barrel running through
                break;
            }
            case loadout::GunStyle::Sniper:
                b.cyl(0, 0, gs, 0, 0, ge, 3.1, 2.7, 8, RGBA(40, 48, 42));
                for (int k = 0; k < 5; k++) {
                    b.box(-3.3, -0.6, gs + 4 + k * 8.5, 3.3, 0.6, gs + 7 + k * 8.5, kBlack);
                }
                break;
            case loadout::GunStyle::Lmg:
                b.cyl(0, 0.2, gs, 0, 0.2, ge, 3.9, 3.5, 8, RGBA(36, 38, 36));
                for (int k = 0; k < 7; k++) {
                    b.box(-4.1, -1.0, gs + 3 + k * 7.5, 4.1, 1.0, gs + 5.5 + k * 7.5, kBlack);
                    b.box(-1.0, -4.1, gs + 3 + k * 7.5, 1.0, 4.1, gs + 5.5 + k * 7.5, kBlack);
                }
                break;
            default:
                b.cyl(0, 0.2, gs, 0, 0.2, ge, 3.5, 3.4, 8, RGBA(32, 34, 38));
                b.box(-1.15, 3.4, gs, 1.15, 4.1, ge, RGBA(28, 29, 33));               // top rail
                for (double z = gs + 1; z < ge - 1; z += 2.1) {
                    b.box(-1.2, 4.0, z, 1.2, 4.5, z + 1.0, RGBA(20, 21, 24));
                }
                for (int k = 0; k < 6; k++) {                                          // M-LOK slots
                    b.box(3.2, -0.7, gs + 3 + k * 4.2, 3.7, 0.7, gs + 5.4 + k * 4.2, kBlack);
                    b.box(-0.7, -3.7, gs + 3 + k * 4.2, 0.7, -3.2, gs + 5.4 + k * 4.2, kBlack);
                }
                b.box(-3.6, -3.6, gs, 3.6, 3.6, gs + 1.2, kMetalLight);               // delta ring
                break;
        }
    }

    // ---- small details: M-LOK slots, gas tube, pins, release buttons, sling swivels ----
    if (s.mag != 5) {
        const bool woodguard = st == loadout::GunStyle::Ak;
        if (!woodguard) {
            for (double z = s.guardStart + 4; z < s.guardEnd - 4; z += 3.6) {
                b.box(3.52, -0.35, z, 3.78, 0.35, z + 1.7, kBlack);          // M-LOK slots, right
                b.box(-3.78, -0.35, z, -3.52, 0.35, z + 1.7, kBlack);        // and left
                b.box(-0.35, -3.78, z, 0.35, -3.52, z + 1.7, kBlack);        // under
            }
        }
        if (st == loadout::GunStyle::Carbine) {
            b.cyl(0, 2.7, s.recFront - 1, 0, 2.7, s.guardEnd - 2, 0.4, 0.4, 6, kMetalLight);   // the gas tube
        }
        b.cyl(-2.45, 2.7, -6.0, 2.45, 2.7, -6.0, 0.42, 0.42, 6, kMetalLight);                  // pivot pin
        b.cyl(-2.45, 2.4, 5.0, 2.45, 2.4, 5.0, 0.38, 0.38, 6, kMetalLight);                    // takedown pin
        b.box(2.3, -5.2, 3.2, 2.95, -3.8, 4.6, kMetalLight);                                   // magazine release
        b.box(2.3, -3.6, 8.0, 2.8, -2.8, 10.6, kMetalLight);                                   // bolt catch
    }
    if (s.stock != 0) {
        b.box(-0.3, -1.4, s.butt + 1.0, 0.3, -0.4, s.butt + 2.4, kMetalLight);                 // sling swivel, stock
    }
    b.box(-0.3, -4.6, s.guardEnd - 6.0, 0.3, -3.6, s.guardEnd - 4.6, kMetalLight);             // and handguard

    // ---- fine detail: screws, panel seams, magwell flare, barrel rings, muzzle crown, butt pad ----
    {
        const RGBA seam(22, 23, 27);
        for (int side = -1; side <= 1; side += 2) {
            const double x = side * 2.31, x2 = side * 2.4;
            const double xa = std::min(x, x2), xb = std::max(x, x2);
            for (int k = 0; k < 3; k++) {
                b.cyl(xa, 4.0 - k * 1.2, -11.4 + k * 0.4, xb, 4.0 - k * 1.2, -11.4 + k * 0.4, 0.3, 0.3, 6, kMetalLight);   // receiver screws
            }
            b.box(xa, 0.15, -13, xb, 0.3, s.recFront, seam);                       // upper / lower receiver seam
            b.box(xa, 2.7, -8.6, xb, 2.85, -8.4, seam);                            // panel line
        }
        b.box(-2.3, -3.2, -12.9, -2.36, -1.9, -9.6, RGBA(150, 154, 160));           // stamped marking plate, left
        if (s.mag != 5) {
            for (double z = s.guardEnd + 3.0; z < s.barrelEnd - 7.0; z += 5.5) {
                b.cyl(0, 0, z, 0, 0, z + 0.9, 1.05, 1.05, 8, kMetal);               // barrel shoulders
            }
            if (muzzleId == attach::NONE && st != loadout::GunStyle::Lmg) {
                b.cyl(0, 0, s.barrelEnd - 5.5, 0, 0, s.barrelEnd, 1.05, 1.05, 8, RGBA(22, 23, 26));   // flash hider
                for (int k = 0; k < 3; k++) {
                    const double a = k * 2.0944;
                    b.box(1.0 * std::cos(a) - 0.18, 1.0 * std::sin(a) - 0.18, s.barrelEnd - 4.0, 1.0 * std::cos(a) + 0.18,
                          1.0 * std::sin(a) + 0.18, s.barrelEnd - 0.8, kBlack);                          // its slots
                }
                b.cyl(0, 0, s.barrelEnd - 0.4, 0, 0, s.barrelEnd, 0.5, 0.5, 8, RGBA(6, 6, 8));         // the bore
            }
        }
        for (int k = 0; k < 4 && s.stock != 0; k++) {
            b.box(-2.4, -8.0 + k * 2.6, s.butt - 0.1, 2.4, -7.7 + k * 2.6, s.butt + 0.15, RGBA(26, 26, 30));   // pad ridges
        }
        if (s.stock != 0) {
            b.box(-2.55, -9.4, s.butt, 2.55, 3.0, s.butt + 0.6, RGBA(10, 10, 12));                      // rubber pad rim
            b.cyl(-2.45, -0.6, s.butt + 3.0, -3.0, -0.6, s.butt + 3.0, 0.6, 0.6, 6, kMetalLight);         // sling socket
        }
    }

    // ---- more detail: vents, fluting, side-saddle, feed lips, rail markings ----
    {
        if (st == loadout::GunStyle::Ak) {
            for (double z = s.guardStart + 4; z < s.guardEnd - 14; z += 3.6) {
                b.box(-1.4, 4.0, z, 1.4, 4.2, z + 1.2, kBlack);                              // heat shield vents
            }
        }
        if (st == loadout::GunStyle::Sniper) {
            for (double z = s.guardEnd + 1.0; z < s.barrelEnd - 8.0; z += 4.2) {
                b.cyl(0, 0, z, 0, 0, z + 0.7, 0.84, 0.84, 8, kBlack);                         // barrel flutes
            }
            b.cyl(0, 0, s.barrelEnd - 4.0, 0, 0, s.barrelEnd - 0.2, 0.9, 0.9, 8, kMetal);     // thread protector
        }
        if (s.mag == 5) {
            // Pump shotgun: a side-saddle of spare shells on the left of the receiver.
            b.box(-3.2, 1.0, -0.4, -2.3, 4.4, 11.4, RGBA(26, 27, 30));
            for (int k = 0; k < 4; k++) {
                b.cyl(-2.4, 2.7, 0.6 + k * 2.7, -3.5, 2.7, 0.6 + k * 2.7, 0.62, 0.62, 8, RGBA(170, 40, 36));
                b.cyl(-3.4, 2.7, 0.6 + k * 2.7, -3.6, 2.7, 0.6 + k * 2.7, 0.62, 0.62, 8, RGBA(206, 170, 80));   // brass heads
            }
        }
        if (s.mag == 0) {
            b.box(-1.6, -9.5, 3.3, 1.6, -8.8, 7.5, kMetalLight);                              // STANAG feed lips
        }
        // Rail markings: every fifth tooth of the top rail carries a slot number.
        int tooth = 0;
        for (double z = -12; z < 20; z += 2.1, tooth++) {
            if (tooth % 5 == 0 && (s.optic == 0 || s.optic == 2 || s.optic == 3)) {
                b.box(-0.5, 6.45, z, 0.5, 6.62, z + 0.6, kMetalLight);
            }
        }
        b.cyl(-2.45, 0.9, 11.0, -2.6, 0.9, 11.0, 0.55, 0.55, 8, kMetalLight);               // bolt release button
    }

    // ---- barrel, gas block, sights ----
    b.cyl(0, 0, s.guardEnd - 1, 0, 0, s.barrelEnd - p.slide * 0, st == loadout::GunStyle::Lmg ? 1.55 : 0.72,
          st == loadout::GunStyle::Lmg ? 1.55 : 0.72, 8, kBlack);
    if (s.mag != 5) {
        b.box(-1.1, -1.1, s.guardEnd - 3, 1.1, 3.6, s.guardEnd + 0.4, kMetal);                  // gas block
    }
    if (s.optic == 0 || s.optic == 1 || s.optic == 3) {
        double fz = s.guardEnd - 2.5;
        // The tip of the front post is the aim line (sightH); the red dot sits higher, so its post stays low.
        double top = s.optic == 0 ? 8.2 : s.sightH;
        if (opticId != attach::NONE) {
            top = std::min(top, 8.4);   // stays under the optic's sight line
        }
        b.box(-0.55, 3.6, fz, 0.55, top, fz + 1.2, kBlack);                                      // front post
        b.box(-1.3, 3.6, fz - 0.2, -0.75, top - 1.2, fz + 1.4, kBlack);                          // ears
        b.box(0.75, 3.6, fz - 0.2, 1.3, top - 1.2, fz + 1.4, kBlack);
        b.box(-0.2, top - 0.55, fz - 0.06, 0.2, top - 0.05, fz + 0.4, RGBA(200, 255, 200));   // tritium dot, proud of the post's back
    }
    if (s.optic == 1 && !s.pump && opticId == attach::NONE) {
        // Rear aperture: a ring with its hole on the aim line, so the front post tip
        // shows in the middle of it, level with the crosshair.
        const double L = s.sightH, rz0 = -10.5, rz1 = -9.4, hole = 0.6;
        b.box(-0.8, 3.6, rz0, 0.8, L - hole - 1.0, rz1, kBlack);                                // base
        b.box(-1.5, L - hole - 1.0, rz0, 1.5, L - hole, rz1, kBlack);                           // ring, bottom
        b.box(-1.5, L + hole, rz0, 1.5, L + hole + 1.0, rz1, kBlack);                           // top
        b.box(-1.5, L - hole, rz0, -hole, L + hole, rz1, kBlack);                               // left
        b.box(hole, L - hole, rz0, 1.5, L + hole, rz1, kBlack);                                 // right
    }
    if (s.pump) {
        b.box(-0.45, 3.6, s.barrelEnd - 1.2, 0.45, s.sightH, s.barrelEnd + 0.4, RGBA(210, 210, 210));  // bead sight (aim line)
        b.box(-0.8, 3.6, 2, 0.8, s.sightH - 0.5, 14, kMetalLight);                                // ventilated rib
    }

    // ---- a gun made from model files: its parts replace everything built above ----
    const CustomGun* cg = customGun(p.weapon);
    if (cg) {
        b.M.polys.clear();
        b.M.append(cg->body);
        b.bodyEnd = b.M.polys.size();
        const attachmodel::Part* drum = fitted(p, attach::MAG) == attach::DRUM_MAG ? fileAttach(attach::DRUM_MAG) : nullptr;
        const size_t fileMag0 = b.M.polys.size();
        size_t onMag0 = fileMag0;
        if (drum != nullptr && cg->hasMag) {
            // A drum: its feed tower in the well (its top at the magazine's feed lips), dropping out the same way.
            SkinScope skin(b, p, attach::MAG);
            addPart(b, *drum, Mat3{}, 0, cg->magTopY - md, cg->magTopZ);
        } else if (cg->hasMag || cg->hasMagExt) {
            // Drops out and goes back in with the reloading hand; the extended one when it is fitted and modelled.
            const V3 off = magPath(md, cg->magTopY > 1.0);
            b.M.appendXf(extMag && cg->hasMagExt ? cg->magExt : cg->mag, Mat3{}, B::v(off.x, off.y, off.z));
            onMag0 = b.M.polys.size();   // rounds and marks drawn on it: moved with it below
            if (p.checkRounds >= 0 && md > 0.6 && cg->hasMag && cg->magProfile.size() > 4 && s.mag != 3 && s.mag != 5) {
                // The ammo check on the model's own magazine: witness holes down its measured sides.
                const double caseLen = s.mag == 4 ? 5.2 : s.mag == 2 ? 2.0 : 4.0;
                const double r = s.mag == 2 ? 0.45 : s.mag == 4 ? 0.55 : 0.46;
                const auto& pr = cg->magProfile;
                auto at = [&](double t) -> std::array<double, 3> {
                    const double depth = 2.5 + t * std::min(12.0, static_cast<double>(pr.size()) - 3.0);
                    const size_t i = std::min(pr.size() - 1, static_cast<size_t>(depth));
                    return {cg->magTopY - md - depth, pr[i].first, pr[i].second + 0.02};
                };
                magCheckMarks(b, p, true, cg->magTopY - md + 0.35, cg->magTopZ, caseLen, r, at);
            }
            if (p.reload >= 0.5 && md > 0.6 && cg->hasMag) {
                // The fresh magazine's top rounds at its feed lips, as on the built-in magazines.
                const double caseLen = s.mag == 4 ? 5.2 : s.mag == 2 ? 2.0 : 4.0;
                const double r = s.mag == 2 ? 0.45 : s.mag == 4 ? 0.55 : 0.46;
                for (int k = 0; k < 2; k++) {
                    const double x = k == 0 ? -0.4 : 0.4, y = cg->magTopY - md + 0.35 - k * 0.75;
                    const double z0 = cg->magTopZ - caseLen * 0.55 - k * 0.25;
                    b.cyl(x, y, z0, x, y, z0 + caseLen, r, r, 12, RGBA(201, 158, 74));
                    b.cyl(x, y, z0 + caseLen, x, y, z0 + caseLen * 1.42, r * 0.92, r * 0.25, 12, RGBA(178, 98, 58));
                }
            }
        }
        if (cg->magTopY > 1.0 && drum == nullptr && (cg->hasMag || cg->hasMagExt)) {
            const V3 off = magPath(md, true), shift = B::v(off.x, off.y + md, off.z);
            for (size_t i = onMag0; i < b.M.polys.size(); i++) {
                for (int k = 0; k < b.M.polys[i].n; k++) {
                    b.M.polys[i].p[k] = b.M.polys[i].p[k] + shift;
                }
            }
        }
        if (p.reload >= 0 && s.mag != 5) {
            noteHeld(b.M, fileMag0, out);
        }
        if (cg->hasPump) {
            b.M.appendXf(cg->pump, Mat3{}, B::v(0, 0, -p.pump));   // the forend racks back with each pump
        }
        if (cg->hasMuzzle && !p.suppressor && muzzleId == attach::NONE) {
            b.M.append(cg->muzzleDev);   // the gun's own flash hider or brake, unless something else is on the barrel
        }
        if (cg->hasHandle) {
            // Racked back at the end of a reload, and kicked back by each shot. A bolt action's handle turns up about
            // the bore (unlocking the lugs) before the bolt comes back, and down again once it is home.
            const Mat3 lift = s.bolt ? Mat3::rotZ(p.boltLift * 62.0 * kDeg) : Mat3{};
            b.M.appendXf(cg->handle, lift, B::v(0, 0, -(reloadRack(p.reload) * 7.0 + p.slide + p.boltBack)));
        }
        b.M.appendXf(cg->trigger, Mat3{}, B::v(0, 0, -0.6 * p.triggerPull));   // squeezed back a little on a shot
        if (cg->hasSights && !p.aimed && opticId == attach::NONE && s.optic == 1) {
            b.M.append(cg->sights);
        }
        if (opticId == attach::NONE && s.optic == 1) {
            // A tritium dot on the front post, as on the built-in iron sights (the post's top is the aim line).
            const double top = cg->aimH, back = cg->frontBackZ;
            b.box(-0.2, top - 0.55, back - 0.4, 0.2, top - 0.05, back + 0.05, RGBA(200, 255, 200));   // proud of the post's back
            if (iron && (!cg->hasSights || p.aimed)) {
                // The model has no rear sight of its own where its optic would go: a rear aperture on the rail, its
                // hole on the aim line so the front post's tip shows in the middle of it.
                const double L = cg->aimH, rz0 = -10.5, rz1 = -10.0, hole = 0.45, w = 0.35, hw = hole + w, base = cg->topH;
                b.box(-0.4, base, rz0, 0.4, L - hole - w, rz1, kBlack);
                b.box(-hw, L - hole - w, rz0, hw, L - hole, rz1, kBlack);
                b.box(-hw, L + hole, rz0, hw, L + hole + w, rz1, kBlack);
                b.box(-hw, L - hole, rz0, -hole, L + hole, rz1, kBlack);
                b.box(hole, L - hole, rz0, hw, L + hole, rz1, kBlack);
            }
        }
    }
    const double railTop = cg ? cg->topH : 6.0;   // where an optic's mount sits
    // Handguard rails: on a model-file gun attach::railGeom already gives the model's own rail (setRailGeom), so the
    // rule positions are used as they are; only the rail faces' distance from the bore comes from the model.
    const bool modelRail = cg && cg->hasRail;
    // On a pump gun the handguard rails are on the forend: they (and what is clamped to them) rack back with it.
    const double pumpShift = (s.pump && fitted(p, attach::RAIL) == attach::RAIL_KIT) ? -p.pump : 0.0;
    auto rz = [pumpShift](double z) { return z + pumpShift; };

    // ---- optics ----
    if (opticId != attach::NONE) {
        SkinScope skin(b, p, attach::OPTIC);
        const bool sniperLong = st == loadout::GunStyle::Sniper;
        const double z0 = (s.optic == 2 ? -2.0 : 0.5) + opticSlide;
        if (p.aimed && opticId != attach::IRON_SIGHTS && fileAttach(opticId)) {
            clearSightLine(b, railTop + fileAttach(opticId)->sightY, 0.9);
        }
        const OpticFit of = fitOptic(b, opticId, railTop, z0, sniperLong, false, p.aimedScope, cg ? &cg->topRail : nullptr);
        aimH = of.aimH;
        // Slid forward or back, the optic keeps the same distance from the eye: the gun comes with it. (A scope or combat
        // sight is placed by its ocular, which z0 already includes.)
        const bool byOcular = opticId == attach::ACOG || opticId == attach::SCOPE4 || opticId == attach::SCOPE6
                || opticId == attach::SCOPE8 || opticId == attach::LPVO || opticId == attach::PRISM_2X;
        out.adsDepth = of.adsDepth - (byOcular && fileAttach(opticId) ? 0.0 : opticSlide * 0.01);
        out.opticMid = B::v(0, of.aimH + 1.2, z0 + 6.0 + of.shift);
        out.sight = B::v(0, aimH, -4);
    } else if (s.optic == 0) {
        // The carbine's own red dot: the same tube sight as the attachment.
        const OpticFit of = fitOptic(b, attach::RED_DOT, railTop, -1.0, false, false, false, cg ? &cg->topRail : nullptr);   // on the model's own rail
        aimH = of.aimH;
        out.sight = B::v(0, aimH, 0);
    } else if (s.optic == 2 && fileAttach(attach::SCOPE8)) {
        // The sniper's own scope is the 8x model, set on the rail the same way.
        const OpticFit of = fitOptic(b, attach::SCOPE8, railTop, -2.0, true, false, p.aimedScope, cg ? &cg->topRail : nullptr);
        aimH = of.aimH;
        out.adsDepth = of.adsDepth;
        out.sight = B::v(0, aimH, -4);
    } else if (s.optic == 2) {
        const double dy = railTop - 6.0;   // a model-file gun's rail may sit higher or lower than the built-in one
        // A compact variable scope, about 28 cm from eyepiece to objective (it used to be 64 cm).
        b.box(-1.2, 5.8 + dy, 0, 1.2, 7.6 + dy, 3, kBlack);                           // rings
        b.box(-1.2, 5.8 + dy, 12, 1.2, 7.6 + dy, 15, kBlack);
        b.cyl(0, 9.2 + dy, -6, 0, 9.2 + dy, 11, 2.3, 2.3, 8, RGBA(24, 26, 30));       // main tube
        b.cyl(0, 9.2 + dy, 11, 0, 9.2 + dy, 18, 3.5, 3.5, 8, RGBA(18, 19, 22));       // objective bell
        b.cyl(0, 9.2 + dy, -6, 0, 9.2 + dy, -10, 3.0, 2.4, 8, RGBA(18, 19, 22));      // eyepiece
        b.box(-0.8, 11.5 + dy, 4, 0.8, 13.4 + dy, 7, kMetal);                         // elevation turret
        b.box(2.3, 8.4 + dy, 4, 4.0, 10.0 + dy, 7, kMetal);                           // windage turret
        b.emissive(-2.8, 6.4 + dy, 18.1, 2.8, 6.4 + dy, 18.1, 2.8, 12.0 + dy, 18.1, -2.8, 12.0 + dy, 18.1, RGBA(80, 150, 210));
        aimH = 9.2 + dy;   // the scope's centre line (a model-file gun's own sight height is its front post)
        out.sight = B::v(0, aimH, -10);
    } else {
        out.sight = B::v(0, s.sightH, -10);
    }

    // ---- mounts that add rails, and the magnifier ----
    {
        const RGBA railCol(30, 31, 35), ribCol(44, 46, 52);
        // A Picatinny strip along z from z0 to z1: a flat bar with a cross slot at every notch. `rot` turns it to face
        // up (top), sideways or down; (x, y) is where its base sits.
        auto strip = [&](double x, double y, double z0, double z1, int face) {
            const size_t rail0 = b.M.polys.size();
            struct Matte { B& b; size_t from; ~Matte() { matteRail(b, from); } } matte{b, rail0};
            const double w = 1.05, h = 0.7;
            for (int k = 0; k <= static_cast<int>((z1 - z0) / attach::kNotch); k++) {
                const double z = z0 + k * attach::kNotch;
                const double zb = std::min(z1, z + attach::kNotch * 0.55);
                if (face == 0) {        // up
                    b.box(x - w, y, z, x + w, y + h, zb, railCol);
                } else if (face == 1) { // out to the right (+x) or left (-x) by the sign of x
                    const double sx = x > 0 ? 1 : -1;
                    b.box(std::min(x, x + sx * h), y - w, z, std::max(x, x + sx * h), y + w, zb, railCol);
                } else {                // down
                    b.box(x - w, y - h, z, x + w, y, zb, railCol);
                }
            }
            // the solid spine under the teeth
            if (face == 0) {
                b.box(x - w * 0.8, y - 0.35, z0, x + w * 0.8, y + 0.05, z1, ribCol);
            } else if (face == 2) {
                b.box(x - w * 0.8, y - 0.05, z0, x + w * 0.8, y + 0.35, z1, ribCol);
            }
        };
        if (fitted(p, attach::MOUNT) == attach::OPTIC_MOUNT) {
            SkinScope skin(b, p, attach::MOUNT);
            // A side-rail mount: a bracket clamped to the left of the receiver, reaching over the top, with a rail on it.
            const double y0 = railTop - 1.4;
            b.box(-3.1, -0.6, -6.0, -2.1, y0, 6.0, railCol);                 // bracket on the receiver's side
            b.box(-3.1, y0 - 0.4, -6.0, 1.3, y0 + 0.7, 6.0, railCol);        // arm over the top
            strip(0, railTop - 0.7, attach::Fit::kTopRear + 0.5, attach::Fit::kSlideMax + 14.0, 0);
            b.cyl(-3.1, 1.2, -1.0, -4.0, 1.2, -1.0, 0.7, 0.7, 6, ribCol);   // clamp lever
        }
        if (fitted(p, attach::RAIL) == attach::RAIL_KIT) {
            SkinScope skin(b, p, attach::RAIL);
            const double side = modelRail ? cg->railSide : 4.3, under = modelRail ? cg->railUnder : -4.3;
            strip(side, 0.4, rz(rg.r0), rz(rg.r1), 1);
            strip(-side, 0.4, rz(rg.r0), rz(rg.r1), 1);
            strip(0, under, rz(rg.r0), rz(rg.underEnd()), 2);
            // the clamp bands round the handguard that hold the rails on
            for (double z : {rz(rg.r0 + 1.0), rz(rg.r1 - 2.0)}) {
                b.box(-side - 0.2, under - 0.2, z, side + 0.2, 1.4, z + 1.0, ribCol);
            }
            // The body between them: a closed quad-rail handguard. Rails held only by the two bands left an open
            // frame you saw the sky through (#41).
            {
                const size_t body0 = b.M.polys.size();
                b.box(-side + 0.1, under + 0.1, rz(rg.r0 + 1.0), side - 0.1, 1.3, rz(rg.r1 - 1.0), B::tone(ribCol, 0.85));
                matteRail(b, body0);
            }
        }
        if (fitted(p, attach::MAGNIFIER) == attach::MAGNIFIER_3X && !(p.magnifierIn && p.magnifierView)) {
            SkinScope skin(b, p, attach::MAGNIFIER);
            const double z0 = 0.5 + p.fit.magnifierSlide, z1 = z0 + attach::kMagnifierLength;
            const double cy = aimH;   // in line with the sight ahead of it
            // The flip mount: a base on the rail and a hinge on the left; the tube swings over to the left when out.
            b.box(-1.4, railTop, z0 + 2.0, 1.4, railTop + 0.9, z1 - 2.0, railCol);
            b.box(-2.6, railTop, z0 + 2.5, -1.4, cy - 0.4, z1 - 2.5, railCol);   // hinge post
            const double tx = p.magnifierIn ? 0.0 : -3.9, ty = p.magnifierIn ? cy : railTop + 1.4;
            const RGBA tube(26, 27, 31), bell(20, 21, 24);
            b.cyl(tx, ty, z0, tx, ty, z0 + 2.0, 1.75, 1.75, 12, bell);           // eyepiece
            b.cyl(tx, ty, z0 + 2.0, tx, ty, z1 - 1.5, 1.45, 1.45, 12, tube);     // body
            b.cyl(tx, ty, z1 - 1.5, tx, ty, z1, 1.6, 1.6, 12, bell);             // objective
            b.emissive(tx - 1.1, ty - 1.1, z1 + 0.01, tx + 1.1, ty - 1.1, z1 + 0.01, tx + 1.1, ty + 1.1, z1 + 0.01,
                       tx - 1.1, ty + 1.1, z1 + 0.01, RGBA(70, 110, 140));                    // lens
            out.magnifierMid = B::v(tx, ty, (z0 + z1) / 2);
        }
    }

    // ---- bipod (folded) ----
    if (s.bipod && !cg) {
        b.box(-1.8, -3.6, s.guardEnd - 14, 1.8, -2.4, s.guardEnd - 2, kMetal);
        b.cyl(-1.6, -3.4, s.guardEnd - 12, -2.4, -3.5, s.guardEnd + 8, 0.4, 0.4, 6, kMetalLight);
        b.cyl(1.6, -3.4, s.guardEnd - 12, 2.4, -3.5, s.guardEnd + 8, 0.4, 0.4, 6, kMetalLight);
    }

    // ---- foregrip ----
    if (gripId != attach::NONE) {
        SkinScope skin(b, p, attach::GRIP);
        const double gz = rz(rg.gripRef + p.fit.gripSlide);   // it slides along the under rail
        out.gripMid = B::v(0, gripId == attach::BIPOD ? -4.0 : -6.5, gripId == attach::BIPOD ? gz + 8.0 : gz + (gripId == attach::VERTICAL_GRIP ? 0.0 : 1.8));
        if (const attachmodel::Part* part = fileAttach(gripId)) {
            // The model's clamp top on the under rail (a model-file gun's handguard may sit higher or lower).
            const double under = modelRail ? cg->railUnder : cg ? cg->underH : -2.4;
            addPart(b, *part, Mat3{}, 0, under, gripId == attach::BIPOD ? gz + 8.0 : gz);
            out.gripMid = B::v(0, under - 4.0, gripId == attach::BIPOD ? gz + 8.0 : gz);
        } else if (gripId == attach::BIPOD) {
            // Legs folded flat against the handguard, pivot just ahead of the hand.
            const RGBA leg(34, 36, 42);
            b.box(-1.9, -3.5, gz - 3.0, 1.9, -2.5, gz + 1.0, kMetal);                      // clamp
            b.cyl(-1.8, -3.9, gz - 1.5, -2.6, -4.2, gz + 17.0, 0.45, 0.45, 6, leg);
            b.cyl(1.8, -3.9, gz - 1.5, 2.6, -4.2, gz + 17.0, 0.45, 0.45, 6, leg);
            b.box(-3.0, -4.7, gz + 16.0, -2.2, -3.7, gz + 18.0, kBlack);                   // feet
            b.box(2.2, -4.7, gz + 16.0, 3.0, -3.7, gz + 18.0, kBlack);
        } else if (gripId == attach::VERTICAL_GRIP) {
            b.box(-1.15, -9.8, gz - 1.7, 1.15, -3.0, gz + 1.7, RGBA(26, 27, 31));
            b.box(-1.7, -3.4, gz - 2.6, 1.7, -2.4, gz + 2.6, kMetal);                    // rail clamp
            for (int k = 0; k < 4; k++) {
                b.box(-1.2, -9.4 + k * 1.5, gz - 1.5, 1.2, -9.0 + k * 1.5, gz + 1.5, RGBA(46, 48, 54));
            }
        } else {
            // Angled: a wedge that sweeps forward.
            b.boxR(0, -5.4, gz + 1.8, 1.1, 3.4, 4.2, -52, 0, 0, RGBA(26, 27, 31));
            b.box(-1.7, -3.4, gz - 2.0, 1.7, -2.4, gz + 3.6, kMetal);
        }
    }

    // ---- muzzle device or suppressor ----
    double tip = s.muzzleEnd;
    if (const attachmodel::Part* can = p.suppressor ? fileAttach(attach::SUPPRESSOR) : nullptr) {
        // The can's model, threaded on at the barrel's end (turning as it goes on).
        SkinScope skin(b, p, attach::MUZZLE);
        const double z0 = s.barrelEnd - 1.0 + p.canOff * 34;
        addPart(b, *can, Mat3::rotZ(p.canSpin), 0, 0, z0);
        tip = z0 + can->length;
    } else if (p.suppressor) {
        SkinScope skin(b, p, attach::MUZZLE);
        double off = p.canOff * 34;
        double z0 = s.barrelEnd - 3 + off;
        double z1 = z0 + 20.5;
        b.cyl(0, 0, z0, 0, 0, z1, 2.05, 2.05, 10, RGBA(52, 54, 62));
        b.cyl(0, 0, z0, 0, 0, z0 + 3.0, 2.3, 2.3, 10, RGBA(24, 25, 28));
        b.cyl(0, 0, z1 - 1.6, 0, 0, z1, 2.2, 2.2, 10, RGBA(18, 19, 22));
        for (int k = 0; k < 5; k++) {
            double zz = z0 + 4.5 + k * 3.2;
            b.cyl(0, 0, zz, 0, 0, zz + 0.9, 2.12, 2.12, 10, RGBA(68, 70, 78));
        }
        tip = z1;
    } else if (!cg) {
        switch (s.muzzle) {
            case 1:
                b.cyl(0, 0, s.barrelEnd, 0, 0, s.muzzleEnd, 1.5, 1.4, 8, RGBA(24, 25, 28));
                b.box(-1.7, 0.5, s.muzzleEnd - 2.6, 1.7, 1.9, s.muzzleEnd, RGBA(14, 15, 17));
                break;
            case 2:
                b.cyl(0, 0, s.barrelEnd, 0, 0, s.muzzleEnd, 0.95, 0.9, 8, RGBA(18, 19, 22));
                break;
            case 3:
                b.cyl(0, 0, s.barrelEnd - 3, 0, 0, s.muzzleEnd, 1.9, 1.9, 8, RGBA(26, 28, 32));
                for (int k = 0; k < 3; k++) {
                    b.box(-2.0, -0.5, s.barrelEnd - 1 + k * 2.4, 2.0, 0.5, s.barrelEnd + 0.4 + k * 2.4, kBlack);
                }
                break;
            case 4:
                b.cyl(0, 0, s.barrelEnd - 8, 0, 0, s.muzzleEnd - 6, 2.0, 2.0, 8, RGBA(26, 27, 30));
                b.cyl(0, 0, s.muzzleEnd - 6, 0, 0, s.muzzleEnd, 1.7, 1.7, 8, RGBA(14, 15, 18));
                for (int k = 0; k < 3; k++) {
                    b.box(-1.9, -0.4, s.muzzleEnd - 5 + k * 1.5, 1.9, 0.4, s.muzzleEnd - 4.2 + k * 1.5, kBlack);
                }
                break;
            case 5:
                b.cyl(0, 0, s.barrelEnd, 0, 0, s.muzzleEnd, 1.9, 1.9, 8, RGBA(18, 19, 22));
                for (int k = 0; k < 3; k++) {
                    b.box(-2.1, 0.6, s.barrelEnd + 1.2 + k * 2.2, 2.1, 1.4, s.barrelEnd + 2.4 + k * 2.2, kBlack);
                }
                break;
            default:
                b.cyl(0, 0, s.barrelEnd, 0, 0, s.muzzleEnd, 1.1, 1.1, 8, RGBA(16, 17, 20));
                for (int k = 0; k < 3; k++) {
                    b.box(-1.25, -0.2, s.barrelEnd + 0.8 + k * 1.2, 1.25, 0.2, s.barrelEnd + 1.6 + k * 1.2, kBlack);
                }
                break;
        }
    }
    if (rails) {
        // Rails round the handguard: sides, top and underneath, with cross-slots (a model-file gun has its own).
        const size_t railPolys = b.M.polys.size();
        const RGBA rail(28, 29, 33), teeth(20, 21, 24);
        const double r0 = rg.r0, r1 = rg.r1;   // attach::railGeom: the same rails the placement rules use
        b.box(3.5, -0.9, r0, 4.3, 0.9, r1, rail);
        b.box(-4.3, -0.9, r0, -3.5, 0.9, r1, rail);
        b.box(-0.9, 3.5, r0, 0.9, 4.3, r1, rail);
        b.box(-0.9, -4.3, r0, 0.9, -3.5, r1, rail);
        for (double z = r0 + 1; z < r1 - 1; z += 2.1) {
            b.box(3.5, -0.95, z, 4.35, 0.95, z + 1.0, teeth);
            b.box(-4.35, -0.95, z, -3.5, 0.95, z + 1.0, teeth);
            b.box(-0.95, 3.5, z, 0.95, 4.35, z + 1.0, teeth);
            b.box(-0.95, -4.35, z, 0.95, -3.5, z + 1.0, teeth);
        }
        // The four diagonal rails between them, so the handguard is railed all round.
        const double mid = (r0 + r1) / 2, half = (r1 - r0) / 2;
        for (int sx = -1; sx <= 1; sx += 2) {
            for (int sy = -1; sy <= 1; sy += 2) {
                b.boxR(sx * 2.7, sy * 2.7, mid, 0.55, 0.8, half, 0, 0, sx * sy * 45.0, rail);
            }
        }
        // Clickable spots: top rail, right rail, left rail (further forward, so it does not sit on the right one in
        // a side view), under rail.
        out.railSpot[0] = B::v(0, 7.4, 6.0);
        out.railSpot[1] = B::v(5.4, 0.4, mid - 9);
        out.railSpot[2] = B::v(-5.4, 1.6, mid + 7);
        out.railSpot[3] = B::v(0, -5.6, mid - 7);
        if (modelRail) {
            out.railSpot[0] = B::v(0, railTop + 1.0, 6.0);
            out.railSpot[1] = B::v(cg->railSide + 0.5, 0.4, rz(mid - 9));
            out.railSpot[2] = B::v(-cg->railSide - 0.5, 1.6, rz(mid + 7));
            out.railSpot[3] = B::v(0, cg->railUnder - 0.5, rz(mid - 7));
        }
        if (cg) {
            b.M.polys.resize(railPolys);   // the spots stay, the drawn rails go
        }
    }
    {
        // Lasers and flashlights clamp to the right, left or under rail of the handguard, wherever they were put.
        // (On a model-file gun: 1.1 cm out from its own rail faces, where addLaser expects the module's middle.)
        const double sideX[4] = {modelRail ? cg->railSide + 1.1 : 5.2, modelRail ? -cg->railSide - 1.1 : -5.2, 0.0, 0.0};
        const double sideY[4] = {modelRail ? 0.0 : 0.4, modelRail ? 0.0 : 0.4, modelRail ? railTop + 1.1 : 5.4,
                                 modelRail ? cg->railUnder - 1.1 : -5.6};
        auto side = [](int v) { return std::max(0, std::min(3, v)); };
        if (laserId != attach::NONE) {
            SkinScope skin(b, p, attach::LASER);
            const int sd = side(p.fit.laserSide);
            out.laserLens = addLaser(b, attach::def(laserId).laser, sideX[sd], sideY[sd], rz(rg.partRef + p.fit.laserSlide), laserId);
        }
        if (lightId != attach::NONE) {
            SkinScope skin(b, p, attach::LIGHT);
            const int sd = side(p.fit.lightSide);
            out.lightLens = addLaser(b, 4, sideX[sd], sideY[sd], rz(rg.partRef + p.fit.lightSlide), lightId);
        }
    }
    if (!p.suppressor && muzzleId != attach::NONE) {
        SkinScope skin(b, p, attach::MUZZLE);
        const double z0 = cg ? s.barrelEnd - 0.2 : s.barrelEnd - 1.0;   // a model's barrel ends where its own device began
        if (const attachmodel::Part* dev = fileAttach(muzzleId)) {
            addPart(b, *dev, Mat3{}, 0, 0, z0);
            tip = z0 + dev->length;
        } else if (muzzleId == attach::MUZZLE_BRAKE) {
            tip = s.muzzleEnd + 4.6;
            b.cyl(0, 0, z0, 0, 0, tip, 1.9, 1.9, 8, RGBA(22, 23, 27));
            for (int k = 0; k < 3; k++) {                                                    // side ports, both sides
                b.box(-2.1, -0.7, tip - 4.0 + k * 1.3, -1.6, 0.7, tip - 3.2 + k * 1.3, kBlack);
                b.box(1.6, -0.7, tip - 4.0 + k * 1.3, 2.1, 0.7, tip - 3.2 + k * 1.3, kBlack);
            }
            b.cyl(0, 0, tip - 0.7, 0, 0, tip, 2.0, 2.0, 8, RGBA(54, 56, 62));
        } else if (muzzleId == attach::COMPENSATOR) {
            tip = s.muzzleEnd + 3.2;
            b.cyl(0, 0, z0, 0, 0, tip, 1.75, 1.75, 8, RGBA(20, 21, 25));
            for (int k = 0; k < 3; k++) {
                b.box(-0.35, 1.0, tip - 3.0 + k * 1.0, 0.35, 2.0, tip - 2.4 + k * 1.0, kBlack);   // vent slots on top
            }
            b.cyl(0, 0, tip - 0.6, 0, 0, tip, 1.8, 1.8, 8, RGBA(48, 50, 56));
        } else {
            tip = s.muzzleEnd + 2.4;
            b.cyl(0, 0, z0, 0, 0, tip - 1.2, 1.35, 1.35, 8, RGBA(20, 21, 25));
            for (int k = 0; k < 4; k++) {                                                      // the prongs
                const double a = k * 3.14159265 / 2 + 0.78;
                b.box(std::cos(a) * 1.1 - 0.25, std::sin(a) * 1.1 - 0.25, tip - 3.0, std::cos(a) * 1.1 + 0.25,
                      std::sin(a) * 1.1 + 0.25, tip, RGBA(26, 27, 31));
            }
        }
    }
    out.muzzle = B::v(0, 0, tip);
    out.barrelZ = B::v(0, 0, s.barrelEnd).z;
    {
        // The gunsmith's click spots for the magazine (a model-file gun's own magazine, else by magazine kind).
        static const double kMagY[6] = {-14, -14, -14, -14, -10, -3.6}, kMagZ[6] = {6.5, 8, 4.5, 5, 5, 0};
        out.magSpot = cg && cg->hasMag ? B::v(0, cg->magTopY - 7.5, cg->magTopZ) : B::v(0, kMagY[s.mag], s.mag == 5 ? s.guardEnd - 6 : kMagZ[s.mag]);
    }
    out.eject = B::v(2.4, 2.6, 4);
    out.sightHeight = aimH * kCm;

    // ---- hands and arms (layer 1: always drawn over the gun) ----
    const RGBA gl = p.glove;
    const RGBA sl = p.sleeve;
    if (p.firingHand) {
        gloveMesh(b, {1.55, -9.4, -9.6}, {0,1,0}, {1,0,0}, {0,0,1}, gl, 1);
        forearm(b, {}, 1.4, -11.2, -13.4, 7.5, -22.0, -42.0, 2.6, 3.5, sl, gl, 1);
    }
    {
        double canCenter = s.barrelEnd - 3 + p.canOff * 34 + 10;
        // A foregrip slid along the under rail takes the hand with it (#511): the hand holds the grip, not the rail
        // where the grip sits by default.
        const int foregrip = fitted(p, attach::GRIP);
        const double handBase = s.handZ
                + (foregrip == attach::VERTICAL_GRIP || foregrip == attach::ANGLED_GRIP ? p.fit.gripSlide : 0.0);
        double hz = handBase - (s.pump ? p.pump : 0)
                + (p.suppressor ? (canCenter - handBase) * p.supportBlend : 0.0);
        const int sLayer = p.supportBehind ? -1 : 1;
        // A laser or light on the under rail where the hand would close: the hand takes the bare rail beside it
        // instead (behind it if there is room, else in front), so the part is not lost in the fingers.
        if (fitted(p, attach::GRIP) == attach::NONE) {
            const attach::RailGeom rgH = attach::railGeom(p.weapon);
            for (int pass = 0; pass < 2; pass++) {
                for (int slot : {attach::LASER, attach::LIGHT}) {
                    const int id = fitted(p, slot);
                    const int side = slot == attach::LASER ? p.fit.laserSide : p.fit.lightSide;
                    if (id == attach::NONE || side != attach::SIDE_BOTTOM) {
                        continue;
                    }
                    const attach::Span sp = attach::partSpan(p.weapon, id, slot == attach::LASER ? p.fit.laserSlide : p.fit.lightSlide);
                    const double z0 = rz(sp.z0), z1 = rz(sp.z1), half = 4.5;
                    if (hz + half > z0 && hz - half < z1) {
                        hz = z0 - half >= rz(rgH.r0) ? z0 - half : z1 + half;
                    }
                }
            }
        }
        const double hz0 = hz;
        // Reloading: the hand leaves the handguard for the magazine (or, on the shotgun, goes to the belt for shells).
        double hdx = 0, hdy = 0, hdz = 0;
        double away = 0;   // 0 hand on the gun .. 1 hand off it (working the magazine or the port)
        if (p.reload >= 0 && s.mag == 5) {
            const ShellReload sr = shellReload(p.reload, p.shells, p.shellFrom, p.shellTo, p.shellBack);
            away = sr.hand;
            const double px = -1.0, py = -13.0, pz = 5.0;   // palm at the loading port
            hdx = sr.hand * (px + sr.px + 1.2);
            hdy = sr.hand * (py + sr.py + 4.4);
            hdz = sr.hand * (pz + sr.pz - hz);
            if (sr.shell) {
                const size_t shell0 = b.M.polys.size();
                const double sx = -1.2 + hdx + 0.5, sy = -4.4 + hdy + 3.4, sz = hz + hdz + 0.5;
                b.cyl(sx, sy, sz - 3.2, sx, sy, sz + 2.4, 1.05, 1.05, 8, RGBA(168, 44, 38), 1);
                b.cyl(sx, sy, sz - 3.6, sx, sy, sz - 2.4, 1.1, 1.1, 8, RGBA(196, 160, 70), 1);
                noteHeld(b.M, shell0, out);
            }
        } else if (p.reload >= 0) {
            const MagReload mr2 = magReload(p.reload);
            away = mr2.hand;
            const double magZ = s.mag == 3 ? 5.0 : s.mag == 2 ? 4.5 : s.mag == 4 ? 4.8 : s.mag == 1 ? 8.0 : 6.5;
            double px = 1.2, py = -13.0 - mr2.drop, pz = (cg && cg->hasMag ? cg->magTopZ : magZ) - 1.0;
            if (out.held) {   // on the magazine, whatever its size and wherever it sits (cm)
                px = std::clamp(px, out.heldLo.x / kCm - 1.0, out.heldHi.x / kCm + 1.0);
                py = std::clamp(py, out.heldLo.y / kCm - 2.0, out.heldHi.y / kCm);
                pz = std::clamp(pz, out.heldLo.z / kCm, out.heldHi.z / kCm);
            }
            hdx = mr2.hand * (px + 1.2);
            hdy = mr2.hand * (py + 4.4);
            hdz = mr2.hand * (pz - hz);
        }
        const double hx = -1.2 + hdx, hy = -4.4 + hdy;
        hz += hdz;
        out.supportHand = B::v(hx, hy, hz);
        // Support hand: palm under the handguard, fingers curling up the side.
        b.oval(hx, hy, hz, 3.75, 1.85, 5.0, gl, sLayer);
        gloveMesh(b, {hx - 2.55, hy + 1.05, hz}, {0,0,-1}, {-1,0,0}, {0,1,0}, gl, sLayer);
        // The elbow: under the handguard normally; with the hand off the gun the forearm hangs down and back from
        // the hand instead (the gun is turned during a reload, so a fixed elbow would point at the camera).
        const double ex = -14.0 + (hx - 8.0 + 14.0) * away, ey = -16.0 + (hy - 24.0 + 16.0) * away;
        const double ez = hz0 - 38.0 + (hz - 22.0 - (hz0 - 38.0)) * away;
        forearm(b, {}, hx - 1.0, hy - 1.2, hz - 5.4, ex, ey, ez, 2.5, 3.5, sl, gl, sLayer);
    }
}

// ---- pistols ----

// The pistol slide's rear edge, as buildPistol computes it, for details that follow the slide.
double sz0Detail(const Params& p, bool /*machine*/) {
    return -4.4 - p.slide;
}

// The revolver's reload from its progress (Params::reload) and plan (shells, shellFrom, shellTo, liveRounds): the
// cylinder swings out on its crane, the ejector punches out the spent cases, a round goes into each empty chamber in
// turn, and the cylinder swings shut. Chambers 0..live-1 keep their live rounds; the next `shells` get fresh ones.
struct RevolverReload {
    static constexpr double kPivotX = -1.3, kPivotY = -2.3;   // the crane's hinge, cm (left of and below the bore)
    double swing = 0;      // 0 shut .. 1 swung right out
    double eject = 0;      // ejector stroke 0..1
    double caseFall = 1;   // the spent cases: 0 in their chambers .. 1 gone (1 = none to show)
    int live = 6, loaded = 0, loading = -1;
    double loadF = 0;      // the round going in now: 0 in the hand .. 1 seated
    double swingAngle() const { return swing * 95.0 * kDeg; }
    // Where a point of the cylinder (x, y cm, shut) is once swung.
    std::pair<double, double> swingPoint(double x, double y) const {
        const double a = swingAngle(), c = std::cos(a), s = std::sin(a);
        const double dx = x - kPivotX, dy = y - kPivotY;
        return {kPivotX + dx * c - dy * s, kPivotY + dx * s + dy * c};
    }
};
// Where chamber k sits in the shut cylinder, cm (a model-file revolver: its own ring, align.txt cyl_y / chamber_r).
std::pair<double, double> revolverChamber(int k, const HandGun* hgun) {
    const double ringY = hgun ? hgun->cylY : 0.6, ringR = hgun ? hgun->chamberR : 2.65;
    const double a = k * 3.14159265 / 3;
    return {ringR * std::cos(a) * (hgun ? 1.0 : 0.98), ringY + ringR * 1.02 * std::sin(a)};
}
// The round going into its chamber, as an offset (cm) from seated: fetched low and behind, up to the chamber's line,
// then pushed home. It is in the hand from kRoundInHand on; before that the hand is on its way down to the belt.
constexpr double kRoundInHand = 0.25;
V3 revolverRoundOffset(double loadF) {
    const double up = lerpStep(loadF, kRoundInHand, 0.7, 0, 1), in = lerpStep(loadF, 0.68, 1.0, 0, 1);
    return {-1.5 * (1 - up), -7.0 * (1 - up), -4.5 * (1 - in)};
}
// The palm while loading (cm): the thumb and first finger pinch the round's head, so the palm sits below and left of
// it. `cup` is the palm on the open cylinder, where the first round's fetch starts from.
V3 revolverLoadPalm(const RevolverReload& rr, const HandGun* hgun, V3 cup) {
    auto pinch = [&](int k, V3 off) {
        const auto c = revolverChamber(k, hgun);
        const auto s = rr.swingPoint(c.first, c.second);
        return V3{s.first + off.x - 1.8, s.second + off.y - 3.0, 3.05 + off.z + 3.0};
    };
    if (rr.loadF >= kRoundInHand) {
        return pinch(rr.loading, revolverRoundOffset(rr.loadF));
    }
    const V3 from = rr.loaded > 0 ? pinch(rr.loading - 1, {0, 0, 0}) : cup;
    const V3 to = pinch(rr.loading, revolverRoundOffset(kRoundInHand));
    return from + (to - from) * lerpStep(rr.loadF, 0.0, kRoundInHand, 0, 1);
}

RevolverReload revolverReload(const Params& p) {
    RevolverReload r;
    const double t = p.reload;
    if (t < 0) {
        return r;
    }
    if (p.checkRounds >= 0) {
        // The ammo check: the cylinder swings open on what is in it; the fired cases stay in their chambers.
        r.swing = std::min(1.0, t / 0.30);
        r.live = std::max(0, std::min(6, p.checkRounds));
        r.eject = 0;
        r.caseFall = 0;
        return r;
    }
    const int shells = std::max(0, std::min(6, p.shells));
    r.live = std::max(0, std::min(6 - shells, p.liveRounds));
    const double from = std::max(0.05, p.shellFrom), to = std::max(from, std::min(0.97, p.shellTo));
    const double openEnd = from * loadout::kRevolverOpenShare;
    const double closeA = to + (1 - to) * 0.05, closeB = to + (1 - to) * 0.55;
    r.swing = lerpStep(t, 0.0, openEnd, 0, 1) * (1.0 - lerpStep(t, closeA, closeB, 0, 1));
    const double e0 = openEnd, e1 = from;
    r.eject = lerpStep(t, e0, e0 + (e1 - e0) * 0.35, 0, 1) * (1.0 - lerpStep(t, e0 + (e1 - e0) * 0.55, e1, 0, 1));
    r.caseFall = t < e0 + (e1 - e0) * 0.35 ? 0.0 : lerpStep(t, e0 + (e1 - e0) * 0.35, e1, 0, 1);
    if (shells > 0 && t >= from) {
        const double each = (to - from) / shells;
        const double k = (t - from) / std::max(1e-6, each);
        r.loaded = std::min(shells, static_cast<int>(std::floor(k)));
        if (r.loaded < shells) {
            r.loading = r.live + r.loaded;
            r.loadF = k - r.loaded;
        }
    }
    return r;
}

void buildPistol(B& b, const Params& p, loadout::GunStyle st, Result& out) {
    const int opticId = fitted(p, attach::OPTIC);
    const bool extMag = fitted(p, attach::MAG) == attach::EXTENDED_MAG;
    const bool comp = fitted(p, attach::MUZZLE) == attach::COMPENSATOR || fitted(p, attach::MUZZLE) == attach::MUZZLE_BRAKE;
    const int laserId = fitted(p, attach::LASER);
    const int lightId = fitted(p, attach::LIGHT);
    const bool revolver = st == loadout::GunStyle::Revolver;
    const bool machine = st == loadout::GunStyle::MachinePistol;
    const RGBA slide = machine ? RGBA(36, 37, 42) : RGBA(44, 46, 52);
    const RGBA frame = RGBA(26, 27, 32);
    // A handgun made from model files: the built-in body is still built (it fixes the sight, muzzle and attachment
    // spots), then swapped for the model's parts; attachments and loose rounds are kept (`keep` blocks).
    const HandGun* hgun = handGun(p.weapon);
    std::vector<std::pair<size_t, size_t>> kept;
    auto keep = [&](auto&& addParts) {
        const size_t n0 = b.M.polys.size();
        addParts();
        kept.push_back({n0, b.M.polys.size()});
    };
    const RGBA gripC = revolver ? kWood : RGBA(22, 23, 27);

    // Grip, leaning back: everything on it is placed along its own axis (u cm down from the top, v cm forward of the
    // axis), so the ribs, panels and magazine base line up with it.
    constexpr double kLean = 14.0 * kDeg;
    const double gTopY = -2.19, gTopZ = -2.30;
    auto gripAt = [&](double u, double v) {
        return std::pair<double, double>{gTopY - u * std::cos(kLean) - v * std::sin(kLean),
                                         gTopZ - u * std::sin(kLean) + v * std::cos(kLean)};
    };
    const double gripLen = 12.4;
    const double magLen = machine ? 9.5 : (extMag ? 4.8 : 0.0);   // the magazine below the grip: a machine pistol's long stick, or the extended one
    const std::pair<double, double> gBottom = gripAt(gripLen, 0);
    {
        // A contoured grip: finger grooves down the front strap, a hump at the backstrap, a beavertail at the top
        // and a flared base. (u down the grip, v forward of its axis.)
        static const double kGrip[][2] = {{-0.4, 2.6}, {2.4, 2.9}, {4.2, 2.45}, {5.4, 2.95}, {6.9, 2.5}, {8.3, 2.95},
                                          {9.9, 2.55}, {12.0, 2.85}, {12.4, 2.4}, {12.4, -2.8}, {11.9, -3.1},
                                          {6.5, -2.85}, {3.2, -3.25}, {1.0, -3.5}, {-0.2, -4.3}, {-0.9, -4.0},
                                          {-0.6, -2.7}};
        std::vector<std::pair<double, double>> outline;
        for (const auto& q : kGrip) {
            outline.push_back(gripAt(revolver ? q[0] * 0.98 : q[0], q[1]));
        }
        b.prism(-1.75, 1.75, outline, gripC);
        // Stippled (or chequered wood) side panels, a little proud and lighter.
        std::vector<std::pair<double, double>> panel{gripAt(2.4, 1.9), gripAt(10.6, 1.9), gripAt(10.6, -2.1), gripAt(2.4, -2.3)};
        b.prism(-1.84, 1.84, panel, revolver ? kWoodDark : B::tone(gripC, 1.6));
    }
    // Reloading: the magazine slides out of the bottom of the grip, is dropped, and a fresh one is pushed home.
    const MagReload mr = revolver ? MagReload{} : magReload(p.reload);
    const double pd = mr.drop;
    const double extra = machine ? magLen + (extMag ? 6.0 : 0.0) : magLen;
    const size_t mag0 = b.M.polys.size();
    if (!revolver) {
        if (pd > 0.05) {
            b.tube(0, {gBottom, gripAt(gripLen + pd, 0)}, 1.5, 2.0, RGBA(28, 29, 33), RGBA(70, 72, 80), 0);   // the magazine body clear of the grip
        }
        if (magLen > 0) {
            b.tube(0, {gripAt(gripLen + pd, 0), gripAt(gripLen + pd + extra, 0)}, machine ? 1.7 : 1.8, machine ? 2.3 : 2.55,
                   RGBA(28, 29, 33), RGBA(70, 72, 80), machine ? 2.4 : 0);
        }
    }
    if (!revolver && p.checkRounds >= 0 && pd > 0.6) {
        // The ammo check: witness holes on the part of the magazine out of the grip (its top is still inside).
        auto at = [&](double t) -> std::array<double, 3> {
            const auto m = gripAt(gripLen + 0.4 + t * std::max(0.5, pd - 0.8), 0);
            return {m.first, m.second, 1.52};
        };
        keep([&] { magCheckMarks(b, p, false, 0, 0, 0, 0, at); });   // (kept on a model-file handgun too)
    }
    const double baseU = gripLen + pd + (revolver ? 0.0 : extra);
    if (!revolver) {
        const auto m = gripAt(baseU + 0.3, 0);   // the magazine's floorplate, one flat piece square to the grip
        b.boxR(0, m.first, m.second, 1.95, 0.6, 3.0, -14, 0, 0, RGBA(14, 15, 17));
        if (p.reload >= 0) {
            noteHeld(b.M, mag0, out);
        }
    } else {
        const auto m = gripAt(gripLen, 0);        // a revolver's butt cap
        b.boxR(0, m.first, m.second, 1.85, 0.5, 2.9, -14, 0, 0, kWoodDark);
    }
    const attach::RailGeom rg = attach::railGeom(p.weapon);
    out.railSpot[0] = B::v(0, revolver ? 5.0 : 6.0, revolver ? 0.0 : -1.0);
    out.railSpot[1] = B::v(2.8, -1.0, rg.partRef + 1.0);
    out.railSpot[2] = B::v(-2.8, 0.2, rg.partRef + 6.0);
    out.railSpot[3] = B::v(0, -4.6, rg.partRef + 3.0);
    {
        const auto mg = gripAt(gripLen * 0.55, 0);   // the magazine in the grip
        out.magSpot = B::v(0, mg.first, mg.second);
    }
    // A handgun with an under rail shows it: a short Picatinny strip under the dust cover, where a light or a laser
    // clamps (they used to sit on the bare frame).
    // (Kept through a model-file frame, whose polygons replace the built-in ones; only where the model has no rail of
    // its own: the M9's file has a plain dust cover, the Glock, USP, Five-seveN and Desert Eagle files have rails.)
    if ((attach::nativeRails(p.weapon) & attach::RAIL_UNDER) && (hgun == nullptr || p.weapon == loadout::M9)) {
        keep([&] {
            const double y = (revolver ? -2.6 : -3.9) + 0.6;
            const double z0 = rg.r1 > rg.r0 ? rg.r0 : rg.partRef - 0.5, z1 = rg.r1 > rg.r0 ? rg.r1 : rg.partRef + 5.0;
            const RGBA railCol(30, 31, 35), ribCol(44, 46, 52);
            for (int k = 0; k <= static_cast<int>((z1 - z0) / attach::kNotch); k++) {
                const double z = z0 + k * attach::kNotch;
                b.box(-0.95, y - 0.6, z, 0.95, y, std::min(z1, z + attach::kNotch * 0.55), railCol);
            }
            b.box(-0.8, y - 0.05, z0, 0.8, y + 0.35, z1, ribCol);
        });
    }
    {
        // Lasers and flashlights clamp to the right, left or under rail of the frame, wherever they were put.
        static const double sideX[4] = {2.5, -2.5, 0.0, 0.0};
        const double underY = revolver ? -2.6 : -3.9;
        const double sideY[4] = {-1.6, -1.6, 2.8, underY};
        auto side = [](int v) { return std::max(0, std::min(3, v)); };
        keep([&] {
            // A handgun takes the compact built-in laser and light: the rifle-sized module models dwarf it.
            const bool files = tFileAttachments;
            tFileAttachments = false;
            if (laserId != attach::NONE) {
                SkinScope skin(b, p, attach::LASER);
                const int sd = side(p.fit.laserSide);
                out.laserLens = addLaser(b, attach::def(laserId).laser, sideX[sd], sideY[sd], rg.partRef + p.fit.laserSlide, laserId);
            }
            if (lightId != attach::NONE) {
                SkinScope skin(b, p, attach::LIGHT);
                const int sd = side(p.fit.lightSide);
                out.lightLens = addLaser(b, 4, sideX[sd], sideY[sd], rg.partRef + p.fit.lightSlide, lightId);
            }
            tFileAttachments = files;
        });
    }
    // Pins, release and lanyard ring.
    b.cyl(-1.65, -0.4, -2.2, 1.65, -0.4, -2.2, 0.3, 0.3, 6, kMetalLight);                       // takedown pin
    b.box(1.5, -4.4, 0.0, 2.0, -3.4, 1.2, kMetalLight);                                         // magazine release
    {
        const auto l = gripAt(11.0, -3.3);                                                       // lanyard loop behind the backstrap
        b.boxR(0, l.first, l.second, 0.3, 0.9, 0.6, -14, 0, 0, kMetalLight);
        b.boxR(0, l.first, l.second - 0.6, 0.3, 0.9, 0.12, -14, 0, 0, kBlack);
    }
    // Trigger guard (a rounded loop with a squared front for the support finger) and a curved trigger.
    b.prism(-0.42, 0.42, {{-1.0, 1.9}, {-1.0, 2.7}, {-4.6, 2.9}, {-5.6, 2.3}, {-5.7, -1.4}, {-4.9, -1.2}, {-4.9, 1.7},
                          {-4.4, 2.1}}, revolver ? kMetal : frame);
    b.prism(-0.34, 0.34, {{-1.0, 0.3}, {-1.0, 1.1}, {-2.4, 1.3}, {-3.9, 0.9}, {-4.2, 0.4}, {-3.6, 0.5}, {-2.4, 0.6}},
            kMetalLight);

    if (revolver) {
        b.box(-1.5, -3.4, -4, 1.5, 1.8, 3, RGBA(62, 64, 72));                        // frame
        // Reloading: the cylinder swings out to the left on its crane, the ejector rod is pushed and the spent cases
        // come out of their chambers and fall, a fresh round goes into each empty chamber one at a time, and the
        // cylinder swings shut (revolverReload).
        const RevolverReload rr = revolverReload(p);
        auto swung = [&](double x, double y) { return rr.swingPoint(x, y); };
        {
            const auto c = swung(0, 0.6);
            b.cyl(c.first, c.second, 3, c.first, c.second, 10.5, 2.9, 2.9, 8, RGBA(80, 82, 92));   // cylinder
        }
        const RGBA brass(196, 160, 70), spentBrass(150, 118, 56), lead(150, 150, 156);
        for (int k = 0; k < 6; k++) {
            const double a = k * 3.14159265 / 3;
            const auto seatXY = revolverChamber(k, hgun);
            {
                const auto f = swung(2.65 * std::cos(a) * 0.98, 0.6 + 2.65 * 1.02 * std::sin(a));
                b.box(f.first - 0.4, f.second - 0.4, 3, f.first + 0.4, f.second + 0.4, 10.4, RGBA(36, 38, 44));   // flutes
            }
            if (p.reload < 0 || (rr.swing <= 0 && rr.loading < 0)) {
                continue;   // shut, the rounds are inside it (the gun is as it is out of a reload)
            }
            const auto ch = swung(seatXY.first, seatXY.second);
            keep([&] {
                // A case (and, for a live round, its bullet) lying along the bore with its head at z.
                auto round = [&](double x, double y, double z, bool live, int layer) {
                    b.cyl(x, y, z, x, y, z + 3.3, 0.48, 0.48, 10, live ? brass : spentBrass, layer);
                    b.cyl(x, y, z - 0.12, x, y, z, 0.56, 0.56, 10, live ? brass : spentBrass, layer);   // rim
                    if (live) {
                        b.cyl(x, y, z + 3.3, x, y, z + 4.1, 0.45, 0.2, 10, lead, layer);
                    }
                };
                const double seat = 3.05;   // the case head just proud of the cylinder's back face
                if (k < rr.live) {
                    round(ch.first, ch.second, seat - rr.eject * 0.3, true, 0);   // live rounds stay put
                } else if (k < rr.live + rr.loaded) {
                    round(ch.first, ch.second, seat, true, 0);                     // loaded this reload
                } else if (k == rr.loading) {
                    if (rr.loadF >= kRoundInHand) {   // (before that it is still on the belt)
                        const V3 off = revolverRoundOffset(rr.loadF);
                        const size_t round0 = b.M.polys.size();
                        round(ch.first + off.x, ch.second + off.y, seat + off.z, true, 1);
                        noteHeld(b.M, round0, out);
                    }
                } else if (rr.caseFall < 1) {
                    // A spent case: pushed back out of its chamber by the ejector star, then dropping away.
                    const double fall = rr.caseFall;
                    round(ch.first - fall * 1.5, ch.second - fall * fall * 24.0, seat - rr.eject * 2.4 - fall * 2.0, false,
                          fall > 0 ? 1 : 0);
                }
            });
        }
        b.cyl(0, 0.9, 10.5, 0, 0.9, 25.5, 0.95, 0.95, 8, RGBA(76, 78, 88));          // barrel
        {
            const auto r = swung(0, -0.6);                                           // ejector rod, on the crane
            b.cyl(r.first, r.second, 10.5 - rr.eject * 2.4, r.first, r.second, 22 - rr.eject * 2.4, 0.8, 0.8, 8, RGBA(56, 58, 66));
        }
        b.box(-0.9, -1.8, 9, 0.9, 0.0, 24, RGBA(58, 60, 68));                         // underlug
        // The aim line is the front sight's tip (3.6 cm over the bore); the rear sight
        // is a notch either side of it.
        b.box(-0.5, 1.9, 24, 0.5, 3.6, 25.2, kBlack);                                 // front sight
        if (opticId == attach::NONE) {
            b.box(-1.2, 1.8, -4, -0.45, 4.0, -2.4, kBlack);                               // rear sight, left
            b.box(0.45, 1.8, -4, 1.2, 4.0, -2.4, kBlack);                                 // rear sight, right
        }
        double hz = -4.0 - out.sightHeight * 0;
        b.boxR(0, 1.9 - p.hammer * 0.3, hz - 0.6, 0.6, 1.5, 0.9, -20 - p.hammer * 25, 0, 0, RGBA(46, 48, 54));   // hammer (kept under the aim line)
        out.muzzle = B::v(0, 0.9, 25.5);
        out.sight = B::v(0, 3.6, -3.0);
        out.sightHeight = 0.036;
        if (opticId != attach::NONE) {
            keep([&] {
                SkinScope skin(b, p, attach::OPTIC);
                // A model's top strap, ahead of its hammer.
                const OpticFit of = fitOptic(b, opticId, hgun ? 2.2 : 1.8, hgun ? 0.0 : -4.0, false, true);
                out.sight = B::v(0, of.aimH, -2.0);
                out.sightHeight = of.aimH * kCm;
            });
        }
        out.eject = B::v(1, 1, 6);
    } else {
        double slen = machine ? 20.0 : 18.2;
        double sz0 = -4.4 - p.slide;
        double sz1 = sz0 + slen + 1.4;
        b.box(-1.5, -3.2, -4, 1.5, -1.0, 12.5, frame);                                // dust cover / rail
        for (int k = 0; k < 3; k++) {
            b.box(-1.55, -2.4, 6 + k * 2.2, 1.55, -1.8, 7.0 + k * 2.2, kBlack);
        }
        b.box(-1.45, -1.0, sz0, 1.45, 3.6, sz1, slide);                               // slide
        b.box(-1.5, 1.8, sz0, 1.5, 3.62, sz1, B::tone(slide, 1.25));                  // lit top (just above the slide: no shared face)
        for (int k = 0; k < 6; k++) {
            b.box(1.46, -0.5, sz0 + 0.8 + k * 0.6, 1.5, 3.0, sz0 + 1.1 + k * 0.6, kBlack);       // rear serrations
            b.box(1.46, -0.5, sz1 - 4.8 + k * 0.6, 1.5, 3.0, sz1 - 4.5 + k * 0.6, kBlack);       // front serrations
        }
        b.box(1.46, 0.2, sz0 + 6.0, 1.52, 2.6, sz0 + 11.0, kBlack);                   // ejection port
        b.box(1.5, 0.5, sz0 + 6.8, 1.55, 1.2, sz0 + 9.2, RGBA(150, 118, 58));         // chambered case glints
        // The aim line is the front post's tip (4.7 cm over the bore); the rear sight is a
        // notch with a post's width of daylight either side of it.
        if (opticId == attach::NONE) {
            b.box(-1.0, 3.6, sz0 + 0.2, -0.4, 5.0, sz0 + 2.2, kBlack);                // rear sight, left
            b.box(0.4, 3.6, sz0 + 0.2, 1.0, 5.0, sz0 + 2.2, kBlack);                  // rear sight, right
        }
        b.box(-0.25, 3.6, sz1 - 1.6, 0.25, 4.7, sz1 - 0.6, kBlack);                   // front sight
        auto nightDots = [&] {
            b.box(-0.18, 4.25, sz1 - 1.66, 0.18, 4.65, sz1 - 1.3, RGBA(190, 255, 180));   // front dot, on the face you see
            if (opticId == attach::NONE) {
                b.box(-0.9, 4.2, sz0 + 0.14, -0.5, 4.8, sz0 + 0.5, RGBA(190, 255, 180));   // rear dots, proud of the back face
                b.box(0.5, 4.2, sz0 + 0.14, 0.9, 4.8, sz0 + 0.5, RGBA(190, 255, 180));
            }
        };
        if (hgun == nullptr || !hgun->sights) {
            keep(nightDots);   // (kept on a model-file pistol whose sights were not found in its parts)
        } else {
            nightDots();       // (built-in sights only: a model-file pistol gets its own, on its own sights, below)
        }
        if (machine) {
            for (int k = 0; k < 3; k++) {
                b.box(-0.9, 3.4, sz1 - 9 + k * 1.3, 0.9, 3.9, sz1 - 8.2 + k * 1.3, kBlack);       // compensator ports
            }
        }
        b.cyl(0, 0.9, sz1, 0, 0.9, sz1 + 1.4, 0.8, 0.8, 8, RGBA(14, 15, 18));         // barrel muzzle
        out.muzzle = B::v(0, 0.9, sz1 + 1.4 + p.slide);
        out.sight = B::v(0, 4.7, sz0);
        out.sightHeight = 0.047;
        if (opticId != attach::NONE) {
            keep([&] {
                SkinScope skin(b, p, attach::OPTIC);
                const OpticFit of = fitOptic(b, opticId, 3.6, sz0 + 2.0, false, true);
                out.sight = B::v(0, of.aimH, sz0 + 2.0);
                out.sightHeight = of.aimH * kCm;
            });
        }
        const size_t muzzleFrom = b.M.polys.size();   // compensator or can, kept on a model-file handgun
        if (comp) {
            b.cyl(0, 0.9, sz1 + 1.4 + p.slide - 1.0, 0, 0.9, sz1 + 4.0 + p.slide, 1.15, 1.15, 8, RGBA(18, 19, 22));
            for (int k = 0; k < 2; k++) {
                b.box(-0.3, 1.8, sz1 + 1.6 + p.slide + k * 1.0, 0.3, 2.3, sz1 + 2.2 + p.slide + k * 1.0, kBlack);
            }
            out.muzzle = B::v(0, 0.9, sz1 + 4.0 + p.slide);
        }
        out.eject = B::v(1.6, 1.6, sz0 + 8);
        if (const attachmodel::Part* can = p.suppressor ? fileAttach(attach::SUPPRESSOR) : nullptr) {
            SkinScope skin(b, p, attach::MUZZLE);
            const double z0 = sz1 - 1.0 + p.canOff * 30;
            addPart(b, *can, Mat3::rotZ(p.canSpin), 0, 0.9, z0);
            out.muzzle = B::v(0, 0.9, z0 + can->length + p.slide);   // as the built-in can
        } else if (p.suppressor) {
            SkinScope skin(b, p, attach::MUZZLE);
            // A can threaded onto the muzzle (sliding on or off with the fit animation).
            const double z0 = sz1 - 1.0 + p.canOff * 30;
            const double z1 = z0 + (machine ? 16.0 : 15.0);
            b.cyl(0, 0.9, z0, 0, 0.9, z1, 1.75, 1.75, 10, RGBA(52, 54, 62));
            b.cyl(0, 0.9, z0, 0, 0.9, z0 + 2.4, 1.95, 1.95, 10, RGBA(24, 25, 28));
            b.cyl(0, 0.9, z1 - 1.3, 0, 0.9, z1, 1.85, 1.85, 10, RGBA(18, 19, 22));
            for (int k = 0; k < 3; k++) {
                const double zz = z0 + 3.6 + k * 3.0;
                b.cyl(0, 0.9, zz, 0, 0.9, zz + 0.8, 1.82, 1.82, 10, RGBA(68, 70, 78));
            }
            out.muzzle = B::v(0, 0.9, z1 + p.slide);
        }
        kept.push_back({muzzleFrom, b.M.polys.size()});
    }

    // A safety lever on the slide, a bumper on the magazine and a rib along the slide top.
    if (!revolver) {
        b.cyl(-1.45, 2.3, sz0Detail(p, machine) + 4.2, -2.0, 2.3, sz0Detail(p, machine) + 4.2, 0.5, 0.5, 6, kMetalLight);
        b.box(-0.35, 3.55, sz0Detail(p, machine) + 3.0, 0.35, 3.8, sz0Detail(p, machine) + 17.0, RGBA(30, 31, 35));
    }
    // Fine detail: checkered grip panels, grip screw, backstrap and frame seams.
    for (int side = -1; side <= 1; side += 2) {
        const double x = side * 1.78;
        (void)x;
        const auto sc = gripAt(4.5, 0.0);
        b.cyl(side * 1.7, sc.first, sc.second, side * 1.95, sc.first, sc.second, 0.35, 0.35, 6, kMetalLight);     // grip screw
    }
    {
        const auto bk = gripAt(gripLen / 2 + 1.0, -2.9);
        b.boxR(0, bk.first, bk.second, 0.6, gripLen / 2 - 1.6, 0.1, -14, 0, 0, B::tone(frame, 1.5));               // backstrap
    }
    if (!revolver) {
        b.box(-1.55, -3.3, -4, -1.5, -3.15, 12.5, RGBA(10, 10, 12));                              // frame seam
        b.box(-1.5, -1.9, sz0Detail(p, machine) + 2.0, -1.55, -1.3, sz0Detail(p, machine) + 4.6, kMetalLight);   // slide stop
        b.box(-0.35, 2.2, sz0Detail(p, machine) - 0.5, 0.35, 3.2, sz0Detail(p, machine) + 0.1, kBlack);          // hammer spur
    }

    if (hgun) {
        // Swap the built-in body for the model's parts, keeping the attachments.
        std::vector<m3::Poly3> keepPolys;
        for (const auto& r : kept) {
            keepPolys.insert(keepPolys.end(), b.M.polys.begin() + static_cast<long>(r.first),
                             b.M.polys.begin() + static_cast<long>(r.second));
        }
        b.M.polys.clear();
        b.M.append(hgun->part[kFrame]);
        b.M.appendXf(hgun->part[kHTrigger], Mat3{}, B::v(0, 0, -0.45 * p.triggerPull));   // squeezed back on a shot
        b.M.appendXf(hgun->part[kSlide], Mat3{}, B::v(0, 0, -p.slide));
        if (opticId == attach::NONE) {
            b.M.appendXf(hgun->part[kRearSight], Mat3{}, B::v(0, 0, revolver ? 0.0 : -p.slide));
        }
        if (hgun->sights) {
            // Night-sight dots on the model's own sights (#410): the front one on the post's back face, the rear pair
            // either side of the notch, proud of its back face. They ride with the slide.
            const double dz = revolver ? 0.0 : -p.slide;
            const double ft = hgun->frontTop, fb = hgun->frontBack + (hgun->frontOnSlide ? dz : 0.0);
            const double rt = hgun->rearTop, rb = hgun->rearBack + dz;
            b.box(-0.18, ft - 0.45, fb - 0.36, 0.18, ft - 0.05, fb + 0.05, RGBA(190, 255, 180));
            if (opticId == attach::NONE) {
                const double c = hgun->rearHalf * 0.66, hw = std::min(0.2, hgun->rearHalf * 0.3);   // on the ears
                b.box(-c - hw, rt - 0.6, rb - 0.36, -c + hw, rt - 0.1, rb + 0.05, RGBA(190, 255, 180));
                b.box(c - hw, rt - 0.6, rb - 0.36, c + hw, rt - 0.1, rb + 0.05, RGBA(190, 255, 180));
            }
        }
        if (hgun->has[kHammer]) {
            // Cocks back about its pin.
            const Mat3 r = Mat3::rotX(p.hammer * 40.0 * kDeg);   // the spur goes back and down (tested)
            const V3 pin = B::v(0, hgun->hammerY, hgun->hammerZ);
            b.M.appendXf(hgun->part[kHammer], r, pin - r.mul(pin));
        }
        if (revolver) {
            // The cylinder swings out to the left on its crane for a reload, as the built-in one does.
            const RevolverReload rr = revolverReload(p);
            const Mat3 r = Mat3::rotZ(rr.swingAngle());
            const V3 pivot = B::v(RevolverReload::kPivotX, RevolverReload::kPivotY, 0);
            // First the turn of the cylinder about its own axis (a chamber a shot), then the swing out on the crane.
            const Mat3 spin = Mat3::rotZ(p.cylinderTurn);
            const V3 axis = B::v(0, hgun->cylY, 0);
            const V3 spinT = axis - spin.mul(axis);
            b.M.appendXf(hgun->part[kCylinder], r * spin, r.mul(spinT) + pivot - r.mul(pivot));
        } else {
            const size_t fileMag0 = b.M.polys.size();
            const int mk = extMag && hgun->has[kHMagExt] ? kHMagExt : kHMag;
            b.M.appendXf(hgun->part[mk], Mat3{}, B::v(0, -pd * std::cos(kLean), -pd * std::sin(kLean)));   // down the grip
            if (p.reload >= 0) {
                noteHeld(b.M, fileMag0, out);
            }
        }
        b.M.polys.insert(b.M.polys.end(), keepPolys.begin(), keepPolys.end());
    }

    // Hands: firing hand around the grip, support hand cupping it from below.
    const RGBA gl = p.glove;
    const RGBA sl = p.sleeve;
    if (p.firingHand) {
        gloveMesh(b, {0.55, -6.2, -4.4}, {0,1,0}, {1,0,0}, {0,0,1}, gl, 1);
        forearm(b, {}, -0.2, -9.0, -7.0, 4.4, -17.5, -30.0, 2.5, 3.4, sl, gl, 1);
    }
    const int sLayer = p.supportBehind ? -1 : 1;
    // Fitting the can: the support hand leaves the grip, reaches out and holds the can (it follows the can
    // as it slides on or off the barrel).
    double hdx = 0, hdy = 0, hdz = 0;
    if (!revolver && p.suppressor && p.supportBlend > 0) {
        const double slen = machine ? 20.0 : 18.2;
        const double sz1 = -4.4 - p.slide + slen + 1.4;
        const double canMid = sz1 - 1.0 + p.canOff * 30 + (machine ? 8.0 : 7.5);
        hdx = 1.1 * p.supportBlend;
        hdy = 8.7 * p.supportBlend;
        hdz = (canMid + 0.4) * p.supportBlend;
    }
    if (p.reload >= 0) {
        // The hand goes to the magazine well (cupping the grip bottom, then following the magazine out and in).
        const double h = revolver ? lerpStep(p.reload, 0.0, 0.18, 0, 1) * (1.0 - lerpStep(p.reload, 0.84, 1.0, 0, 1)) : mr.hand;
        if (revolver) {
            hdx = h * -2.9;
            hdy = h * 7.9;
            hdz = h * 7.4;
            // For each round: down to the belt for it, then up to the chamber with it, pinched in the fingers.
            const RevolverReload rr = revolverReload(p);
            const V3 base{-1.6, -11.4, -0.4}, cup = base + V3{-2.9, 7.9, 7.4};
            V3 palm = cup;
            if (rr.loading >= 0) {
                palm = revolverLoadPalm(rr, hgun, cup);
            } else if (rr.loaded > 0) {
                // The last round is in: from its chamber back to the cylinder, to swing it shut.
                RevolverReload last = rr;
                last.loading = rr.live + rr.loaded - 1;
                last.loaded = rr.loaded - 1;
                last.loadF = 1.0;
                const double to = p.shellTo, k = lerpStep(p.reload, to, to + (1 - to) * 0.3, 0, 1);
                const V3 from = revolverLoadPalm(last, hgun, cup);
                palm = from + (cup - from) * k;
            }
            hdx = h * (palm.x - base.x);
            hdy = h * (palm.y - base.y);
            hdz = h * (palm.z - base.z);
        } else {
            const auto tgt = gripAt(gripLen + 1.5 + pd, 0);
            hdx = h * 1.6;
            hdy = h * (tgt.first + 11.4 - 1.0);
            hdz = h * (tgt.second + 0.4);
        }
    }
    out.supportHand = B::v(-1.6 + hdx, -11.4 + hdy, -0.4 + hdz);
    b.oval(-1.6 + hdx, -11.4 + hdy, -0.4 + hdz, 3.0, 1.5, 2.9, gl, sLayer);
    gloveMesh(b, {-2.5 + hdx, -10.5 + hdy, 0.1 + hdz}, {0,0,-1}, {-1,0,0}, {0,1,0}, gl, sLayer);
    forearm(b, {}, -3.0 + hdx, -13.0 + hdy, -2.0 + hdz, -12.0, -22.0, -26.0, 2.5, 3.4, sl, gl, sLayer);
}

} // namespace

// How shiny each part is: blued steel and polymer catch a highlight, wood a softer one, gloves and sleeves hardly any.
void finish(m3::Model& m) {
    for (m3::Poly3& q : m.polys) {
        if (q.layer != 0) q.surface = 2; // fine grain on fabric and leather
        if (q.gloss > 0 || q.emissive) {
            continue;
        }
        const RGBA c = q.color;
        if (q.layer != 0) {   // hands and sleeves (layer -1 when drawn under an aimed gun)
            q.gloss = 0.06f;
        } else if (c.r > c.g + 25 && c.r > c.b + 40) {
            q.gloss = 0.2f;   // wood
        } else if (c.r + c.g + c.b > 330) {
            q.gloss = 0.7f;   // bright steel
        } else {
            q.gloss = 0.42f;
        }
    }
}

bool hasModelFiles(int weapon) {
    const loadout::GunStyle st = loadout::def(weapon).style;
    const bool hand = st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver || st == loadout::GunStyle::MachinePistol;
    // Whether the files exist, whatever the last build() asked for (a soldier's gun is built without them, and that
    // setting stays on this thread until the next build).
    const bool was = tFileModels;
    tFileModels = true;
    const bool has = hand ? handGun(weapon) != nullptr : customGun(weapon) != nullptr;
    tFileModels = was;
    return has;
}

void preload() {
    std::thread([] {
        for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
            const loadout::GunStyle st = loadout::def(w).style;
            if (st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver || st == loadout::GunStyle::MachinePistol) {
                handGun(w);
            } else {
                customGun(w);
            }
        }
        for (int k = 0; k < loadout::MELEE_COUNT; k++) {
            meleeModel(k);
        }
        for (int k = 0; k < loadout::UTIL_COUNT; k++) {
            grenadeModel(k);
        }
    }).detach();
}

Result build(const Params& p) {
    Result out;
    B b;
    tFileAttachments = p.fileAttachments;
    tFileModels = p.fileModels;
    const loadout::WeaponDef& wd = loadout::def(p.weapon);
    const bool pistol = wd.style == loadout::GunStyle::Pistol || wd.style == loadout::GunStyle::Revolver
            || wd.style == loadout::GunStyle::MachinePistol;
    if (pistol) {
        buildPistol(b, p, wd.style, out);
    } else {
        Spec s = specFor(p.weapon);
        if (const CustomGun* cg = customGun(p.weapon)) {
            // The model's own length, muzzle, sight line and handguard.
            s.butt = cg->butt;
            s.muzzleEnd = cg->muzzle;
            s.barrelEnd = cg->barrelEnd;
            s.handZ = cg->handZ;
            s.sightH = cg->aimH;
        }
        if (fitted(p, attach::OPTIC) == attach::IRON_SIGHTS) {
            s.optic = 1;   // open sights instead of the stock red dot or scope
        }
        out.adsDepth = wd.style == loadout::GunStyle::Sniper ? 0.38 : 0.30;   // an optic may move it
        buildLong(b, p, s, wd.style, out);
    }
    // Where the muzzle device is clicked: just above the barrel near its end (the fitted device moves the tip).
    out.muzzleSpot = out.muzzle + B::v(0, 3.4, -3.0);
    const size_t bodyEnd = std::min(b.bodyEnd, b.M.polys.size());
    out.model = std::move(b.M);
    if (p.supportBehind && (wd.style == loadout::GunStyle::Shotgun) && bodyEnd > 0 && bodyEnd != SIZE_MAX) {
        // Aiming down a shotgun's low rib the eye is just over the stock, which ran from under it to the receiver
        // and filled the lower half of the view: the stock behind the wrist is left out (the hands stay).
        const double cut = -12.0 * kCm;
        auto& polys = out.model.polys;
        // (only the body's own polygons: a magnifier slid back over the wrist keeps its eyepiece)
        polys.erase(std::remove_if(polys.begin(), polys.begin() + static_cast<std::ptrdiff_t>(bodyEnd), [&](const m3::Poly3& q) {
            if (q.layer != 0) {
                return false;
            }
            for (int k = 0; k < q.n; k++) {
                if (q.p[k].z >= cut) {
                    return false;
                }
            }
            return true;
        }), polys.begin() + static_cast<std::ptrdiff_t>(bodyEnd));
    }
    finish(out.model);
    return out;
}

} // namespace gunmodel

namespace gunmodel {

double magReloadDip(double t) {
    if (t < 0 || t >= 1) {
        return 0;
    }
    const double in = std::min(1.0, t / 0.2), out = std::min(1.0, (1 - t) / 0.16);
    const double d = std::min(in, out);
    return d * d * (3 - 2 * d);
}

m3::Xform tiltedPose(double pitch, double yaw, double roll, m3::V3 pos, const ReloadTilt& tilt) {
    using m3::Mat3;
    const Mat3 before = Mat3::rotZ(roll) * Mat3::rotY(yaw) * Mat3::rotX(pitch);
    m3::Xform x;
    x.r = Mat3::rotZ(roll + tilt.roll) * Mat3::rotY(yaw + tilt.yaw) * Mat3::rotX(pitch + tilt.pitch);
    // Keep the pivot where it was, then move.
    x.t = pos + before.mul(tilt.pivot) - x.r.mul(tilt.pivot) + tilt.move;
    return x;
}

ReloadTilt reloadTilt(int weapon, double dip) {
    ReloadTilt r;
    const loadout::GunStyle st = loadout::def(weapon).style;
    const bool handgun = st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver
            || st == loadout::GunStyle::MachinePistol;
    if (handgun) {
        r.move = {-0.04 * dip, 0.13 * dip, 0.08 * dip};
        r.pitch = 0.3 * dip;
        r.yaw = -0.7 * dip;
        r.roll = -0.2 * dip;
        r.pivot = {0.0, -0.06, -0.02};
    } else {
        // Swung round about the grip to show the left side, raised and pushed out so the magazine well and the
        // magazine below it are on screen.
        r.move = {-0.025 * dip, 0.16 * dip, 0.10 * dip};
        r.pitch = 0.25 * dip;
        r.yaw = -0.6 * dip;
        r.roll = -0.35 * dip;
        r.pivot = {0.0, -0.05, -0.12};
    }
    return r;
}

ReloadTilt inspectTilt(int weapon, double t) {
    ReloadTilt r;
    if (t <= 0 || t >= 1) {
        return r;
    }
    auto ss = [](double a, double b, double x) {
        x = std::max(0.0, std::min(1.0, (x - a) / (b - a)));
        return x * x * (3 - 2 * x);
    };
    const double up = ss(0.0, 0.16, t) * (1.0 - ss(0.88, 1.0, t));   // brought up and in, then lowered
    const double u = std::max(0.0, std::min(1.0, (t - 0.16) / 0.72));
    const double turn = std::sin(u * 2.0 * 3.14159265358979);                         // left side, back through the middle, right side
    const loadout::GunStyle st = loadout::def(weapon).style;
    const bool handgun = st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver
            || st == loadout::GunStyle::MachinePistol;
    r.move = {-0.05 * up, 0.075 * up, handgun ? 0.07 * up : 0.12 * up};
    r.pitch = 0.2 * up - 0.12 * std::fabs(turn) * up;
    r.yaw = -1.05 * turn * up;
    r.roll = 0.16 * turn * up;
    r.pivot = handgun ? m3::V3{0.0, -0.06, -0.02} : m3::V3{0.0, -0.05, -0.12};
    return r;
}

Pose hipPose(int weapon) {
    switch (loadout::def(weapon).style) {
        case loadout::GunStyle::Pistol:
        case loadout::GunStyle::Revolver:
        case loadout::GunStyle::MachinePistol:
            return {{0.085, -0.125, 0.40}, -0.05, 0.0};
        case loadout::GunStyle::Smg:
            return {{0.12, -0.15, 0.40}, -0.07, -0.02};
        case loadout::GunStyle::Shotgun:
        case loadout::GunStyle::Lmg:
            return {{0.12, -0.16, 0.42}, -0.07, -0.03};
        case loadout::GunStyle::Sniper:
            return {{0.12, -0.165, 0.44}, -0.07, -0.03};
        default:
            return {{0.12, -0.155, 0.42}, -0.065, -0.03};
    }
}

// Aimed: the sight picture sits on the view axis, a little way from the eye.
Pose adsPose(int weapon, const Result& gun) {
    (void)weapon;
    // Cheek down on the stock: the eye is closer to the sights than the model's nominal sight distance, so the
    // receiver, rails and stock fill more of the picture around the sight line.
    return {{0.0, -gun.sightHeight, gun.adsDepth * kEyeCloser}, 0.0, 0.0};
}

} // namespace gunmodel

namespace gunmodel {

namespace {

// A one-piece model file: the first .glb / .gltf in dir, cut down to a budget, mirrored into the game's axes (metres).
std::unique_ptr<m3::Model> loadFileModel(const std::string& dir, RGBA fallback) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (std::getenv("FPS_MODELS") && std::string(std::getenv("FPS_MODELS")) == "off") {
        return nullptr;
    }
    if (!fs::is_directory(dir, ec)) {
        return nullptr;
    }
    std::vector<gltf::Tri> tris;
    if (!gltf::loadFirstInFolder(dir, tris)) {
        return nullptr;
    }
    gltf::simplify(tris, kGunPartTriangles);
    auto m = std::make_unique<m3::Model>();
    trisToModel(tris, fallback, [](m3::V3 q) { return m3::V3{-q.x, q.y, q.z}; }, *m);
    for (m3::Poly3& q : m->polys) {
        q.gloss = 0.3f;
    }
    if (m->polys.empty()) {
        return nullptr;
    }
    return m;
}

const char* kMeleeFolder[loadout::MELEE_COUNT] = {"knife", "machete", "crowbar", "tomahawk"};
const char* kGrenadeFolder[loadout::UTIL_COUNT] = {"frag", "flashbang", "decoy", "smoke", "breach"};

} // namespace

// Where a one-piece model's folder is: with FPS_MODELS=<dir>, <dir>/<sub>/<name> when that folder exists (the guns
// read <dir>/<gun>), otherwise assets/models/<sub>/<name>.
std::string onePieceDir(const char* sub, const char* name) {
    if (const char* env = std::getenv("FPS_MODELS")) {
        const std::string mine = std::string(env) + "/" + sub + "/" + name;
        std::error_code ec;
        if (std::string(env) != "off" && std::filesystem::is_directory(mine, ec)) {
            return mine;
        }
    }
    return std::string("assets/models/") + sub + "/" + name;
}

std::string meleeModelDir(int kind) {
    return kind >= 0 && kind < loadout::MELEE_COUNT ? onePieceDir("melee", kMeleeFolder[kind]) : std::string();
}

std::string grenadeModelDir(int kind) {
    return kind >= 0 && kind < loadout::UTIL_COUNT ? onePieceDir("grenades", kGrenadeFolder[kind]) : std::string();
}

const m3::Model* meleeModel(int kind) {
    if (kind < 0 || kind >= loadout::MELEE_COUNT) {
        return nullptr;
    }
    static std::once_flag once[loadout::MELEE_COUNT];
    static m3::Model* models[loadout::MELEE_COUNT] = {};
    std::call_once(once[kind], [&]() {
        models[kind] = loadFileModel(meleeModelDir(kind), RGBA(168, 174, 184)).release();
    });
    return models[kind];
}

const m3::Model* grenadeModel(int kind) {
    if (kind < 0 || kind >= loadout::UTIL_COUNT) {
        return nullptr;
    }
    static std::once_flag once[loadout::UTIL_COUNT];
    static m3::Model* models[loadout::UTIL_COUNT] = {};
    std::call_once(once[kind], [&]() {
        models[kind] = loadFileModel(grenadeModelDir(kind), RGBA(72, 80, 56)).release();
    });
    return models[kind];
}

double grenadeRadius(int kind) {
    if (kind < 0 || kind >= loadout::UTIL_COUNT) {
        return 0.03;
    }
    static std::once_flag once[loadout::UTIL_COUNT];
    static double radius[loadout::UTIL_COUNT] = {};
    std::call_once(once[kind], [&]() {
        double r = 0.03;
        if (const m3::Model* m = grenadeModel(kind)) {
            for (const m3::Poly3& q : m->polys) {
                for (int c = 0; c < q.n; c++) {
                    r = std::max(r, m3::length(q.p[c]));
                }
            }
        }
        radius[kind] = r;
    });
    return radius[kind];
}

bool rasterGrenade(int kind, double cx, double cy, double r, double roll, double lit, int screenW, int screenH,
                   const GrenadeInWorld* world, m3::RasterOut& out, m3::V3* lightScreen) {
    const m3::Model* gm = grenadeModel(kind);
    if (gm == nullptr) {
        return false;
    }
    // The model, turned by the roll and tipped toward the viewer, filling the sprite's size.
    m3::Camera cam;
    cam.cx = cx;
    cam.cy = cy;
    const double depth = cam.f * grenadeRadius(kind) / std::max(1.0, r * 1.25);
    m3::Xform xf;
    xf.r = m3::Mat3::rotZ(roll) * m3::Mat3::rotX(-0.35) * m3::Mat3::rotY(0.6);
    xf.t = {0, 0, depth};
    if (lightScreen) {
        // Local coordinates in metres from the grenade assets: the decoy LED is beside its grille.
        const m3::V3 anchor = kind == loadout::UTIL_DECOY ? m3::V3{0, 0.021, -0.026}
                            : m3::V3{0, (kind == loadout::UTIL_FLASH ? 0.062 : 0.044), 0};
        *lightScreen = m3::project(xf.apply(anchor), cam);
    }
    m3::Light light;
    if (world != nullptr && world->hasLight) {
        light = world->light;   // sun, lamps and flashlight where it lies, in colour (#534)
    } else {
        light.brightness = std::clamp(lit, 0.25, 1.1);   // lit like a soldier standing there (it was always daylight)
    }
    light.perPixel = r > 12;
    // In the world its picture's depths scale to the grenade's own camera depth, so scenery nearer than any part of
    // it (a crate edge, a door frame) hides that part.
    const float* scene = world != nullptr && world->depth > 0 ? world->sceneDepth : nullptr;
    const double scale = scene != nullptr ? world->depth / depth : 1.0;
    if (!m3::rasterize(*gm, xf, cam, light, screenW, screenH, scene, scale, out)) {
        return false;
    }
    if (world != nullptr && world->haze > 0) {
        m3::fogPixels(out.rgba, world->haze, world->fog.r, world->fog.g, world->fog.b);
    }
    for (uint32_t px : out.rgba) {
        if ((px >> 24) != 0) return true;
    }
    return false;   // all of it behind scenery
}

m3::Model buildThrowHand(RGBA glove, RGBA sleeve) {
    B b;
    gloveMesh(b, {0,0,0}, {1,0,0}, {0,0,-1}, {0,1,0}, glove, 1, .58);
    forearm(b, {}, 1.7, -3.1, 0, 18, -29, -12, 2.5, 3.5, sleeve, glove, 1);
    finish(b.M);
    return std::move(b.M);
}

m3::Model buildMelee(int kind, RGBA glove, RGBA sleeve) {
    B b;
    const RGBA steel(168, 174, 184), steelDark(104, 110, 120), grip(28, 29, 33);
    if (const m3::Model* file = meleeModel(kind)) {
        b.M.append(*file);   // the model file replaces the built-in weapon; the hand and sleeve are added below
        kind = -1;
    }
    switch (kind) {
        case -1:
            break;
        case loadout::KNIFE:
            b.box(-1.1, -1.5, -9, 1.1, 1.5, 0, grip);
            for (int k = 0; k < 4; k++) {
                b.box(-1.15, -1.55, -8 + k * 2.0, 1.15, 1.55, -7.3 + k * 2.0, RGBA(48, 50, 56));
            }
            b.box(-2.2, -2.3, 0, 2.2, 2.3, 1.0, steelDark);
            b.box(-0.45, -1.6, 1.0, 0.45, 1.6, 13.0, steel);
            b.box(-0.4, -0.9, 13.0, 0.4, 1.6, 16.5, steel);
            b.box(-0.5, 1.4, 1.0, 0.5, 1.7, 13.0, RGBA(205, 210, 220));            // the edge-lit spine
            break;
        case loadout::MACHETE:
            b.box(-1.2, -1.6, -11, 1.2, 1.6, 0, RGBA(70, 46, 28));
            b.box(-1.3, -1.7, -11.4, 1.3, 1.7, -10.6, grip);
            b.box(-0.45, -2.9, 0.4, 0.45, 2.9, 38, steel);
            b.box(-0.4, -1.8, 38, 0.4, 3.2, 44, steel);                          // clipped point
            b.box(-0.5, 2.7, 0.4, 0.5, 3.1, 38, RGBA(205, 210, 220));
            break;
        case loadout::CROWBAR:
            b.cyl(0, 0, -12, 0, 0, 40, 1.1, 1.1, 8, RGBA(150, 36, 32));
            b.cyl(0, 0, 10, 0, 0, 14, 1.15, 1.15, 8, RGBA(30, 30, 34));
            b.boxR(0, 0.6, -12.6, 1.5, 1.0, 0.8, 0, 0, 0, steelDark);              // chisel end
            b.boxR(0, 1.5, 41, 0.9, 1.0, 3.2, -35, 0, 0, RGBA(150, 36, 32));         // the hook
            b.boxR(0, 4.4, 45, 0.9, 0.9, 3.0, -75, 0, 0, RGBA(150, 36, 32));
            b.box(-0.35, 2.3, 44.5, 0.35, 5.2, 46.5, RGBA(28, 28, 32));                // the claw slot
            break;
        default:   // tomahawk
            b.cyl(0, 0, -9, 0, 0, 30, 1.2, 1.2, 8, RGBA(120, 78, 44));
            b.box(-0.7, -2.0, 24, 0.7, 7.5, 31, steel);                                // head
            b.box(-0.6, 5.5, 31, 0.6, 7.3, 36.5, steel);                               // the cutting edge
            b.box(-0.6, -3.0, 24, 0.6, -1.0, 29, steelDark);                           // back spike
            b.box(-1.3, -1.3, -9.6, 1.3, 1.3, -8.4, grip);
            break;
    }
    // The gloved hand round the grip and a sleeve running back toward the shoulder.
    gloveMesh(b, {0, 0, -4.2}, {1,0,0}, {0,1,0}, {0,0,1}, glove, 1);
    forearm(b, {}, 0.2, -1.6, -8.5, 3.4, -11.0, -32.0, 2.5, 3.4, sleeve, glove, 1);
    m3::Model m = std::move(b.M);
    finish(m);
    return m;
}

int specMagKind(int weapon) { return specFor(weapon).mag; }

bool magCheckShows(const Params& p) {
    const loadout::GunStyle st = loadout::def(p.weapon).style;
    if (st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver || st == loadout::GunStyle::MachinePistol) {
        return true;
    }
    if (loadout::traits(p.weapon).action == loadout::Action::Bolt) {
        return true;   // the bolt opens on the top round (#23)
    }
    const int kind = specFor(p.weapon).mag;
    if (kind == 3 || kind == 5) {
        return false;
    }
    if (const CustomGun* cg = customGun(p.weapon)) {
        if (fitted(p, attach::MAG) == attach::DRUM_MAG || !cg->hasMag || cg->magProfile.size() <= 4) {
            return false;
        }
    }
    return true;
}

} // namespace gunmodel
