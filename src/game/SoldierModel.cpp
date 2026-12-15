#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "core/Cosmetics.h"
#include "game/Game.h"
#include "gfx/GunModels.h"

using m3::Mat3;
using m3::Model;
using m3::V3;

namespace {

constexpr double kPi = 3.14159265358979323846;
std::string facePath;
std::vector<m3::Poly3> facePolys;
bool faceAttempted = false;

bool appendRealFace(Model& model, RGBA color) {
    if (!faceAttempted) {
        faceAttempted = true;
        std::ifstream f(facePath, std::ios::binary);
        char magic[4] = {};
        uint32_t version = 0, count = 0;
        if (f.read(magic, 4) && std::string(magic, 4) == "MHHD" &&
            f.read(reinterpret_cast<char*>(&version), 4) &&
            f.read(reinterpret_cast<char*>(&count), 4) && version == 1 && count > 0 && count < 20000) {
            facePolys.reserve(count);
            for (uint32_t i = 0; i < count; i++) {
                float values[18];
                if (!f.read(reinterpret_cast<char*>(values), sizeof(values))) {
                    facePolys.clear();
                    break;
                }
                m3::Poly3 p;
                p.n = 3;
                p.smooth = true;
                for (int k = 0; k < 3; k++) {
                    const float* v = values + k * 6;
                    p.p[k] = {v[0], v[1], v[2]};
                    p.vn[k] = m3::normalized({v[3], v[4], v[5]});
                }
                p.normal = m3::normalized(m3::cross(p.p[1] - p.p[0], p.p[2] - p.p[0]));
                facePolys.push_back(p);
            }
        }
    }
    if (facePolys.empty()) return false;
    const size_t base = model.polys.size();
    model.polys.insert(model.polys.end(), facePolys.begin(), facePolys.end());
    for (size_t i = base; i < model.polys.size(); i++) model.polys[i].color = color;
    return true;
}

RGBA scaled(RGBA c, double k) {
    return RGBA(static_cast<int>(c.r * k), static_cast<int>(c.g * k), static_cast<int>(c.b * k), c.a);
}

RGBA mix(RGBA a, RGBA b, double t) {
    return RGBA(static_cast<int>(a.r + (b.r - a.r) * t), static_cast<int>(a.g + (b.g - a.g) * t),
                static_cast<int>(a.b + (b.b - a.b) * t), a.a);
}

double lerp(double a, double b, double t) { return a + (b - a) * t; }

// How many times the sides of every round part: far 1, middle 2, close up 6.
int lodSides(int detail) { return detail >= 2 ? 6 : detail >= 1 ? 2 : 1; }
V3 lerp(V3 a, V3 b, double t) { return a + (b - a) * t; }

// Elbow or knee of a two-bone limb reaching from root toward target, bent toward pole. *end is where the limb
// actually gets to (the target, or as far as it reaches).
V3 bend(V3 root, V3 target, double l1, double l2, V3 pole, V3* end) {
    const V3 d = target - root;
    const double reach = std::max(1e-4, std::min(m3::length(d), (l1 + l2) * 0.999));
    const V3 dir = m3::normalized(d);
    *end = root + dir * reach;
    const double along = (l1 * l1 - l2 * l2 + reach * reach) / (2 * reach);
    const double h = std::sqrt(std::max(0.0, l1 * l1 - along * along));
    const V3 perp = m3::normalized(pole - dir * m3::dot(pole, dir));
    return root + dir * along + perp * h;
}

// Clothing: the pattern goes on every part made while it is set.
void cloth(Model& m, RGBA base, bool camo) {
    m.pattern = camo ? 1 : 0;
    m.patternA = scaled(base, 0.68);
    m.patternB = mix(base, RGBA(178, 160, 120), 0.38);
}

void plain(Model& m) { m.pattern = 0; }

// One cross-section of a limb, t along its bone (0 at the root end, 1 at the far end): the half width across the
// joint's hinge, and the half depth toward the outside of the bend (knee cap, elbow point) and toward the inside.
struct LimbStation {
    double t, side, out, in;
};

// Thigh, shin: the thigh narrows to the knee, the calf bulges behind the shin, the ankle is slim.
constexpr LimbStation kThigh[] = {{0.0, 0.056, 0.056, 0.054}, {0.35, 0.058, 0.06, 0.055}, {0.75, 0.05, 0.05, 0.046},
                                  {1.0, 0.044, 0.045, 0.04}};
constexpr LimbStation kShin[] = {{0.0, 0.044, 0.045, 0.04}, {0.3, 0.042, 0.036, 0.05}, {0.62, 0.036, 0.031, 0.04},
                                 {1.0, 0.031, 0.03, 0.03}};
// Upper arm, forearm: a shoulder cap, the biceps on the inside of the bend, the forearm swelling below the elbow
// and flattening to the wrist.
constexpr LimbStation kUpperArm[] = {{0.0, 0.041, 0.042, 0.041}, {0.25, 0.04, 0.039, 0.04}, {0.58, 0.035, 0.034, 0.04},
                                     {1.0, 0.031, 0.033, 0.029}};
constexpr LimbStation kForearm[] = {{0.0, 0.031, 0.033, 0.029}, {0.3, 0.035, 0.033, 0.032}, {1.0, 0.028, 0.022, 0.022}};

LimbStation limbAt(const LimbStation* s, int n, double t) {
    for (int i = 1; i < n; i++) {
        if (t <= s[i].t || i == n - 1) {
            const double k = std::max(0.0, std::min(1.0, (t - s[i - 1].t) / std::max(1e-9, s[i].t - s[i - 1].t)));
            return {t, lerp(s[i - 1].side, s[i].side, k), lerp(s[i - 1].out, s[i].out, k), lerp(s[i - 1].in, s[i].in, k)};
        }
    }
    return s[0];
}

// A two-bone limb as one closed, smoothly shaded mesh: rings of points shaped by the stations, lofted from root to
// joint to end. Both bones share the ring at the joint (turned halfway between them), so the knee or elbow bends
// without a seam or gap; the two ends are shallow domes. Distance drops rings and points: far 6 points by 3 rings
// per bone (36 faces), middle 8 by 4 (64), close 12 by 7 (168). bendHint: where the joint points when the limb is
// straight (knees forward, elbows toward the pole).
void limb(Model& m, V3 root, V3 joint, V3 end, V3 bendHint, const LimbStation* upper, int nUpper, const LimbStation* lower,
          int nLower, int detail, RGBA c) {
    const int sides = detail >= 2 ? 12 : detail >= 1 ? 8 : 6;
    static const double kFar[] = {0, 0.5, 1}, kMid[] = {0, 0.35, 0.7, 1}, kClose[] = {0, 0.15, 0.35, 0.55, 0.75, 0.88, 1};
    const double* ts = detail >= 2 ? kClose : detail >= 1 ? kMid : kFar;
    const int nt = detail >= 2 ? 7 : detail >= 1 ? 4 : 3;
    const V3 d1 = m3::normalized(joint - root), d2 = m3::normalized(end - joint);
    // The bend's outside: thigh minus shin direction, nudged by the hint so a straight limb still has a front.
    const V3 bendOut = d1 - d2 + m3::normalized(bendHint) * 0.15;
    struct Ring {
        V3 p[12], n[12];
    };
    auto ring = [&](V3 centre, V3 axis, const LimbStation& st) {
        V3 front = bendOut - axis * m3::dot(bendOut, axis);
        if (m3::length(front) < 1e-6) {
            front = m3::cross(axis, std::fabs(axis.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0});
        }
        front = m3::normalized(front);
        const V3 across = m3::cross(axis, front);
        Ring r;
        for (int i = 0; i < sides; i++) {
            const double a = 2 * kPi * i / sides, ca = std::cos(a), sa = std::sin(a);
            const double rf = ca >= 0 ? st.out : st.in;
            r.p[i] = centre + front * (ca * rf) + across * (sa * st.side);
            r.n[i] = m3::normalized(front * (ca / rf) + across * (sa / st.side));
        }
        return r;
    };
    std::vector<Ring> rings;
    std::vector<V3> centres;
    for (int k = 0; k < nt - 1; k++) {   // the upper bone, up to the joint
        centres.push_back(lerp(root, joint, ts[k]));
        rings.push_back(ring(centres.back(), d1, limbAt(upper, nUpper, ts[k])));
    }
    V3 jointAxis = m3::normalized(d1 + d2);
    if (m3::length(jointAxis) < 0.5) {
        jointAxis = d1;   // folded right back on itself
    }
    centres.push_back(joint);
    rings.push_back(ring(joint, jointAxis, limbAt(upper, nUpper, 1.0)));
    for (int k = 1; k < nt; k++) {   // the lower bone, from the joint on
        centres.push_back(lerp(joint, end, ts[k]));
        rings.push_back(ring(centres.back(), d2, limbAt(lower, nLower, ts[k])));
    }
    for (size_t k = 0; k + 1 < rings.size(); k++) {
        for (int i = 0; i < sides; i++) {
            const int j = (i + 1) % sides;
            const V3 p[4] = {rings[k].p[i], rings[k].p[j], rings[k + 1].p[j], rings[k + 1].p[i]};
            const V3 n[4] = {rings[k].n[i], rings[k].n[j], rings[k + 1].n[j], rings[k + 1].n[i]};
            m.face(4, p, n, c);
        }
    }
    // Domed ends: a fan to a point a little beyond each end.
    for (int e = 0; e < 2; e++) {
        const Ring& r = e == 0 ? rings.front() : rings.back();
        const V3 axis = e == 0 ? d1 * -1.0 : d2;
        const LimbStation st = e == 0 ? limbAt(upper, nUpper, 0.0) : limbAt(lower, nLower, 1.0);
        const V3 tip = (e == 0 ? centres.front() : centres.back()) + axis * (0.4 * std::min(st.side, std::min(st.out, st.in)));
        for (int i = 0; i < sides; i++) {
            const int j = (i + 1) % sides;
            // The rings turn counter-clockwise about the bone, so the root's dome takes its corners the other way.
            const int a = e == 0 ? j : i, b = e == 0 ? i : j;
            const V3 p[3] = {tip, r.p[a], r.p[b]};
            const V3 n[3] = {axis, m3::normalized(r.n[a] + axis), m3::normalized(r.n[b] + axis)};
            m.face(3, p, n, c);
        }
    }
}

template <size_t A, size_t B>
void limb(Model& m, V3 root, V3 joint, V3 end, V3 bendHint, const LimbStation (&upper)[A], const LimbStation (&lower)[B],
          int detail, RGBA c) {
    limb(m, root, joint, end, bendHint, upper, static_cast<int>(A), lower, static_cast<int>(B), detail, c);
}

// A trouser leg from hip to knee to ankle, in the uniform's pattern.
void trouserLeg(Model& body, RGBA pants, bool camo, const V3& hip, const V3& knee, const V3& foot, V3 kneeHint, int detail) {
    cloth(body, pants, camo);
    limb(body, hip, knee, foot, kneeHint, kThigh, kShin, detail, pants);
    plain(body);
}

// A sleeved arm from shoulder to elbow to wrist, in the uniform's pattern.
void sleeve(Model& m, RGBA uniform, bool camo, const V3& shoulder, const V3& elbow, const V3& hand, V3 elbowHint, int detail) {
    cloth(m, uniform, camo);
    limb(m, shoulder, elbow, hand, elbowHint, kUpperArm, kForearm, detail, uniform);
    plain(m);
}

// The first-person M4, every part of it, shrunk into the soldier's rifle frame (built once).
const Model& fullRifle() {
    static const Model m = [] {
        gunmodel::Params gp;
        gp.weapon = loadout::M4;
        gp.firingHand = false;
        gp.fileAttachments = false;   // the built-in red dot: a file model is far too many triangles at this size
        gp.fileModels = false;        // and the built-in rifle, for the same reason (the generated M4 is ~6,000)
        const gunmodel::Result g = gunmodel::build(gp);
        Model parts;
        double zMin = 1e9, zMax = -1e9;
        for (const m3::Poly3& q : g.model.polys) {
            if (q.layer != 0) {
                continue;   // the hands
            }
            parts.polys.push_back(q);
            for (int i = 0; i < q.n; i++) {
                zMin = std::min(zMin, q.p[i].z);
                zMax = std::max(zMax, q.p[i].z);
            }
        }
        const double k = 0.575 / std::max(0.1, zMax - zMin);
        Model out;
        out.appendXf(parts, Mat3::scale(k, k, k), {0, 0, -zMin * k});
        return out;
    }();
    return m;
}

// A muzzle flash at distance z along the barrel.
void muzzleFlash(Model& r, double z) {
    const RGBA outer(255, 176, 60, 200), core(255, 246, 210, 245);
    r.quad({-0.05, 0, z}, {0.05, 0, z}, {0.02, 0, z + 0.105}, {-0.02, 0, z + 0.105}, outer, 0, true, true);
    r.quad({0, -0.05, z}, {0, 0.05, z}, {0, 0.02, z + 0.105}, {0, -0.02, z + 0.105}, outer, 0, true, true);
    r.quad({-0.02, -0.02, z + 0.005}, {0.02, -0.02, z + 0.005}, {0.02, 0.02, z + 0.005}, {-0.02, 0.02, z + 0.005}, core, 0, true, true);
}

// A belt-fed machine gun (the machine gunner's): heavy receiver, ammo box on the left, perforated barrel shroud,
// carry handle and a folded bipod. Same frame as the rifle; grip and handguard where the hands expect them.
Model buildMachineGun(bool muzzle) {
    Model r;
    const RGBA gun(28, 29, 32), gunLight(60, 62, 66), box(70, 78, 52), belt(176, 140, 64);
    r.box({-0.016, -0.046, 0.0}, {0.016, 0.016, 0.13}, gun);                       // stock
    r.box({-0.024, -0.026, 0.12}, {0.024, 0.034, 0.32}, gun);                      // receiver
    r.boxRot({0, -0.05, 0.165}, {0.011, 0.03, 0.013}, Mat3::rotX(-0.35), gun);     // pistol grip
    r.box({-0.074, -0.082, 0.18}, {-0.026, -0.008, 0.27}, box);                     // ammo box
    r.box({-0.03, -0.012, 0.2}, {-0.022, 0.02, 0.25}, belt);                       // belt into the feed tray
    r.box({-0.02, -0.024, 0.29}, {0.02, 0.022, 0.42}, gunLight);                   // handguard
    r.cylinder({0, 0, 0.42}, {0, 0, 0.62}, 0.014, 0.014, 8, gun);                  // barrel shroud
    r.cylinder({0, 0, 0.62}, {0, 0, 0.7}, 0.009, 0.009, 6, gun);                   // barrel
    r.box({-0.006, 0.034, 0.17}, {0.006, 0.062, 0.3}, gun);                        // carry handle
    r.cylinder({0.0, -0.014, 0.6}, {0.034, -0.03, 0.42}, 0.004, 0.004, 4, gunLight);    // bipod legs, folded
    r.cylinder({0.0, -0.014, 0.6}, {-0.034, -0.03, 0.42}, 0.004, 0.004, 4, gunLight);
    if (muzzle) {
        muzzleFlash(r, 0.7);
    }
    return r;
}

// A bolt-action sniper rifle (the sniper's): long thin barrel, a big scope with a bright objective lens, cheek pad.
Model buildSniperRifle(bool muzzle) {
    Model r;
    const RGBA stock(66, 74, 50), gun(26, 27, 30), scope(16, 17, 19), lens(150, 200, 230);
    r.box({-0.015, -0.05, 0.0}, {0.015, 0.014, 0.16}, stock);                      // stock
    r.box({-0.016, 0.014, 0.04}, {0.016, 0.03, 0.13}, stock);                      // cheek pad
    r.box({-0.017, -0.026, 0.16}, {0.017, 0.022, 0.42}, stock);                    // fore-end
    r.boxRot({0, -0.05, 0.18}, {0.011, 0.03, 0.013}, Mat3::rotX(-0.35), stock);    // grip
    r.box({-0.012, -0.004, 0.17}, {0.012, 0.026, 0.3}, gun);                       // action
    r.box({0.012, 0.01, 0.22}, {0.034, 0.016, 0.228}, gun);                        // bolt handle
    r.cylinder({0, 0.006, 0.3}, {0, 0.006, 0.76}, 0.007, 0.006, 6, gun);           // barrel
    r.cylinder({0, 0.006, 0.76}, {0, 0.006, 0.8}, 0.011, 0.011, 6, gun);           // muzzle brake
    r.cylinder({0, 0.058, 0.13}, {0, 0.058, 0.36}, 0.016, 0.016, 8, scope);        // scope tube
    r.cylinder({0, 0.058, 0.33}, {0, 0.058, 0.4}, 0.016, 0.024, 8, scope);         // objective bell
    r.cylinder({0, 0.058, 0.4}, {0, 0.058, 0.402}, 0.021, 0.021, 8, lens);         // the lens that glints
    r.box({-0.006, 0.026, 0.2}, {0.006, 0.044, 0.29}, scope);                      // scope mounts
    if (muzzle) {
        muzzleFlash(r, 0.8);
    }
    return r;
}

// The rifle in its own frame: butt at the origin, barrel along +z, top up.
Model buildRifle(bool muzzle, int detail, int kind = 0) {
    if (kind == 1) {
        return buildMachineGun(muzzle);
    }
    if (kind == 2) {
        return buildSniperRifle(muzzle);
    }
    Model r;
    if (detail >= 2) {
        r = fullRifle();
    }
    const RGBA gun(30, 31, 35), gunLight(62, 64, 70), furniture(54, 52, 46), optic(18, 20, 22);
    if (detail < 2) {
    r.box({-0.014, -0.042, 0.0}, {0.014, 0.012, 0.12}, gun);                      // stock
    r.box({-0.016, -0.02, 0.12}, {0.016, 0.024, 0.29}, gun);                      // receiver
    r.boxRot({0, -0.047, 0.165}, {0.011, 0.03, 0.013}, Mat3::rotX(-0.35), gun);   // pistol grip
    r.boxRot({0, -0.068, 0.235}, {0.011, 0.046, 0.019}, Mat3::rotX(0.18), gun);   // magazine
    r.box({-0.019, -0.022, 0.29}, {0.019, 0.021, 0.45}, furniture);               // handguard
    r.box({-0.009, 0.021, 0.13}, {0.009, 0.028, 0.44}, gunLight);                 // top rail
    r.box({-0.013, 0.028, 0.165}, {0.013, 0.055, 0.235}, optic);                  // optic
    r.cylinder({0, 0, 0.45}, {0, 0, 0.545}, 0.0075, 0.0075, 6, gun);              // barrel
    r.cylinder({0, 0, 0.535}, {0, 0, 0.575}, 0.011, 0.011, 6, gun);               // flash hider
    }
    if (muzzle) {
        muzzleFlash(r, 0.575);
    }
    return r;
}

// Every soldier of a weapon type carries the same rifle model; only its pose transform changes. Memoise the built
// model per exactly what buildRifle reads (muzzle flash, detail, kind). At most 2 * 3 * 3 entries exist, but the map
// is cleared past kRifleCacheMax anyway so a stray kind value cannot grow it without bound.
constexpr size_t kRifleCacheMax = 32;
struct RifleCache {
    std::map<int, Model> models;
    int builds = 0;
};
RifleCache& rifleCache() {
    thread_local RifleCache c;
    return c;
}
const Model& buildRifleCached(bool muzzle, int detail, int kind) {
    RifleCache& c = rifleCache();
    const int key = (kind * 8 + std::clamp(detail, 0, 3)) * 2 + (muzzle ? 1 : 0);
    auto it = c.models.find(key);
    if (it != c.models.end()) return it->second;
    if (c.models.size() >= kRifleCacheMax) c.models.clear();
    ++c.builds;
    return c.models.emplace(key, buildRifle(muzzle, detail, kind)).first->second;
}

// The head in its own frame (origin at the centre of the skull), with face gear and headgear.
Model buildHead(const SoldierLook& lk, int detail) {
    Model h;
    h.detail = lodSides(detail);
    h.bevel = detail >= 2 ? 0.004 : 0.0;
    const RGBA skin = lk.skin;
    const RGBA wrap = lk.face == 1 ? lk.gear : skin;   // balaclava
    // At inspection distance the cropped MHHD surface exposes its open
    // jaw and overlaps the visor. Use a closed skull and jaw with a known
    // brow depth so the eyewear can wrap around them without intersections.
    const bool realFace = detail == 1 && lk.face != 1 && appendRealFace(h, skin);
    if (!realFace) {
        const int sides = detail >= 2 ? 20 : 10;
        h.ellipsoid({0, 0.003, -0.004}, {0.056, 0.068, 0.064}, sides, sides / 2, wrap);
        h.ellipsoid({0, -0.026, 0.012}, {0.049, 0.045, 0.046}, sides, sides / 2, wrap);
        if (lk.face != 1 && lk.face != 2) {
            h.ellipsoid({0, -0.017, 0.057}, {0.009, 0.019, 0.011}, 10, 6, scaled(skin, 0.96));
            h.ellipsoid({0, -0.029, 0.061}, {0.011, 0.007, 0.011}, 10, 6, scaled(skin, 0.91));
            h.ellipsoid({0, -0.044, 0.054}, {0.016, 0.0025, 0.003}, 12, 4, scaled(skin, 0.63));
        }
    }
    if (lk.face == 1) {
        h.ellipsoid({0, -0.006, 0.047}, {0.042, 0.014, 0.014}, 12, 6, skin);
    }
    if (lk.face == 2) {   // scarf pulled up over the nose
        h.ellipsoid({0, -0.03, 0.016}, {0.06, 0.048, 0.064}, 10, 6, scaled(lk.vest, 0.95));
    }
    if (lk.face == 4) {   // face paint
        h.box({-0.05, -0.016, 0.044}, {-0.018, -0.004, 0.06}, RGBA(28, 34, 22));
        h.box({0.018, -0.016, 0.044}, {0.05, -0.004, 0.06}, RGBA(28, 34, 22));
    }
    // Ears.
    if (!realFace) for (int s = -1; s <= 1; s += 2) {
        h.ellipsoid({s * 0.054, -0.004, 0.004}, {0.01, 0.022, 0.016}, 6, 4, scaled(skin, 0.93));
    }
    const bool nvgDown = lk.nvgType > 0 && lk.nvgDown && lk.helmetStyle != 1 && lk.helmetStyle != 5;
    if (!nvgDown) {
        // Shooting glasses (or the darker sunglasses): a wraparound band across the eyes.
        const RGBA lens = lk.face == 3 ? RGBA(6, 6, 9) : RGBA(16, 24, 28);
        const double front = realFace ? 0.075 : 0.068;
        const RGBA frame(24, 26, 27);
        for (int side : {-1, 1}) {
            const double x = side * 0.026;
            h.ellipsoid({x, -0.006, front}, {0.025, 0.014, 0.006}, 12, 6, frame);
            h.ellipsoid({x, -0.006, front + 0.003}, {0.022, 0.011, 0.005}, 12, 6, lens);
            h.cylinder({side * 0.048, -0.003, front}, {side * 0.058, -0.002, 0.004},
                       0.003, 0.003, 6, frame);
            if (detail) {
                h.ellipsoid({x - 0.005, -0.002, front + 0.0075}, {0.009, 0.0015, 0.001},
                            8, 4, RGBA(90, 128, 136));
            }
        }
        h.cylinder({-0.008, -0.004, front}, {0.008, -0.004, front}, 0.003, 0.003, 6, frame);
    }
    const bool hat = lk.helmetStyle == 1 || lk.helmetStyle == 5;
    if (!hat) {
        // Headset ear cups and the boom microphone.
        for (int s = -1; s <= 1; s += 2) {
            h.ellipsoid({s * 0.062, -0.002, 0.0}, {0.018, 0.032, 0.03}, 8, 5, lk.gear);
        }
        if (detail) {
            h.cylinder({-0.064, -0.016, 0.02}, {-0.026, -0.05, 0.066}, 0.004, 0.004, 4, RGBA(24, 24, 28));
            h.cylinder({-0.058, 0.0, 0.0}, {-0.04, -0.07, 0.03}, 0.003, 0.003, 4, scaled(lk.gear, 0.8));   // chin strap
            h.cylinder({0.058, 0.0, 0.0}, {0.04, -0.07, 0.03}, 0.003, 0.003, 4, scaled(lk.gear, 0.8));
        }
    }

    const RGBA hc = lk.helmet, hd = scaled(lk.helmet, 0.72);
    switch (lk.helmetStyle) {
        case 1: {   // boonie hat: soft crown and a wide brim
            cloth(h, hc, true);
            h.ellipsoid({0, 0.028, 0}, {0.064, 0.052, 0.068}, 12, 5, hc, 0.0, kPi / 2);
            const int n = 14;
            for (int i = 0; i < n; i++) {
                const double a0 = 2 * kPi * i / n, a1 = 2 * kPi * (i + 1) / n;
                const double y = 0.024 - 0.008;
                h.quad({std::sin(a0) * 0.062, 0.026, std::cos(a0) * 0.066}, {std::sin(a1) * 0.062, 0.026, std::cos(a1) * 0.066},
                       {std::sin(a1) * 0.12, y, std::cos(a1) * 0.124}, {std::sin(a0) * 0.12, y, std::cos(a0) * 0.124},
                       scaled(hc, 0.85), 0, true);
            }
            plain(h);
            break;
        }
        case 5:   // wool beanie with a folded cuff
            h.ellipsoid({0, 0.022, -0.002}, {0.062, 0.07, 0.066}, 12, 6, scaled(lk.uniformDark, 0.9), -0.1, kPi / 2);
            h.cylinder({0, 0.004, -0.002}, {0, 0.028, -0.002}, 0.064, 0.064, 12, scaled(lk.uniformDark, 1.2), 0, false);
            break;
        case 2:   // FAST: high-cut shell with side rails
            cloth(h, hc, true);
            h.ellipsoid({0, 0.018, -0.006}, {0.071, 0.066, 0.077}, 12, 6, hc, 0.18, kPi / 2);
            plain(h);
            h.box({-0.074, 0.02, -0.03}, {-0.066, 0.036, 0.04}, lk.gear);
            h.box({0.066, 0.02, -0.03}, {0.074, 0.036, 0.04}, lk.gear);
            break;
        case 3:   // ballistic: deep shell over the ears
        case 4:   // heavy: the same with a face shield and mandible guard
            cloth(h, hc, true);
            h.ellipsoid({0, 0.008, -0.004}, {0.08, 0.075, 0.085}, 12, 7, hc, -0.45, kPi / 2);
            plain(h);
            h.cylinder({0, -0.026, -0.004}, {0, -0.018, -0.004}, 0.078, 0.078, 12, hd, 0, false);
            if (lk.helmetStyle == 4) {
                h.box({-0.05, -0.078, 0.042}, {0.05, -0.048, 0.078}, lk.gear);
                h.box({-0.064, -0.06, 0.07}, {0.064, 0.034, 0.08}, RGBA(30, 60, 80, 130));
            }
            break;
        default:   // standard helmet with a cover and a brim band
            cloth(h, hc, true);
            h.ellipsoid({0, 0.012, -0.004}, {0.075, 0.07, 0.08}, 12, 6, hc, 0.0, kPi / 2);
            plain(h);
            h.cylinder({0, 0.004, -0.004}, {0, 0.016, -0.004}, 0.077, 0.077, 12, hd, 0, false);
            break;
    }
    if (lk.nvgType > 0 && !hat) {
        const RGBA tube(24, 26, 28);
        const RGBA tint = cosmetics::nvg(lk.nvgType).tint;
        h.box({-0.016, 0.034, 0.068}, {0.016, 0.058, 0.084}, RGBA(40, 42, 46));   // mount
        h.box({-0.026, 0.02, -0.092}, {0.026, 0.05, -0.074}, RGBA(30, 32, 34));   // battery pack at the back
        for (int s = -1; s <= 1; s += 2) {
            if (nvgDown) {
                h.cylinder({s * 0.018, 0.013, 0.066}, {s * 0.018, 0.013, 0.112}, 0.013, 0.012, 8, tube);
                h.quad({s * 0.018 - 0.009, 0.004, 0.1125}, {s * 0.018 + 0.009, 0.004, 0.1125},
                       {s * 0.018 + 0.009, 0.022, 0.1125}, {s * 0.018 - 0.009, 0.022, 0.1125}, tint, 0, true, true);
            } else {
                h.cylinder({s * 0.018, 0.052, 0.082}, {s * 0.018, 0.094, 0.07}, 0.012, 0.011, 8, tube);
            }
        }
    }
    return h;
}

} // namespace

