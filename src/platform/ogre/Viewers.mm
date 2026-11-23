#include "Viewers.h"
#include "MetalScreenshots.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "core/Config.h"
#include "game/SoldierSheet.h"
#include "gfx/GunViews.h"
#include "gfx/HeldGunMesh.h"
#include "gfx/SoldierGpu.h"
#include "OgreRoot.h"
#include "OgreTextureGpuManager.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace platform {
namespace {

Image frame(Ogre::Root& root, MetalScreenshots& capture) {
    root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
    auto image = capture.readComposedFrame();
    if (!image) throw std::runtime_error("Viewer capture failed");
    return *image;
}

// Logical pixel (x, y) of a w x h output from a frame `scale` times larger: each frame pixel the model covers
// (it differs from the empty frame) keeps its colour, the rest take `bg`; averaged over the scale x scale block.
void composite(const Image& shot, const Image& empty, int scale, int x, int y, const uint8_t bg[3], uint8_t out[3]) {
    int sum[3] = {0, 0, 0};
    for (int j = 0; j < scale; ++j)
        for (int i = 0; i < scale; ++i) {
            const size_t k = (size_t(y * scale + j) * shot.width + size_t(x * scale + i)) * 4;
            const bool model = std::memcmp(&shot.pixels[k], &empty.pixels[k], 3) != 0;
            for (int c = 0; c < 3; ++c) sum[c] += model ? shot.pixels[k + c] : bg[c];
        }
    for (int c = 0; c < 3; ++c) out[c] = uint8_t((sum[c] + scale * scale / 2) / (scale * scale));
}

int frameScale(const Image& img, int logicalWidth) {
    const int s = std::max(1, int(std::lround(double(img.width) / logicalWidth)));
    if (img.width != logicalWidth * s) throw std::runtime_error("Unexpected viewer frame size");
    return s;
}

} // namespace

void gunView(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, std::vector<std::string> args) {
    std::vector<char*> argv{const_cast<char*>("gunview")};
    for (std::string& a : args) argv.push_back(a.data());
    const gunviews::Args a = gunviews::parse(int(argv.size()), argv.data(), 1);
    std::filesystem::create_directories(a.dir);
    MetalScreenshots capture(root, window);
    const m3::Camera cam = gunviews::camera();
    w3d::View view;   // the viewmodel camera over an empty world
    view.ez = 48;
    view.focal = cam.f;
    view.cx = cam.cx;
    view.cy = cam.cy;
    view.nearZ = cam.nearZ * 60;
    world.setStatic({});
    world.setSoldiers({});
    world.setCamera(view);
    world.hideHeldGun();
    const Image empty = frame(root, capture);
    const int scale = frameScale(empty, gunviews::kWidth);
    StbImages images;
    for (int id : a.ids) {
        for (int v = 0; v < gunviews::viewCount(a); ++v) {
            const gunviews::Shot s = gunviews::shot(a, id, v);
            world.setCamera(view);
            world.setHeldItem(heldgun::build(s.gun.model, false), s.xf, cam, heldgun::Light{});
            const Image shot = frame(root, capture);
            Image out;
            out.width = gunviews::kWidth;
            out.height = gunviews::kHeight;
            out.pixels.assign(size_t(out.width) * out.height * 4, 255);
            for (int y = 0; y < out.height; ++y) {
                const RGBA b = gunviews::background(y);
                const uint8_t bg[3] = {uint8_t(b.r), uint8_t(b.g), uint8_t(b.b)};
                for (int x = 0; x < out.width; ++x) composite(shot, empty, scale, x, y, bg, &out.pixels[(size_t(y) * out.width + x) * 4]);
            }
            const m3::V3 mp = gunviews::decorate(out.pixels, s);
            const std::string name = gunviews::fileName(a, id, v);
            if (!images.writePng(name, out)) throw std::runtime_error("Cannot write " + name);
            std::printf("%s  polys %zu  muzzle screen %.0f,%.0f\n", name.c_str(), s.gun.model.polys.size(), mp.x, mp.y);
        }
    }
    world.hideHeldGun();
}

