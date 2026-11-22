#include "LightingCheck.h"
#include "MetalScreenshots.h"
#include "OgreSpace.h"
#include "OgreWorld.h"
#include "StbImages.h"
#include "WorldLighting.h"
#include "audio/Audio.h"
#include "game/Game.h"
#include "gfx/SoldierGpu.h"
#include "gfx/WorldModel.h"
#include "game/SoldierTypes.h"
#include "OgreCamera.h"
#include "Compositor/OgreCompositorWorkspace.h"
#include "Compositor/OgreCompositorWorkspaceListener.h"
#include "Compositor/Pass/PassScene/OgreCompositorPassScene.h"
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

// Read the actual R16 cluster headers of this camera's Forward+ grid. W12d: OGRE caches a grid per camera and
// shadow node, and resets the current shadow node to none when the scene pass ends, so after the frame a lookup
// with shadows on finds nothing and getGridBuffer dereferences null. The grid is therefore taken inside the main
// scene pass, just after frustum culling (where collectLights has filled it, with the pass's shadow node current),
// and read back once the frame is queued. A frame without the pass reports the missing grid instead of crashing.
class ClusterLog final : public Ogre::FrameListener, public Ogre::CompositorWorkspaceListener {
public:
    ClusterLog(Ogre::SceneManager& scene, Ogre::Camera& camera, const std::string& path, bool saturated)
        : scene_(scene), camera_(camera), out_(path), saturated_(saturated) { out_.exceptions(std::ios::failbit | std::ios::badbit); }
    void passSceneAfterFrustumCulling(Ogre::CompositorPassScene* pass) override {
        if (pass->getCamera() == &camera_ && scene_.getForwardPlus()) grid_ = scene_.getForwardPlus()->getGridBuffer(&camera_);
    }
    bool frameRenderingQueued(const Ogre::FrameEvent&) override {
        using namespace worldlighting;
        if (!grid_) throw std::runtime_error("No Forward+ grid was built for the camera this frame");
        constexpr size_t kCells = size_t(kClusterWidth) * kClusterHeight * kClusterSlices;
        // Metal tex buffers count elements in bytes; the cells are R16.
        if (grid_->getTotalSizeBytes() < kCells * (kMaxLamps + 3) * sizeof(uint16_t))
            throw std::runtime_error("Forward+ grid smaller than 3072 clusters");
        auto ticket = grid_->readRequest(0, grid_->getNumElements());
        auto* cells = static_cast<const uint16_t*>(ticket->map());
        unsigned peak = 0, occupied = 0;
        size_t rows = 0;
        out_ << "x,y,slice,point_lights\n";
        for (unsigned z = 0; z < kClusterSlices; ++z)
            for (unsigned y = 0; y < kClusterHeight; ++y)
                for (unsigned x = 0; x < kClusterWidth; ++x) {
                    size_t i = (z * kClusterHeight + y) * kClusterWidth + x;
                    unsigned count = cells[i * (kMaxLamps + 3)];
                    peak = std::max(peak, count);
                    occupied += count != 0;
                    ++rows;
                    out_ << x << ',' << y << ',' << z << ',' << count << '\n';
                }
        ticket->unmap();
        grid_ = nullptr;
        std::cout << "cluster peak " << peak << ", occupied " << occupied << " of " << rows << '\n';
        if (!peak || peak > kMaxLamps || (saturated_ && peak != kMaxLamps)) throw std::runtime_error("Unexpected cluster occupancy");
        return true;
    }
private:
    Ogre::SceneManager& scene_;
    Ogre::Camera& camera_;
    std::ofstream out_;
    bool saturated_;
    Ogre::TexBufferPacked* grid_ = nullptr;
};
void logClusters(Ogre::Root& root, Ogre::SceneManager& scene, Ogre::Camera& camera, Ogre::CompositorWorkspace& workspace,
                 const std::string& path, bool saturated) {
    ClusterLog log(scene, camera, path, saturated);
    root.addFrameListener(&log);
    workspace.addListener(&log);
    try {
        root.renderOneFrame();
    } catch (...) {
        workspace.removeListener(&log);
        root.removeFrameListener(&log);
        throw;
    }
    workspace.removeListener(&log);
    root.removeFrameListener(&log);
}

} // namespace

