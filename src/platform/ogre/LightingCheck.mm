#include "LightingCheck.h"
#include "MetalScreenshots.h"
#include "OgreSpace.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "WorldLighting.h"
#include "audio/Audio.h"
#include "game/Game.h"
#include "OgreCamera.h"
#include "OgreForwardPlusBase.h"
#include "OgreMetalDevice.h"
#include "OgreMetalRenderSystem.h"
#include "OgreRoot.h"
#include "OgreTextureGpu.h"
#include "OgreWindow.h"
#include "OgreSceneManager.h"
#include "OgreTextureGpuManager.h"
#include "Vao/OgreAsyncTicket.h"
#include "Vao/OgreTexBufferPacked.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <ctime>

namespace platform {
namespace {
// A doorway along x = 600. Both probes stay on the same floor texels as the eye crosses the threshold.
void doorway(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& dir) {
    w3d::MeshData mesh;
    mesh.box(0, 0, -8, 1200, 1200, 0, 0xb0b0b0, w3d::kPlastic, 0, false);
    mesh.box(592, 0, 0, 608, 180, 175, 0x918777, w3d::kPlastic, 0, false);
    mesh.box(592, 520, 0, 608, 1200, 175, 0x918777, w3d::kPlastic, 0, false);
    mesh.box(592, 180, 148, 608, 520, 175, 0x918777, w3d::kPlastic, 0, false);
    world.setStatic(mesh);
    std::vector<uint32_t> zones(12 * 24, 0xffffff00u);
    for (size_t i = 0; i < zones.size(); ++i)
        if (i % 12 >= 6) zones[i] |= 255;
    world.setZones(zones.data(), 12, 24, 100);
    w3d::View view;
    view.w = 1200; view.h = 800;
    view.ey = 240; view.ez = 65; view.yaw = 1.57079632679; view.pitch = -0.17;
    for (int c = 0; c < 3; ++c) {
        view.sunCol[c] = 0;
        view.ambOut[c] = 0.12f;
        view.ambIn[c] = 0.24f;
    }
    const char* states[] = {"off", "room", "street", "torch", "off-again"};
    MetalScreenshots capture(root, window);
    for (int inside = 0; inside <= 1; ++inside) {
        view.ex = inside ? 626 : 574;
        double base[2]{};
        for (int state = 0; state < 5; ++state) {
            view.lights.clear();
            if (state == 1 || state == 2)
                view.lights.push_back({600, 465, 100, state == 1 ? -450.f : 450.f, 1, 1, 1});
            view.flashlight = state == 3 ? 1 : 0;
            world.setCamera(view);
            root.renderOneFrame();
            root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
            auto image = capture.readComposedFrame();
            if (!image) throw std::runtime_error("Doorway capture failed");
            const std::string name = std::string(inside ? "inside-" : "outside-") + states[state];
            if (!StbImages().writePng(dir + "/" + name + ".png", *image)) throw std::runtime_error("Doorway PNG failed");
            for (int room = 0; room <= 1; ++room) {
                double x, y;
                if (!ogrespace::legacyPixel(view, room ? 638 : 562, 465, 0, x, y))
                    throw std::runtime_error("Doorway probe behind camera");
                int px = int(x * image->width / view.w), py = int(y * image->height / view.h);
                if (px < 2 || py < 2 || px + 2 >= image->width || py + 2 >= image->height)
                    throw std::runtime_error("Doorway probe outside capture");
                double value = 0;
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx)
                        value += image->pixels[4 * ((py + dy) * image->width + px + dx) + 1] / 25.0;
                if (!state) base[room] = value;
                bool lit = state == 3 || (state == 1 && room) || (state == 2 && !room);
                std::cout << name << (room ? " indoor " : " outdoor ") << value << " delta " << value-base[room] << '\n';
                if (lit ? value <= base[room] + 4 : std::abs(value - base[room]) > 1)
                    throw std::runtime_error("Doorway light or zone mismatch: " + name);
            }
        }
    }
}

// Read the actual R16 cluster headers while this camera's Forward+ grid is current.
class ClusterLog final : public Ogre::FrameListener {
public:
    ClusterLog(Ogre::SceneManager& scene, Ogre::Camera& camera, const std::string& path, bool saturated)
        : scene_(scene), camera_(camera), out_(path), saturated_(saturated) { out_.exceptions(std::ios::failbit | std::ios::badbit); }
    bool frameRenderingQueued(const Ogre::FrameEvent&) override {
        using namespace worldlighting;
        auto* grid = scene_.getForwardPlus()->getGridBuffer(&camera_);
        auto ticket = grid->readRequest(0, grid->getNumElements());
        auto* cells = static_cast<const uint16_t*>(ticket->map());
        unsigned peak = 0, occupied = 0;
        out_ << "x,y,slice,point_lights\n";
        for (unsigned z = 0; z < kClusterSlices; ++z)
            for (unsigned y = 0; y < kClusterHeight; ++y)
                for (unsigned x = 0; x < kClusterWidth; ++x) {
                    size_t i = (z * kClusterHeight + y) * kClusterWidth + x;
                    unsigned count = cells[i * (kMaxLamps + 3)];
                    peak = std::max(peak, count);
                    occupied += count != 0;
                    out_ << x << ',' << y << ',' << z << ',' << count << '\n';
                }
        ticket->unmap();
        std::cout << "cluster peak " << peak << ", occupied " << occupied << " of 3072\n";
        if (!peak || peak > kMaxLamps || (saturated_ && peak != kMaxLamps)) throw std::runtime_error("Unexpected cluster occupancy");
        return true;
    }
private:
    Ogre::SceneManager& scene_;
    Ogre::Camera& camera_;
    std::ofstream out_;
    bool saturated_;
};
void logClusters(Ogre::Root& root, Ogre::SceneManager& scene, Ogre::Camera& camera,
                 const std::string& path, bool saturated) {
    ClusterLog log(scene, camera, path, saturated);
    root.addFrameListener(&log);
    try {
        root.renderOneFrame();
    } catch (...) {
        root.removeFrameListener(&log);
        throw;
    }
    root.removeFrameListener(&log);
}

} // namespace

