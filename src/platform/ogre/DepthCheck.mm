#include "DepthCheck.h"
#include "MetalScreenshots.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "game/WorldSprites.h"
#include "game/WorldEffects.h"
#include "gfx/WorldProjection.h"
#include "gfx/FloorPaint.h"
#include "gfx/SoldierSkin.h"
#include "gfx/SoldierGpu.h"
#include "game/SoldierTypes.h"
#include "FirstPerson.h"
#include "core/Ragdoll.h"
#include "OgreRoot.h"
#include "OgreTextureGpuManager.h"
#include <array>
#include <filesystem>
#include <iostream>

namespace platform {
// Compare the GPU silhouette to the same triangles posed with the source palette on the CPU.
void checkSoldier(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    const auto body = w3d::loadSoldierSkin("assets/models/soldier/body.mhsk");
    w3d::View view;
    view.ez = 48;
    world.setCamera(view);
    MetalScreenshots capture(root, window);
    auto frame = [&] {
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = capture.readComposedFrame();
        if (!image) throw std::runtime_error("Soldier capture failed");
        return *image;
    };
    const auto clear = frame();
    for (bool bind : {true, false}) {
        SoldierPose pose;
        pose.walk = 1.45;
        pose.speed01 = pose.run = pose.raise = 1;
        auto actor = soldiergpu::actor(pose, {}, 180, 0, 0, 0.65f, 100);
        if (bind) {
            actor.bones.fill(0);
            for (int i = 0; i < w3d::kSoldierBones; ++i)
                for (int j = 0; j < 4; ++j) actor.bones[16*i + 5*j] = 1;
        }
        world.setStatic({});
        world.setSoldier(actor);
        const auto gpu = frame();
        const std::string name = bind ? "bind" : "running";
        if (!StbImages().writePng(directory + "/" + name + ".png", gpu))
            throw std::runtime_error("Cannot save soldier capture");

        w3d::MeshData reference;
        const float c = std::cos(actor.facing), s = std::sin(actor.facing);
        for (const auto& v : body) {
            float p[3]{};
            for (int k = 0; k < 4; ++k) {
                const float* m = actor.bones.data() + 16 * v.bone[k];
                for (int j = 0; j < 3; ++j)
                    p[j] += v.weight[k]*(m[j]*v.x + m[4+j]*v.y + m[8+j]*v.z + m[12+j]);
            }
            w3d::Vert out{};
            out.x = actor.x + actor.height*(-s*p[0] + c*p[1]);
            out.y = actor.y + actor.height*(c*p[0] + s*p[1]);
            out.z = actor.z + actor.height*p[2];
            out.nz = 1;
            out.r = out.g = out.b = out.a = 255;
            reference.idx.push_back(reference.v.size());
            reference.v.push_back(out);
        }
        actor.x = -1000; // move the GPU item behind the eye for the reference pass
        world.setSoldier(actor);
        world.setStatic(reference);
        const auto cpu = frame();
        if (gpu.width != clear.width || gpu.height != clear.height ||
            cpu.width != clear.width || cpu.height != clear.height)
            throw std::runtime_error("Soldier fixture resized during capture");
        size_t both = 0, either = 0;
        for (size_t i = 0; i < clear.pixels.size(); i += 4) {
            const bool a = std::memcmp(&clear.pixels[i], &gpu.pixels[i], 3) != 0;
            const bool b = std::memcmp(&clear.pixels[i], &cpu.pixels[i], 3) != 0;
            both += a && b;
            either += a || b;
        }
        std::cout << name << " matching silhouette " << both << "/" << either << std::endl;
        if (either < 1000 || both < 0.99 * either) throw std::runtime_error("Soldier pose mismatch");
    }
}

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
        view.roll = direction * 0.1;   // E08a: verify door and pickup anchors in both lean directions
        view.rollZoom = std::cos(view.roll) + 1.5 * std::abs(std::sin(view.roll));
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
// E06: blended effects against glass panes and opaque water. Each case renders the scene with and without the
// effects and counts the changed pixels of the particle (upper half) and tracer (lower half), as in checkEffects.
// OGRE sorts transparent items by one distance per item (its AABB), not per pane or particle; a far or near decoy
// pane moves the static glass group's box past the effects group's, so both item orders are exercised. Every case is recorded before any failure is reported.
void checkTransparency(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    MetalScreenshots capture(root, window);
    auto frame = [&](const w3d::MeshData& mesh) {
        world.setDynamic(mesh);
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = capture.readComposedFrame();
        if (!image) throw std::runtime_error("Transparency capture failed");
        return std::move(*image);
    };
    struct Count {
        int band[2][2] = {{0, 0}, {0, 0}};   // [particle, tracer][left, right]
        int total(int b) const { return band[b][0] + band[b][1]; }
    };
    auto changed = [](const Image& image, const Image& base, const std::string& file) {
        if (!file.empty() && !StbImages().writePng(file, image)) throw std::runtime_error("Could not save capture");
        Count c;
        for (int y = 0; y < image.height; ++y)
            for (int x = 0; x < image.width; ++x) {
                const size_t i = 4 * (y * image.width + x);
                int diff = 0;
                for (size_t k = i; k < i + 3; ++k) diff = std::max(diff, std::abs(int(image.pixels[k]) - base.pixels[k]));
                if (diff >= 8) ++c.band[y < image.height / 2 ? 0 : 1][x < image.width / 2 ? 0 : 1];
            }
        return c;
    };
    auto pane = [](w3d::MeshData& m, float x) { m.box(x, -400, -40, x + 2, 400, 160, 0x9fc8d8, w3d::kGlass, 0, false); };
    // One particle and one tracer per call; z in world units.
    // behind: the game's glassOnRay verdict for the main particle and tracer (Game::appendWorldEffects).
    auto effects = [](const w3d::View& view, double py, double pz, bool crossing, bool behind, bool wide = false) {
        w3d::MeshData mesh;
        worldeffects::Draw fx(mesh, view);
        fx.setBehindGlass(behind);
        if (wide) {   // smoke behind the player: the effects group's box then encloses the camera, as in play
            Particle back(-4000, py, 0, 100, 1, {20, 255, 40}, 24);
            back.height01 = pz / cfg::WALL_WORLD_HEIGHT;
            fx.particle(back);
        }
        Particle p(300, py, 0, 100, 1, {20, 255, 40}, 24);
        p.height01 = pz / cfg::WALL_WORLD_HEIGHT;
        fx.particle(p);
        if (crossing)   // head beyond x = 300, tail in front of it: a pane at 300 cuts it in two
            fx.streak(380, 60, 20 / cfg::WALL_WORLD_HEIGHT, std::atan2(1.0, 1.0), 160, 20 / cfg::WALL_WORLD_HEIGHT, 1);
        else
            fx.streak(300, 50, 30 / cfg::WALL_WORLD_HEIGHT, cfg::kPi / 2, 100, 30 / cfg::WALL_WORLD_HEIGHT, 1);
        return mesh;
    };
    w3d::View view;
    view.ez = 50;
    world.setCamera(view);
    bool ok = true;
    std::array<int, 3> clearCentre{};
    // The particle's centre colour, to compare tinting in front of and behind a pane.
    auto centre = [&](const Image& image) {
        double sx, sy;
        if (!w3d::project(view, 300, -25, 70, sx, sy)) throw std::runtime_error("Particle centre behind camera");
        const int px = int(sx * image.width / view.w), py = int(sy * image.height / view.h);
        if (px < 0 || py < 0 || px >= image.width || py >= image.height)
            throw std::runtime_error("Particle centre outside capture");
        const size_t i = 4 * (size_t(py) * image.width + px);
        return std::array<int, 3>{image.pixels.at(i), image.pixels.at(i + 1), image.pixels.at(i + 2)};
    };
    auto rgb = [](const std::array<int, 3>& c) {
        return std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]);
    };
    const auto clearGreen = [&] { return clearCentre[1]; };
    auto tint = [&](const std::string& name, const std::array<int, 3>& c) {
        const bool pass = c[1] <= clearGreen() - 30;
        ok = ok && pass;
        if (!pass) std::cout << name << " particle not tinted by the pane in front of it  FAIL\n";
    };
    auto untinted = [&](const std::string& name, const std::array<int, 3>& c) {
        const bool pass = c[1] >= clearGreen() - 10;
        ok = ok && pass;
        if (!pass) std::cout << name << " particle tinted by a pane behind it  FAIL\n";
    };
    auto record = [&](const std::string& name, const Count& c, const Count& ref, double need) {
        for (int b = 0; b < 2; ++b) {
            const bool pass = c.total(b) >= need * ref.total(b);
            ok = ok && pass;
            std::cout << name << (b ? " tracer " : " particle ") << c.total(b) << "/" << ref.total(b) << " visible"
                      << (pass ? "" : "  FAIL (needs " + std::to_string(int(need * 100)) + "%)") << '\n';
        }
    };
    // Reference: no glass.
    world.setStatic({});
    const auto empty = frame({});
    const auto clearImage = frame(effects(view, -25, 70, false, false));
    const Count clear = changed(clearImage, empty, directory + "/clear.png");
    clearCentre = centre(clearImage);
    std::cout << "clear particle centre " << rgb(clearCentre) << '\n';
    if (clear.total(0) < 50 || clear.total(1) < 50) throw std::runtime_error("Missing reference effects");
    const Count clearCross = changed(frame(effects(view, -25, 70, true, false)), empty, "");
    // tinted: the effects are behind glass (the game's verdict), so the pane draws over them and the particle takes
    // its tint (green at least 30 below clear). Otherwise the pane draws first and the particle keeps its clear
    // colour (green within 10). Without the sub-groups OGRE's item sort decides, which the pixel counts cannot see.
    struct Case { const char* name; std::vector<float> panes; bool crossing; double need; bool tinted; bool wide = false; };
    const Case cases[] = {
        {"behind-pane", {200}, false, 0.7, true},            // effects 100 beyond the pane
        {"behind-pane-far-decoy", {200, 3000}, false, 0.7, true},
        {"front-of-pane", {400}, false, 0.9, false},         // pane 100 beyond the effects: untinted (E06a)
        {"front-of-pane-near-decoy", {400, 60}, false, 0.7, true},   // the near decoy also covers the effects
        {"behind-two-panes", {200, 250}, false, 0.7, true},
        {"behind-pane-wide-effects", {200}, false, 0.7, true, true},   // its group's box encloses the camera
        {"tracer-through-pane", {300}, true, 0.7, true},     // judged by its head, beyond the pane
    };
    for (const auto& k : cases) {
        w3d::MeshData glass;
        for (float x : k.panes) pane(glass, x);
        world.setStatic(glass);
        const auto base = frame({});
        const auto image = frame(effects(view, -25, 70, k.crossing, k.tinted, k.wide));
        std::cout << k.name << " particle centre " << rgb(centre(image)) << " (pane alone " << rgb(centre(base)) << ")\n";
        if (k.tinted) tint(k.name, centre(image));
        else untinted(k.name, centre(image));
        record(k.name, changed(image, base, directory + "/" + k.name + ".png"), k.crossing ? clearCross : clear, k.need);
    }
    // A car window is dynamic glass: submitted with the effects, still drawn after them.
    {
        world.setStatic({});
        w3d::MeshData window;
        pane(window, 200);
        const auto base = frame(window);
        w3d::MeshData mesh = effects(view, -25, 70, false, true);
        const size_t first = mesh.v.size();
        mesh.v.insert(mesh.v.end(), window.v.begin(), window.v.end());
        for (uint32_t i : window.idx) mesh.idx.push_back(uint32_t(first + i));
        const auto image = frame(mesh);
        std::cout << "dynamic-pane particle centre " << rgb(centre(image)) << '\n';
        record("dynamic-pane", changed(image, base, directory + "/dynamic-pane.png"), clear, 0.7);
        tint("dynamic-pane", centre(image));
    }
    // Both effect groups in one frame: the particle beyond the pane is tinted, the one before it is not.
    {
        w3d::MeshData glass;
        pane(glass, 250);
        world.setStatic(glass);
        w3d::MeshData mesh;
        worldeffects::Draw fx(mesh, view);
        fx.setBehindGlass(true);
        Particle far(300, -25, 0, 100, 1, {20, 255, 40}, 24);
        far.height01 = 70 / cfg::WALL_WORLD_HEIGHT;
        fx.particle(far);
        fx.setBehindGlass(false);
        Particle near(200, 25, 0, 100, 1, {20, 255, 40}, 24);
        near.height01 = 70 / cfg::WALL_WORLD_HEIGHT;
        fx.particle(near);
        const auto image = frame(mesh);
        if (!StbImages().writePng(directory + "/mixed.png", image)) throw std::runtime_error("Could not save capture");
        auto at = [&](double x, double y) {
            double sx, sy;
            if (!w3d::project(view, x, y, 70, sx, sy)) throw std::runtime_error("Mixed probe behind camera");
            const int px = int(sx * image.width / view.w), py = int(sy * image.height / view.h);
            if (px < 0 || py < 0 || px >= image.width || py >= image.height) throw std::runtime_error("Mixed probe outside");
            return int(image.pixels[4 * (size_t(py) * image.width + px) + 1]);
        };
        const int farGreen = at(300, -25), nearGreen = at(200, 25);
        const bool pass = farGreen <= clearGreen() - 30 && nearGreen >= clearGreen() - 10;
        ok = ok && pass;
        std::cout << "mixed: behind-glass particle green " << farGreen << ", front particle green " << nearGreen
                  << (pass ? "" : "  FAIL") << '\n';
    }
    // Two panes must both blend: the frame through both differs from the frame through one.
    {
        w3d::MeshData one, two;
        pane(one, 200);
        pane(two, 200);
        pane(two, 250);
        world.setStatic(one);
        const auto single = frame({});
        world.setStatic(two);
        const auto both = frame({});
        const Count c = changed(both, single, "");
        const bool pass = c.total(0) + c.total(1) > single.width * single.height / 2;
        ok = ok && pass;
        std::cout << "second pane changed " << c.total(0) + c.total(1) << " of " << single.width * single.height
                  << " pixels" << (pass ? "" : "  FAIL") << '\n';
    }
    // Opaque water: a pool whose surface is at z = 20. The left particle is under it, the right one above.
    {
        w3d::View down = view;
        down.pitch = -0.2;
        world.setCamera(down);
        w3d::MeshData pool;
        pool.box(150, -400, -60, 700, 400, 20, 0x3a7aa4, w3d::kWater);
        auto pair = [&](void) {
            w3d::MeshData mesh;
            worldeffects::Draw fx(mesh, down);
            for (double y : {-60.0, 60.0}) {
                Particle p(300, y, 0, 100, 1, {20, 255, 40}, 24);
                p.height01 = (y < 0 ? 0.0 : 60.0) / cfg::WALL_WORLD_HEIGHT;
                fx.particle(p);
            }
            return mesh;
        };
        world.setStatic({});
        const auto none = frame({});
        const Count dry = changed(frame(pair()), none, "");
        world.setStatic(pool);
        const auto water = frame({});
        const Count wet = changed(frame(pair()), water, directory + "/water.png");
        const int underDry = dry.band[0][0] + dry.band[1][0], aboveDry = dry.band[0][1] + dry.band[1][1];
        const int under = wet.band[0][0] + wet.band[1][0], above = wet.band[0][1] + wet.band[1][1];
        const bool pass = underDry > 50 && under == 0 && above >= 0.9 * aboveDry;
        ok = ok && pass;
        std::cout << "water: under-surface particle " << under << "/" << underDry << ", above-surface particle "
                  << above << "/" << aboveDry << (pass ? "" : "  FAIL") << '\n';
        world.setCamera(view);
    }
    if (!ok) throw std::runtime_error("Transparent ordering failed (see the lines marked FAIL)");
}