// tools/ogre_w12b_swatches.py supplies two textured boards. Both go through the
// same material and lighting; the reference has the expected blends in its texture.
void checkPaint(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    w3d::View view;
    view.ex = 200; view.ey = 100; view.ez = 400;
    view.yaw = 1.57079632679; view.pitch = -1.57079632679;
    std::fill_n(view.sunCol, 3, 0.0f);
    std::fill_n(view.ambOut, 3, 0.85f);
    world.setCamera(view);
    constexpr uint32_t cells[] = {0, 0x8030a0c0, 0xff30a0c0, 0xff1018a0};
    for (bool reference : {false, true}) {
        const std::string name = reference ? "reference" : "paint";
        w3d::MeshData board;
        if (!worldmodel::append(board, directory + "/" + name + ".mdl", 0, 0, 0, 400, 200, 1, false))
            throw std::runtime_error("Missing paint swatch board; run tools/ogre_w12b_swatches.py");
        for (auto& vertex : board.v) vertex.paintSurface = w3d::PaintSurface::Floor;
        world.setStatic(board);
        std::vector<uint32_t> paint(16 * 16);
        if (!reference)
            for (size_t i = 0; i < paint.size(); ++i) paint[i] = cells[(i % 16) / 4];
        world.setPaint(paint.data(), 16, 16, 25);
        root.renderOneFrame();
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = MetalScreenshots(root, window).readComposedFrame();
        if (!image || !StbImages().writePng(directory + "/" + name + ".png", *image))
            throw std::runtime_error("Paint swatch capture failed");
    }
}

// Compare the two submission paths under the same camera, then swap the room/street
// zones to prove both sampled regions actually contain zone-lit model pixels.
void checkInstanceLighting(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    const std::string file = "assets/models/world/boulder_01.mdl";
    std::vector<w3d::ModelPlacement> models{
        {file, 420, 440, 12, 550, 506, 114, false},
        {file, 650, 440, 12, 780, 506, 114, false}
    };
    w3d::MeshData baked;
    for (const auto& p : models)
        if (!worldmodel::append(baked, file, p.x0, p.y0, p.z0, p.x1, p.y1, p.z1, false, false))
            throw std::runtime_error("Missing instance test model");
    w3d::View view;
    view.ex = 600; view.ey = 140; view.ez = 80;
    view.yaw = 1.57079632679; view.pitch = -0.07;
    std::fill_n(view.sunCol, 3, 0.0f);
    std::fill_n(view.ambOut, 3, 0.15f);
    std::fill_n(view.ambIn, 3, 0.95f);
    world.setCamera(view);
    // Alternating narrow ambient bands also exercise the eight-unit normal offset in the zone lookup.
    constexpr int width = 120, cell = 10;
    std::vector<uint32_t> zones(width * 2 * width);
    for (size_t i = 0; i < zones.size(); ++i) {
        const int column = i % width;
        zones[i] = 0xffff0000u | (column % 2 ? 0xff00u : 0x6000u) | (column >= width / 2 ? 255u : 0u);
    }
    world.setZones(zones.data(), width, 2 * width, cell);
    auto capture = [&](const char* name) {
        root.renderOneFrame();
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = MetalScreenshots(root, window).readComposedFrame();
        if (!image || !StbImages().writePng(directory + "/" + name + ".png", *image))
            throw std::runtime_error("Instance lighting capture failed");
        return std::move(*image);
    };
    world.setStatic(baked);
    const Image reference = capture("baked");
    world.setStatic({});
    world.setModels(models);
    const Image instances = capture("instances");
    for (uint32_t& zone : zones) zone ^= 255;
    world.setZones(zones.data(), width, 2 * width, cell);
    const Image swapped = capture("zones-swapped");
    for (const auto& p : models) {
        double x, y;
        if (!ogrespace::legacyPixel(view, (p.x0+p.x1)/2, (p.y0+p.y1)/2, (p.z0+p.z1)/2, x, y))
            throw std::runtime_error("Instance probe behind camera");
        const int cx = int(x * reference.width / view.w), cy = int(y * reference.height / view.h);
        const int radius = reference.height / 30;
        double error = 0, contrast = 0;
        for (int dy = -radius; dy <= radius; ++dy)
            for (int dx = -radius; dx <= radius; ++dx) {
                const size_t i = 4 * ((cy + dy) * reference.width + cx + dx) + 1;
                error += std::abs(int(instances.pixels.at(i)) - reference.pixels.at(i));
                contrast += std::abs(int(instances.pixels.at(i)) - swapped.pixels.at(i));
            }
        const int samples = (2 * radius + 1) * (2 * radius + 1);
        std::cout << "Instance x=" << p.x0 << " baked mean error " << error/samples
                  << ", zone swap " << contrast/samples << '\n';
        if (error/samples > 1 || contrast/samples < 5)
            throw std::runtime_error("Baked/instanced zone lighting mismatch");
    }
}

