#include "WeatherCheck.h"
#include "MetalScreenshots.h"
#include "OgreSpace.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "WorldFog.h"
#include "WorldSky.h"
#include "LensReference.h"
#include "MetalCanvas.h"
#include "core/Config.h"

#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreTextureGpuManager.h"
#include "OgreWindow.h"

#include <algorithm>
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

void checkSky(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    world.setSky(true);
    struct Case {
        const char* name;
        bool night;
        double pitch;
        float clouds = 0.5f, time = 0;
    };
    bool ok = true;
    for (const Case& k : {Case{"day", false, 0.25}, Case{"night", true, 0.35}, Case{"below", false, -0.45},
                         Case{"overcast", false, 0.3, 0.95f, 5000}, Case{"overcast-later", false, 0.3, 0.95f, 5060}}) {
        w3d::View view;
        view.w = 1200, view.h = 800, view.cx = 600, view.cy = 400, view.focal = 780;
        view.ez = 85, view.yaw = 0.4, view.pitch = k.pitch;
        // The sun a little right of the view's centre and up, so the disc and its glow are in the frame.
        const double sy = 0.55, sp = 0.3;
        view.sunDir[0] = float(std::cos(sy) * std::cos(sp)), view.sunDir[1] = float(std::sin(sy) * std::cos(sp));
        view.sunDir[2] = float(std::sin(sp));
        if (k.night) {
            const float top[] = {0.03f, 0.05f, 0.11f}, hor[] = {0.09f, 0.11f, 0.18f}, sun[] = {0.18f, 0.2f, 0.28f};
            std::copy_n(top, 3, view.skyTop), std::copy_n(hor, 3, view.skyHorizon), std::copy_n(sun, 3, view.sunCol);
            view.stars = true;
            view.sunDisc = false;
        }
        view.time = k.time;
        view.clouds = k.clouds;
        world.setCamera(view);
        const Image image = frame(root, window);
        save(image, directory + "/sky-" + k.name + ".png");
        const double scale = double(image.width) / view.w;
        const worldsky::Params params = worldsky::fromView(view);
        // Below the cloud line (ray rising under 0.01) every pixel must match. Above it the clouds' noise hashes a sine
        // of large arguments, which Metal and the CPU round differently (legacy's GPU too): there the mean colour must
        // match, and the cover must move with time.
        double sum = 0, worst = 0, gpuSky[3]{}, cpuSky[3]{};
        size_t samples = 0, over = 0, skyN = 0;
        for (int iy = 2; iy < image.height; iy += 4) {
            for (int ix = 2; ix < image.width; ix += 4) {
                const ogrespace::V3 ray = pixelRay(view, scale, ix, iy);
                float expect[3];
                worldsky::colour(params, ray, expect);
                const size_t at = (size_t(iy) * image.width + ix) * 4;
                if (ray.y > 0.01) {
                    for (int c = 0; c < 3; ++c) {
                        gpuSky[c] += image.pixels[at + c];
                        cpuSky[c] += 255.0 * std::clamp(expect[c], 0.0f, 1.0f);
                    }
                    ++skyN;
                    continue;
                }
                double err = 0;
                for (int c = 0; c < 3; ++c)
                    err = std::max(err, std::abs(double(image.pixels[at + c]) - 255.0 * std::clamp(expect[c], 0.0f, 1.0f)));
                sum += err;
                worst = std::max(worst, err);
                over += err > 3;
                ++samples;
            }
        }
        const double mean = samples ? sum / samples : 0;
        double skyErr = 0;
        for (int c = 0; c < 3; ++c) skyErr = std::max(skyErr, skyN ? std::abs(gpuSky[c] - cpuSky[c]) / skyN : 0.0);
        // Large overcast blotches make the mean depend on where the CPU's and the GPU's hashes put them: 15 levels
        // catches a missing or doubled cloud layer, not a different blotch. Parity with legacy's own clouds (the same
        // GPU sine) is measured on game captures (F02b record).
        bool pass = mean < 1.0 && over <= samples / 500 && skyErr < 15;
        if (k.time > 0) {
            // Drift: the same view a minute on has moved its clouds (the overcast cases follow each other).
            static Image earlier;
            if (k.time > 5000) {
                double moved = 0;
                for (size_t i = 0; i < image.pixels.size(); i += 4) moved += std::abs(int(image.pixels[i]) - int(earlier.pixels[i]));
                moved /= image.pixels.size() / 4;
                std::cout << "F02b clouds moved by a mean " << moved << " levels in 60 s\n";
                pass = pass && moved > 1.0;
            }
            earlier = image;
        }
        std::cout << "F02 sky check " << k.name << ": " << samples << " pixels under the clouds, mean error " << mean
                  << " levels, worst " << worst << ", " << over << " over 3 levels; " << skyN
                  << " cloud-line pixels, mean colour off by " << skyErr << " levels: " << (pass ? "pass" : "FAIL") << '\n';
        ok = ok && pass;
    }
    if (!ok) throw std::runtime_error("F02 sky check failed");
    std::cout << "F02 sky check passed\n";
}