// C05: a stand-in viewmodel (a green box low and right in view space, 1 to 5 units ahead, its inner side in view)
// against the world. Its pixels must not
// change when a wall cuts through it, when the world's field of view zooms, or when a front effect (E06a) sits behind
// it on screen; its outline must be where the viewmodel lens puts it.
void checkViewmodel(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    MetalScreenshots capture(root, window);
    w3d::View view;
    view.ez = 50;
    std::fill_n(view.sunCol, 3, 0.0f);
    std::fill_n(view.ambOut, 3, 1.0f);
    m3::Camera lens;
    lens.f = view.w * 0.5 / std::tan(cfg::toRadians(75.0) * 0.5);   // legacy viewmodelCamera
    lens.cx = view.w / 2.0;
    lens.cy = view.h / 2.0;
    w3d::MeshData gun;   // a box's (x, y, z) swapped to view space (x right, y up, z ahead): x 0.2..0.5, y -0.3..-0.1
    gun.box(0.2f, 1.0f, -0.3f, 0.5f, 5.0f, -0.1f, 0x20e040, w3d::kPlastic, 0, false);
    for (auto& v : gun.v) {
        std::swap(v.y, v.z);
        std::swap(v.ny, v.nz);
    }
    struct Box {
        int pixels = 0, x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
    };
    auto green = [](const Image& image) {
        Box b;
        for (int y = 0; y < image.height; ++y)
            for (int x = 0; x < image.width; ++x) {
                const auto* p = &image.pixels[4 * (size_t(y) * image.width + x)];
                if (p[1] > 80 && p[1] > 2 * p[0] && p[1] > 2 * p[2]) {
                    ++b.pixels;
                    b.x0 = std::min(b.x0, x), b.y0 = std::min(b.y0, y), b.x1 = std::max(b.x1, x), b.y1 = std::max(b.y1, y);
                }
            }
        return b;
    };
    auto shot = [&](const std::string& name, const w3d::MeshData& walls, const w3d::MeshData& effects) {
        world.setCamera(view);
        world.setStatic(walls);
        world.setDynamic(effects);
        world.setViewmodel(gun, lens);
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = capture.readComposedFrame();
        if (!image || !StbImages().writePng(directory + "/" + name + ".png", *image))
            throw std::runtime_error("Viewmodel capture failed");
        const Box b = green(*image);
        std::cout << name << ": " << b.pixels << " gun pixels, box " << b.x0 << "," << b.y0 << " - " << b.x1 << ","
                  << b.y1 << '\n';
        return std::make_pair(b, std::move(*image));
    };
    bool ok = true;
    auto expect = [&](bool pass, const std::string& what) {
        ok = ok && pass;
        if (!pass) std::cout << "FAIL: " << what << '\n';
    };
    const auto [clear, clearImage] = shot("clear", {}, {});
    // Where the lens puts the box: its far inner corner (z = 5) bounds it left and top, its near outer corner (z = 1)
    // right and bottom.
    double lx, ty, rx, by;
    firstperson::ogrePixel(lens, view, 0.2, -0.1, 5.0, lx, ty);
    firstperson::ogrePixel(lens, view, 0.5, -0.3, 1.0, rx, by);
    const double sx = double(clearImage.width) / view.w, sy = double(clearImage.height) / view.h;
    std::cout << "lens outline " << lx * sx << "," << ty * sy << " - " << rx * sx << "," << by * sy << '\n';
    // Within 1.5 px: a covered pixel's centre lies inside the edge, so the last row or column can end up to a pixel
    // and a half short of the projected line.
    expect(clear.pixels > 1000 && std::abs(clear.x0 - lx * sx) <= 1.5 && std::abs(clear.x1 - rx * sx) <= 1.5 &&
               std::abs(clear.y0 - ty * sy) <= 1.5 && std::abs(clear.y1 - by * sy) <= 1.5,
           "gun outline differs from the viewmodel lens");
    // A wall 3 units ahead, inside the gun's 1 to 5 units (world near plane 2): the gun stays whole.
    w3d::MeshData wall;
    wall.box(53, -400, -100, 55, 400, 200, 0x905040, w3d::kConcrete, 0, false);
    view.ex = 50;   // the eye 3 units from the wall face at x = 53
    const auto [walled, walledImage] = shot("wall-through-gun", wall, {});
    view.ex = 0;
    expect(walled.pixels == clear.pixels && walled.x0 == clear.x0 && walled.y1 == clear.y1,
           "a wall through the gun changed it");
    // ADS-style zoom of the world: the world's focal doubles, the viewmodel lens does not.
    view.focal *= 2;
    const auto [zoomed, zoomedImage] = shot("world-zoomed", {}, {});
    view.focal /= 2;
    expect(zoomed.pixels == clear.pixels && zoomed.x0 == clear.x0 && zoomed.y0 == clear.y0,
           "the world's field of view moved the gun");
    // Leaning: the world rolls and zooms, the held items stay upright and unscaled (legacy drawHeldItems).
    view.roll = 0.12;
    view.rollZoom = 1.1;
    const auto [leaning, leaningImage] = shot("leaning", {}, {});
    view.roll = 0;
    view.rollZoom = 1;
    // The rolled camera and the counter-rolled node round differently along the edges (well under 0.5%).
    expect(std::abs(leaning.pixels - clear.pixels) <= clear.pixels / 200 && std::abs(leaning.x0 - clear.x0) <= 1 &&
               std::abs(leaning.y0 - clear.y0) <= 1 && std::abs(leaning.x1 - clear.x1) <= 1 &&
               std::abs(leaning.y1 - clear.y1) <= 1,
           "leaning rolled or scaled the gun");
    // The same box uploaded once about its own centre and posed by the node (turned half a turn about the view axis,
    // which maps the box onto itself): the same pixels, give or take rasterization of the moved triangles.
    {
        const w3d::MeshData posedGun = gun;
        for (auto& v : gun.v) {
            v.x -= 0.35f, v.y += 0.2f, v.z -= 3.0f;
            v.x = -v.x, v.y = -v.y, v.nx = -v.nx, v.ny = -v.ny;   // undo the half turn the pose applies
        }
        m3::Xform pose;
        pose.r = m3::Mat3::rotZ(cfg::kPi);
        pose.t = {0.35, -0.2, 3.0};
        world.setViewmodelPose(pose);
        const auto [posed, posedImage] = shot("posed", {}, {});
        world.setViewmodelPose(m3::Xform{});
        gun = posedGun;
        expect(std::abs(posed.pixels - clear.pixels) <= clear.pixels / 200 && std::abs(posed.x0 - clear.x0) <= 1 &&
                   std::abs(posed.y1 - clear.y1) <= 1,
               "the node pose did not match the posed mesh");
    }
    // A front effect (E06a sub-group 2) straight ahead, behind the gun on screen: the gun covers it.
    w3d::MeshData effects;
    {
        worldeffects::Draw fx(effects, view);
        Particle p(300, 0, 0, 100, 1, {255, 30, 30}, 400);   // reaches past the gun on screen
        p.height01 = view.ez / cfg::WALL_WORLD_HEIGHT;
        fx.particle(p);
    }
    const auto [covered, coveredImage] = shot("effect-behind-gun", {}, effects);
    const size_t centre = 4 * (size_t((clear.y0 + clear.y1) / 2) * coveredImage.width + (clear.x0 + clear.x1) / 2);
    int diff = 0;
    for (size_t k = centre; k < centre + 3; ++k) diff = std::max(diff, std::abs(int(coveredImage.pixels[k]) - clearImage.pixels[k]));
    std::cout << "effect behind gun: gun centre pixel difference " << diff << '\n';
    expect(covered.pixels == clear.pixels && diff == 0, "a front effect drew over the gun");
    // The wall and the effect are really there: they change the picture around the gun.
    auto changed = [&](const Image& image) {
        int n = 0;
        for (size_t i = 0; i < image.pixels.size(); i += 4) {
            int d = 0;
            for (size_t k = i; k < i + 3; ++k) d = std::max(d, std::abs(int(image.pixels[k]) - clearImage.pixels[k]));
            n += d > 20;
        }
        return n;
    };
    std::cout << "pixels changed around the gun: wall " << changed(walledImage) << ", effect " << changed(coveredImage)
              << '\n';
    expect(changed(walledImage) > clearImage.width * clearImage.height / 2, "the wall did not render");
    expect(changed(coveredImage) > 5000, "the effect did not render");
    world.setViewmodel({}, lens);
    if (!ok) throw std::runtime_error("Viewmodel check failed");
}