Model buildSoldierLimb(bool arm, V3 root, V3 joint, V3 end, V3 bendHint, int detail) {
    Model m;
    if (arm) {
        limb(m, root, joint, end, bendHint, kUpperArm, kForearm, detail, RGBA(90, 100, 80));
    } else {
        limb(m, root, joint, end, bendHint, kThigh, kShin, detail, RGBA(90, 100, 80));
    }
    return m;
}

void setSoldierModelDir(const std::string& assetsDir) {
    const std::string next = assetsDir + "/models/soldier/head.mhhd";
    if (facePath == next) return;
    facePath = next;
    facePolys.clear();
    faceAttempted = false;
}

namespace {
constexpr double kStrideWalk = 0.17, kStrideRun = 0.27;   // how far each foot reaches ahead, in soldier heights
}

double runBlend(double speed) { return std::max(0.0, std::min(1.0, (speed - 100.0) / 60.0)); }

double gaitRate(double speed, double run) {
    // A foot on the ground sweeps back twice its reach per step, two steps a cycle; the soldier is about 0.52 of
    // a wall tall, and a little reach is lost where the leg cannot stretch that far.
    const double cycle = 4 * lerp(kStrideWalk, kStrideRun, run) * 0.52 * cfg::WALL_WORLD_HEIGHT * 0.92;
    return 2 * kPi * speed / cycle;
}