void checkLighting(Ogre::Root& root, Ogre::Window& window, Ogre::SceneManager& scene, Ogre::Camera& camera,
                   Ogre::CompositorWorkspace& workspace, OgreWorld& world, const std::string& directory,
                   int shadowSplits) {
    std::filesystem::create_directories(directory);
    const bool shadows = shadowSplits > 0;
    std::cout << "W08 lighting check with " << shadowSplits << " sun shadow splits\n";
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
            std::cout << "W08 GPU ms splits=" << shadowSplits << " fog=" << fog << " lamps=" << view.lights.size()
                      << " torch=" << view.flashlight << " p50=" << times[44] << " p95=" << times[85] << '\n';
            if (lights && !fog)
                logClusters(root, scene, camera, workspace, directory + (shadows ? "/shadow-clusters.csv" : "/clusters.csv"), false);
        }
    }
    if (!shadows) {
        // Force all 32 into the same visible cells to detect truncation at the game's limit.
        const auto back = ogrespace::cameraBasis(view).back;
        view.lights.assign(worldlighting::kMaxLamps,
                           {float(view.ex - 250 * back.x), float(view.ey - 250 * back.z),
                            float(view.ez - 250 * back.y), -180, 0.1f, 0.1f, 0.1f});
        world.setCamera(view);
        logClusters(root, scene, camera, workspace, directory + "/clusters-overlap.csv", true);
    }
}
} // namespace platform

// C10b: the level's soldier looks, and each one's hit-flash variant, are built when the level loads (Game's first
// syncDynamicMesh hands them to OgreWorld::prewarmSoldiers); soldiers of those looks, flashing or not, then cost no
// body mesh (OgreWorld::soldierMeshBuilds stays put).
namespace platform {
void checkSoldierPrewarm(Ogre::Root& root, Ogre::Window&, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    Audio audio;
    GameOptions options;
    options.layout = 0;
    options.seed = 1;
    options.enemies = true;
    options.reinforcements = true;
    Game game(audio, "assets", options);
    const size_t before = world.soldierMeshBuilds();
    game.syncDynamicMesh(world);   // the level's first sync: prewarms
    const size_t warmed = world.soldierMeshBuilds() - before;
    std::cout << "prewarm: " << warmed << " body meshes built at level load (" << world.soldierMeshes() << " held)\n";
    if (warmed == 0 || world.soldierMeshes() != world.soldierMeshBuilds())
        throw std::runtime_error("The level load built no soldier bodies");
    if (!root.renderOneFrame()) throw std::runtime_error("Metal stopped during the prewarm check");
    game.syncDynamicMesh(world);
    if (world.soldierMeshBuilds() != before + warmed) throw std::runtime_error("A second sync prewarmed again");
    // Every type and variant (what reinforcements can bring), plain and flashing, standing in view.
    Rng spare(1);
    Enemy probe(0, 0, spare);
    std::vector<w3d::SkinActor> actors;
    for (int flash = 0; flash < 2; ++flash)
        for (int type = 0; type <= static_cast<int>(EnemyType::Sniper); ++type)
            for (int variant = 0; variant < 3; ++variant) {
                probe.type = static_cast<EnemyType>(type);
                probe.variant = variant;
                SoldierLook look = lookForEnemy(probe);
                if (flash) look.skin = pal::White;
                actors.push_back(soldiergpu::actor(SoldierPose{}, look, 200.f + 40 * float(actors.size()), 0, 0, 0, 100));
            }
    w3d::View view;
    view.ez = 48;
    world.setCamera(view);
    const size_t builtBefore = world.soldierMeshBuilds();
    for (int step = 0; step < 3; ++step) {
        for (size_t i = 0; i < actors.size(); ++i) actors[i].alpha = step == 2 && i % 2 ? 0.5f : 1.0f;   // a fade too
        world.setSoldiers(actors);
        if (!root.renderOneFrame()) throw std::runtime_error("Metal stopped during the prewarm check");
    }
    const size_t extra = world.soldierMeshBuilds() - builtBefore;
    std::cout << "prewarm: " << actors.size() << " actors (plain and flashing) in 3 frames built " << extra
              << " body meshes\n";
    if (extra != 0) throw std::runtime_error("Soldiers of prewarmed looks built a body mesh");
    std::cout << "soldier prewarm check passed\n";
}
}