// C03: three soldiers in one frame, each in a gameplay pose, against the same bodies skinned on the CPU (as C02); then
// two appearances, whose region colours must show on the bodies.
void checkSoldierPoses(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    const auto body = w3d::loadSoldierSkin("assets/models/soldier/body.mhsk");
    if (body.empty()) throw std::runtime_error("Cannot load soldier bind mesh");
    w3d::View view;
    view.ez = 48;
    std::fill_n(view.sunCol, 3, 0.0f);   // flat light: colours and silhouettes only
    std::fill_n(view.ambOut, 3, 1.0f);
    world.setCamera(view);
    MetalScreenshots capture(root, window);
    auto frame = [&] {
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = capture.readComposedFrame();
        if (!image) throw std::runtime_error("Soldier capture failed");
        return *image;
    };
    auto cpuSkin = [&](w3d::MeshData& out, const w3d::SkinActor& actor) {
        const float c = std::cos(actor.facing), s = std::sin(actor.facing);
        for (const auto& v : body) {
            float p[3]{};
            for (int k = 0; k < 4; ++k) {
                const float* m = actor.bones.data() + 16 * v.bone[k];
                for (int j = 0; j < 3; ++j) p[j] += v.weight[k] * (m[j] * v.x + m[4 + j] * v.y + m[8 + j] * v.z + m[12 + j]);
            }
            w3d::Vert o{};
            o.x = actor.x + actor.height * (-s * p[0] + c * p[1]);
            o.y = actor.y + actor.height * (c * p[0] + s * p[1]);
            o.z = actor.z + actor.height * p[2];
            o.nz = 1;
            o.r = o.g = o.b = o.a = 255;
            out.idx.push_back(uint32_t(out.v.size()));
            out.v.push_back(o);
        }
    };
    auto differs = [](const Image& a, const Image& b, size_t i) { return std::memcmp(&a.pixels[i], &b.pixels[i], 3) != 0; };
    world.setStatic({});
    world.setSoldiers({});
    const auto clear = frame();
    struct Set {
        const char* name;
        std::array<SoldierPose, 3> poses;
    };
    std::array<Set, 2> sets{};
    sets[0].name = "crouch-aim-lean";
    sets[0].poses[0].crouch = 1;                                           // crouched
    sets[0].poses[1].raise = 1, sets[0].poses[1].aimPitch = 0.35;          // shouldered, aiming up
    sets[0].poses[2].lean = 1, sets[0].poses[2].armed = false;             // leaning, hands empty
    sets[1].name = "walk-run-idle";
    sets[1].poses[0].walk = 0.8, sets[1].poses[0].speed01 = 0.5;           // walking
    sets[1].poses[1].walk = 2.1, sets[1].poses[1].speed01 = 1, sets[1].poses[1].run = 1;   // running
    sets[1].poses[2].idle = 3.7;                                           // standing, breathing
    for (const Set& set : sets) {
        std::vector<w3d::SkinActor> actors;
        for (int i = 0; i < 3; ++i)
            actors.push_back(soldiergpu::actor(set.poses[size_t(i)], {}, 230, float(-75 + 75 * i), 0, 0.4f + 0.5f * i, 100));
        world.setSoldiers(actors);
        const auto gpu = frame();
        if (!StbImages().writePng(directory + "/" + set.name + ".png", gpu))
            throw std::runtime_error("Cannot save soldier capture");
        w3d::MeshData reference;
        for (const auto& a : actors) cpuSkin(reference, a);
        world.setSoldiers({});
        world.setStatic(reference);
        const auto cpu = frame();
        world.setStatic({});
        size_t both = 0, either = 0;
        for (size_t i = 0; i < clear.pixels.size(); i += 4) {
            const bool a = differs(clear, gpu, i), b = differs(clear, cpu, i);
            both += a && b;
            either += a || b;
        }
        std::cout << set.name << " matching silhouettes " << both << "/" << either << " (" << world.soldierItems()
                  << " items, " << world.soldierMeshes() << " looks)" << std::endl;
        if (either < 3000 || both < 0.99 * either) throw std::runtime_error("Soldier pose mismatch");
    }
    // Appearance: one soldier with every region red but the skin (region 5) green, one all blue.
    std::array<float, 18> redGreen{}, blue{};
    for (int r = 0; r < 6; ++r) {
        redGreen[size_t(3 * r)] = r == 5 ? 0.1f : 0.85f;
        redGreen[size_t(3 * r + 1)] = r == 5 ? 0.85f : 0.1f;
        redGreen[size_t(3 * r + 2)] = 0.1f;
        blue[size_t(3 * r)] = blue[size_t(3 * r + 1)] = 0.1f;
        blue[size_t(3 * r + 2)] = 0.85f;
    }
    auto a = soldiergpu::actor(SoldierPose{}, {}, 230, -45, 0, 0, 100);
    auto b = soldiergpu::actor(SoldierPose{}, {}, 230, 45, 0, 0, 100);
    a.colors = redGreen;
    b.colors = blue;
    world.setSoldiers({a, b});
    const auto looks = frame();
    if (!StbImages().writePng(directory + "/looks.png", looks)) throw std::runtime_error("Cannot save soldier capture");
    size_t red = 0, green = 0, blueCount = 0, other = 0;
    for (size_t i = 0; i < clear.pixels.size(); i += 4) {
        if (!differs(clear, looks, i)) continue;
        const int r = looks.pixels[i], g = looks.pixels[i + 1], bl = looks.pixels[i + 2];
        if (r > 2 * g && r > 2 * bl) ++red;
        else if (g > 2 * r && g > 2 * bl) ++green;
        else if (bl > 2 * r && bl > 2 * g) ++blueCount;
        else ++other;
    }
    std::cout << "looks: red " << red << ", green (skin) " << green << ", blue " << blueCount << ", other " << other
              << " (" << world.soldierMeshes() << " looks)" << std::endl;
    if (red < 1000 || green < 50 || green > red / 2 || blueCount < 1000 || other > (red + green + blueCount) / 20)
        throw std::runtime_error("Soldier appearance colours wrong");
    world.setSoldiers({});
}

