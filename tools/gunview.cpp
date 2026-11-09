// Offline model viewer: renders each weapon with the game's 3D code into
// PNG files (software rasteriser, no window needed).
//
//   make gunview && build/gunview out_dir [--fit optic,muzzle,grip,mag,laser,rail,light,magnifier,mount] [weapon_id ...]
//   (GV_MAGIN=1 shows a fitted magnifier flipped in)
//   (--bare drops the hands; --fit takes attachment ids from core/Attachments.h, 0 = stock; --can fits the
//   suppressor in every view)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/Weapons.h"
#include "gfx/GunModels.h"
#include "gfx/Model3D.h"
#include "gfx/Raster3D.h"
#include "raylib.h"

namespace {

struct Img {
    int w, h;
    std::vector<unsigned char> px;   // RGBA
    Img(int w_, int h_) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_ * 4) {}
    void set(int x, int y, RGBA c) {
        if (x < 0 || y < 0 || x >= w || y >= h) {
            return;
        }
        unsigned char* p = &px[(static_cast<size_t>(y) * w + x) * 4];
        double a = c.a / 255.0;
        p[0] = static_cast<unsigned char>(p[0] * (1 - a) + c.r * a);
        p[1] = static_cast<unsigned char>(p[1] * (1 - a) + c.g * a);
        p[2] = static_cast<unsigned char>(p[2] * (1 - a) + c.b * a);
        p[3] = 255;
    }
};

void fillPoly(Img& img, const m3::Poly2& q) {
    double minY = 1e9, maxY = -1e9;
    for (int i = 0; i < q.n; i++) {
        minY = std::min(minY, q.y[i]);
        maxY = std::max(maxY, q.y[i]);
    }
    for (int y = std::max(0, static_cast<int>(std::floor(minY))); y <= std::min(img.h - 1, static_cast<int>(maxY)); y++) {
        double sy = y + 0.5;
        double xl = 1e9, xr = -1e9;
        for (int i = 0; i < q.n; i++) {
            int j = (i + 1) % q.n;
            double y0 = q.y[i], y1 = q.y[j];
            if ((y0 <= sy && y1 > sy) || (y1 <= sy && y0 > sy)) {
                double t = (sy - y0) / (y1 - y0);
                double x = q.x[i] + (q.x[j] - q.x[i]) * t;
                xl = std::min(xl, x);
                xr = std::max(xr, x);
            }
        }
        for (int x = std::max(0, static_cast<int>(std::floor(xl))); x <= std::min(img.w - 1, static_cast<int>(xr)); x++) {
            img.set(x, y, q.color);
        }
    }
}

void edge(Img& img, double x0, double y0, double x1, double y1, RGBA c) {
    int n = static_cast<int>(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0))) + 1;
    for (int i = 0; i <= n; i++) {
        img.set(static_cast<int>(x0 + (x1 - x0) * i / n), static_cast<int>(y0 + (y1 - y0) * i / n), c);
    }
}

void save(const Img& img, const std::string& path) {
    Image im{};
    im.data = const_cast<unsigned char*>(img.px.data());
    im.width = img.w;
    im.height = img.h;
    im.mipmaps = 1;
    im.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    ExportImage(im, path.c_str());
}

} // namespace