// The torso in the pelvis frame (y up from the hips): uniform, belt, plate carrier with pouches and radio, pack, neck.
static void addTorso(Model& up, const SoldierLook& lk, int detail) {
    const bool camo = true;
    const RGBA gear = lk.gear;
    cloth(up, lk.uniform, camo);
    up.box({-0.088, 0.03, -0.056}, {0.088, 0.135, 0.058}, lk.uniform);    // belly
    up.box({-0.114, 0.12, -0.066}, {0.114, 0.29, 0.07}, lk.uniform);      // chest
    for (int s = -1; s <= 1; s += 2) {
        up.ellipsoid({s * 0.118, 0.272, 0.0}, {0.052, 0.046, 0.058}, 8, 5, lk.uniform);   // shoulders
    }
    plain(up);
    up.box({-0.1, 0.045, -0.067}, {0.1, 0.08, 0.067}, gear);   // belt
    if (detail) {
        up.box({-0.014, 0.05, 0.067}, {0.014, 0.075, 0.072}, RGBA(120, 116, 100));   // buckle
    }
    // Plate carrier: front and back plates, cummerbund, shoulder straps, mag pouches, radio.
    cloth(up, lk.vest, true);
    up.box({-0.102, 0.12, 0.062}, {0.102, 0.29, 0.094}, lk.vest);
    up.box({-0.102, 0.12, -0.098}, {0.102, 0.29, -0.062}, lk.vest);
    up.box({-0.112, 0.1, -0.078}, {0.112, 0.17, 0.08}, scaled(lk.vest, 0.9));
    for (int s = -1; s <= 1; s += 2) {
        up.box({s * 0.07 - 0.026, 0.288, -0.074}, {s * 0.07 + 0.026, 0.306, 0.078}, lk.vest);
    }
    for (int k = -1; k <= 1; k++) {
        const double cx = k * 0.063;
        up.box({cx - 0.026, 0.124, 0.094}, {cx + 0.026, 0.205, 0.121}, scaled(lk.vest, 0.92));
        up.box({cx - 0.028, 0.19, 0.092}, {cx + 0.028, 0.212, 0.125}, scaled(lk.vest, 0.8));   // flap
    }
    plain(up);
    up.box({-0.098, 0.212, 0.094}, {-0.06, 0.272, 0.114}, scaled(gear, 0.8));   // radio
    if (detail) {
        up.cylinder({-0.08, 0.272, 0.104}, {-0.098, 0.43, 0.08}, 0.004, 0.003, 4, RGBA(26, 26, 28));   // antenna
        up.box({-0.04, 0.255, 0.094}, {0.04, 0.27, 0.098}, scaled(lk.vest, 0.55));                    // name tape
        up.cylinder({0.05, 0.3, 0.07}, {0.04, 0.2, 0.1}, 0.005, 0.005, 4, scaled(lk.vest, 0.5));         // hydration tube
    }
    for (int s = -1; s <= 1; s += 2) {   // belt pouches
        up.box({s * 0.1 - 0.02, 0.0, -0.035}, {s * 0.1 + 0.02, 0.075, 0.04}, scaled(gear, 1.1));
    }
    if (lk.pack != 3) {
        const double pw = lk.pack == 1 ? 0.092 : lk.pack == 2 ? 0.075 : 0.085;
        const double depth = lk.pack == 2 ? 0.035 : 0.055;
        const double bottom = lk.pack == 2 ? 0.16 : 0.09;
        const RGBA pc = lk.pack == 1 ? lk.uniformDark : gear;
        up.box({-pw, bottom, -0.098 - depth}, {pw, 0.31, -0.098}, pc);
        up.box({-pw * 0.85, 0.27, -0.102 - depth}, {pw * 0.85, 0.32, -0.096}, scaled(pc, 1.25));   // lid
        if (lk.pack == 1) {
            up.cylinder({pw * 0.6, 0.31, -0.13}, {pw * 0.75, 0.52, -0.15}, 0.004, 0.003, 4, RGBA(26, 26, 28));
        }
    }
    const RGBA neck = lk.face == 1 ? lk.gear : scaled(lk.skin, 0.88);
    up.cylinder({0, 0.293, 0}, {0, 0.382, 0.008}, 0.048, 0.036, 12, neck);
    up.cylinder({0, 0.281, 0}, {0, 0.333, 0.004}, 0.078, 0.053, 14, lk.uniformDark);
    up.cylinder({0, 0.326, 0.004}, {0, 0.337, 0.004}, 0.059, 0.056, 14, lk.uniform);
}