// C04: a body falling as its ragdoll steps on a flat floor, at three moments. Each frame's skin must match the same
// palette skinned on the CPU, and every physics joint (projected) must lie on the drawn body.
void checkRagdoll(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    const auto body = w3d::loadSoldierSkin("assets/models/soldier/body.mhsk");
    if (body.empty()) throw std::runtime_error("Cannot load soldier bind mesh");
    w3d::View view;
    view.ez = 60;
    view.pitch = -0.3;
    std::fill_n(view.sunCol, 3, 0.0f);
    std::fill_n(view.ambOut, 3, 1.0f);
    world.setCamera(view);
    MetalScreenshots capture(root, window);
    auto frame = [&] {
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = capture.readComposedFrame();
        if (!image) throw std::runtime_error("Ragdoll capture failed");
        return *image;
    };
    struct Flat final : rag::World {
        double floorAt(double, double) const override { return 0; }
        bool solid(double, double, double) const override { return false; }
    } floor;
    const double tall = 0.52 * cfg::WALL_WORLD_HEIGHT;
    rag::Ragdoll rd;
    rd.start(200, 0, 0, 2.2, tall, 0);
    rd.pushAll(-40, 25, 0);
    world.setStatic({});
    world.setSoldiers({});
    const auto clear = frame();
    int stepped = 0;
    for (int at : {0, 20, 240}) {
        for (; stepped < at; ++stepped) rd.step(1.0 / 60, floor);
        const w3d::SkinActor a = soldiergpu::ragdoll(rd.p, SoldierLook{}, 200, 0, 0, float(tall));
        world.setSoldiers({a});
        const auto gpu = frame();
        const std::string name = "step-" + std::to_string(at);
        if (!StbImages().writePng(directory + "/" + name + ".png", gpu)) throw std::runtime_error("Cannot save capture");
        w3d::MeshData reference;   // the same palette on the CPU (as checkSoldier)
        for (const auto& v : body) {
            float p[3]{};
            for (int k = 0; k < 4; ++k) {
                const float* m = a.bones.data() + 16 * v.bone[k];
                for (int j = 0; j < 3; ++j) p[j] += v.weight[k] * (m[j] * v.x + m[4 + j] * v.y + m[8 + j] * v.z + m[12 + j]);
            }
            w3d::Vert o{};
            o.x = a.x + a.height * p[1];
            o.y = a.y + a.height * p[0];
            o.z = a.z + a.height * p[2];
            o.nz = 1;
            o.r = o.g = o.b = o.a = 255;
            reference.idx.push_back(uint32_t(reference.v.size()));
            reference.v.push_back(o);
        }
        world.setSoldiers({});
        world.setStatic(reference);
        const auto cpu = frame();
        world.setStatic({});
        auto drawn = [&](const Image& im, size_t i) { return std::memcmp(&clear.pixels[i], &im.pixels[i], 3) != 0; };
        size_t both = 0, either = 0;
        for (size_t i = 0; i < clear.pixels.size(); i += 4) {
            const bool g = drawn(gpu, i), c = drawn(cpu, i);
            both += g && c;
            either += g || c;
        }
        // Each joint near a body pixel (2400 x 1600 capture). Within 6 px where the bones are anchored (pelvis,
        // chest, neck, shoulders, hips). The chained limbs only point at the others, and the ragdoll's proportions
        // differ from the skin's (its forearm reaches 0.45 m to the hand on the rifle, the skin's 0.23 m; its
        // shoulders are 5 cm wider), so elbows, knees, hands, feet and the head are reported and fail only beyond
        // 60 px (a limb turned the wrong way). The headless test checks every limb's direction exactly.
        int onBody = 0, joints = 0;
        for (int j = 0; j < rag::GUN_BUTT; ++j) {
            double sx, sy;
            if (!w3d::project(view, rd.p[j].x, rd.p[j].y, rd.p[j].z, sx, sy)) continue;
            ++joints;
            const int px = int(sx * gpu.width / view.w), py = int(sy * gpu.height / view.h);
            const bool anchored = j == rag::PELVIS || j == rag::NECK || j == rag::CHEST || j == rag::L_SHOULDER ||
                                  j == rag::R_SHOULDER || j == rag::L_HIP || j == rag::R_HIP;
            const int reach = anchored ? 6 : 60;
            bool hit = false;
            for (int dy = -reach; dy <= reach && !hit; ++dy)
                for (int dx = -reach; dx <= reach && !hit; ++dx) {
                    const int x = px + dx, y = py + dy;
                    if (x >= 0 && y >= 0 && x < gpu.width && y < gpu.height)
                        hit = drawn(gpu, 4 * (size_t(y) * gpu.width + x));
                }
            onBody += hit;
            if (!anchored || !hit) {   // how far off: the nearest body pixel within 60 px
                int best = 1 << 30;
                for (int dy = -60; dy <= 60; ++dy)
                    for (int dx = -60; dx <= 60; ++dx) {
                        const int x = px + dx, y = py + dy;
                        if (x >= 0 && y >= 0 && x < gpu.width && y < gpu.height && drawn(gpu, 4 * (size_t(y) * gpu.width + x)))
                            best = std::min(best, dx * dx + dy * dy);
                    }
                if (best > 0)
                    std::cout << "  joint " << j << " off the body by " << std::sqrt(double(best)) << " px" << std::endl;
            }
        }
        std::cout << name << ": pelvis height " << rd.p[rag::PELVIS].z << ", matching silhouette " << both << "/" << either
                  << ", joints on the body " << onBody << "/" << joints << std::endl;
        if (either < 2000 || both < 0.99 * either || onBody != joints || joints != rag::GUN_BUTT)
            throw std::runtime_error("Ragdoll body out of line with its physics");
    }
    if (rd.p[rag::PELVIS].z > 0.25 * tall) throw std::runtime_error("The body did not fall");
    world.setSoldiers({});
}
}

