#pragma once

// The gun viewer's set-up (tools/gunview.cpp on the CPU raster, `fpsgame-ogre --gunview` on OGRE, V08): its
// arguments, the views (hip, aimed, side, and with --bare top and back), each view's model build and pose, the file
// names and the 2D decorations (background, crosshair, muzzle marker). Both renderers share it so their pictures
// are the same shots. No platform code.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/Attachments.h"
#include "core/Weapons.h"
#include "gfx/GunModels.h"
#include "gfx/Model3D.h"

namespace gunviews {

constexpr int kWidth = 1200, kHeight = 800;

struct Args {
    std::string dir = ".";
    std::vector<int> ids;
    attach::Fit fit;
    double reload = -1;   // --reload 0..1: the hand and magazine mid-reload
    bool bare = false;    // --bare: no hands or arms, plus top and back views
    bool can = false;     // --can: the suppressor in every view
};

// argv[first] is the output directory; the rest are options and weapon ids (none: every weapon).
inline Args parse(int argc, char** argv, int first) {
    Args a;
    if (argc > first) a.dir = argv[first];
    for (int i = first + 1; i < argc; i++) {
        const std::string s = argv[i];
        if (s == "--bare") {
            a.bare = true;
        } else if (s == "--reload" && i + 1 < argc) {
            a.reload = std::atof(argv[++i]);
        } else if (s == "--slide" && i + 3 < argc) {
            // --slide SLOT SIDE CM: slide a fitted laser (4) / light (6) / grip (2) to CM on side SIDE (0 right,
            // 1 left, 3 under)
            const int slot = std::atoi(argv[++i]);
            const int side = std::atoi(argv[++i]);
            const double cm = std::atof(argv[++i]);
            if (slot == attach::LASER) { a.fit.laserSide = side; a.fit.laserSlide = cm; }
            if (slot == attach::LIGHT) { a.fit.lightSide = side; a.fit.lightSlide = cm; }
            if (slot == attach::GRIP) { a.fit.gripSlide = cm; }
        } else if (s == "--can") {
            a.can = true;
        } else if (s == "--fit" && i + 1 < argc) {
            int slot = 0;
            for (char* tok = std::strtok(argv[++i], ","); tok != nullptr && slot < attach::SLOT_COUNT;
                 tok = std::strtok(nullptr, ",")) {
                a.fit[slot++] = std::atoi(tok);
            }
        } else {
            a.ids.push_back(std::atoi(argv[i]));
        }
    }
    if (a.ids.empty())
        for (int i = 0; i < loadout::WEAPON_COUNT; i++) a.ids.push_back(i);
    return a;
}

inline int viewCount(const Args& a) { return a.bare ? 5 : 3; }   // 0 hip, 1 aimed, 2 side; --bare: 3 top, 4 back

// The legacy viewmodel camera at 1200 x 800.
inline m3::Camera camera() {
    m3::Camera cam;
    cam.f = 782;
    cam.cx = 600;
    cam.cy = 400;
    return cam;
}

struct Shot {
    gunmodel::Result gun;
    m3::Xform xf;
};

inline Shot shot(const Args& a, int id, int view) {
    gunmodel::Params p;
    p.weapon = id;
    p.fit = a.fit;
    p.fit.clampMounts(id);   // what the game would allow on this gun (real rails, mounts, magnifier rules)
    p.magnifierIn = std::getenv("GV_MAGIN") != nullptr;
    p.reload = a.reload;
    p.suppressor = a.can || (view == 1 && id == loadout::M4);
    p.supportBehind = view == 1;   // aimed, as the game sets it
    Shot s{gunmodel::build(p), {}};
    if (a.bare) {
        auto& ps = s.gun.model.polys;
        ps.erase(std::remove_if(ps.begin(), ps.end(), [](const m3::Poly3& q) { return q.layer >= 1; }), ps.end());
    }
    m3::Xform& xf = s.xf;
    if (view == 0) {
        gunmodel::Pose hp = gunmodel::hipPose(id);
        // Mid-reload the gun is turned the way the game turns it (gunmodel::reloadTilt).
        gunmodel::ReloadTilt rt = gunmodel::reloadTilt(id, gunmodel::magReloadDip(a.reload));
        if (const char* tune = std::getenv("GV_TILT")) {   // "mx,my,mz,pitch,yaw,roll" at full dip, for tuning
            const double d = gunmodel::magReloadDip(a.reload);
            double v[6] = {0, 0, 0, 0, 0, 0};
            std::sscanf(tune, "%lf,%lf,%lf,%lf,%lf,%lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
            rt.move = {v[0] * d, v[1] * d, v[2] * d};
            rt.pitch = v[3] * d;
            rt.yaw = v[4] * d;
            rt.roll = v[5] * d;
            if (const char* pv = std::getenv("GV_PIVOT")) {
                std::sscanf(pv, "%lf,%lf,%lf", &rt.pivot.x, &rt.pivot.y, &rt.pivot.z);
            }
        }
        xf = gunmodel::tiltedPose(hp.pitch, hp.yaw, 0, hp.pos, rt);
    } else if (view == 1) {
        gunmodel::Pose ap = gunmodel::adsPose(id, s.gun);
        xf.r = m3::Mat3();
        xf.t = ap.pos;
    } else if (view == 3) {
        xf.r = m3::Mat3::rotX(1.5708);   // from above: muzzle to the right
        xf.r = xf.r * m3::Mat3::rotY(1.5708);
        xf.t = {0.0, 0.0, id >= loadout::M9 ? 0.42 : 0.8};
    } else if (view == 4) {
        xf.r = m3::Mat3::rotY(0.0);      // down the bore from behind
        xf.t = {0.0, -0.02, 0.5};
    } else {
        const loadout::GunStyle st = loadout::def(id).style;
        const bool handgun = st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver
                || st == loadout::GunStyle::MachinePistol;
        xf.r = m3::Mat3::rotY(a.bare ? 1.5708 : 1.35) * m3::Mat3::rotX(a.bare ? 0.0 : 0.12);
        xf.t = {0.0, -0.02, a.bare ? (handgun ? 0.42 : 0.8) : 1.1};
        if (a.bare) {
            // Framed by its own length: centred along the bore, far enough back to fit.
            double z0 = 1e9, z1 = -1e9;
            for (const m3::Poly3& q : s.gun.model.polys) {
                for (int k = 0; k < q.n; k++) {
                    z0 = std::min(z0, q.p[k].z);
                    z1 = std::max(z1, q.p[k].z);
                }
            }
            xf.t.x = -(z0 + z1) / 2;
            xf.t.z = std::max(handgun ? 0.42 : 0.6, (z1 - z0) * 0.85);
            if (handgun) {
                xf.t.y = 0.03;   // the handguns hang below the bore: centre them
            }
        }
    }
    return s;
}

inline std::string fileName(const Args& a, int id, int view) {
    char name[512];
    std::snprintf(name, sizeof name, "%s/gun_%d_%s%s.png", a.dir.c_str(), id,
                  view == 0 ? "hip" : view == 1 ? "ads" : view == 2 ? "side" : view == 3 ? "top" : "back",
                  a.reload >= 0 ? ("_rl" + std::to_string(static_cast<int>(a.reload * 100))).c_str() : "");
    return name;
}

// RGBA8, kWidth x kHeight, top row first.
inline void put(std::vector<unsigned char>& px, int x, int y, RGBA c) {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
    unsigned char* p = &px[(static_cast<size_t>(y) * kWidth + x) * 4];
    const double al = c.a / 255.0;
    p[0] = static_cast<unsigned char>(p[0] * (1 - al) + c.r * al);
    p[1] = static_cast<unsigned char>(p[1] * (1 - al) + c.g * al);
    p[2] = static_cast<unsigned char>(p[2] * (1 - al) + c.b * al);
    p[3] = 255;
}

// The background behind the gun: a dark blue-grey gradient, lighter downwards.
inline RGBA background(int y) {
    const int sh = 70 + y * 60 / kHeight;
    return RGBA(sh, sh + 8, sh + 18);
}

// Crosshair at the middle and a red cross on the muzzle; returns the muzzle's screen point.
inline m3::V3 decorate(std::vector<unsigned char>& px, const Shot& s) {
    for (int d = -10; d <= 10; d++) {
        put(px, 600 + d, 400, RGBA(255, 255, 255, 160));
        put(px, 600, 400 + d, RGBA(255, 255, 255, 160));
    }
    const m3::V3 mp = m3::project(s.xf.apply(s.gun.muzzle), camera());
    for (int d = -4; d <= 4; d++) {
        put(px, static_cast<int>(mp.x) + d, static_cast<int>(mp.y), RGBA(255, 60, 60));
        put(px, static_cast<int>(mp.x), static_cast<int>(mp.y) + d, RGBA(255, 60, 60));
    }
    return mp;
}

} // namespace gunviews
