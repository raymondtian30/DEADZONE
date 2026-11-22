#include "DepthCheck.h"
#include "MetalScreenshots.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "game/WorldSprites.h"
#include "game/WorldEffects.h"
#include "gfx/WorldProjection.h"
#include "gfx/FloorPaint.h"
#include "OgreRoot.h"
#include "OgreTextureGpuManager.h"
#include <filesystem>
#include <iostream>

namespace platform {
void checkBillboardDepth(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    w3d::View view;
    view.ez = 50;
    world.setCamera(view);
    w3d::MeshData sprite;
    w3d::billboard(sprite, 300, 0, 20, 90, 60, view.yaw, 0x10ff10, 1);
    size_t clearLeft = 0, clearRight = 0;
    for (std::string state : {"clear", "solid", "partial"}) {
        w3d::MeshData walls;
        if (state != "clear") walls.box(180, -100, 0, 200, state == "solid" ? 100 : 0, 115, 0x905040, w3d::kConcrete);
        world.setStatic(walls);
        world.setDynamic(sprite);
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = MetalScreenshots(root, window).readComposedFrame();
        if (!image || !StbImages().writePng(directory + "/" + state + ".png", *image))
            throw std::runtime_error("Billboard capture failed");
        size_t left = 0, right = 0;
        for (int y = 0; y < image->height; ++y)
            for (int x = 0; x < image->width; ++x) {
                const auto* rgb = &image->pixels[4 * (y * image->width + x)];
                if (rgb[1] > 80 && rgb[1] > 2 * rgb[0] && rgb[1] > 2 * rgb[2])
                    ++(x < image->width / 2 ? left : right);
            }
        std::cout << state << " green pixels left/right " << left << "/" << right << '\n';
        if (state == "clear") {
            clearLeft = left;
            clearRight = right;
            if (std::min(left, right) < 500) throw std::runtime_error("Missing unobstructed billboard");
        } else if (state == "solid" ? left + right != 0 : left > clearLeft / 100 || right < 0.98 * clearRight) {
            throw std::runtime_error("Billboard did not share the wall depth buffer");
        }
    }
}

// All seventeen shipped paint codes use the gameplay palette. Compare against the
// same unpainted triangles to measure attachment independently of lighting and texture.
void checkGroundMarks(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    constexpr int cells = 24, plane = cells * cells;
    std::vector<uint32_t> paint(3 * plane);
    w3d::View view;
    view.ex = -155;
    view.ey = 192;
    view.ez = 315;
    view.pitch = -0.80;
    view.focal = 700;
    std::fill_n(view.sunCol, 3, 0.0f);
    std::fill_n(view.ambOut, 3, 1.0f);
    auto capture = [&](const std::string& name) {
        world.setPaint(paint.data(), cells, cells * 3, PAINT_CELL, 3);
        root.renderOneFrame();
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = MetalScreenshots(root, window).readComposedFrame();
        if (!image || (!name.empty() && !StbImages().writePng(directory + "/" + name + ".png", *image)))
            throw std::runtime_error("Ground mark capture failed");
        return std::move(*image);
    };
    auto difference = [&](const Image& a, const Image& b, double x, double y, double z) {
        double sx, sy;
        if (!w3d::project(view, x, y, z, sx, sy)) throw std::runtime_error("Ground probe behind camera");
        const int px = int(sx * a.width / view.w), py = int(sy * a.height / view.h);
        if (px < 0 || py < 0 || px >= a.width || py >= a.height)
            throw std::runtime_error("Ground probe outside capture");
        const size_t i = 4 * (py * a.width + px);
        int diff = 0;
        for (size_t k = i; k < i + 3; ++k) diff = std::max(diff, std::abs(int(a.pixels.at(k)) - b.pixels.at(k)));
        return diff;
    };
    auto surface = [](w3d::MeshData& mesh, float x0, float y0, float x1, float y1, float z0, float z1,
                      w3d::PaintSurface receiver, bool adjacent = false) {
        const float a[]{x0, y0, z0}, b[]{x1, y0, z1}, c[]{x1, y1, z1}, d[]{x0, y1, z0};
        const float slope = (z1 - z0) / (x1 - x0), inv = 1 / std::hypot(1.0f, slope);
        const float normal[]{-slope * inv, 0, inv};
        const size_t first = mesh.v.size();
        mesh.quad(a, b, c, d, normal, 0xaba499, w3d::kConcrete);
        for (size_t i = first; i < mesh.v.size(); ++i) {
            mesh.v[i].paintSurface = receiver;
            if (adjacent) mesh.v[i].mat += 64;
        }
    };
    for (std::string name : {"flat", "slope", "slope-side"}) {
        const double grade = name == "flat" ? 0 : 0.5;
        if (name == "slope-side") {
            view.ey = 90;
            view.yaw = std::atan2(102.0, 275.0);
        }
        world.setCamera(view);
        w3d::MeshData board;
        surface(board, 48, 48, 192, 336, 0, 144 * grade, w3d::PaintSurface::Floor);
        world.setStatic(board);
        std::fill(paint.begin(), paint.end(), 0);
        const auto bare = capture("");
        for (int n = 0; n < kPaintPath; ++n) {
            const int x0 = 3 + (n / 6) * 3, y0 = 3 + (n % 6) * 3;
            for (int y = y0; y < y0 + 3; ++y)
                for (int x = x0; x < x0 + 3; ++x) paint[y * cells + x] = w3d::paintTexel(n + 1, x, y);
        }
        const auto marked = capture(name);
        int minChanged = 49;
        for (int n = 0; n < kPaintPath; ++n) {
            const int x0 = 48 + (n / 6) * 48, y0 = 48 + (n % 6) * 48;
            int changed = 0;
            for (int dx = 6; dx <= 42; dx += 6)
                for (int dy = 6; dy <= 42; dy += 6)
                    changed += difference(bare, marked, x0 + dx, y0 + dy, (x0 + dx - 48) * grade) > 3;
            if (changed < 5) throw std::runtime_error(name + " missing paint code " + std::to_string(n + 1));
            minChanged = std::min(minChanged, changed);
        }
        // The circular manhole's seat ends before the corners of its 3 x 3 patch.
        constexpr int mx = 48 + ((kPaintManhole - 1) / 6) * 48, my = 48 + ((kPaintManhole - 1) % 6) * 48;
        if (difference(bare, marked, mx + 3, my + 3, (mx + 3 - 48) * grade) != 0 ||
            difference(bare, marked, mx + 24, my + 24, (mx + 24 - 48) * grade) < 10)
            throw std::runtime_error("Manhole did not follow the receiving surface");
        std::cout << name << " 17 paint codes, minimum changed probes " << minChanged << "/49\n";
    }
    // A raised adjacent floor, upper building and unpainted prop overlap the
    // base floor. Toggle one atlas plane at a time; only its exposed probe can change.
    w3d::MeshData overlap;
    surface(overlap, 48, 48, 192, 336, 0, 0, w3d::PaintSurface::Floor);
    surface(overlap, 65, 120, 180, 188, 35, 35, w3d::PaintSurface::Floor, true);
    surface(overlap, 65, 192, 180, 260, 35, 35, w3d::PaintSurface::UpperBuilding);
    surface(overlap, 65, 264, 180, 332, 35, 35, w3d::PaintSurface::None);
    world.setStatic(overlap);
    std::fill(paint.begin(), paint.end(), 0);
    const auto bare = capture("");
    constexpr uint8_t codes[] = {kPaintYellow, kPaintBlood, kPaintCarpetBlue};
    for (int layer = 0; layer < 3; ++layer) {
        std::fill(paint.begin(), paint.end(), 0);
        std::fill_n(paint.begin() + plane * layer, plane, w3d::paintTexel(codes[layer], 0, 0));
        const auto marked = capture("");
        for (int probe = 0; probe < 4; ++probe) {
            const int diff = difference(bare, marked, 120, 84 + 72 * probe, probe ? 35 : 0);
            if (probe == layer ? diff < 15 : diff != 0)
                throw std::runtime_error("Overlapping floor paint leaked or disappeared");
        }
    }
    for (int layer = 0; layer < 3; ++layer)
        std::fill_n(paint.begin() + plane * layer, plane, w3d::paintTexel(codes[layer], 0, 0));
    capture("overlap");
    std::cout << "Overlap: 3 receivers and unpainted prop passed all 12 isolation probes\n";
    // The preview uses two-sided meshes. A camera below the slab must see its unmarked underside.
    view.ex = 120; view.ey = 192; view.ez = -250; view.pitch = cfg::kPi/2;
    world.setCamera(view);
    const auto underside = capture("underside");
    std::fill(paint.begin(), paint.end(), 0);
    const auto unpainted = capture("");
    if (underside.pixels != unpainted.pixels) throw std::runtime_error("Ground marks visible on underside");
    std::cout << "Underside matched the unpainted frame pixel for pixel\n";
}

// Compare two effect silhouettes against the same scene without effects. Track motion
// and fading independently of the background colour, then cover half or all of the trail.
void checkEffects(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    w3d::View view;
    view.ez = 50;
    world.setCamera(view);
    MetalScreenshots capture(root, window);
    auto frame = [&](const w3d::MeshData& mesh) {
        world.setDynamic(mesh);
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = capture.readComposedFrame();
        if (!image) throw std::runtime_error("Effect capture failed");
        return std::move(*image);
    };
    struct Coverage {
        int left = 0, right = 0, peak = 0;
        double xsum = 0;
    };
    Coverage clear[2];
    for (std::string state : {"initial", "moving", "partial", "solid", "expired"}) {
        w3d::MeshData wall, effects;
        if (state == "solid" || state == "partial")
            wall.box(150, -100, -40, 160, state == "solid" ? 100 : 0, 150, 0x564031, w3d::kConcrete);
        world.setStatic(wall);
        const auto baseline = frame({});
        const double age = state == "moving" ? 0.5 : state == "expired" ? 1 : 0;
        Particle p(300, -25 + age * 100, 0, 100, 1, {20, 255, 40}, 24);
        p.age = age;
        p.height01 = 70 / cfg::WALL_WORLD_HEIGHT;
        worldeffects::Draw fx(effects, view);
        fx.particle(p);
        fx.streak(300, 50 + age * 40, 30 / cfg::WALL_WORLD_HEIGHT, cfg::kPi / 2, 100, 30 / cfg::WALL_WORLD_HEIGHT,
                  1 - age);
        const auto image = frame(effects);
        if (!StbImages().writePng(directory + "/" + state + ".png", image))
            throw std::runtime_error("Could not save effect capture");
        Coverage bands[2];
        for (int y = 0; y < image.height; ++y) {
            auto& band = bands[y < image.height / 2 ? 0 : 1];
            for (int x = 0; x < image.width; ++x) {
                const size_t i = 4 * (y * image.width + x);
                int diff = 0;
                for (size_t c = i; c < i + 3; ++c)
                    diff = std::max(diff, std::abs(int(image.pixels[c]) - baseline.pixels[c]));
                if (diff < 8) continue;
                ++(x < image.width / 2 ? band.left : band.right);
                band.xsum += x;
                band.peak = std::max(band.peak, diff);
            }
        }
        for (int i = 0; i < 2; ++i) {
            auto& b = bands[i];
            const int total = b.left + b.right;
            const double center = b.xsum / std::max(1, total);
            std::cout << state << (i ? " tracer " : " particle ") << b.left << "/" << b.right << " center " << center
                      << " peak " << b.peak << '\n';
            if (state == "initial") {
                clear[i] = b;
                if (total < 50) throw std::runtime_error("Missing effect");
            } else if (state == "moving") {
                const double previous = clear[i].xsum / (clear[i].left + clear[i].right);
                if (total < 30 || center <= previous + 10 || b.peak >= clear[i].peak)
                    throw std::runtime_error("Effect failed to move and fade");
            } else if (state == "partial") {
                if (b.left || (i ? b.right < clear[i].right * 0.95 : b.right != 0))
                    throw std::runtime_error("Wall edge failed to clip effects");
            } else if (total)
                throw std::runtime_error("Hidden or expired effect remained visible");
        }
    }
}

// Render the same pickup, utility and door meshes that syncDynamicMesh submits.
// Compare against the empty scene at each probe, from both sides of the slab.
void checkFloorSprites(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    for (int direction : {-1, 1}) {
        const float floorZ = direction * float(cfg::WALL_WORLD_HEIGHT + 0.5);
        w3d::View view;
        view.pitch = std::atan2(floorZ + 12, 220);
        std::fill_n(view.sunCol, 3, 0.0f); // shadows cannot satisfy a probe in place of the geometry
        std::fill_n(view.ambOut, 3, 1.0f);
        world.setCamera(view);
        w3d::MeshData sprites;
        std::vector<ItemDrop> drops;
        for (int kind = 0; kind < 4; ++kind)
            drops.push_back({220, double(-90 + 30 * kind), kind, 0, 1, loadout::UTIL_SMOKE});
        Grenade thrown(220, 30, 0, 0, 0.2);
        thrown.h = 0.08;
        worldsprites::append(sprites, drops, {thrown}, floorZ, view.yaw, 0.05);
        Door door(215, 55, 10, 32, 0, 40);
        worldsprites::doors(sprites, {door}, floorZ);
        for (bool opening : {false, true}) {
            const float slabZ = direction * 25.0f;
            w3d::MeshData slab;
            if (opening) {
                slab.box(-600, -600, slabZ, 600, -60, slabZ + 4, 0x915643, w3d::kConcrete, 0, false);
                slab.box(-600, 60, slabZ, 600, 600, slabZ + 4, 0x915643, w3d::kConcrete, 0, false);
            } else {
                slab.box(-600, -600, slabZ, 600, 600, slabZ + 4, 0x915643, w3d::kConcrete, 0, false);
            }
            world.setStatic(slab);
            world.setDynamic({});
            root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
            MetalScreenshots capture(root, window);
            auto empty = capture.readComposedFrame();
            world.setDynamic(sprites);
            root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
            auto image = capture.readComposedFrame();
            const std::string name = std::string(direction > 0 ? "from-below" : "from-above") + (opening ? "-opening" : "-solid");
            if (!image || !empty || image->width != empty->width || image->height != empty->height ||
                !StbImages().writePng(directory + "/" + name + ".png", *image))
                throw std::runtime_error("Floor sprite capture failed");
            const double probes[][2] = {{-90,1.5}, {-60,2.5}, {-30,2}, {0,4}, {30,thrown.h*cfg::WALL_WORLD_HEIGHT+4}, {71,45}};
            std::cout << name << " changed pixels per object:";
            for (const auto& pt : probes) {
                double x, y;
                if (!w3d::project(view, 220, pt[0], floorZ + pt[1], x, y))
                    throw std::runtime_error("Floor sprite probe behind camera");
                const int cx = int(x * image->width / view.w), cy = int(y * image->height / view.h);
                int changed = 0;
                for (int dy = -3; dy <= 3; ++dy)
                    for (int dx = -3; dx <= 3; ++dx) {
                        const size_t i = 4 * ((cy + dy) * image->width + cx + dx);
                        int diff = 0;
                        for (size_t c = i; c < i+3; ++c) diff = std::max(diff, std::abs(int(image->pixels.at(c)) - empty->pixels.at(c)));
                        changed += diff > 5;
                    }
                std::cout << ' ' << changed;
                if (opening ? changed < 20 : changed != 0) throw std::runtime_error("Unexpected floor sprite visibility: " + name);
            }
            std::cout << '\n';
        }
    }
}
}
