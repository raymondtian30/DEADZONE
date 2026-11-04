#include "gfx/GunModels.h"

#include <algorithm>
#include <cmath>

#include "core/Weapons.h"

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

constexpr double kCm = 0.01;
constexpr double kDeg = 3.14159265358979 / 180.0;

// Builder with centimetre coordinates.
struct B {
    m3::Model M;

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
        double run = 0, nextRib = ribFrom;
        for (size_t i = 0; i + 1 < pts.size(); i++) {
            const double dy = pts[i + 1].first - pts[i].first, dz = pts[i + 1].second - pts[i].second;
            const double len = std::hypot(dy, dz);
            if (len < 1e-6) {
                continue;
            }
            const double ey = dy / len * 0.25, ez = dz / len * 0.25;   // overlap into the next leg
            const bool last = i + 2 == pts.size();
            strip(x, pts[i].first, pts[i].second, pts[i + 1].first + (last ? 0 : ey), pts[i + 1].second + (last ? 0 : ez), hx, hd, c);
            while (pitch > 0 && nextRib < run + len - 0.3) {
                const double t = (nextRib - run) / len;
                const double ry = pts[i].first + dy * t, rz = pts[i].second + dz * t;
                strip(x, ry - dy / len * 0.28, rz - dz / len * 0.28, ry + dy / len * 0.28, rz + dz / len * 0.28, hx + 0.08, hd + 0.08, rib);
                nextRib += pitch;
            }
            run += len;
        }
    }
    void cyl(double ax, double ay, double az, double bx, double by, double bz, double ra, double rb, int n, RGBA c,
             int layer = 0, bool caps = true) {
        M.cylinder(v(ax, ay, az), v(bx, by, bz), ra * kCm, rb * kCm, n, c, layer, caps);
    }
    void emissive(double x0, double y0, double z0, double x1, double y1, double z1, double x2, double y2, double z2,
                  double x3, double y3, double z3, RGBA c, int layer = 0) {
        M.quad(v(x0, y0, z0), v(x1, y1, z1), v(x2, y2, z2), v(x3, y3, z3), c, layer, true, true);
    }
};

const RGBA kMetal(62, 64, 72);
const RGBA kMetalLight(128, 133, 144);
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
};