void checkLighting(Ogre::Root& root, Ogre::Window& window, Ogre::SceneManager& scene, Ogre::Camera& camera,
                   OgreWorld& world, const std::string& directory, bool shadows) {
    std::filesystem::create_directories(directory);
    if (!shadows) doorway(root, window, world, directory);
    Audio audio;
    GameOptions options;
    options.layout = 0; options.seed = 1; options.env.time = env::NIGHT;
    Game game(audio, "assets", options);
    game.syncStaticMesh(world);
    game.syncDynamicMesh(world);
    game.syncFloorGrids(world);
    w3d::View view;
    game.worldView(view);
    auto lamps = view.lights;
    if (lamps.size() != worldlighting::kMaxLamps) throw std::runtime_error("Expected 32 game lamps");
    auto* device = static_cast<Ogre::MetalRenderSystem*>(root.getRenderSystem())->getActiveDevice();
    std::ofstream frames(directory + (shadows ? "/shadow-times.csv" : "/times.csv"));
    frames.exceptions(std::ios::failbit | std::ios::badbit);
    frames << "fog,lamps,torch,frame,gpu_ms,submit_cpu_ms\n";
    std::cout << "Drawable " << window.getTexture()->getWidth() << " x " << window.getTexture()->getHeight() << '\n';
    for (bool fog : {false, true}) {
        world.setFixtureFog(fog);
        for (bool lights : {false, true}) {
            view.lights = lights ? lamps : std::vector<w3d::PointLight>{};
            view.flashlight = lights ? 1 : 0;
            world.setCamera(view);
            root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
            std::vector<double> times;
            for (int frame = 0; frame < 120; ++frame) {
                @autoreleasepool {
                    id<MTLCommandBuffer> buffer = device->mCurrentCommandBuffer;
                    timespec begin{}, end{};
                    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &begin);
                    if (!root.renderOneFrame()) throw std::runtime_error("Lighting benchmark stopped");
                    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &end);
                    [device->mCommitedCommandBuffer waitUntilCompleted];
                    if (frame >= 30) {
                        if (buffer != device->mCommitedCommandBuffer || buffer.status != MTLCommandBufferStatusCompleted)
                            throw std::runtime_error("Incomplete GPU frame timing");
                        times.push_back((buffer.GPUEndTime - buffer.GPUStartTime) * 1000);
                        const double cpu = (end.tv_sec-begin.tv_sec)*1000.0 + (end.tv_nsec-begin.tv_nsec)*1e-6;
                        frames << fog << ',' << view.lights.size() << ',' << view.flashlight << ',' << frame
                               << ',' << times.back() << ',' << cpu << '\n';
                    }
                }
            }
            std::sort(times.begin(), times.end());
            std::cout << "W08 GPU ms shadows=" << shadows << " fog=" << fog << " lamps=" << view.lights.size()
                      << " torch=" << view.flashlight << " p50=" << times[44] << " p95=" << times[85] << '\n';
            if (lights && !shadows && !fog)
                logClusters(root, scene, camera, directory + "/clusters.csv", false);
        }
    }
    if (!shadows) {
        // Force all 32 into the same visible cells to detect truncation at the game's limit.
        const auto back = ogrespace::cameraBasis(view).back;
        view.lights.assign(worldlighting::kMaxLamps,
                           {float(view.ex - 250 * back.x), float(view.ey - 250 * back.z),
                            float(view.ez - 250 * back.y), -180, 0.1f, 0.1f, 0.1f});
        world.setCamera(view);
        logClusters(root, scene, camera, directory + "/clusters-overlap.csv", true);
    }
}
} // namespace platform
