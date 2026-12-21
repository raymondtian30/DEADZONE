#include "LightingCheck.h"
#include "ColourRamp.h"
#include "effects/Blast.h"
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
#include "gfx/WorldProjection.h"
#include "world/Windows.h"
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
#include <climits>
#include <ctime>
#include <memory>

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

// Two coincident room footprints. Keep the camera inside the probed room and switch only
// the light, so a slab cannot hide leakage at the other floor's exactly aligned texels.
void stackedRooms(Ogre::Root& root, Ogre::Window& window, OgreWorld& world) {
    w3d::View v;
    v.storey = 170.5f;
    v.ex = v.ey = 400;
    v.pitch = -1.57079632679;
    std::fill_n(v.sunCol, 3, 0.f);
    std::fill_n(v.ambIn, 3, 0.08f);
    w3d::MeshData mesh;
    for (float base : {-v.storey, 0.f})
        mesh.box(0, 0, base - 8, 800, 800, base, 0xb0b0b0, w3d::kPlastic, 0, false);
    world.setStatic(mesh);
    const std::vector<uint32_t> zones(8 * 16, 0xffffffffu);
    world.setZones(zones.data(), 8, 16, 100);
    MetalScreenshots capture(root, window);
    const auto blast = blastfx::light(1, 0);
    for (float probe : {-v.storey, 0.f}) {
        v.ez = probe + 90;
        double off[3]{};
        for (int state = 0; state <= 4; ++state) {
            v.lights.clear();
            const float base = state % 2 ? -v.storey : 0.f;
            if (state == 1 || state == 2)
                v.lights.push_back({400, 400, base + 156, -537.5f, 1, 1, 1, base});
            if (state >= 3)
                v.lights.push_back({400, 400, base + float(blast.z), -float(blast.radius),
                                    float(blast.r), float(blast.g), float(blast.b), base});
            world.setCamera(v);
            root.renderOneFrame();
            root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
            auto image = capture.readComposedFrame();
            if (!image) throw std::runtime_error("Stacked room capture failed");
            for (int c = 0; c < 3; ++c) {
                double value = 0;
                for (int y = -2; y <= 2; ++y)
                    for (int x = -2; x <= 2; ++x)
                        value += image->pixels.at(4 * ((image->height / 2 + y) * image->width + image->width / 2 + x) + c) / 25.0;
                if (!state) off[c] = value;
                else if (base == probe ? value <= off[c] + 4 : std::abs(value - off[c]) > 1)
                    throw std::runtime_error("Stacked room light mismatch at z=" + std::to_string(probe) +
                                             " state=" + std::to_string(state) + " channel=" + std::to_string(c));
            }
        }
    }
}