void soldierView(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::vector<std::string>& args) {
    using namespace soldiersheet;
    const std::string path = args.size() > 0 ? args[0] : "soldiers.png";
    const double yaw = args.size() > 1 ? std::atof(args[1].c_str()) : 1.5708;   // default: side on, walking right
    // Game units: buildSoldierModel's figure is one model unit tall, and soldiergpu::actor's height is the figure's
    // height, so actor height 100 makes 100 game units to the model unit. The camera looks along +x from the feet's
    // height, kDistance units away, as the CPU viewer's camera does.
    constexpr double kUnits = 100;
    MetalScreenshots capture(root, window);
    w3d::View view;
    view.ex = -kDistance * kUnits;
    view.ey = 0;
    view.ez = 0;
    view.yaw = 0;
    view.focal = kFocal;
    view.cx = cfg::WIDTH / 2.0;
    view.cy = cfg::HEIGHT / 2.0 + 150;   // the feet row: the soldier stands above the view axis
    view.nearZ = 10;
    // The CPU viewer's light: towards (-0.45, 0.75, -0.5) in view space, ambient 0.5.
    const double len = std::sqrt(0.45 * 0.45 + 0.75 * 0.75 + 0.5 * 0.5);
    // View space x right, y up, z ahead; looking along +x the right is +y.
    view.sunDir[0] = float(-0.5 / len);
    view.sunDir[1] = float(-0.45 / len);
    view.sunDir[2] = float(0.75 / len);
    std::fill_n(view.sunCol, 3, 0.65f);
    std::fill_n(view.ambOut, 3, 0.5f);
    view.sunShadow = 0;
    world.setStatic({});
    world.setDynamic({});
    world.hideHeldGun();
    world.setSoldiers({});
    world.setCamera(view);
    const Image empty = frame(root, capture);
    const int scale = frameScale(empty, cfg::WIDTH);
    std::vector<uint32_t> img(size_t(kWidth) * kHeight);
    for (int y = 0; y < kHeight; y++)
        for (int x = 0; x < kWidth; x++) img[size_t(y) * kWidth + x] = background(y);
    // The CPU viewer turns the model (facing +z, away from its camera) by `yaw` about its up axis; seen along +x
    // here, facing f points the model along (cos f, sin f) with +y to the camera's right, so the same turn is
    // f = yaw (yaw 1.5708: walking to the right).
    const float facing = float(yaw);
    for (int r = 0; r < kRows; r++)
        for (int c = 0; c < kCols; c++) {
            world.setCamera(view);
            const SoldierPose p = pose(r, c);
            world.setSoldiers({soldiergpu::actor(p, look(), 0, 0, 0, facing, float(kUnits))});
            // The rifle is a dynamic attachment, as the game sends it (GameWorld3D.cpp).
            w3d::MeshData rifle;
            if (p.armed) soldiergpu::append(rifle, buildSoldierWeapon(p, 1), 0, 0, 0, facing, float(kUnits));
            world.setDynamic(rifle);
            const Image shot = frame(root, capture);
            const int x0 = int(view.cx) - kCellW / 2, y0 = int(view.cy) - kGround;
            for (int y = 0; y < kCellH; ++y)
                for (int x = 0; x < kCellW; ++x) {
                    uint32_t& d = img[size_t(r * kCellH + y) * kWidth + size_t(c * kCellW + x)];
                    const uint8_t bg[3] = {uint8_t(d & 255), uint8_t((d >> 8) & 255), uint8_t((d >> 16) & 255)};
                    uint8_t o[3];
                    composite(shot, empty, scale, x0 + x, y0 + y, bg, o);
                    d = 0xFF000000u | uint32_t(o[2]) << 16 | uint32_t(o[1]) << 8 | o[0];
                }
        }
    world.setSoldiers({});
    world.setDynamic({});
    groundLines(img);
    Image out;
    out.width = kWidth;
    out.height = kHeight;
    out.pixels.resize(img.size() * 4);
    std::memcpy(out.pixels.data(), img.data(), out.pixels.size());
    if (!StbImages().writePng(path, out)) throw std::runtime_error("Cannot write " + path);
    std::printf("%s\n", path.c_str());
}

} // namespace platform