int main(int argc, char** argv) {
    SetTraceLogLevel(LOG_WARNING);
    std::string dir = argc > 1 ? argv[1] : ".";
    std::vector<int> ids;
    attach::Fit fit;
    double reloadT = -1;
    bool bare = false;   // leave the hands and arms out so the gun itself can be checked
    bool can = false;    // --can: the suppressor on in every view
    for (int i = 2; i < argc; i++) {
        if (std::string(argv[i]) == "--bare") {
            bare = true;
            continue;
        }
        if (std::string(argv[i]) == "--reload" && i + 1 < argc) {
            reloadT = std::atof(argv[++i]);   // reload progress 0..1: shows the hand and magazine mid-reload
            continue;
        }
        if (std::string(argv[i]) == "--slide" && i + 3 < argc) {
            // --slide SLOT SIDE CM: slide a fitted laser (4) / light (6) / grip (2) to CM on side SIDE (0 right,
            // 1 left, 3 under)
            const int slot = std::atoi(argv[++i]);
            const int side = std::atoi(argv[++i]);
            const double cm = std::atof(argv[++i]);
            if (slot == attach::LASER) { fit.laserSide = side; fit.laserSlide = cm; }
            if (slot == attach::LIGHT) { fit.lightSide = side; fit.lightSlide = cm; }
            if (slot == attach::GRIP) { fit.gripSlide = cm; }
            continue;
        }
        if (std::string(argv[i]) == "--can") {
            can = true;
            continue;
        }
        if (std::string(argv[i]) == "--fit" && i + 1 < argc) {
            int slot = 0;
            for (char* tok = std::strtok(argv[++i], ","); tok != nullptr && slot < attach::SLOT_COUNT;
                 tok = std::strtok(nullptr, ",")) {
                fit[slot++] = std::atoi(tok);
            }
            continue;
        }
        ids.push_back(std::atoi(argv[i]));
    }
    if (ids.empty()) {
        for (int i = 0; i < loadout::WEAPON_COUNT; i++) {
            ids.push_back(i);
        }
    }
    m3::Camera cam;
    cam.f = 782;
    cam.cx = 600;
    cam.cy = 400;
    m3::Light light;

    for (int id : ids) {
        for (int view = 0; view < (bare ? 5 : 3); view++) {   // --bare adds a top view and a front view
            // view 0: hip, 1: aimed, 2: side-on turntable shot of the model alone
            gunmodel::Params p;
            p.weapon = id;
            p.fit = fit;
            p.fit.clampMounts(id);   // what the game would allow on this gun (real rails, mounts, magnifier rules)
            p.magnifierIn = std::getenv("GV_MAGIN") != nullptr;
            p.reload = reloadT;
            p.suppressor = can || (view == 1 && id == loadout::M4);
            p.supportBehind = view == 1;   // aimed, as the game sets it
            gunmodel::Result gun = gunmodel::build(p);
            if (bare) {
                auto& ps = gun.model.polys;
                ps.erase(std::remove_if(ps.begin(), ps.end(), [](const m3::Poly3& q) { return q.layer >= 1; }), ps.end());
            }
            Img img(1200, 800);
            for (int y = 0; y < img.h; y++) {
                for (int x = 0; x < img.w; x++) {
                    int sh = 70 + y * 60 / img.h;
                    img.set(x, y, RGBA(sh, sh + 8, sh + 18));
                }
            }
            m3::Xform xf;
            if (view == 0) {
                gunmodel::Pose hp = gunmodel::hipPose(id);
                // Mid-reload the gun is turned the way the game turns it (gunmodel::reloadTilt).
                gunmodel::ReloadTilt rt = gunmodel::reloadTilt(id, gunmodel::magReloadDip(reloadT));
                if (const char* tune = std::getenv("GV_TILT")) {   // "mx,my,mz,pitch,yaw,roll" at full dip, for tuning
                    const double d = gunmodel::magReloadDip(reloadT);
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
                gunmodel::Pose ap = gunmodel::adsPose(id, gun);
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
                xf.r = m3::Mat3::rotY(bare ? 1.5708 : 1.35) * m3::Mat3::rotX(bare ? 0.0 : 0.12);
                xf.t = {0.0, -0.02, bare ? (handgun ? 0.42 : 0.8) : 1.1};
                if (bare) {
                    // Framed by its own length: centred along the bore, far enough back to fit.
                    double z0 = 1e9, z1 = -1e9;
                    for (const m3::Poly3& q : gun.model.polys) {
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
            light.perPixel = true;
            m3::RasterClip clip;
            clip.alwaysSupersample = true;
            m3::RasterOut ro;
            if (m3::rasterize(gun.model, xf, cam, light, img.w, img.h, nullptr, 1.0, ro, clip)) {
                for (int y = 0; y < ro.h; y++) {
                    for (int x = 0; x < ro.w; x++) {
                        const uint32_t c = ro.rgba[static_cast<size_t>(y) * ro.w + x];
                        const int al = static_cast<int>(c >> 24);
                        if (al == 0) {
                            continue;
                        }
                        unsigned char* d = &img.px[(static_cast<size_t>(ro.y0 + y) * img.w + ro.x0 + x) * 4];
                        d[0] = static_cast<unsigned char>(((c & 255) * al + d[0] * (255 - al)) / 255);
                        d[1] = static_cast<unsigned char>((((c >> 8) & 255) * al + d[1] * (255 - al)) / 255);
                        d[2] = static_cast<unsigned char>((((c >> 16) & 255) * al + d[2] * (255 - al)) / 255);
                    }
                }
            }
            // crosshair
            for (int d = -10; d <= 10; d++) {
                img.set(600 + d, 400, RGBA(255, 255, 255, 160));
                img.set(600, 400 + d, RGBA(255, 255, 255, 160));
            }
            // muzzle marker
            m3::V3 mz = xf.apply(gun.muzzle);
            m3::V3 mp = m3::project(mz, cam);
            for (int d = -4; d <= 4; d++) {
                img.set(static_cast<int>(mp.x) + d, static_cast<int>(mp.y), RGBA(255, 60, 60));
                img.set(static_cast<int>(mp.x), static_cast<int>(mp.y) + d, RGBA(255, 60, 60));
            }
            char name[256];
            std::snprintf(name, sizeof name, "%s/gun_%d_%s%s.png", dir.c_str(), id, view == 0 ? "hip" : view == 1 ? "ads" : view == 2 ? "side" : view == 3 ? "top" : "back", reloadT >= 0 ? ("_rl" + std::to_string(static_cast<int>(reloadT * 100))).c_str() : "");
            save(img, name);
            std::printf("%s  polys %zu  muzzle screen %.0f,%.0f\n", name, gun.model.polys.size(), mp.x, mp.y);
        }
    }
    return 0;
}