OpticFit fitOptic(B& b, int optic, double baseY, double z0, bool sniperLong, bool mini = false) {
    const RGBA fr(52, 54, 62);
    switch (optic) {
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
            b.box(-1.5, baseY, z0 + 1.5, 1.5, baseY + 1.2, z0 + 10.5, kBlack);                   // mount
            const double y0 = baseY + 1.2;
            b.box(-2.3, y0, z0, 2.3, y0 + 1.0, z0 + 11.6, fr);                                  // base plate
            b.box(-2.3, y0 + 4.2, z0, 2.3, y0 + 5.2, z0 + 11.6, fr);                            // hood
            b.box(-2.3, y0 + 1.0, z0, -1.7, y0 + 4.2, z0 + 11.6, fr);                           // pillars
            b.box(1.7, y0 + 1.0, z0, 2.3, y0 + 4.2, z0 + 11.6, fr);
            b.emissive(-1.7, y0 + 1.0, z0 + 12.0, 1.7, y0 + 1.0, z0 + 12.0, 1.7, y0 + 4.2, z0 + 12.0, -1.7, y0 + 4.2,
                       z0 + 12.0, RGBA(80, 150, 210, 44));
            const double aim = y0 + 2.6;
            b.emissive(-0.25, aim - 0.25, z0 + 12.05, 0.25, aim - 0.25, z0 + 12.05, 0.25, aim + 0.25, z0 + 12.05, -0.25,
                       aim + 0.25, z0 + 12.05, RGBA(255, 70, 60));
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

// A laser module: a boxy body with a coloured lens. (x, y, z) is the middle of the back of it.
void addLaser(B& b, int laser, double x, double y, double z, Result& out) {
    out.laserLens = B::v(x, y, z + 6.6);
    const RGBA body(30, 31, 36);
    const RGBA lens = laser == 1 ? RGBA(255, 60, 50) : laser == 2 ? RGBA(70, 255, 110) : laser == 4 ? RGBA(255, 250, 225)
                                                                                           : RGBA(150, 80, 220);
    if (laser == 4) {
        // A tactical flashlight: a fatter, longer body with a reflector head and a pressure switch.
        const double sx4 = x < 0 ? -1.0 : 1.0;
        b.cyl(x, y, z, x, y, z + 7.2, 1.35, 1.35, 10, body);
        b.cyl(x, y, z + 7.2, x, y, z + 9.4, 1.75, 1.75, 10, kMetal);                      // head
        b.cyl(x, y, z + 9.3, x, y, z + 9.6, 1.45, 1.45, 10, lens);                        // lens
        b.box(sx4 > 0 ? x - 1.5 : x + 0.2, y - 1.0, z + 1.0, sx4 > 0 ? x - 0.2 : x + 1.5, y + 1.0, z + 5.6, kMetal);   // clamp
        b.box(x - 0.45, y + 1.3, z + 2.0, x + 0.45, y + 1.8, z + 3.2, RGBA(70, 72, 80));  // switch
        out.laserLens = B::v(x, y, z + 9.6);
        return;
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
}

// ---- hands ----

// Gloved hand: palm block, four finger segments and a thumb. grip=true wraps
// the fingers around something round at the origin of the call.
void hand(B& b, V3 /*unused*/, double cx, double cy, double cz, double spread, double fingerLen, double fingerCurl,
          bool leftSide, RGBA glove, int layer) {
    // Palm.
    b.boxR(cx, cy, cz, 3.8, 1.6, 4.2, 0, 0, 0, glove, layer);
    // Knuckle highlight.
    b.boxR(cx, cy + 1.5, cz + 3.4, 3.4, 0.3, 0.7, 0, 0, 0, B::tone(glove, 1.9), layer);
    // Fingers wrap forward and down.
    for (int i = 0; i < 4; i++) {
        double fx = cx + (leftSide ? 1 : -1) * (-2.9 + i * spread);
        b.boxR(fx, cy - 0.4, cz + 4.6 + fingerLen * 0.5, 0.78, 0.9, fingerLen * 0.5, fingerCurl, 0, 0, glove, layer);
        b.boxR(fx, cy - 1.6 - fingerLen * 0.12, cz + 4.6 + fingerLen * 0.95, 0.72, 0.8, 0.9, fingerCurl * 2.1, 0, 0,
               B::tone(glove, 1.15), layer);
    }
    // Thumb.
    double tx = cx + (leftSide ? -1 : 1) * 3.6;
    b.boxR(tx, cy + 0.2, cz + 1.2, 0.85, 0.9, 2.4, 0, leftSide ? 18 : -18, 0, glove, layer);
}

// Forearm from a wrist point back toward the shooter, with a glove cuff.
void forearm(B& b, V3 /*unused*/, double wx, double wy, double wz, double ex, double ey, double ez, double r0, double r1,
             RGBA sleeve, RGBA glove, int layer) {
    b.cyl(wx, wy, wz, ex, ey, ez, r0, r1, 8, sleeve, layer);
    // Folded cuff and a shaded band of fabric.
    b.cyl(wx, wy, wz, wx + (ex - wx) * 0.16, wy + (ey - wy) * 0.16, wz + (ez - wz) * 0.16, r0 + 0.35, r0 + 0.45, 8,
          glove, layer);
    b.cyl(wx + (ex - wx) * 0.5, wy + (ey - wy) * 0.5, wz + (ez - wz) * 0.5, wx + (ex - wx) * 0.56, wy + (ey - wy) * 0.56,
          wz + (ez - wz) * 0.56, r0 + 0.5, r0 + 0.55, 8, B::tone(sleeve, 0.72), layer);
}

// ---- reload animation ----

double lerpStep(double t, double a, double b, double v0, double v1) {
    if (t <= a) return v0;
    if (t >= b) return v1;
    const double f = (t - a) / (b - a);
    return v0 + (v1 - v0) * f * f * (3 - 2 * f);
}

// Magazine-fed guns: the support hand reaches to the magazine, pulls it out and drops it, brings a fresh one up
// from the belt and seats it, then returns to the handguard.
struct MagReload {
    double drop = 0;      // how far the magazine (and the hand holding it) is below its seat, cm
    bool magShown = true; // false for the moment between dropping the old one and the new one appearing
    double hand = 0;      // 0 hand on the handguard .. 1 hand on the magazine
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
        r.drop = lerpStep(t, 0.38, 0.5, 10, 28);
    } else if (t < 0.58) {
        r.drop = lerpStep(t, 0.5, 0.58, 28, 24);
        r.magShown = false;
    } else if (t < 0.7) {
        r.drop = lerpStep(t, 0.58, 0.7, 24, 14);
    } else {
        r.drop = lerpStep(t, 0.7, 0.84, 14, 0);
    }
    return r;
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
    r.py = -14.0 * at;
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

void buildLong(B& b, const Params& p, const Spec& s, loadout::GunStyle st, Result& out) {
    const int opticId = fitted(p, attach::OPTIC);
    const int muzzleId = fitted(p, attach::MUZZLE);
    const int gripId = fitted(p, attach::GRIP);
    const bool extMag = fitted(p, attach::MAG) == attach::EXTENDED_MAG;
    const int laserId = fitted(p, attach::LASER);
    const int lightId = fitted(p, attach::LIGHT);
    const bool rails = p.fit.hasRails();
    const int opticSlide = rails ? p.fit.opticSlide : 0;
    double aimH = s.sightH;   // height of the sight picture above the bore
    const bool wood = s.wood;
    const RGBA body = st == loadout::GunStyle::Lmg ? RGBA(70, 76, 68) : kMetal;
    const RGBA upper = st == loadout::GunStyle::Sniper ? RGBA(78, 90, 80) : RGBA(78, 81, 90);

    // ---- stock ----
    switch (s.stock) {
        case 0:
            b.cyl(0, -1.0, -28, 0, -1.0, -12, 1.7, 1.7, 8, kMetal);
            b.box(-2.4, -7.5, -40, 2.4, 2.8, -26, kPoly);
            b.box(-1.8, 2.8, -37, 1.8, 4.4, -28, B::tone(kPoly, 1.1));
            b.box(-2.7, -8.2, -41.4, 2.7, 3.4, -40, RGBA(14, 15, 17));
            b.box(-0.7, -9.2, -35, 0.7, -7.5, -30, kBlack);                  // adjustment lever
            break;
        case 1:
            b.box(-2.3, -8.6, -35.5, 2.3, 3.6, -22, kWood);
            b.box(-2.1, -6.6, -26, 2.1, 2.4, -12.5, kWood);
            b.box(-2.7, -9.4, -37.4, 2.7, 4.4, -35.5, kWoodDark);           // butt plate
            for (int k = 0; k < 4; k++) {
                b.box(-2.32, -2.0 - k * 1.4, -34 + k * 2, 2.32, -1.6 - k * 1.4, -24 + k * 2, kWoodDark);
            }
            break;
        case 2:
            b.cyl(-1.7, -1.0, -11, -1.7, -1.5, -30, 0.38, 0.38, 6, kMetalLight);
            b.cyl(1.7, -1.0, -11, 1.7, -1.5, -30, 0.38, 0.38, 6, kMetalLight);
            b.box(-2.3, -5.2, -33, 2.3, 2.0, -31, kBlack);                   // butt plate
            b.cyl(-1.7, -1.5, -30, -1.7, 1.6, -31.5, 0.38, 0.38, 6, kMetalLight);
            b.cyl(1.7, -1.5, -30, 1.7, 1.6, -31.5, 0.38, 0.38, 6, kMetalLight);
            break;
        case 3:
            b.box(-2.4, -8.8, -42, 2.4, 3.6, -26, upper);
            b.box(-2.1, -5.4, -28, 2.1, 1.0, -12, upper);
            b.box(-1.7, 3.6, -36, 1.7, 7.0, -24, B::tone(upper, 1.25));     // tall cheek riser
            b.box(-2.7, -9.6, -43.5, 2.7, 4.0, -42, RGBA(16, 17, 18));
            b.box(-2.5, -9.0, -42.6, 2.5, 3.0, -42, RGBA(70, 74, 70));      // spacer
            break;
        default:
            b.box(-2.7, -10.0, -39, 2.7, 3.6, -22, RGBA(38, 42, 38));
            b.box(-2.4, -7.0, -26, 2.4, 1.6, -12, RGBA(38, 42, 38));
            b.box(-3.0, -10.8, -40.6, 3.0, 4.2, -39, RGBA(14, 15, 16));
            break;
    }

    // ---- lower receiver, trigger guard, grip ----
    b.box(-2.3, -6.6, -13, 2.3, 0.2, 13, body);
    b.box(-2.55, -9.8, 0.5, 2.55, -6.6, 9.8, B::tone(body, 0.9));        // magwell
    b.box(-0.45, -9.4, 10.2, 0.45, -6.6, 11.2, kBlack);                  // trigger guard front
    b.box(-0.45, -9.8, 3.0, 0.45, -8.9, 11.2, kBlack);                   // trigger guard bottom
    b.box(-0.4, -8.2, 4.6, 0.4, -6.6, 5.5, kMetalLight);                 // trigger
    // The pistol grip leans back; its texture ribs follow its slope.
    b.tube(0, {{-6.0, -8.18}, {-17.72, -11.99}}, 1.95, 2.5, wood && st == loadout::GunStyle::Ak ? kWoodDark : kBlack,
           B::tone(kPoly, 1.5), 2.0, 1.8);
    b.box(-2.34, -5.2, -12.4, 2.34, -4.2, -6, kMetalLight);              // selector plate
    b.box(2.3, -4.6, -4.2, 3.0, -3.2, -1.4, kBlack);                     // selector lever (right side)

    // ---- magazine ----
    const MagReload mr = s.mag == 5 ? MagReload{} : magReload(p.reload);
    const double md = mr.drop;   // the magazine rides down with the reloading hand
    if (mr.magShown) {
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
    if (extMag) {
        const RGBA ext(34, 36, 42);
        switch (s.mag) {
            case 4: b.box(-1.55, -21.0 - md, 2.6, 1.55, -12.2 - md, 7.0, ext); break;                    // sniper box
            default: break;
        }
    }
    }

    // ---- upper receiver ----
    b.box(-2.3, 0.2, -13, 2.3, 5.2, s.recFront, upper);
    b.box(-2.34, 0.8, -12.8, 2.34, 4.6, -8.6, B::tone(upper, 0.82));
    if (s.mag == 5) {
        // Shotgun: smooth receiver with a loading port and a red shell visible.
        b.box(2.31, 0.8, -2, 2.37, 4.4, 9, kBlack);
        b.box(2.375, 1.4, 1.2, 2.4, 2.6, 6.8, RGBA(150, 40, 36));
    } else {
        b.box(2.31, 1.0, 0.5, 2.37, 4.4, 10.5, kBlack);                  // ejection port
        b.box(2.375, 1.0, -2.0, 2.4, 4.6, 0.3, B::tone(upper, 1.3));     // dust cover hinge
        b.box(2.3, 1.6, -6.2, 3.5, 3.2, -3.0, B::tone(upper, 1.1));       // forward assist
    }
    if (s.bolt) {
        b.cyl(2.3, 3.0, 2, 6.6, 3.8, 1, 0.45, 0.45, 6, kMetalLight);
        b.cyl(6.4, 3.8, 0.4, 6.8, 3.8, 1.6, 1.1, 1.1, 8, kMetal);
        // The bolt handle visibly drops back a touch with the shot.
    } else if (s.mag != 5) {
        const double ch = -reloadRack(p.reload) * 5.5;                   // racked back at the end of a reload
        b.box(-1.5, 5.2, -13 + ch, 1.5, 6.5, -8.5 + ch, kBlack);         // charging handle
        b.box(-2.5, 5.6, -11 + ch, 2.5, 6.4, -9.4 + ch, kMetalLight);
    }

    // ---- top rail with teeth ----
    if (s.optic == 0 || s.optic == 2 || s.optic == 3 || (opticId != attach::NONE && s.optic == 1)) {
        double railEnd = (s.railTo > 0 ? s.railTo : s.recFront + 4) + (rails ? attach::Fit::kSlideMax : 0);   // fixed length: sliding the optic must not stretch the rail
        b.box(-1.15, 5.2, -13, 1.15, 6.0, railEnd, RGBA(28, 29, 33));
        for (double z = -12; z < railEnd - 1; z += 2.1) {
            b.box(-1.2, 5.9, z, 1.2, 6.5, z + 1.0, RGBA(20, 21, 24));
        }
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
    b.box(-0.3, -1.4, s.butt + 1.0, 0.3, -0.4, s.butt + 2.4, kMetalLight);                     // sling swivel, stock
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
            b.box(xa, -6.7, -12.6, xb, -6.55, 12.4, seam);                         // magwell seam
        }
        b.box(-2.95, -10.35, 0.2, 2.95, -9.8, 10.2, B::tone(body, 0.8));             // flared magwell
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
        b.box(-2.55, -9.4, s.butt, 2.55, 3.0, s.butt + 0.6, RGBA(10, 10, 12));                          // rubber pad rim
        for (int k = 0; k < 4; k++) {
            b.box(-2.4, -8.0 + k * 2.6, s.butt - 0.1, 2.4, -7.7 + k * 2.6, s.butt + 0.15, RGBA(26, 26, 30));   // pad ridges
        }
        b.cyl(-2.45, -0.6, s.butt + 3.0, -3.0, -0.6, s.butt + 3.0, 0.6, 0.6, 6, kMetalLight);             // sling socket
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
        b.box(-0.2, top - 0.5, fz + 0.2, 0.2, top, fz + 1.0, RGBA(200, 255, 200));            // tritium dot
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

    // ---- optics ----
    if (opticId != attach::NONE) {
        const bool sniperLong = st == loadout::GunStyle::Sniper;
        const double z0 = (s.optic == 2 ? -2.0 : 0.5) + opticSlide;
        const OpticFit of = fitOptic(b, opticId, 6.0, z0, sniperLong);
        aimH = of.aimH;
        // Slid forward or back, the optic keeps the same distance from the eye: the gun comes with it.
        out.adsDepth = of.adsDepth - opticSlide * 0.01;
        out.opticMid = B::v(0, of.aimH + 1.2, z0 + 6.0);
        out.sight = B::v(0, aimH, -4);
    } else if (s.optic == 0) {
        b.box(-1.5, 6.0, 0.5, 1.5, 7.2, 9.5, kBlack);                      // mount
        // Housing as an open frame around a glass window (you aim through it).
        const RGBA fr(52, 54, 62);
        b.box(-2.3, 7.2, -1.0, 2.3, 8.2, 10.6, fr);                        // base plate
        b.box(-2.3, 11.4, -1.0, 2.3, 12.4, 10.6, fr);                      // hood
        b.box(-2.3, 8.2, -1.0, -1.7, 11.4, 10.6, fr);                      // left pillar
        b.box(1.7, 8.2, -1.0, 2.3, 11.4, 10.6, fr);                        // right pillar
        b.emissive(-1.7, 8.2, 11.0, 1.7, 8.2, 11.0, 1.7, 11.4, 11.0, -1.7, 11.4, 11.0, RGBA(80, 150, 210, 44));   // glass
        b.emissive(-0.25, 9.6, 11.05, 0.25, 9.6, 11.05, 0.25, 10.1, 11.05, -0.25, 10.1, 11.05, RGBA(255, 70, 60)); // dot
        out.sight = B::v(0, 9.85, 0);
    } else if (s.optic == 2) {
        b.box(-1.2, 5.8, 0, 1.2, 7.6, 3, kBlack);                           // rings
        b.box(-1.2, 5.8, 34, 1.2, 7.6, 37, kBlack);
        b.cyl(0, 9.2, -6, 0, 9.2, 46, 2.3, 2.3, 8, RGBA(24, 26, 30));       // main tube
        b.cyl(0, 9.2, 46, 0, 9.2, 54, 3.5, 3.5, 8, RGBA(18, 19, 22));       // objective bell
        b.cyl(0, 9.2, -6, 0, 9.2, -10, 3.0, 2.4, 8, RGBA(18, 19, 22));      // eyepiece
        b.box(-0.8, 11.5, 14, 0.8, 13.4, 17, kMetal);                       // elevation turret
        b.box(2.3, 8.4, 14, 4.0, 10.0, 17, kMetal);                         // windage turret
        b.emissive(-2.8, 6.4, 54.1, 2.8, 6.4, 54.1, 2.8, 12.0, 54.1, -2.8, 12.0, 54.1, RGBA(80, 150, 210));
        out.sight = B::v(0, 9.2, -10);
    } else {
        out.sight = B::v(0, s.sightH, -10);
    }

    // ---- bipod (folded) ----
    if (s.bipod) {
        b.box(-1.8, -3.6, s.guardEnd - 14, 1.8, -2.4, s.guardEnd - 2, kMetal);
        b.cyl(-1.6, -3.4, s.guardEnd - 12, -2.4, -3.5, s.guardEnd + 8, 0.4, 0.4, 6, kMetalLight);
        b.cyl(1.6, -3.4, s.guardEnd - 12, 2.4, -3.5, s.guardEnd + 8, 0.4, 0.4, 6, kMetalLight);
    }

    // ---- foregrip ----
    if (gripId != attach::NONE) {
        const double gz = s.handZ + 7.5 + (rails ? p.fit.gripSlide : 0);   // with rails it slides along the handguard
        out.gripMid = B::v(0, gripId == attach::BIPOD ? -4.0 : -6.5, gripId == attach::BIPOD ? gz + 8.0 : gz + (gripId == attach::VERTICAL_GRIP ? 0.0 : 1.8));
        if (gripId == attach::BIPOD) {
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
    if (p.suppressor) {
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
    } else {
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
        // Rails round the handguard: sides, top and underneath, with cross-slots.
        const RGBA rail(28, 29, 33), teeth(20, 21, 24);
        const double r0 = s.guardStart + 3.0, r1 = s.guardEnd - 1.0;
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
        out.railSpot[0] = B::v(0, 7.4, 6.0);
        out.railSpot[1] = B::v(0, 5.6, mid + 6);
        out.railSpot[2] = B::v(5.4, 0.4, mid - 6);
        out.railSpot[3] = B::v(0, -5.6, mid + 4);
    }
    if (laserId != attach::NONE) {
        // On the right side of the handguard, a few centimetres back from its end, unless rails let you put it
        // on another side and slide it.
        static const double sideX[4] = {5.2, -5.2, 0.0, 0.0};
        static const double sideY[4] = {0.4, 0.4, 5.4, -5.6};
        const int side = rails ? p.fit.laserSide : 0;
        const double lx = rails ? sideX[side] : 3.8;
        const double ly = rails ? sideY[side] : 0.4;
        const double lz = s.guardEnd - 12.0 + (rails ? p.fit.laserSlide : 0);
        addLaser(b, attach::def(laserId).laser, lx, ly, lz, out);
    }
    if (lightId != attach::NONE) {
        // The flashlight rides the other side of the handguard from the laser (left, or right if the laser is there).
        const m3::V3 keep = out.laserLens;
        const bool laserLeft = laserId != attach::NONE && rails && p.fit.laserSide == 1;
        addLaser(b, 4, laserLeft ? 3.8 : -3.8, 0.4, s.guardEnd - 12.0, out);
        if (laserId != attach::NONE) {
            out.laserLens = keep;   // the laser's beam and drag handle stay with the laser
        }
    }
    if (!p.suppressor && muzzleId != attach::NONE) {
        const double z0 = s.barrelEnd - 1.0;
        if (muzzleId == attach::MUZZLE_BRAKE) {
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
    out.eject = B::v(2.4, 2.6, 4);
    out.sightHeight = aimH * kCm;

    // ---- hands and arms (layer 1: always drawn over the gun) ----
    const RGBA gl = p.glove;
    const RGBA sl = p.sleeve;
    if (p.firingHand) {
        hand(b, {}, 0.4, -9.6, -9.6, 1.9, 4.2, -52, false, gl, 1);
        forearm(b, {}, 1.4, -11.2, -13.4, 7.5, -22.0, -42.0, 2.6, 3.5, sl, gl, 1);
    }
    {
        double canCenter = s.barrelEnd - 3 + p.canOff * 34 + 10;
        double hz = s.handZ - (st == loadout::GunStyle::Shotgun ? p.pump : 0)
                + (p.suppressor ? (canCenter - s.handZ) * p.supportBlend : 0.0);
        const int sLayer = p.supportBehind ? -1 : 1;
        const double hz0 = hz;
        // Reloading: the hand leaves the handguard for the magazine (or, on the shotgun, goes to the belt for shells).
        double hdx = 0, hdy = 0, hdz = 0;
        if (p.reload >= 0 && s.mag == 5) {
            const ShellReload sr = shellReload(p.reload, p.shells, p.shellFrom, p.shellTo, p.shellBack);
            const double px = -1.0, py = -13.0, pz = 5.0;   // palm at the loading port
            hdx = sr.hand * (px + sr.px + 1.2);
            hdy = sr.hand * (py + sr.py + 4.4);
            hdz = sr.hand * (pz + sr.pz - hz);
            if (sr.shell) {
                const double sx = -1.2 + hdx + 0.5, sy = -4.4 + hdy + 3.4 + sr.shellPush, sz = hz + hdz + 0.5;
                b.cyl(sx, sy, sz - 3.2, sx, sy, sz + 2.4, 1.05, 1.05, 8, RGBA(168, 44, 38), 1);
                b.cyl(sx, sy, sz - 3.6, sx, sy, sz - 2.4, 1.1, 1.1, 8, RGBA(196, 160, 70), 1);
            }
        } else if (p.reload >= 0) {
            const MagReload mr2 = magReload(p.reload);
            const double magZ = s.mag == 3 ? 5.0 : s.mag == 2 ? 4.5 : s.mag == 4 ? 4.8 : s.mag == 1 ? 8.0 : 6.5;
            hdx = mr2.hand * 2.4;
            hdy = mr2.hand * (-13.0 - mr2.drop + 4.4);
            hdz = mr2.hand * (magZ - 1.0 - hz);
        }
        const double hx = -1.2 + hdx, hy = -4.4 + hdy;
        hz += hdz;
        // Support hand: palm under the handguard, fingers curling up the side.
        b.boxR(hx, hy, hz, 3.9, 1.5, 4.8, 0, 0, 0, gl, sLayer);
        for (int i = 0; i < 4; i++) {
            double fz = hz - 3.0 + i * 2.0;
            b.boxR(hx - 3.4, hy + 3.0, fz, 0.8, 2.8, 0.82, 0, 0, 12, gl, sLayer);
            b.boxR(hx - 3.0, hy + 5.9, fz, 0.76, 0.9, 0.78, 0, 0, 60, B::tone(gl, 1.15), sLayer);
        }
        b.boxR(hx + 3.6, hy + 1.8, hz - 1.0, 0.9, 1.0, 2.8, 0, 14, 0, gl, sLayer);   // thumb on the far side
        forearm(b, {}, hx - 1.0, hy - 1.2, hz - 5.4, -14.0, -16.0, hz0 - 38.0, 2.5, 3.5, sl, gl, sLayer);
    }
}

// ---- pistols ----

// The pistol slide's rear edge, as buildPistol computes it, for details that follow the slide.
double sz0Detail(const Params& p, bool /*machine*/) {
    return -4.4 - p.slide;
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
    b.tube(0, {gripAt(0, 0), gBottom}, 1.75, 2.7, gripC, gripC, 0);
    // Reloading: the magazine slides out of the bottom of the grip, is dropped, and a fresh one is pushed home.
    const MagReload mr = revolver ? MagReload{} : magReload(p.reload);
    const double pd = mr.drop;
    const double extra = machine ? magLen + (extMag ? 6.0 : 0.0) : magLen;
    if (mr.magShown && !revolver) {
        if (pd > 0.05) {
            b.tube(0, {gBottom, gripAt(gripLen + pd, 0)}, 1.5, 2.0, RGBA(28, 29, 33), RGBA(70, 72, 80), 0);   // the magazine body clear of the grip
        }
        if (magLen > 0) {
            b.tube(0, {gripAt(gripLen + pd, 0), gripAt(gripLen + pd + extra, 0)}, machine ? 1.7 : 1.8, machine ? 2.3 : 2.55,
                   RGBA(28, 29, 33), RGBA(70, 72, 80), machine ? 2.4 : 0);
        }
    }
    const double baseU = gripLen + pd + (revolver ? 0.0 : extra);
    if (!revolver) {
        if (mr.magShown) {
            const auto m = gripAt(baseU + 0.3, 0);   // the magazine's floorplate, one flat piece square to the grip
            b.boxR(0, m.first, m.second, 1.95, 0.6, 3.0, -14, 0, 0, RGBA(14, 15, 17));
        }
    } else {
        const auto m = gripAt(gripLen, 0);        // a revolver's butt cap
        b.boxR(0, m.first, m.second, 1.85, 0.5, 2.9, -14, 0, 0, kWoodDark);
    }
    // Front-strap ridges and the checkered side panels.
    for (int k = 0; k < 5; k++) {
        const auto r = gripAt(3.0 + k * 1.6, 2.7);
        b.boxR(0, r.first, r.second, 1.5, 0.3, 0.1, -14, 0, 0, revolver ? kWoodDark : B::tone(kPoly, 1.4));
    }
    if (p.fit.hasRails()) {
        out.railSpot[0] = B::v(0, revolver ? 5.0 : 6.0, revolver ? 0.0 : -1.0);
        out.railSpot[1] = B::v(0, revolver ? 3.2 : 3.4, revolver ? 18.0 : 12.0);
        out.railSpot[2] = B::v(2.8, -1.0, revolver ? 8.0 : 5.0);
        out.railSpot[3] = B::v(0, -4.6, revolver ? 8.0 : 6.0);
    }
    if (laserId != attach::NONE) {
        // Under the frame, ahead of the trigger guard (or, with rails, on any side).
        static const double sideX[4] = {2.5, -2.5, 0.0, 0.0};
        static const double sideY[4] = {-1.6, -1.6, 2.8, -3.9};
        const bool rails = p.fit.hasRails();
        const int side = rails ? p.fit.laserSide : 3;
        const double lz = (revolver ? 6.0 : 3.5) + (rails ? p.fit.laserSlide * 0.5 : 0.0);
        addLaser(b, attach::def(laserId).laser, rails ? sideX[side] : 0.0,
                 rails ? sideY[side] : (revolver ? -2.6 : -3.9), lz, out);
    }
    if (lightId != attach::NONE) {
        // Under the frame like a laser would sit; with a laser fitted too, on the left of the frame.
        const m3::V3 keep = out.laserLens;
        const bool both = laserId != attach::NONE;
        addLaser(b, 4, both ? -2.5 : 0.0, both ? -1.6 : (revolver ? -2.6 : -3.9), revolver ? 6.0 : 3.5, out);
        if (both) {
            out.laserLens = keep;
        }
    }
    // Pins, release and lanyard ring.
    b.cyl(-1.65, -0.4, -2.2, 1.65, -0.4, -2.2, 0.3, 0.3, 6, kMetalLight);                       // takedown pin
    b.box(1.5, -4.4, 0.0, 2.0, -3.4, 1.2, kMetalLight);                                         // magazine release
    {
        const auto l = gripAt(11.0, -3.3);                                                       // lanyard loop behind the backstrap
        b.boxR(0, l.first, l.second, 0.3, 0.9, 0.6, -14, 0, 0, kMetalLight);
        b.boxR(0, l.first, l.second - 0.6, 0.3, 0.9, 0.12, -14, 0, 0, kBlack);
    }
    // Trigger guard and trigger.
    b.box(-0.4, -5.2, 1.8, 0.4, -1.0, 2.6, kBlack);
    b.box(-0.4, -5.6, -1.0, 0.4, -4.8, 2.6, kBlack);
    b.box(-0.35, -4.2, 0.2, 0.35, -1.0, 1.0, kMetalLight);

    if (revolver) {
        b.box(-1.5, -3.4, -4, 1.5, 1.8, 3, RGBA(62, 64, 72));                        // frame
        // Reloading: the cylinder swings out to the left, the spent cases fall, fresh rounds go in, it swings shut.
        const double rt = p.reload;
        const double open = rt < 0 ? 0.0 : lerpStep(rt, 0.1, 0.25, 0, 1) * (1.0 - lerpStep(rt, 0.8, 0.92, 0, 1));
        const double cx0 = -5.5 * open;
        b.cyl(cx0, 0.6, 3, cx0, 0.6, 10.5, 2.9, 2.9, 8, RGBA(80, 82, 92));           // cylinder
        const RGBA brass(196, 160, 70);
        for (int k = 0; k < 6; k++) {
            double a = k * 3.14159 / 3;
            const double fx = cx0 + 2.6 * std::cos(a) * 0.9, fy = 0.6 + 2.7 * std::sin(a);
            b.box(fx - 0.4, fy - 0.4, 3, fx + 0.4, fy + 0.4, 10.4, RGBA(36, 38, 44));   // flutes
            if (rt >= 0.3 && rt < 0.5) {
                const double fall = (rt - 0.3) / 0.2 * 26.0;   // the spent cases drop out
                b.box(fx - 0.4, fy - 0.4 - fall, 4.5, fx + 0.4, fy + 0.4 - fall, 8.5, brass, 1);
            } else if (rt >= 0.5 && rt < 0.8) {
                const double rise = 9.0 * (1.0 - lerpStep(rt, 0.5, 0.72, 0, 1));   // fresh rounds come up out of the hand
                b.box(fx - 0.4, fy - 0.4 - rise, 4.5, fx + 0.4, fy + 0.4 - rise, 8.5, brass, 1);
            }
        }
        b.cyl(0, 0.9, 10.5, 0, 0.9, 25.5, 0.95, 0.95, 8, RGBA(76, 78, 88));          // barrel
        b.cyl(0, -0.6, 10.5, 0, -0.6, 22, 0.8, 0.8, 8, RGBA(56, 58, 66));            // ejector rod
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
            const OpticFit of = fitOptic(b, opticId, 1.8, -4.0, false, true);
            out.sight = B::v(0, of.aimH, -2.0);
            out.sightHeight = of.aimH * kCm;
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
        b.box(-1.5, 1.8, sz0, 1.5, 3.6, sz1, B::tone(slide, 1.25));                   // lit top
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
        b.box(-0.18, 4.3, sz1 - 1.3, 0.18, 4.7, sz1 - 0.9, RGBA(190, 255, 180));
        if (opticId == attach::NONE) {
            b.box(-0.9, 4.2, sz0 + 0.8, -0.5, 4.8, sz0 + 1.1, RGBA(190, 255, 180));
            b.box(0.5, 4.2, sz0 + 0.8, 0.9, 4.8, sz0 + 1.1, RGBA(190, 255, 180));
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
            const OpticFit of = fitOptic(b, opticId, 3.6, sz0 + 2.0, false, true);
            out.sight = B::v(0, of.aimH, sz0 + 2.0);
            out.sightHeight = of.aimH * kCm;
        }
        if (comp) {
            b.cyl(0, 0.9, sz1 + 1.4 + p.slide - 1.0, 0, 0.9, sz1 + 4.0 + p.slide, 1.15, 1.15, 8, RGBA(18, 19, 22));
            for (int k = 0; k < 2; k++) {
                b.box(-0.3, 1.8, sz1 + 1.6 + p.slide + k * 1.0, 0.3, 2.3, sz1 + 2.2 + p.slide + k * 1.0, kBlack);
            }
            out.muzzle = B::v(0, 0.9, sz1 + 4.0 + p.slide);
        }
        out.eject = B::v(1.6, 1.6, sz0 + 8);
        if (p.suppressor) {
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
    }

    // A safety lever on the slide, a bumper on the magazine and a rib along the slide top.
    if (!revolver) {
        b.cyl(-1.45, 2.3, sz0Detail(p, machine) + 4.2, -2.0, 2.3, sz0Detail(p, machine) + 4.2, 0.5, 0.5, 6, kMetalLight);
        b.box(-0.35, 3.55, sz0Detail(p, machine) + 3.0, 0.35, 3.8, sz0Detail(p, machine) + 17.0, RGBA(30, 31, 35));
    }
    // Fine detail: checkered grip panels, grip screw, backstrap and frame seams.
    for (int side = -1; side <= 1; side += 2) {
        const double x = side * 1.78;
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 3; c++) {
                const auto d = gripAt(3.0 + r * 1.5, -1.4 + c * 1.4);
                b.boxR(x, d.first, d.second, 0.06, 0.4, 0.4, -14, 0, 0, RGBA(10, 10, 12));
            }
        }
        const auto sc = gripAt(4.5, 0.0);
        b.cyl(side * 1.7, sc.first, sc.second, side * 1.95, sc.first, sc.second, 0.35, 0.35, 6, kMetalLight);     // grip screw
    }
    {
        const auto bk = gripAt(gripLen / 2, -2.75);
        b.boxR(0, bk.first, bk.second, 0.5, gripLen / 2, 0.1, -14, 0, 0, B::tone(frame, 1.5));                     // backstrap
    }
    if (!revolver) {
        b.box(-1.55, -3.3, -4, -1.5, -3.15, 12.5, RGBA(10, 10, 12));                              // frame seam
        b.box(-1.5, -1.9, sz0Detail(p, machine) + 2.0, -1.55, -1.3, sz0Detail(p, machine) + 4.6, kMetalLight);   // slide stop
        b.box(-0.35, 2.2, sz0Detail(p, machine) - 0.5, 0.35, 3.2, sz0Detail(p, machine) + 0.1, kBlack);          // hammer spur
    }

    // Hands: firing hand around the grip, support hand cupping it from below.
    const RGBA gl = p.glove;
    const RGBA sl = p.sleeve;
    if (p.firingHand) {
        b.boxR(-0.2, -6.2, -4.4, 2.6, 4.2, 3.6, -14, 0, 0, gl, 1);
        for (int i = 0; i < 3; i++) {
            b.boxR(0.2, -5.0 - i * 1.9, 0.5, 1.4, 0.82, 1.6, -14, 0, 0, gl, 1);
        }
        b.boxR(1.9, -1.4, -2.2, 0.8, 0.85, 3.2, 0, -6, 0, gl, 1);     // thumb along the frame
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
        } else {
            const auto tgt = gripAt(gripLen + 1.5 + pd, 0);
            hdx = h * 1.6;
            hdy = h * (tgt.first + 11.4 - 1.0);
            hdz = h * (tgt.second + 0.4);
        }
    }
    b.boxR(-1.6 + hdx, -11.4 + hdy, -0.4 + hdz, 3.0, 1.4, 2.8, -14 * (1.0 - p.supportBlend), 0, 0, gl, sLayer);   // support hand underneath
    for (int i = 0; i < 3; i++) {
        b.boxR(-2.4 - i * 0.1 + hdx, -8.0 - i * 1.7 + hdy, 1.0 + hdz, 0.8, 0.9, 1.5, 0, 0, 30, B::tone(gl, 1.1), sLayer);
    }
    b.boxR(1.8 + hdx, -7.6 + hdy, -0.6 + hdz, 0.85, 0.9, 2.6, 0, 8, 0, gl, sLayer);
    forearm(b, {}, -3.0 + hdx, -13.0 + hdy, -2.0 + hdz, -12.0, -22.0, -26.0, 2.5, 3.4, sl, gl, sLayer);
}

} // namespace

Result build(const Params& p) {
    Result out;
    B b;
    const loadout::WeaponDef& wd = loadout::def(p.weapon);
    const bool pistol = wd.style == loadout::GunStyle::Pistol || wd.style == loadout::GunStyle::Revolver
            || wd.style == loadout::GunStyle::MachinePistol;
    if (pistol) {
        buildPistol(b, p, wd.style, out);
    } else {
        Spec s = specFor(wd.style);
        out.adsDepth = wd.style == loadout::GunStyle::Sniper ? 0.38 : 0.30;   // an optic may move it
        buildLong(b, p, s, wd.style, out);
    }
    out.model = std::move(b.M);
    return out;
}

} // namespace gunmodel

namespace gunmodel {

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
    return {{0.0, -gun.sightHeight, gun.adsDepth}, 0.0, 0.0};
}

} // namespace gunmodel

namespace gunmodel {

m3::Model buildMelee(int kind, RGBA glove, RGBA sleeve) {
    B b;
    const RGBA steel(168, 174, 184), steelDark(104, 110, 120), grip(28, 29, 33);
    switch (kind) {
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
    b.boxR(0, 0, -4.2, 2.9, 2.4, 3.8, 0, 0, 0, glove, 1);
    for (int i = 0; i < 4; i++) {
        b.boxR(-2.2 + i * 1.5, 1.6, -4.2, 0.7, 0.9, 3.2, 0, 0, 0, B::tone(glove, 1.15), 1);
    }
    b.boxR(2.6, -0.4, -2.2, 0.9, 1.0, 2.4, 0, 10, 0, glove, 1);
    forearm(b, {}, 0.2, -1.6, -8.5, 3.4, -11.0, -32.0, 2.5, 3.4, sleeve, glove, 1);
    return std::move(b.M);
}

} // namespace gunmodel
