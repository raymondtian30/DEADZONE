#include "WeatherCheck.h"
#include "MetalScreenshots.h"
#include "OgreSpace.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "WorldFog.h"

#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreTextureGpuManager.h"
#include "OgreWindow.h"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace platform {
namespace {
Image frame(Ogre::Root& root, Ogre::Window& window) {
    root.renderOneFrame();
    root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
    root.renderOneFrame();
    auto image = MetalScreenshots(root, window).readComposedFrame();
    if (!image) throw std::runtime_error("Frame capture failed");
    return *image;
}

void save(const Image& image, const std::string& path) {
    if (!StbImages().writePng(path, image)) throw std::runtime_error("Could not write " + path);
}

// The unit ray (OGRE space) through drawable pixel (ix, iy) of a frame `scale` drawable pixels per view pixel.
ogrespace::V3 pixelRay(const w3d::View& v, double scale, int ix, int iy) {
    const ogrespace::Basis b = ogrespace::cameraBasis(v);
    const ogrespace::Extents e = ogrespace::extents(v);
    const double px = (ix + 0.5) / scale, py = (iy + 0.5) / scale;
    const double tx = e.left + px / v.w * (e.right - e.left), ty = e.top - py / v.h * (e.top - e.bottom);
    ogrespace::V3 r{b.right.x * tx + b.up.x * ty - b.back.x, b.right.y * tx + b.up.y * ty - b.back.y,
                    b.right.z * tx + b.up.z * ty - b.back.z};
    const double len = std::sqrt(ogrespace::dot(r, r));
    return {r.x / len, r.y / len, r.z / len};
}
} // namespace

void checkFog(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    // Ground from the eye out to 9,000 units, and a wall 2,000 units tall at x = 5,000: the height term thins the fog
    // up the wall, the distance term thickens it along the ground, and the sun ahead brightens it.
    constexpr float kWallX = 5000;
    w3d::MeshData mesh;
    mesh.box(-200, -6000, -8, 9000, 6000, 0, 0x8a8a8a, w3d::kPlastic, 0, false);
    mesh.box(kWallX, -6000, 0, kWallX + 40, 6000, 2000, 0x5a6a7a, w3d::kPlastic, 0, false);
    world.setStatic(mesh);
    w3d::View view;
    view.w = 1200, view.h = 800, view.cx = 600, view.cy = 400, view.focal = 780;
    view.ex = 0, view.ey = 0, view.ez = 85, view.yaw = 0.15, view.pitch = 0.08;
    view.sunDir[0] = 0.9f, view.sunDir[1] = 0.15f, view.sunDir[2] = 0.25f;
    view.sunCol[0] = 0.9f, view.sunCol[1] = 0.84f, view.sunCol[2] = 0.75f;
    view.sunShadow = 0;
    view.fog[0] = 0.64f, view.fog[1] = 0.67f, view.fog[2] = 0.72f;
    view.fogPerUnit = 0.0004f;
    view.fogMax = 0.92f;
    world.setCamera(view);
    world.setFog(false);
    const Image off = frame(root, window);
    world.setFog(true);
    const Image on = frame(root, window);
    save(off, directory + "/fog-off.png");
    save(on, directory + "/fog-on.png");
    if (off.width != on.width || off.height != on.height) throw std::runtime_error("Fog frames differ in size");
    const double scale = double(on.width) / view.w;
    const worldfog::Params params = worldfog::fromView(view);
    const ogrespace::V3 eye = ogrespace::toOgre(view.ex, view.ey, view.ez);
    Image errors{on.width / 8, on.height / 8, std::vector<uint8_t>(size_t(on.width / 8) * (on.height / 8) * 4, 0)};
    double sum = 0, worst = 0, ground = 0, wall = 0;
    size_t samples = 0, groundN = 0, wallN = 0, over = 0, clipped = 0;
    int worstX = 0, worstY = 0;
    double worstT = 0;
    bool worstWall = false;
    for (int iy = 4; iy < on.height; iy += 8) {
        for (int ix = 4; ix < on.width; ix += 8) {
            const ogrespace::V3 r = pixelRay(view, scale, ix, iy);
            // OGRE x is game x, OGRE y is game z.
            double t = 1e30;
            bool onWall = false;
            if (r.y < -1e-4) t = -eye.y / r.y;   // the ground's top (game z 0)
            if (r.x > 1e-4) {
                const double tw = (kWallX - eye.x) / r.x;
                if (tw < t && eye.y + r.y * tw <= 2000) t = tw, onWall = true;
            }
            if (t > 1e29) continue;   // the empty background: no surface, no fog
            const double hitX = eye.x + r.x * t;
            if (!onWall && hitX > kWallX - 40) continue;   // near the wall's foot (its edge pixels)
            if (onWall && eye.y + r.y * t > 1960) continue;   // its top edge
            const size_t at = (size_t(iy) * on.width + ix) * 4;
            // A clipped input (the sun's highlight) hides the value the shader fogged.
            if (off.pixels[at] >= 254 || off.pixels[at + 1] >= 254 || off.pixels[at + 2] >= 254) {
                ++clipped;
                continue;
            }
            float in[3], expect[3];
            for (int c = 0; c < 3; ++c) in[c] = worldfog::decode(off.pixels[at + c] / 255.0f);
            worldfog::apply(params, r, float(t), in, expect);
            double err = 0;
            for (int c = 0; c < 3; ++c)
                err = std::max(err, std::abs(double(on.pixels[at + c]) - 255.0 * worldfog::encode(expect[c])));
            sum += err;
            if (err > 6) ++over;
            if (iy / 8 < errors.height && ix / 8 < errors.width) {
                uint8_t* e = &errors.pixels[(size_t(iy / 8) * errors.width + ix / 8) * 4];
                e[0] = uint8_t(std::min(255.0, err * 20)), e[1] = onWall ? 80 : 0, e[3] = 255;
            }
            if (err > worst) worstX = ix, worstY = iy, worstT = t, worstWall = onWall;
            worst = std::max(worst, err);
            ++samples;
            (onWall ? wall : ground) += double(on.pixels[at]) - off.pixels[at];
            ++(onWall ? wallN : groundN);
        }
    }
    save(errors, directory + "/fog-error.png");
    const double mean = samples ? sum / samples : 1e9;
    std::cout << "F01 fog check: " << samples << " pixels (" << groundN << " ground, " << wallN << " wall), mean error "
              << mean << " levels, worst " << worst << "; mean red rise ground " << (groundN ? ground / groundN : 0)
              << ", wall " << (wallN ? wall / wallN : 0) << "; " << over << " over 6 levels, " << clipped << " clipped inputs skipped; worst at (" << worstX << ", "
              << worstY << ") " << (worstWall ? "wall" : "ground") << " distance " << worstT << '\n';
    // 8-bit input and output: one level of rounding each way, plus edge pixels where the ray meets two surfaces.
    if (samples < 10000 || groundN < 1000 || wallN < 1000 || mean > 1.5 || worst > 4 || clipped > samples / 10)
        throw std::runtime_error("F01 fog check failed");
    std::cout << "F01 fog check passed\n";
}
} // namespace platform