uint64_t soldierLookKey(const SoldierLook& look) {
    uint64_t key = 1469598103934665603ull;   // FNV-1a over every field buildSoldierModel reads
    auto mix = [&](uint64_t v) {
        for (int i = 0; i < 8; i++) {
            key = (key ^ ((v >> (8 * i)) & 0xff)) * 1099511628211ull;
        }
    };
    for (RGBA c : {look.uniform, look.uniformDark, look.pants, look.vest, look.helmet, look.gear, look.skin}) {
        mix(static_cast<uint64_t>(c.r) | static_cast<uint64_t>(c.g) << 8 | static_cast<uint64_t>(c.b) << 16 |
            static_cast<uint64_t>(c.a) << 24);
    }
    mix(static_cast<uint64_t>(static_cast<uint32_t>(look.helmetStyle)));
    mix(static_cast<uint64_t>(static_cast<uint32_t>(look.nvgType)));
    mix(static_cast<uint64_t>(static_cast<uint32_t>(look.face)));
    mix(static_cast<uint64_t>(static_cast<uint32_t>(look.pack)));
    mix((look.nvgDown ? 1u : 0u) | (look.hostile ? 2u : 0u));
    return key;
}

Model buildSoldierModel(const SoldierPose& p, const SoldierLook& lk, int detail) {
    Model body;
    body.detail = lodSides(detail);
    body.bevel = detail >= 2 ? 0.004 : 0.0;
    const bool camo = true;
    const double sp = std::max(0.0, std::min(1.0, p.speed01));
    const double crouch = std::max(0.0, std::min(1.0, p.crouch));
    const RGBA gear = lk.gear;

    const double run = std::max(0.0, std::min(1.0, p.run)) * sp;
    const double w = p.walk;
    // Standing still: breathing, a slow sway, and the weight drifting from one leg to the other.
    const double still = (1 - sp) * (1 - crouch);
    const double breath = std::sin(p.idle * 1.7);
    const double weightSide = std::sin(p.idle * 0.13 + 0.8);   // +1: on the right leg
    const double hipTilt = weightSide * 0.011 * still;

    // ---- legs (feet frame) ----
    // Walking the hips ride highest as the legs pass; running they sink into each landing and rise in flight.
    const double passing = std::fabs(std::cos(w)) - 0.5;
    const double bob = lerp(passing * 0.024, -passing * 0.05, run) * sp;
    const double pelvisY = 0.49 + bob - 0.2 * crouch - 0.025 * run;
    // The hips carry the weight over the foot on the ground.
    const double shiftX = std::cos(w) * 0.013 * sp * (1 - 0.5 * run) + weightSide * 0.016 * still;
    const double stride = lerp(kStrideWalk, kStrideRun, run) * sp;
    for (int s = -1; s <= 1; s += 2) {   // -1 his left, +1 his right
        const double ph = w + (s > 0 ? kPi : 0.0);
        const double swing = std::sin(ph) * stride;
        const double forward = std::max(0.0, std::cos(ph));   // the foot is travelling forward, off the ground
        double lift = forward * lerp(0.06, 0.13, run) * sp;
        lift += forward * std::max(0.0, -std::sin(ph)) * 0.16 * run;   // running: the heel kicks up behind
        const V3 hip{s * 0.058 + shiftX, pelvisY - 0.01 + s * hipTilt, 0};
        // Standing, the leg that bears no weight relaxes: knee a little bent, foot a touch forward and out.
        const double relaxed = still * std::max(0.0, -s * weightSide);
        V3 ankle{s * (0.07 + 0.012 * relaxed), 0.045 + lift, swing + crouch * 0.05 + 0.035 * relaxed};
        V3 knee, foot;
        knee = bend(hip, ankle, 0.222, 0.222, V3{0, 0, 1}, &foot);   // standing, the leg is nearly straight
        trouserLeg(body, lk.pants, camo, hip, knee, foot, V3{0, 0, 1}, detail);
        // Knee pad on the front of the bend (thigh minus shin points out of the knee).
        const V3 f = m3::normalized(knee - hip) - m3::normalized(foot - knee);
        const V3 out = m3::length(f) < 0.2 ? V3{0, 0, 1} : m3::normalized(f + V3{0, 0, 0.3});
        body.ellipsoid(knee + out * 0.034, {0.036, 0.042, 0.026}, 8, 4, gear);
        // Boot: toe forward, tipped toe-down as the foot leaves the ground.
        const double toe = 1.0;
        const RGBA boot = mix(gear, RGBA(120, 104, 80), 0.35);
        const double tip = lift > 0.01 ? -0.5 * std::min(1.0, lift / 0.1) * (std::sin(ph) < 0 ? 1.0 : -0.4) : 0.0;
        Model bootM;
        bootM.box({-0.034, -0.048, -(toe > 0 ? 0.045 : 0.09)}, {0.034, 0.03, toe > 0 ? 0.09 : 0.045}, boot);
        if (detail) {
            bootM.box({-0.036, -0.05, -(toe > 0 ? 0.047 : 0.092)}, {0.036, -0.038, toe > 0 ? 0.092 : 0.047}, scaled(boot, 0.45));   // sole
        }
        if (detail >= 2) {
            for (int k = 0; k < 4; k++) {   // laces across the boot's tongue
                bootM.box({-0.02, 0.026 - k * 0.002, 0.02 + k * 0.014}, {0.02, 0.031 - k * 0.002, 0.026 + k * 0.014}, scaled(boot, 0.6));
            }
        }
        body.appendXf(bootM, Mat3::rotX(tip), foot);
    }
    cloth(body, lk.pants, camo);
    body.appendXf([&] {
        Model hips;
        hips.box({-0.096, -0.05, -0.062}, {0.096, 0.07, 0.062}, lk.pants);
        return hips;
    }(), Mat3::rotZ(hipTilt * 2.2), {shiftX, pelvisY, 0});   // hips
    plain(body);
    if (detail) {
        body.box({0.098 + shiftX, pelvisY - 0.17, -0.03}, {0.13 + shiftX, pelvisY - 0.05, 0.04}, gear);   // thigh holster
        body.box({0.1 + shiftX, pelvisY - 0.12, -0.002}, {0.132 + shiftX, pelvisY - 0.1, 0.042}, scaled(gear, 0.7));
    }

    // ---- upper body (pelvis frame: y up from the hips) ----
    Model up;
    up.detail = lodSides(detail);
    up.bevel = detail >= 2 ? 0.004 : 0.0;
    const double raise = std::max(0.0, std::min(1.0, p.raise));
    addTorso(up, lk, detail);

    // Head.
    const Model head = buildHead(lk, detail);
    const double leanFwd = 0.05 + crouch * 0.32 + 0.24 * run + 0.06 * raise * (1 - run)
                         - 0.035 * (1 - raise) * (1 - run) + (breath * 0.008 + std::sin(p.idle * 0.83 + 1.3) * 0.01) * still;
    // The eyes stay level: the head takes back most of the lean.
    up.appendXf(head, Mat3::rotX(-0.06 * raise + leanFwd * 0.6), {0, 0.416, 0.01});

    // ---- arms ----
    const double l1 = 0.185, l2 = 0.185;   // shoulder to wrist plus the hand
    const V3 shoulderL{-0.13, 0.272, 0.07 * raise};   // the shooting stance blades the support shoulder forward
    const V3 shoulderR{0.13, 0.272, -0.02 * raise};
    auto arm = [&](V3 shoulder, V3 target, V3 pole, int side) {
        V3 hand;
        const V3 elbow = bend(shoulder, target, l1, l2, pole, &hand);
        sleeve(up, lk.uniform, camo, shoulder, elbow, hand, pole, detail);
        up.ellipsoid(hand, {0.024, 0.03, 0.027}, 8, 4, gear);   // glove
        if (detail >= 2) {
            // Close up: four fingers and a thumb curled round whatever the hand holds.
            const V3 fwd = m3::normalized(hand - elbow);
            for (int f = 0; f < 4; f++) {
                const V3 base = hand + fwd * 0.018 + V3{(f - 1.5) * 0.009, -0.006, 0.0};
                up.cylinder(base, base + fwd * 0.022 + V3{0, -0.012, 0}, 0.0055, 0.0045, 6, scaled(gear, 0.92));
            }
            up.cylinder(hand + V3{side * 0.014, 0.004, 0}, hand + V3{side * 0.024, -0.008, 0.016}, 0.006, 0.005, 6, scaled(gear, 0.92));
        }
        if (side < 0 && detail) {
            // Shoulder flag patch on the upper arm: yours red, white and blue; the other side black and crimson.
            const RGBA bands[2][3] = {{RGBA(190, 40, 48), RGBA(240, 240, 236), RGBA(40, 70, 160)},
                                      {RGBA(22, 22, 24), RGBA(176, 30, 34), RGBA(22, 22, 24)}};
            const V3 at = lerp(shoulder, elbow, 0.3) + V3{-0.039, 0, 0};   // on the sleeve's surface
            for (int k = 0; k < 3; k++) {
                up.box({at.x - 0.004, at.y + 0.018 - k * 0.012, at.z - 0.022}, {at.x + 0.002, at.y + 0.03 - k * 0.012, at.z + 0.022},
                       bands[lk.hostile ? 1 : 0][k]);
            }
        }
        return hand;
    };

    if (p.armed) {
        // Low ready (muzzle down and across the body) up to shouldered and pointing where he looks.
        // The rifle weighs: at low ready it sags and rides each step; shouldered, the muzzle never holds dead
        // still. Running, it is carried higher across the chest and bounces.
        const double carry = run * (1 - raise);
        const double hold = std::sin(p.idle * 1.3) * 0.012 + breath * 0.009;
        double down = lerp(lerp(0.6, 0.32, carry), -p.aimPitch, raise) + hold * (0.4 + 0.6 * raise);
        double yaw = lerp(lerp(-0.42, -0.62, carry), -0.05, raise) + std::sin(p.idle * 0.9 + 0.7) * 0.016;
        down += std::cos(2 * w) * lerp(0.025, 0.05, run) * sp * (1 - 0.6 * raise);
        down -= 0.24 * run * raise;   // shouldered, the muzzle stays on target however far he leans into a run
        yaw += std::sin(w) * 0.05 * sp * (1 - 0.7 * raise);
        const Mat3 R = Mat3::rotY(yaw) * Mat3::rotX(-down);   // rotX(+) lifts the muzzle
        V3 butt = lerp(lerp(V3{0.1, 0.18, 0.1}, V3{0.08, 0.23, 0.12}, carry), V3{0.06, 0.25, 0.08}, raise);
        butt.y += passing * 0.014 * sp * (1 + run);
        const V3 gripLocal{0, -0.058, 0.162}, supportLocal{0, -0.03, 0.31};
        // Keep the rifle in both hands: if the support hand cannot reach the handguard, bring the rifle to it.
        V3 reach;
        const V3 support = butt + R.mul(supportLocal);
        bend(shoulderL, support, l1, l2, V3{-0.6, -1, 0}, &reach);
        butt = butt + (reach - support);
        arm(shoulderL, butt + R.mul(supportLocal), V3{-0.6, -1, 0}, -1);
        arm(shoulderR, butt + R.mul(gripLocal), V3{1, -0.7, -0.4}, 1);
        up.appendXf(buildRifleCached(p.muzzle, detail, p.weapon), R, butt);
    } else {
        for (int s = -1; s <= 1; s += 2) {
            V3 target, pole;
            if (p.handsUp) {
                target = {s * 0.2, 0.6, 0.04};
                pole = {s * 1.0, -0.4, 0.0};
            } else {   // hanging, swinging against the stride
                const double swing = std::sin(w + (s > 0 ? 0.0 : kPi)) * lerp(0.09, 0.2, run) * sp;
                target = {s * lerp(0.165, 0.14, run), -0.04 + 0.15 * run + std::max(0.0, swing) * 0.15 * run, swing + 0.01 + 0.04 * run};
                pole = {s * 0.2, 0.0, -1.0};
            }
            arm(s < 0 ? shoulderL : shoulderR, target, pole, s);
        }
    }

    // Shoulders turn against the hips with each stride (less with a rifle held on target), and tilt against
    // the hip that carries the weight.
    const double twist = -std::sin(w) * lerp(0.07, 0.12, run) * sp * (p.armed ? 1 - 0.7 * raise : 1.0);
    const double tilt = -hipTilt * 2.6 + std::sin(p.idle * 0.55) * 0.012 * still;
    body.appendXf(up, Mat3::rotZ(-p.lean * 0.22 + tilt) * Mat3::rotX(-leanFwd) * Mat3::rotY(twist),
                  {shiftX * 0.8, pelvisY + breath * 0.003 * still, 0});
    if (p.handsUp) {
        body.append(buildSurrenderRifle(detail, p.weapon));   // his rifle, put down in front of him (#507)
    }
    return body;
}

