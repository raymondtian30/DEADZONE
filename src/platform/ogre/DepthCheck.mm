#include "DepthCheck.h"
#include "MetalScreenshots.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "game/WorldSprites.h"
#include "gfx/WorldProjection.h"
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