void checkRain(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    w3d::MeshData mesh;
    mesh.box(-2000, -2000, -8, 2000, 2000, 0, 0x8a8a8a, w3d::kPlastic, 0, false);
    mesh.box(900, -2000, 0, 940, 2000, 400, 0x5a6a7a, w3d::kPlastic, 0, false);   // its face at x 2900 once shifted
    world.setFog(true);
    world.setSky(true);
    w3d::View view;
    view.ez = 85, view.yaw = 0, view.pitch = 0.05;
    view.sunShadow = 0;
    view.time = 3;
    auto zones = [&](bool indoor) {
        std::vector<uint32_t> grid(40 * 80, indoor ? 0xffffffffu : 0xffffff00u);   // r: indoor; this floor, other floor
        world.setZones(grid.data(), 40, 80, 100);   // 4,000 units each way from the map origin
    };
    // Shift the scene into the grid: the eye at (2000, 2000).
    view.ex = 2000, view.ey = 2000;
    for (auto& v : mesh.v) v.x += 2000, v.y += 2000;
    world.setStatic(mesh);
    struct Shot {
        const char* name;
        bool indoor;
        float sheet;
    };
    Image frames[4];
    int i = 0;
    for (const Shot& shot : {Shot{"dry", false, 0}, Shot{"rain", false, 1}, Shot{"dry-indoors", true, 0},
                             Shot{"rain-indoors", true, 1}}) {
        zones(shot.indoor);
        view.rainSheet = shot.sheet;
        world.setCamera(view);
        frames[i] = frame(root, window);
        save(frames[i], directory + "/" + shot.name + ".png");
        ++i;
    }
    // Changed pixels against the dry frame, on the level (below the wall's top) and in the sky (above it).
    auto changed = [&](const Image& a, const Image& dry, bool sky) {
        size_t n = 0, all = 0;
        const double scale = double(a.width) / view.w;
        for (int y = 0; y < a.height; y += 2)
            for (int x = 0; x < a.width; x += 2) {
                const ogrespace::V3 r = pixelRay(view, scale, x, y);
                const bool aboveWall = r.x <= 1e-4 || view.ez + r.y * ((2900 - view.ex) / r.x) > 400;   // OGRE y: game z
                if (aboveWall != sky) continue;
                ++all;
                const size_t at = (size_t(y) * a.width + x) * 4;
                int d = 0;
                for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(a.pixels[at + c]) - int(dry.pixels[at + c])));
                n += d > 2;
            }
        return std::pair<size_t, size_t>{n, all};
    };
    const auto rainLevel = changed(frames[1], frames[0], false), rainSky = changed(frames[1], frames[0], true);
    const auto inLevel = changed(frames[3], frames[2], false), inSky = changed(frames[3], frames[2], true);
    auto pct = [](std::pair<size_t, size_t> p) { return 100.0 * p.first / std::max<size_t>(1, p.second); };
    std::cout << "F02c rain check: changed by the sheets, level " << pct(rainLevel) << " %, sky " << pct(rainSky)
              << " %; with the air indoors, level " << pct(inLevel) << " %, sky " << pct(inSky) << " %\n";
    // Out of doors the streaks cover a few per cent of the view; with the eye's surroundings indoors (below 175 units)
    // the level shows none of the near sheets, and the sky (legacy: no zones there) keeps its own.
    if (pct(rainLevel) < 1 || pct(rainSky) < 1 || pct(inLevel) > pct(rainLevel) * 0.25 || pct(inSky) < 1)
        throw std::runtime_error("F02c rain check failed");
    std::cout << "F02c rain check passed\n";
}