namespace {
Model soldierWeapon(const SoldierPose& p, int /*detail*/, const Model& rifle) {
    Model out;
    if (!p.armed) return out;
    const double sp = std::clamp(p.speed01, 0.0, 1.0);
    const double run = std::clamp(p.run, 0.0, 1.0) * sp;
    const double raise = std::clamp(p.raise, 0.0, 1.0);
    const double carry = run * (1 - raise);
    const double hold = std::sin(p.idle * 1.3) * 0.012 + std::sin(p.idle * 1.7) * 0.009;
    double down = lerp(lerp(0.6, 0.32, carry), -p.aimPitch, raise) + hold * (0.4 + 0.6 * raise);
    down += std::cos(2 * p.walk) * lerp(0.025, 0.05, run) * sp * (1 - 0.6 * raise);
    down -= 0.24 * run * raise;
    const double yaw = lerp(lerp(-0.42, -0.62, carry), -0.05, raise)
                     + std::sin(p.idle * 0.9 + 0.7) * 0.016
                     + std::sin(p.walk) * 0.05 * sp * (1 - 0.7 * raise);
    const Mat3 R = Mat3::rotY(yaw) * Mat3::rotX(-down);
    V3 butt = lerp(lerp(V3{0.1, 0.18, 0.1}, V3{0.08, 0.23, 0.12}, carry), V3{0.06, 0.25, 0.08}, raise);
    butt.y += (std::fabs(std::cos(p.walk)) - 0.5) * 0.014 * sp * (1 + run);
    Model gun;
    gun.appendXf(rifle, R, butt);
    out.appendXf(gun, Mat3::rotZ(-p.lean * 0.22), {0, 0.49 - 0.2 * std::clamp(p.crouch, 0.0, 1.0), 0});
    return out;
}
}