void sceneRamp(Ogre::Root& root, Ogre::Window& window, OgreWorld& world) {
    world.setStatic({});
    world.setSky(true);
    MetalScreenshots capture(root, window);
    w3d::View v;
    v.sunDisc = false;
    v.clouds = 0;
    v.pitch = -0.1; // below the cloud layer
    for (float exposure : {tonemap::exposureFor(0), tonemap::exposureFor(2)}) {
        v.exposure = exposure;
        int previous = -1;
        for (float level : colourramp::kRadiance) {
            for (float* rgb : {v.skyTop, v.skyHorizon, v.fog}) std::fill_n(rgb, 3, level);
            world.setCamera(v);
            root.renderOneFrame();
            auto image = capture.readComposedFrame();
            if (!image) throw std::runtime_error("Scene ramp capture failed");
            const int code = image->pixels.at(4 * ((image->height / 2) * image->width + image->width / 2) + 1);
            const int expected = colourramp::sceneCode(level, exposure);
            std::cout << "Scene ramp " << level << " x " << exposure << ": " << code << " expected " << expected << '\n';
            if (code < previous || std::abs(code - expected) > 1)
                throw std::runtime_error("Scene ramp exposure or highlight mismatch");
            previous = code;
        }
    }
    world.setSky(false);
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
    if (!shadows) {
        doorway(root, window, world, directory);
        stackedRooms(root, window, world);
        sceneRamp(root, window, world);
    }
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
        world.setFog(fog);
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
// C09f: the soldiers C09d sends from other floors (Game::appendSoldiers), on the Metal frame of a real Game. Each
// stage compares a frame with one soldier against the same frame without him: seen, he must change pixels only
// round where the world camera projects his feet and head at his own storey; moved to where this floor's floor or
// ceiling covers him (and still sent to OGRE), he must change none. The sun is turned off and the ambient light
// raised, so no shadow of his can change pixels away from him and he stands out wherever he is seen.
namespace {
struct ActorCount final : w3d::WorldMeshSink {
    size_t actors = 0;
    bool wantsSoldiers() const override { return true; }
    void setSoldiers(const std::vector<w3d::SkinActor>& a) override { actors = a.size(); }
    void setStatic(const w3d::MeshData&) override {}
    void setDynamic(const w3d::MeshData&) override {}
};
struct Shot {
    Image image;
    w3d::View view;
    size_t actors = 0;
};
struct Seen {
    bool projected = false;
    double headX = 0, headY = 0, feetX = 0, feetY = 0, bodyPx = 0;   // capture pixels
    int box[4] = {0, 0, 0, 0};                                          // x0, y0, x1, y1: "near him"
    size_t inBox = 0, outside = 0;
    int top = INT_MAX, bottom = -1;
};
bool changedPixel(const Image& a, const Image& b, size_t i) {
    int d = 0;
    for (size_t c = i; c < i + 3; ++c) d = std::max(d, std::abs(int(a.pixels[c]) - int(b.pixels[c])));
    return d > 6;
}
}

void checkOtherFloorSoldiers(Ogre::Root& root, Ogre::Window& window, OgreWorld& world, const std::string& directory) {
    std::filesystem::create_directories(directory);
    Audio audio;
    const double storey = cfg::WALL_WORLD_HEIGHT + 0.5, tall = 0.52 * cfg::WALL_WORLD_HEIGHT;
    MetalScreenshots capture(root, window);
    auto shoot = [&](Game& game) {
        ActorCount count;
        game.syncStaticMesh(world);
        game.syncDynamicMesh(count);
        game.syncDynamicMesh(world);
        game.syncFloorGrids(world);
        Shot shot;
        game.worldView(shot.view);
        std::fill_n(shot.view.sunCol, 3, 0.0f);
        std::fill_n(shot.view.ambOut, 3, 0.9f);
        std::fill_n(shot.view.ambIn, 3, 0.9f);
        world.setCamera(shot.view);
        world.hideHeldGun();
        world.setVeil(0);
        root.renderOneFrame();
        root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
        auto image = capture.readComposedFrame();
        if (!image) throw std::runtime_error("Other-floor soldier capture failed");
        shot.image = std::move(*image);
        shot.actors = count.actors;
        return shot;
    };
    auto save = [&](const Shot& shot, const std::string& name) {
        if (!StbImages().writePng(directory + "/" + name + ".png", shot.image))
            throw std::runtime_error("Other-floor soldier PNG failed: " + name);
    };
    auto toPixels = [](const Shot& s, double& x, double& y) {
        x = x * s.image.width / s.view.w;
        y = y * s.image.height / s.view.h;
    };
    // Where the camera puts a soldier whose feet are at feetZ (this floor's coordinates), and which pixels changed.
    auto compare = [&](const Shot& base, const Shot& shot, double x, double y, double feetZ) {
        Seen s;
        if (base.image.width != shot.image.width || base.image.height != shot.image.height)
            throw std::runtime_error("Other-floor soldier frames differ in size");
        s.projected = w3d::project(shot.view, x, y, feetZ, s.feetX, s.feetY) &&
                      w3d::project(shot.view, x, y, feetZ + tall, s.headX, s.headY);
        if (s.projected) {
            toPixels(shot, s.feetX, s.feetY);
            toPixels(shot, s.headX, s.headY);
            s.bodyPx = std::hypot(s.feetX - s.headX, s.feetY - s.headY);
            const double half = 0.5 * s.bodyPx + 8;
            s.box[0] = int(std::min(s.feetX, s.headX) - half);
            s.box[2] = int(std::max(s.feetX, s.headX) + half);
            s.box[1] = int(std::min(s.feetY, s.headY) - 0.25 * s.bodyPx - 8);
            s.box[3] = int(std::max(s.feetY, s.headY) + 0.15 * s.bodyPx + 8);
        }
        for (int py = 0; py < shot.image.height; ++py)
            for (int px = 0; px < shot.image.width; ++px) {
                if (!changedPixel(base.image, shot.image, 4 * (size_t(py) * shot.image.width + px))) continue;
                const bool in = s.projected && px >= s.box[0] && px <= s.box[2] && py >= s.box[1] && py <= s.box[3];
                if (in) {
                    ++s.inBox;
                    s.top = std::min(s.top, py);
                    s.bottom = std::max(s.bottom, py);
                } else {
                    ++s.outside;
                }
            }
        return s;
    };
    auto inFrame = [&](const Shot& shot, double x, double y, double feetZ) {
        for (double z : {feetZ, feetZ + tall}) {
            double px, py;
            if (!w3d::project(shot.view, x, y, z, px, py)) return false;
            if (px < 0.03 * shot.view.w || px > 0.97 * shot.view.w || py < 0.03 * shot.view.h || py > 0.97 * shot.view.h)
                return false;
        }
        return true;
    };
    // Seen: plenty of changed pixels round him, none away from him, and the top of them at his projected head.
    auto seenWell = [](const Seen& s) {
        return s.projected && s.inBox >= 80 && s.outside == 0 && std::abs(s.top - s.headY) <= 0.25 * s.bodyPx + 8;
    };
    auto report = [&](const std::string& name, const Shot& base, const Shot& shot, const Seen& s, double wrongZ,
                      double x, double y) {
        double wx = 0, wy = 0;
        const bool wrong = w3d::project(shot.view, x, y, wrongZ + tall, wx, wy);
        if (wrong) toPixels(shot, wx, wy);
        std::cout << name << ": actors " << base.actors << " -> " << shot.actors << ", changed near him " << s.inBox
                  << ", elsewhere " << s.outside;
        std::cout << " head " << int(s.headX) << "," << int(s.headY);
        if (s.inBox)
            std::cout << ", changed rows " << s.top << ".." << s.bottom << ", projected head y " << int(s.headY)
                      << " feet y " << int(s.feetY) << " (body " << int(s.bodyPx) << " px)";
        if (wrong) std::cout << "; at this floor's height his head would be at y " << int(wy);
        std::cout << " (capture " << shot.image.width << " x " << shot.image.height << ")\n";
    };
    auto expectHidden = [&](const std::string& name, const Shot& base, const Shot& shot, const Seen& s, double wrongZ,
                            double x, double y) {
        report(name, base, shot, s, wrongZ, x, y);
        if (shot.actors != base.actors + 1) throw std::runtime_error(name + ": the soldier was not sent to OGRE");
        if (s.inBox + s.outside != 0) throw std::runtime_error(name + ": a covered soldier changed pixels");
    };

    // A map with an upper floor, with windows, reached by a staircase from the ground.
    GameOptions options;
    options.reinforcements = false;
    options.traffic = false;
    options.env.time = env::DAY;
    options.env.weather = env::CLEAR;
    std::unique_ptr<Game> game;
    for (int layout = 2; layout >= 0 && !game; --layout)
        for (uint64_t seed = 1; seed <= 12 && !game; ++seed) {
            options.layout = layout;
            options.seed = seed;
            auto g = std::make_unique<Game>(audio, "assets", options);
            if (g->climbForCheck() && !g->floorsForCheck().windows.empty()) game = std::move(g);
        }
    if (!game) throw std::runtime_error("No map with an upper floor");
    game->clearSoldiersForCheck();
    game->skipFade();
    shoot(*game);   // builds the floor drawn with this one
    const Game::FloorsForCheck upper = game->floorsForCheck();
    std::cout << "C09f map: layout " << options.layout << " seed " << options.seed << ", upper floor " << upper.level
              << " (other floor " << upper.otherLevel << ", dz " << upper.otherDz << "), footprint " << upper.footprint.x
              << "," << upper.footprint.y << " " << upper.footprint.width << " x " << upper.footprint.height << '\n';
    if (upper.otherLevel != 0 || upper.otherDz != -1) throw std::runtime_error("Upper floor without the ground below");
    const IRect f = upper.footprint;
    auto inside = [](const IRect& r, double x, double y, double m) {
        return x >= r.x + m && x <= r.x + r.width - m && y >= r.y + m && y <= r.y + r.height - m;
    };
    auto inOpening = [](const std::vector<Stair>& stairs, double x, double y, double m) {
        for (const Stair& st : stairs)
            if (x >= st.rect.x - m && x <= st.rect.x + st.rect.width + m && y >= st.rect.y - m &&
                y <= st.rect.y + st.rect.height + m)
                return true;
        return false;
    };
    auto nearWell = [](const std::vector<Stair>& stairs, double x, double y) {
        for (const Stair& st : stairs)
            if (std::hypot(x - (st.rect.x + st.rect.width / 2.0), y - (st.rect.y + st.rect.height / 2.0)) < 1000)
                return true;
        return false;
    };
    // Lines from the eye to his feet, middle and head (and out to his sides) cross the plane z = planeZ on solid
    // floor: inside the building, off every stairwell opening.
    auto covered = [&](const Shot& shot, const std::vector<Stair>& stairs, const IRect& building, double x, double y,
                       double feetZ, double planeZ) {
        const double ex = shot.view.ex, ey = shot.view.ey, ez = shot.view.ez;
        for (double z : {feetZ, feetZ + 0.5 * tall, feetZ + tall})
            for (double side : {-25.0, 0.0, 25.0}) {
                const double len = std::max(1e-6, std::hypot(x - ex, y - ey));
                const double px = x + side * -(y - ey) / len, py = y + side * (x - ex) / len;
                if ((z - planeZ) * (ez - planeZ) >= 0) return false;   // the line does not cross the plane
                const double t = (planeZ - ez) / (z - ez);
                const double cx = ex + (px - ex) * t, cy = ey + (py - ey) * t;
                if (!inside(building, cx, cy, 15) || inOpening(stairs, cx, cy, 25)) return false;
            }
        return true;
    };

    // 1. At an upper-floor window, looking down into the street at a soldier a storey below.
    {
        bool found = false;
        std::cout << upper.windows.size() << " windows on the upper floor\n";
        // Windows facing open street first: the most pixels of him seen at the shortest distance (pass 0 finds it,
        // pass 1 runs the stage there).
        size_t bestWindow = SIZE_MAX, bestPixels = 0;
        double bestOut = 0;
        for (int pass = 0; pass < 2 && !found; ++pass)
        for (size_t wi = 0; wi < upper.windows.size(); ++wi) {
            if (found) break;
            if (pass == 1 && wi != bestWindow) continue;
            const Vec2& w = upper.windows[wi];
            // Out of the building: the normal of the footprint edge the window is on.
            const double dl = std::abs(w.x - f.x), dr = std::abs(w.x - (f.x + f.width));
            const double dt = std::abs(w.y - f.y), db = std::abs(w.y - (f.y + f.height));
            const double m = std::min(std::min(dl, dr), std::min(dt, db));
            if (m > 40) continue;   // not on the outside of this building
            struct Side { double ox, oy; } sd{m == dl ? -1.0 : m == dr ? 1.0 : 0.0, m == dt ? -1.0 : m == db ? 1.0 : 0.0};
            if (sd.ox != 0) sd.oy = 0;
            {
                // The nearest free spot inside this window, looking out and down through it.
                double inset = 0, ex = 0, ey = 0;
                const double angle = std::atan2(sd.oy, sd.ox);
                // In line with the middle of the right pane (a mullion parts the two panes).
                const double px = w.x + std::abs(sd.oy) * windows::kWidth / 4, py = w.y + std::abs(sd.ox) * windows::kWidth / 4;
                for (double in = 40; in <= 160 && !inset; in += 15) {
                    ex = px - sd.ox * in;
                    ey = py - sd.oy * in;
                    if (game->placeForCheck(ex, ey, angle, -0.35)) inset = in;
                }
                if (!inset) continue;
                // Out in the street, nearest first: close in, the sill and the wall under the window hide him.
                game->clearSoldiersForCheck();
                const Shot base = shoot(*game);
                Shot shot;
                Seen seen;
                double sx = 0, sy = 0;
                for (double out : {200.0, 300.0, 400.0, 550.0, 700.0, 850.0}) {
                    if (pass == 1 && out != bestOut) continue;
                    sx = ex + sd.ox * (inset + out);
                    sy = ey + sd.oy * (inset + out);
                    game->clearSoldiersForCheck();
                    game->putSoldierForCheck(0, sx, sy, angle + 3.14159265358979);
                    shot = shoot(*game);
                    seen = compare(base, shot, sx, sy, -storey);
                    if (seenWell(seen)) break;
                }
                if (!seenWell(seen) || shot.actors != 1 || base.actors != 0) continue;
                if (pass == 0) {
                    if (seen.inBox > bestPixels) {
                        bestPixels = seen.inBox;
                        bestWindow = wi;
                        for (double out : {200.0, 300.0, 400.0, 550.0, 700.0, 850.0})
                            if (std::abs(std::hypot(sx - ex, sy - ey) - inset - out) < 1) bestOut = out;
                    }
                    continue;
                }
                found = true;
                // The same frame without him again: nothing else changed between the two.
                game->clearSoldiersForCheck();
                const Shot again = shoot(*game);
                const Seen still = compare(base, again, sx, sy, -storey);
                std::cout << "window base frames: changed " << still.inBox + still.outside << '\n';
                if (still.inBox + still.outside) throw std::runtime_error("Window frame not repeatable");
                save(base, "window-empty");
                save(shot, "window-street-soldier");
                report("street soldier through an upper-floor window", base, shot, seen, 0, sx, sy);
                // Moved in to the foot of this wall, under this floor (the eye line crosses the facade below its
                // floor), with the view tipped down so he is in frame: covered by this floor.
                game->placeForCheck(ex, ey, angle, -1.1);
                game->clearSoldiersForCheck();
                const Shot under = shoot(*game);
                double best = -1;
                for (double d = 10; d <= 300; d += 5) {
                    const double hx = ex + sd.ox * (inset + d), hy = ey + sd.oy * (inset + d);
                    const double cross = under.view.ez + (-storey + tall - under.view.ez) * inset / (inset + d);
                    if (cross < -4 && inFrame(under, hx, hy, -storey)) best = d;
                }
                if (best < 0) throw std::runtime_error("No covered street spot in frame below the window");
                const double hx = ex + sd.ox * (inset + best), hy = ey + sd.oy * (inset + best);
                game->putSoldierForCheck(0, hx, hy, angle + 3.14159265358979);
                const Shot hidden = shoot(*game);
                save(under, "window-down-empty");
                save(hidden, "window-down-covered-soldier");
                std::cout << "covered street spot " << best << " units out from the facade\n";
                expectHidden("street soldier under this floor", under, hidden, compare(under, hidden, hx, hy, -storey),
                             0, hx, hy);
            }
            if (found) break;
        }
        if (!found) throw std::runtime_error("No window shows a street soldier");
    }

    // 2. Down the stairwell from the upper floor, at a soldier on the ground floor.
    // 3. Up the stairwell from the ground floor, at a soldier on the upper floor.
    // The camera stands as standByStairs puts it: back from the end of the flight, looking along it into the well.
    auto stairStage = [&](Game& g, const char* name, int soldierLevel, double feetZ, double planeZ,
                          const IRect& building, double pitch) {
        const Game::FloorsForCheck here = g.floorsForCheck();
        const Stair* flight = nullptr;
        for (const Stair& st : here.stairs)
            if (!flight && (soldierLevel == 0 ? !st.up && st.toLevel == 0 : st.up && st.toLevel == soldierLevel))
                flight = &st;
        if (!flight) throw std::runtime_error(std::string(name) + ": no staircase to the other floor");
        const Stair s = *flight;
        const double cx = s.rect.x + s.rect.width / 2.0, cy = s.rect.y + s.rect.height / 2.0;
        const bool alongX = s.rect.width > s.rect.height;
        const double len = alongX ? s.rect.width : s.rect.height, dir = s.up ? 1.0 : -1.0;
        const double fx = alongX ? dir : 0, fy = alongX ? 0 : dir;   // along the flight, away from the eye
        bool placed = false;
        double ex = 0, ey = 0;
        for (double back : {90.0, 60.0, 40.0, 140.0}) {
            ex = cx - fx * (len / 2 + back);
            ey = cy - fy * (len / 2 + back);
            if ((placed = g.placeForCheck(ex, ey, std::atan2(fy, fx), pitch))) break;
        }
        if (!placed) throw std::runtime_error(std::string(name) + ": no free spot by the flight");
        g.clearSoldiersForCheck();
        const Shot base = shoot(g);
        const Game::FloorsForCheck now = g.floorsForCheck();
        if (now.otherLevel != soldierLevel) throw std::runtime_error(std::string(name) + ": other floor not drawn");
        // Seen: the first spot near the far end of the flight that shows him round his projection.
        bool found = false;
        double sx = 0, sy = 0;
        for (double along : {len / 2 + 50, len / 2 + 100, len / 2, len / 4, len / 2 + 160, 0.0, -len / 4})
            for (double lateral : {0.0, 45.0, -45.0}) {
                if (found) break;
                sx = cx + fx * along + fy * lateral;
                sy = cy + fy * along + fx * lateral;
                if (!inside(building, sx, sy, 30)) continue;
                g.clearSoldiersForCheck();
                g.putSoldierForCheck(soldierLevel, sx, sy, std::atan2(-fy, -fx));
                const Shot shot = shoot(g);
                const Seen seen = compare(base, shot, sx, sy, feetZ);
                if (!seenWell(seen) || shot.actors != 1 || base.actors != 0) continue;
                found = true;
                save(base, std::string(name) + "-empty");
                save(shot, std::string(name) + "-soldier");
                report(std::string(name) + " soldier through the stairwell", base, shot, seen, 0, sx, sy);
            }
        if (!found) throw std::runtime_error(std::string(name) + ": the soldier is not seen through the stairwell");
        // Covered: the nearest spot (to the seen one) in frame whose eye lines all cross this floor's floor or
        // ceiling on solid slab, and close enough to the well to be sent.
        const double rx = -fy, ry = fx;
        double bestD = 1e9, hx = 0, hy = 0;
        for (double a = -200; a <= 900; a += 20)
            for (double b = -600; b <= 600; b += 20) {
                const double px = ex + fx * a + rx * b, py = ey + fy * a + ry * b;
                if (!inside(building, px, py, 40) || !nearWell(here.stairs, px, py) || !inFrame(base, px, py, feetZ) ||
                    !covered(base, here.stairs, building, px, py, feetZ, planeZ))
                    continue;
                const double d = std::hypot(px - sx, py - sy);
                if (d < bestD) {
                    bestD = d;
                    hx = px;
                    hy = py;
                }
            }
        if (bestD > 1e8) throw std::runtime_error(std::string(name) + ": no covered spot in frame");
        g.clearSoldiersForCheck();
        g.putSoldierForCheck(soldierLevel, hx, hy, std::atan2(-fy, -fx));
        const Shot hidden = shoot(g);
        save(hidden, std::string(name) + "-covered-soldier");
        std::cout << name << " covered spot " << int(bestD) << " units from the seen one\n";
        expectHidden(std::string(name) + " soldier covered by this floor's " + (planeZ > 0 ? "ceiling" : "floor"), base,
                     hidden, compare(base, hidden, hx, hy, feetZ), 0, hx, hy);
    };
    stairStage(*game, "stairwell-down", 0, -storey, 0, f, -0.42);
    // A fresh game of the same map, on the ground floor.
    game = std::make_unique<Game>(audio, "assets", options);
    game->clearSoldiersForCheck();
    game->skipFade();
    stairStage(*game, "stairwell-up", upper.level, storey, cfg::WALL_WORLD_HEIGHT, f, 0.32);
    std::cout << "C09f other-floor soldiers OK\n";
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
        for (int type = 0; type <= static_cast<int>(EnemyType::Heavy); ++type)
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