void checkWet(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    w3d::MeshData mesh;
    mesh.box(0, 0, -8, 4000, 4000, 0, 0x8a8a8a, w3d::kAsphalt, 0, false);
    world.setStatic(mesh);
    world.setFog(true);
    world.setSky(true);
    w3d::View view;
    view.ex = 2000, view.ey = 2000, view.ez = 85, view.yaw = 0, view.pitch = -0.12;
    const float top[] = {0.03f, 0.05f, 0.11f}, hor[] = {0.09f, 0.11f, 0.18f}, sun[] = {0.12f, 0.13f, 0.18f};
    std::copy_n(top, 3, view.skyTop), std::copy_n(hor, 3, view.skyHorizon), std::copy_n(sun, 3, view.sunCol);
    std::fill_n(view.ambOut, 3, 0.18f);
    view.sunShadow = 0;
    view.sunDisc = false;
    view.fogPerUnit = 0.00005f;
    // A street lamp 700 units ahead, 200 up.
    view.lights.push_back({2700, 2000, 200, 450, 1.0f, 0.85f, 0.6f});
    view.time = 2;
    auto zones = [&](bool indoor) {
        std::vector<uint32_t> grid(40 * 80, indoor ? 0xffffffffu : 0xffffff00u);
        world.setZones(grid.data(), 40, 80, 100);
    };
    Image frames[4];
    const char* names[] = {"dry", "wet", "dry-indoors", "wet-indoors"};
    for (int i = 0; i < 4; ++i) {
        zones(i >= 2);
        view.wet = i % 2 == 1;
        view.rain = view.wet ? 0.5f : 0;
        world.setCamera(view);
        frames[i] = frame(root, window);
        save(frames[i], directory + "/" + names[i] + ".png");
    }
    const double scale = double(frames[0].width) / view.w;
    double lampX = 0, lampY = 0;
    ogrespace::ogrePixel(view, 2700, 2000, 200, lampX, lampY);
    auto diff = [&](const Image& a, const Image& b) {
        double sum = 0;
        size_t n = 0;
        for (int y = 0; y < a.height; y += 2)
            for (int x = 0; x < a.width; x += 2) {
                if (pixelRay(view, scale, x, y).y > -0.02) continue;   // the ground only
                const size_t at = (size_t(y) * a.width + x) * 4;
                for (int c = 0; c < 3; ++c) sum += std::abs(int(a.pixels[at + c]) - int(b.pixels[at + c]));
                n += 3;
            }
        return sum / std::max<size_t>(1, n);
    };
    const double outdoors = diff(frames[1], frames[0]), indoors = diff(frames[3], frames[2]);
    // The lamp's reflection: in the wet frame, the brightest ground column (summed brightness gain over the dry frame)
    // lies under the lamp.
    std::vector<double> gain(size_t(frames[0].width), 0);
    for (int y = 0; y < frames[0].height; ++y)
        for (int x = 0; x < frames[0].width; ++x) {
            if (pixelRay(view, scale, x, y).y > -0.02) continue;
            const size_t at = (size_t(y) * frames[0].width + x) * 4;
            gain[size_t(x)] += std::max(0, int(frames[1].pixels[at]) - int(frames[0].pixels[at]) + 40);
        }
    const int brightest = int(std::max_element(gain.begin(), gain.end()) - gain.begin());
    const double offBy = std::abs(brightest / scale - lampX);
    std::cout << "F02d wet check: ground changes by a mean " << outdoors << " levels out of doors, " << indoors
              << " indoors; brightest wet column " << brightest / scale << " px, lamp at " << lampX << " px\n";
    if (outdoors < 4 || indoors > 0.5 || offBy > 40) throw std::runtime_error("F02d wet check failed");
    std::cout << "F02d wet check passed\n";
}

void checkGlow(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    w3d::MeshData mesh;
    mesh.box(0, 0, -8, 4000, 4000, 0, 0x707070, w3d::kConcrete, 0, false);
    mesh.box(3000, 0, 0, 3040, 4000, 600, 0x707070, w3d::kConcrete, 0, false);   // a wall 1,000 units ahead
    world.setStatic(mesh);
    world.setFog(true);
    world.setSky(true);
    w3d::View view;
    view.ex = 2000, view.ey = 2000, view.ez = 85, view.yaw = 0, view.pitch = 0.05;
    const float top[] = {0.03f, 0.05f, 0.11f}, hor[] = {0.09f, 0.11f, 0.18f}, sun[] = {0.05f, 0.05f, 0.08f};
    std::copy_n(top, 3, view.skyTop), std::copy_n(hor, 3, view.skyHorizon), std::copy_n(sun, 3, view.sunCol);
    std::fill_n(view.ambOut, 3, 0.12f);
    view.fog[0] = 0.1f, view.fog[1] = 0.12f, view.fog[2] = 0.16f;
    view.sunShadow = 0;
    view.sunDisc = false;
    // A lamp 600 units ahead, in front of the wall (left), and one beyond the wall (right, hidden), far enough apart on
    // screen that the first one's halo (0.9 of its reach) does not reach the second.
    const w3d::PointLight front{2600, 1800, 200, 200, 1.0f, 0.85f, 0.6f}, behind{3400, 2300, 200, 200, 1.0f, 0.85f, 0.6f};
    struct Shot {
        const char* name;
        float glow;
        bool room;
    };
    Image frames[3];
    int i = 0;
    for (const Shot& shot : {Shot{"no-glow", 0, false}, Shot{"glow", 1, false}, Shot{"glow-room-light", 1, true}}) {
        view.fogGlow = shot.glow;
        view.lights = {front, behind};
        if (shot.room)
            for (auto& l : view.lights) l.radius = -l.radius;
        world.setCamera(view);
        frames[i] = frame(root, window);
        save(frames[i], directory + "/" + shot.name + ".png");
        ++i;
    }
    const double scale = double(frames[0].width) / view.w;
    auto gainAround = [&](const Image& a, const Image& base, const w3d::PointLight& l) {
        double px = 0, py = 0;
        ogrespace::ogrePixel(view, l.x, l.y, l.z, px, py);
        double sum = 0;
        size_t n = 0;
        for (int dy = -40; dy <= 40; dy += 2)
            for (int dx = -40; dx <= 40; dx += 2) {
                const int x = int((px + dx) * scale), y = int((py + dy) * scale);
                if (x < 0 || y < 0 || x >= a.width || y >= a.height) continue;
                const size_t at = (size_t(y) * a.width + x) * 4;
                sum += int(a.pixels[at]) - int(base.pixels[at]);
                ++n;
            }
        return n ? sum / n : 0.0;
    };
    const double frontGlow = gainAround(frames[1], frames[0], front), hiddenGlow = gainAround(frames[1], frames[0], behind);
    const double roomGlow = gainAround(frames[2], frames[0], front);
    std::cout << "F02e glow check: red gain round the lamp " << frontGlow << " levels, round the lamp behind the wall "
              << hiddenGlow << ", round a room light " << roomGlow << '\n';
    if (frontGlow < 10 || std::abs(hiddenGlow) > 1 || std::abs(roomGlow) > 1) throw std::runtime_error("F02e glow check failed");
    std::cout << "F02e glow check passed\n";
}