Model buildSoldierWeapon(const SoldierPose& p, int detail) {
    if (p.handsUp) return buildSurrenderRifle(detail, p.weapon);
    if (!p.armed) return Model();
    return soldierWeapon(p, detail, buildRifleCached(p.muzzle, detail, p.weapon));
}
Model buildSoldierWeaponUncached(const SoldierPose& p, int detail) {
    if (!p.armed) return Model();
    return soldierWeapon(p, detail, buildRifle(p.muzzle, detail, p.weapon));
}
int soldierRifleBuilds() { return rifleCache().builds; }
void clearSoldierRifleCache() { rifleCache().models.clear(); }

// ---- the body as its physics skeleton lies ----

namespace {

// A rotation whose columns are the model's right, up and forward axes.
Mat3 frame(V3 right, V3 up, V3 fwd) {
    Mat3 m;
    m.m[0] = right.x; m.m[1] = up.x; m.m[2] = fwd.x;
    m.m[3] = right.y; m.m[4] = up.y; m.m[5] = fwd.y;
    m.m[6] = right.z; m.m[7] = up.z; m.m[8] = fwd.z;
    return m;
}

// Up along `up`, right as near `rightHint` as it can be while square to it.
Mat3 frameUp(V3 up, V3 rightHint) {
    up = m3::normalized(up);
    V3 right = rightHint - up * m3::dot(rightHint, up);
    if (m3::length(right) < 1e-6) {
        right = std::fabs(up.x) < 0.9 ? V3{1, 0, 0} : V3{0, 0, 1};
        right = m3::normalized(right - up * m3::dot(right, up));
    } else {
        right = m3::normalized(right);
    }
    return frame(right, up, m3::cross(right, up));
}

} // namespace