void checkGlass(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    world.setSky(true);
    w3d::View view;
    view.ex = 0, view.ey = 0, view.ez = 85, view.yaw = 0, view.pitch = -0.05;
    std::fill_n(view.sunCol, 3, 0.0f);   // no sun highlight: a black pane shows only the mirrored sky
    std::fill_n(view.ambOut, 3, 0.5f);
    view.sunShadow = 0;
    view.sunDisc = false;
    view.fogPerUnit = 0.0003f;
    view.fogMax = 0.9f;
    // The pane: a vertical quad 900 units ahead turned 50 degrees, its face toward the eye.
    const double th = 0.87;
    const ogrespace::V3 centre{900, 85, 0};   // OGRE space (x, game z, game y)
    const double nx = -std::cos(th), nz = -std::sin(th);   // OGRE x and z of its normal
    const double ux = -nz, uz = nx;                         // along the pane
    auto paneMesh = [&](w3d::MeshData& m) {
        const float n[3] = {float(nx), float(nz), 0};
        auto corner = [&](double s, double h, float* out) {
            out[0] = float(centre.x + ux * s), out[1] = float(centre.z + uz * s), out[2] = float(h);
        };
        float a[3], b[3], c[3], d[3];
        corner(-450, -40, a), corner(450, -40, b), corner(450, 360, c), corner(-450, 360, d);
        m.quad(a, b, c, d, n, 0x000000, w3d::kGlass);
    };
    auto wallMesh = [&](w3d::MeshData& m, uint32_t rgb) { m.box(2400, -3000, -3000, 2440, 3000, 3000, rgb, w3d::kPlastic, 0, false); };
    struct Result {
        double coverErr = 0, colourErr = 0, worst = 0;
        size_t n = 0;
    };
    const worldsky::Params sky = worldsky::fromView(view);
    auto skyAt = [&](const ogrespace::V3& d, float out[3]) {   // legacy skyAt: the gradient alone
        const float t = std::sqrt(std::clamp(float(d.y), 0.0f, 1.0f));
        for (int c = 0; c < 3; ++c) out[c] = sky.horizon[c] + (sky.top[c] - sky.horizon[c]) * t;
    };
    bool ok = true;
    for (bool fog : {false, true}) {
        world.setFog(fog);
        world.setCamera(view);
        Image bg[2], over[2];
        const uint32_t walls[2] = {0x181818, 0xe8e8e8};
        for (int k = 0; k < 2; ++k) {
            w3d::MeshData m;
            wallMesh(m, walls[k]);
            world.setStatic(m);
            bg[k] = frame(root, window);
            paneMesh(m);
            world.setStatic(m);
            over[k] = frame(root, window);
            save(over[k], directory + "/glass-" + (fog ? "fog-" : "") + std::to_string(k) + ".png");
        }
        const double scale = double(bg[0].width) / view.w;
        const worldfog::Params fp = worldfog::fromView(view);
        Result r;
        for (int y = 2; y < bg[0].height; y += 6)
            for (int x = 2; x < bg[0].width; x += 6) {
                const ogrespace::V3 d = pixelRay(view, scale, x, y);
                const ogrespace::V3 eye = ogrespace::toOgre(view.ex, view.ey, view.ez);
                const double denom = d.x * nx + d.z * nz;
                if (std::abs(denom) < 1e-3) continue;
                const double t = ((centre.x - eye.x) * nx + (centre.z - eye.z) * nz) / denom;
                if (t <= 0) continue;
                const double hx = eye.x + d.x * t, hy = eye.y + d.y * t, hz = eye.z + d.z * t;
                const double along = (hx - centre.x) * ux + (hz - centre.z) * uz;
                if (std::abs(along) > 420 || hy < -10 || hy > 330) continue;   // inside the pane, off its edges
                const double ndv = std::max(0.0, -(d.x * nx + d.z * nz));
                const double cover = std::clamp(0.22 + 0.6 * std::pow(1 - ndv, 3.0), 0.0, 0.92);
                const double fres = 0.3 + 0.6 * std::pow(1 - ndv, 3.0);
                // The reflected ray: d - 2 (d.n) n.
                const ogrespace::V3 refl{d.x - 2 * (d.x * nx + d.z * nz) * nx, d.y, d.z - 2 * (d.x * nx + d.z * nz) * nz};
                float s[3], want[3];
                skyAt(refl, s);
                for (int c = 0; c < 3; ++c) want[c] = float(fres * s[c]);   // a black pane: legacy's mix(0, sky, fres)
                if (fog) {
                    float lin[3], out[3];
                    for (int c = 0; c < 3; ++c) lin[c] = worldfog::decode(want[c]);
                    worldfog::apply(fp, d, float(t), lin, out);
                    for (int c = 0; c < 3; ++c) want[c] = worldfog::encode(out[c]);
                }
                const size_t at = (size_t(y) * bg[0].width + x) * 4;
                double coverSum = 0, colErr = 0;
                for (int c = 0; c < 3; ++c) {
                    const double b0 = worldfog::decode(bg[0].pixels[at + c] / 255.0f), b1 = worldfog::decode(bg[1].pixels[at + c] / 255.0f);
                    const double o0 = worldfog::decode(over[0].pixels[at + c] / 255.0f), o1 = worldfog::decode(over[1].pixels[at + c] / 255.0f);
                    // out = a C + (1 - a) bg, in linear light. In fog the walls behind lose most of their contrast,
                    // so the cover measured in the clear run (legacy's formula) recovers the colour there.
                    const double measured = 1 - (o1 - o0) / (b1 - b0);
                    const double a = fog ? cover : measured;
                    coverSum += measured;
                    const double C = (o0 - (1 - a) * b0) / std::max(a, 1e-3);
                    colErr = std::max(colErr, std::abs(255.0 * worldfog::encode(float(C)) - 255.0 * want[c]));
                }
                r.coverErr += std::abs(coverSum / 3 - cover);
                r.colourErr += colErr;
                r.worst = std::max(r.worst, colErr);
                ++r.n;
            }
        const double coverMean = r.coverErr / std::max<size_t>(1, r.n), colMean = r.colourErr / std::max<size_t>(1, r.n);
        // (In fog the measured cover is only reported: the fogged walls differ by a few levels.)
        const bool pass = r.n > 1000 && (fog || coverMean < 0.02) && colMean < 3;
        std::cout << "F03 glass " << (fog ? "in fog" : "clear") << ": " << r.n << " pane pixels, cover off by a mean "
                  << coverMean << ", colour by " << colMean << " levels (worst " << r.worst << "): " << (pass ? "pass" : "FAIL") << '\n';
        ok = ok && pass;
    }
    // Water: a black pool's surface (z 20) mirrors the sky; opaque.
    for (bool fog : {false, true}) {
        world.setFog(fog);
        w3d::View down = view;
        down.pitch = -0.25;
        world.setCamera(down);
        w3d::MeshData m;
        m.box(100, -2000, -60, 3000, 2000, 20, 0x000000, w3d::kWater);
        world.setStatic(m);
        const Image img = frame(root, window);
        save(img, directory + std::string("/water") + (fog ? "-fog" : "") + ".png");
        const double scale = double(img.width) / down.w;
        const worldfog::Params fp = worldfog::fromView(down);
        // The water's own normal map ripples each pixel's normal (as in legacy), so the comparison is of 48-pixel
        // block means against the flat surface's.
        constexpr int kBlock = 48;
        const int bw = img.width / kBlock, bh = img.height / kBlock;
        std::vector<double> got(size_t(bw) * bh * 3, 0), exp(size_t(bw) * bh * 3, 0);
        std::vector<int> count(size_t(bw) * bh, 0);
        for (int y = 2; y < img.height; y += 3)
            for (int x = 2; x < img.width; x += 3) {
                const ogrespace::V3 d = pixelRay(down, scale, x, y);
                if (d.y > -0.02) continue;
                const double t = (20 - down.ez) / d.y;
                const double hx = down.ex + d.x * t, hz = down.ey + d.z * t;
                if (hx < 130 || hx > 2970 || std::abs(hz) > 1970) continue;
                const double ndv = -d.y;   // the surface faces up (OGRE +y)
                const double fres = 0.3 + 0.6 * std::pow(1 - ndv, 3.0);
                const ogrespace::V3 refl{d.x, -d.y, d.z};
                float s[3], want[3];
                skyAt(refl, s);
                for (int c = 0; c < 3; ++c) want[c] = float(fres * s[c]);
                if (fog) {
                    float lin[3], out[3];
                    for (int c = 0; c < 3; ++c) lin[c] = worldfog::decode(want[c]);
                    worldfog::apply(fp, d, float(t), lin, out);
                    for (int c = 0; c < 3; ++c) want[c] = worldfog::encode(out[c]);
                }
                const size_t at = (size_t(y) * img.width + x) * 4;
                const size_t b = size_t(std::min(bh - 1, y / kBlock)) * bw + std::min(bw - 1, x / kBlock);
                for (int c = 0; c < 3; ++c) got[b * 3 + c] += img.pixels[at + c], exp[b * 3 + c] += 255.0 * want[c];
                ++count[b];
            }
        double err = 0, worst = 0;
        size_t n = 0;
        for (size_t b = 0; b < count.size(); ++b) {
            if (count[b] < 200) continue;   // blocks wholly on the water
            double e = 0;
            for (int c = 0; c < 3; ++c) e = std::max(e, std::abs(got[b * 3 + c] - exp[b * 3 + c]) / count[b]);
            err += e, worst = std::max(worst, e), ++n;
        }
        const double mean = err / std::max<size_t>(1, n);
        const bool pass = n > 300 && mean < 4;   // the ripples bias a block's mean a little
        std::cout << "F03 water " << (fog ? "in fog" : "clear") << ": " << n << " blocks, colour off by a mean " << mean
                  << " levels (worst " << worst << "): " << (pass ? "pass" : "FAIL") << '\n';
        ok = ok && pass;
    }
    if (!ok) throw std::runtime_error("F03 glass check failed");
    std::cout << "F03 glass check passed\n";
}

// F05a: the lens pass against LensReference.h, and its glare, dirt and grain switched on and off. `lens` is what the
// canvas pass's lens reads each frame.
void checkLens(Ogre::Root& root, Ogre::Window& window, MetalCanvasPass& canvas, lens::Params& lens,
               const std::string& directory) {
    std::filesystem::create_directories(directory);
    // Let the board's textures finish streaming in first.
    for (int i = 0; i < 3; ++i) {
        root.renderOneFrame();
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
    }
    auto shot = [&](const char* name) {
        root.renderOneFrame();
        canvas.rethrowPending();
        auto image = MetalScreenshots(root, window).readComposedFrame();
        canvas.rethrowPending();
        if (!image) throw std::runtime_error("Lens capture failed");
        StbImages().writePng(directory + "/" + name + ".png", *image);
        return *image;
    };
    const float aspect = float(cfg::WIDTH) / cfg::HEIGHT;
    lens::Params none;
    none.vigMax = 0;
    lens = none;
    const Image identity = shot("identity");
    const lens::Params full = lens::params(lens::LENS_FULL, 0, false, 1.0);
    lens::Params optics = full;   // geometry and vignette only
    optics.glare = optics.dirt = optics.grain = 0;
    lens = optics;
    const Image warped = shot("optics");
    double sum = 0, worst = 0;
    size_t n = 0, over = 0;
    for (int y = 1; y < warped.height; y += 3)
        for (int x = 1; x < warped.width; x += 3) {
            float want[3];
            lensref::pixel(identity, optics, aspect, x, y, want);
            const size_t at = (size_t(y) * warped.width + x) * 4;
            double e = 0;
            for (int c = 0; c < 3; ++c) e = std::max(e, std::abs(double(warped.pixels[at + c]) - 255.0 * want[c]));
            sum += e, worst = std::max(worst, e), over += e > 4, ++n;
        }
    const double mean = sum / n;
    std::cout << "F05a lens optics: " << n << " pixels against the C++ reference, mean " << mean << " levels, worst "
              << worst << ", " << over << " over 4\n";
    // Each optical extra on its own over `optics`: where it changes the picture.
    // The white square: the centre of the frame's pure white pixels.
    double lightX = 0, lightY = 0, whites = 0;
    for (int y = 0; y < warped.height; ++y)
        for (int x = 0; x < warped.width; ++x) {
            const size_t at = (size_t(y) * warped.width + x) * 4;
            if (warped.pixels[at] >= 250 && warped.pixels[at + 1] >= 250 && warped.pixels[at + 2] >= 250)
                lightX += x, lightY += y, ++whites;
        }
    if (whites < 20) throw std::runtime_error("Lens check: the bright square is not in view");
    lightX /= whites, lightY /= whites;
    // Mean change of a over b (signed: glare and dirt add light) within 3 % of the width round the square, or
    // elsewhere; `dark`: only where b is dark.
    auto region = [&](const Image& a, const Image& b, bool nearLight, bool dark) {
        double total = 0;
        size_t count = 0;
        for (int y = 0; y < a.height; y += 2)
            for (int x = 0; x < a.width; x += 2) {
                const size_t at = (size_t(y) * a.width + x) * 4;
                const double dx = x - lightX, dy = y - lightY;
                const bool near = dx * dx + dy * dy < (a.width * 0.03) * (a.width * 0.03);
                const int l = (b.pixels[at] + b.pixels[at + 1] + b.pixels[at + 2]) / 3;
                if (near != nearLight || (dark && l > 50)) continue;
                for (int c = 0; c < 3; ++c)
                    total += dark ? std::abs(int(a.pixels[at + c]) - int(b.pixels[at + c]))
                                  : int(a.pixels[at + c]) - int(b.pixels[at + c]);
                count += 3;
            }
        return count ? total / count : 0.0;
    };
    lens::Params glare = optics;
    glare.glare = full.glare;
    lens = glare;
    const Image glared = shot("glare");
    const double glareNear = region(glared, warped, true, false), glareFar = region(glared, warped, false, false);
    // The glare against the C++ reference: glared = optics + the glare legacy adds (the vignette scales both).
    double glareErr = 0, glareWorst = 0;
    size_t glareN = 0;
    {
        const auto chain = lensref::brightChain(identity, cfg::WIDTH, cfg::HEIGHT);
        for (int y = 2; y < glared.height; y += 8)
            for (int x = 2; x < glared.width; x += 8) {
                float base[3], add[3];
                lensref::pixel(identity, glare, aspect, x, y, base);
                lens::Params flat = glare;
                flat.vigMax = 0;
                float unvig[3];
                lensref::pixel(identity, flat, aspect, x, y, unvig);
                lensref::glare(chain, glare, aspect, glared.width, glared.height, x, y, add);
                const size_t at = (size_t(y) * glared.width + x) * 4;
                double e = 0;
                for (int c = 0; c < 3; ++c) {
                    // vignette factor k = base / unvig (the same k scales the glare: it is applied after)
                    const float k = unvig[c] > 1e-4f ? base[c] / unvig[c] : 1.0f;
                    const float want = std::min(1.0f, (unvig[c] + add[c]) * k);
                    e = std::max(e, std::abs(double(glared.pixels[at + c]) - 255.0 * want));
                }
                glareErr += e, glareWorst = std::max(glareWorst, e), ++glareN;
            }
    }
    std::cout << "F05a glare against the C++ reference: " << glareN << " pixels, mean " << glareErr / glareN
              << " levels, worst " << glareWorst << '\n';
    lens::Params dirt = glare;
    dirt.dirt = full.dirt;
    lens = dirt;
    const Image dirty = shot("dirt");
    const double dirtNear = region(dirty, glared, true, false), dirtFar = region(dirty, glared, false, false);
    lens::Params grain = optics;
    grain.grain = full.grain;
    lens = grain;
    const Image grainy = shot("grain");
    const double grainDark = region(grainy, warped, false, true);
    // F05b: the hurt look. Desaturation, dimming and tunnel against the reference; blur and drops switched on.
    lens::Params hurt = optics;
    hurt.desat = 0.6f, hurt.dim = 0.15f, hurt.tunnel = 0.7f;
    lens = hurt;
    const Image hurtImg = shot("hurt");
    double hurtSum = 0, hurtWorst = 0;
    size_t hurtN = 0;
    for (int y = 1; y < hurtImg.height; y += 5)
        for (int x = 1; x < hurtImg.width; x += 5) {
            float want[3];
            lensref::pixel(identity, hurt, aspect, x, y, want);
            const size_t at = (size_t(y) * hurtImg.width + x) * 4;
            double e = 0;
            for (int c = 0; c < 3; ++c) e = std::max(e, std::abs(double(hurtImg.pixels[at + c]) - 255.0 * want[c]));
            hurtSum += e, hurtWorst = std::max(hurtWorst, e), ++hurtN;
        }
    // Blur: the picture's fine detail (the summed difference between neighbours) drops, more toward the edges.
    lens::Params blur = optics;
    blur.blur = 0.8f;
    lens = blur;
    const Image blurred = shot("blur");
    auto detail = [](const Image& a, bool edge) {
        double sum = 0;
        size_t n = 0;
        for (int y = 2; y < a.height - 2; y += 3)
            for (int x = 2; x < a.width - 2; x += 3) {
                const double rx = (x - a.width / 2.0) / (a.width / 2.0), ry = (y - a.height / 2.0) / (a.height / 2.0);
                if ((rx * rx + ry * ry > 0.5) != edge) continue;
                const size_t at = (size_t(y) * a.width + x) * 4;
                sum += std::abs(int(a.pixels[at + 1]) - int(a.pixels[at + 5])) + std::abs(int(a.pixels[at + 1]) - int(a.pixels[at + a.width * 4 + 1]));
                ++n;
            }
        return sum / std::max<size_t>(1, n);
    };
    const double sharpEdge = detail(warped, true), blurEdge = detail(blurred, true);
    const double sharpMid = detail(warped, false), blurMid = detail(blurred, false);
    // Drops: one blood drop, one grime drop and one sweat drop; the picture changes round them and nowhere else.
    lens::Params drops = optics;
    const float dropSpots[3][2] = {{-0.8f, 0.3f}, {0.2f, -0.4f}, {0.9f, 0.5f}};
    for (int i = 0; i < 3; ++i) {
        float* a = &drops.dropA[i * 4];
        float* b = &drops.dropB[i * 4];
        a[0] = dropSpots[i][0], a[1] = dropSpots[i][1], a[2] = 0.08f, a[3] = 1.0f;
        b[0] = i == 0 ? 0.25f : 0.0f, b[1] = float(i == 0 ? 0 : i == 1 ? 2 : 1);
    }
    drops.drops = 3;
    lens = drops;
    const Image dropped = shot("drops");
    size_t inside = 0, insideN = 0, outside = 0;
    for (int y = 0; y < dropped.height; y += 2)
        for (int x = 0; x < dropped.width; x += 2) {
            const float qx = ((x + 0.5f) / dropped.width * 2 - 1) * aspect, qy = 1 - (y + 0.5f) / dropped.height * 2;
            bool near = false;
            for (int i = 0; i < 3; ++i) {
                const float dx = qx - dropSpots[i][0], dy = qy - dropSpots[i][1];
                near = near || (dx * dx + dy * dy < 0.12f * 0.12f) || (i == 0 && std::abs(dx) < 0.1f && dy > 0 && dy < 0.35f);
            }
            const size_t at = (size_t(y) * dropped.width + x) * 4;
            int d = 0;
            for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(dropped.pixels[at + c]) - int(warped.pixels[at + c])));
            if (near) inside += d > 4, ++insideN;
            else outside += d > 4;
        }
    std::cout << "F05b hurt: desaturation, dimming and tunnel against the reference, mean " << hurtSum / hurtN
              << " levels, worst " << hurtWorst << "; blur: detail at the edges " << sharpEdge << " -> " << blurEdge
              << ", in the middle " << sharpMid << " -> " << blurMid << "; drops: " << inside << " of " << insideN
              << " pixels changed round them, " << outside << " elsewhere\n";
    const bool hurtOk = hurtSum / hurtN < 1.5 && blurEdge < 0.6 * sharpEdge && blurMid < sharpMid &&
                        blurEdge / sharpEdge < blurMid / sharpMid && inside > insideN / 4 && outside == 0;
    // F05c: night vision. The tube's picture; its glow persisting (and fading) once the gain is cut; lightning
    // through the tube; then the lens off again (the final identity check) with no trace left.
    auto meanGreen = [](const Image& a) {
        double sum = 0;
        for (size_t i = 1; i < a.pixels.size(); i += 4) sum += a.pixels[i];
        return sum / (a.pixels.size() / 4);
    };
    lens::Params tube;
    tube.vigMax = 0;
    tube.nvg = true;
    tube.nvgGain = 1.0f;
    tube.nvgTint[0] = 0.35f, tube.nvgTint[1] = 1.0f, tube.nvgTint[2] = 0.45f;
    lens = tube;
    shot("nvg-warm");
    const Image nvgImg = shot("nvg");
    const double lit = meanGreen(nvgImg);
    double fading[3];
    lens::Params cut = tube;
    cut.nvgGain = 0.0f;
    lens = cut;
    for (int i = 0; i < 3; ++i) fading[i] = meanGreen(shot(("nvg-cut-" + std::to_string(i)).c_str()));
    // The steady picture with the gain cut, for what persistence adds on top.
    for (int i = 0; i < 8; ++i) root.renderOneFrame();
    const double floor = meanGreen(shot("nvg-cut-settled"));
    lens::Params flash = tube;
    flash.flash = 0.5f;
    lens = tube;
    shot("nvg-again");
    const double before = meanGreen(shot("nvg-again-2"));
    lens = flash;
    const double flashed = meanGreen(shot("nvg-lightning"));
    std::cout << "F05c night vision: mean green " << lit << " in the tube; gain cut: " << fading[0] << ", " << fading[1]
              << ", " << fading[2] << " (settled " << floor << "); lightning " << before << " -> " << flashed << '\n';
    // (Each shot is two frames; the glow keeps max(v, 0.55 x last frame's), so it is gone within a few frames.)
    const bool nvgOk = lit > 40 && fading[0] - floor > 0.3 && fading[2] - floor < 0.5 * (fading[0] - floor) &&
                       flashed > before + 5;
    lens = none;
    const Image again = shot("identity-again");
    size_t stale = 0;
    for (size_t i = 0; i < again.pixels.size(); ++i) stale += again.pixels[i] != identity.pixels[i];
    std::cout << "F05a glare: mean rise " << glareNear << " levels near the bright square, " << glareFar
              << " elsewhere; dirt: " << dirtNear << " near, " << dirtFar << " elsewhere; grain in the dark: "
              << grainDark << "; switched off again: " << stale << " bytes differ from the first frame\n";
    const bool ok = nvgOk && hurtOk && mean < 1.5 && over < n / 200 && glareErr / glareN < 1.5 && glareNear > 2 * glareFar && glareNear > 3 && dirtNear > dirtFar &&
                    grainDark > 0.3 && stale == 0;
    if (!ok) throw std::runtime_error("F05a lens check failed");
    std::cout << "F05a lens check passed\n";
}
} // namespace platform