void ragdollToModel(const rag::Ragdoll& r, double ox, double oy, double tall, V3* out) {
    for (int i = 0; i < rag::POINT_COUNT; i++) {
        out[i] = {(r.p[i].y - oy) / tall, r.p[i].z / tall, (r.p[i].x - ox) / tall};
    }
}

Model buildSoldierRagdollModel(const V3* j, const SoldierLook& lk, int detail, int weapon) {
    Model body;
    body.detail = lodSides(detail);
    body.bevel = detail >= 2 ? 0.004 : 0.0;
    const bool camo = true;
    const RGBA gear = lk.gear;
    // The torso's frame: up the spine, right across the shoulders.
    const V3 right = j[rag::R_SHOULDER] - j[rag::L_SHOULDER];
    const Mat3 torso = frameUp(j[rag::NECK] - j[rag::PELVIS], right);
    const V3 fwd{torso.m[2], torso.m[5], torso.m[8]};

    // Legs.
    for (int s = -1; s <= 1; s += 2) {
        const V3 hip = j[s < 0 ? rag::L_HIP : rag::R_HIP];
        const V3 knee = j[s < 0 ? rag::L_KNEE : rag::R_KNEE];
        const V3 foot = j[s < 0 ? rag::L_FOOT : rag::R_FOOT];
        trouserLeg(body, lk.pants, camo, hip, knee, foot, fwd, detail);
        const V3 f = m3::normalized(knee - hip) - m3::normalized(foot - knee);
        const V3 out = m3::length(f) < 0.2 ? fwd : m3::normalized(f);
        body.ellipsoid(knee + out * 0.034, {0.036, 0.042, 0.026}, 8, 4, gear);   // knee pad
        // Boot: along the body's forward, square to the shin.
        const RGBA boot = mix(gear, RGBA(120, 104, 80), 0.35);
        Model bootM;
        bootM.box({-0.034, -0.048, -0.045}, {0.034, 0.03, 0.09}, boot);
        if (detail) {
            bootM.box({-0.036, -0.05, -0.047}, {0.036, -0.038, 0.092}, scaled(boot, 0.45));   // sole
        }
        const Mat3 shin = frameUp(knee - foot, right);
        body.appendXf(bootM, shin, foot);
    }
    // Hips and torso.
    cloth(body, lk.pants, camo);
    {
        Model hips;
        hips.box({-0.096, -0.05, -0.062}, {0.096, 0.07, 0.062}, lk.pants);
        body.appendXf(hips, torso, j[rag::PELVIS]);
    }
    plain(body);
    Model up;
    up.detail = body.detail;
    addTorso(up, lk, detail);
    body.appendXf(up, torso, j[rag::PELVIS]);
    // Head: up from the neck, turned with the shoulders.
    body.appendXf(buildHead(lk, detail), frameUp(j[rag::HEAD] - j[rag::NECK], right), j[rag::HEAD]);
    // Arms, limp.
    for (int s = -1; s <= 1; s += 2) {
        const V3 sh = j[s < 0 ? rag::L_SHOULDER : rag::R_SHOULDER];
        const V3 el = j[s < 0 ? rag::L_ELBOW : rag::R_ELBOW];
        const V3 hand = j[s < 0 ? rag::L_HAND : rag::R_HAND];
        sleeve(body, lk.uniform, camo, sh, el, hand, fwd * -1.0, detail);
        body.ellipsoid(hand, {0.024, 0.03, 0.027}, 8, 4, gear);   // glove
    }
    body.appendXf(buildRagdollRifle(j, detail, weapon), Mat3{}, V3{});
    return body;
}

// A surrendered soldier's rifle on the ground just in front of his knees, lying across his front (model space:
// x right, y up from the feet, z forward, in soldier heights).
Model buildSurrenderRifle(int detail, int weapon) {
    V3 j[rag::POINT_COUNT] = {};
    j[rag::GUN_BUTT] = {-0.27, 0.015, 0.34};
    j[rag::GUN_MUZZLE] = {0.27, 0.015, 0.40};
    return buildRagdollRifle(j, detail, weapon);
}

// The dropped rifle: butt at its point, barrel toward the muzzle point, lying on its side.
Model buildRagdollRifle(const V3* j, int detail, int weapon) {
    Model rifle;
    const V3 along = m3::normalized(j[rag::GUN_MUZZLE] - j[rag::GUN_BUTT]);
    V3 side = m3::cross(V3{0, 1, 0}, along);
    if (m3::length(side) < 1e-6) {
        side = {1, 0, 0};
    }
    side = m3::normalized(side);
    const V3 upv = m3::cross(along, side);
    rifle.appendXf(buildRifleCached(false, detail, weapon), frame(upv, side * -1.0, along), j[rag::GUN_BUTT]);
    return rifle;
}
