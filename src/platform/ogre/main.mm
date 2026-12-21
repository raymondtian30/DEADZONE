#import <Cocoa/Cocoa.h>

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>

#include "Compositor/OgreCompositorManager2.h"
#include "Compositor/OgreCompositorShadowNode.h"
#include "Compositor/OgreCompositorShadowNodeDef.h"
#include "Compositor/OgreCompositorNodeDef.h"
#include "Compositor/OgreCompositorWorkspaceDef.h"
#include "Compositor/Pass/PassScene/OgreCompositorPassSceneDef.h"
#include "Compositor/Pass/PassClear/OgreCompositorPassClearDef.h"
#include "Compositor/OgreCompositorNode.h"
#include "Compositor/OgreCompositorWorkspace.h"
#include "OgreTextureGpu.h"
#include "MetalLens.h"
#include "OgreLight.h"
#include "OgreAbiUtils.h"
#include "OgreCamera.h"
#include "OgreRoot.h"
#include "OgreTextureGpu.h"
#include "OgreWindow.h"
#include "OgreMeshManager2.h"
#include "OgreItem.h"
#include "OgreSceneManager.h"
#include "Vao/OgreVaoManager.h"
#include "OgreRenderSystem.h"
#include "OgreTextureGpuManager.h"
#include "SdlInput.h"
#include "GameUi.h"
#include "platform/CaptureReport.h"
#include "platform/RendererSelection.h"
#include "MetalCanvas.h"
#include "CanvasDiagnostics.h"
#include "MetalScreenshots.h"
#include "StbImages.h"
#include "OgreWorld.h"
#include "AxisFixture.h"
#include "MaterialBoard.h"
#include "LightingCheck.h"
#include "WeatherCheck.h"
#include "ColourRamp.h"
#include "DepthCheck.h"
#include "FirstPerson.h"
#include "ShadowPlan.h"
#include "WorldGroups.h"
#include "FrozenScene.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <mach/mach.h>
#include <memory>
#include <cmath>
#include <stdexcept>
#include "Viewers.h"
#include "OgrePaths.h"
#include "OgreModes.h"
#include "game/LensPreview.h"
#include <optional>

namespace {

// Layout `layout`, seed 1, with no soldiers: the level alone, for the world checks.
GameOptions emptyLevel(int layout) {
    GameOptions options;
    options.layout = layout;
    options.seed = 1;
    options.enemies = false;
    options.reinforcements = false;
    return options;
}
// V08: the review tools' own arguments (--gunview, --soldierview) and --lensview's lens options.
std::vector<std::string> gViewerArgs;
std::optional<lenspreview::Options> gLensPreview;
class Video {
public:
    Video() {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) throw std::runtime_error(SDL_GetError());
    }
    ~Video() { SDL_Quit(); }
};

double threadCpuMs() {
    timespec time{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time);
    return time.tv_sec * 1000.0 + time.tv_nsec * 1e-6;
}

// Brings the OGRE world up to date with the game before a frame: the level mesh when it changed, and the camera.
void syncWorld(Game* game, platform::OgreWorld* world, bool gameView) {
    if (!game || !world) return;
    game->syncStaticMesh(*world);
    game->syncDynamicMesh(*world);
    game->syncFloorGrids(*world);
    w3d::View view;
    game->worldView(view);
    world->setCamera(view);
    // C06a: the gun or blade in hand, in the first-person pass, while the game view (and its HUD) is on screen.
    static Game::HeldItem held;
    if (gameView && game->heldItem(held)) world->setHeldItem(*held.mesh, held.xf, held.lens, held.light, held.extraGlass);
    else world->hideHeldGun();
    world->setVeil(gameView ? game->smokeVeilAlpha() : 0);   // under the held item, as legacy paints it
    // F05e: legacy's screen vignette with the lens optics off, also under the held item (the lens has its own).
    double r0 = 0, r1 = 1, vignette = 0;
    if (!gameView || !game->screenVignette(r0, r1, vignette)) vignette = 0;
    world->setVignette(float(r0), float(r1), float(vignette));
}

// #1147: compositor execution bits. A frozen frame runs only the passes that carry kPresentPass.
constexpr Ogre::uint8 kPresentPass = 0x01, kScenePass = 0x02;

// #1147: before each frame, keep the resident scene frame or bring the world up to date and draw it again.
// Returns true when the scene is drawn.
bool prepareScene(FrozenScene& frozen, const platform::GameUi* ui, Ogre::Root& root, Ogre::Window& target,
                  Ogre::CompositorWorkspace& workspace, Game* game, platform::OgreWorld* world, bool mustDraw = false) {
    auto* texture = target.getTexture();
    const bool hold = ui && frozen.hold(ui->sceneFreezable() && !mustDraw, ui->screenId(), texture->getWidth(),
                                        texture->getHeight(), ui->sceneRevision(),
                                        !root.getRenderSystem()->getTextureGpuManager()->isDoneStreaming());
    workspace.setExecutionMask(hold ? kPresentPass : kPresentPass | kScenePass);
    if (!hold) syncWorld(game, world, !ui || ui->showsGameView());
    return !hold;
}

// W02: every layout's level, uploaded and read back from OGRE's own objects, against the game's mesh.
bool checkWorldUpload(Audio& audio, Ogre::Root& root, platform::OgreWorld& world) {
    struct Tee final : w3d::WorldMeshSink {
        platform::OgreWorld* world = nullptr;
        w3d::MeshData copy;
        std::vector<w3d::ModelPlacement> models;
        bool wantsModelInstances() const override { return true; }
        void setModels(const std::vector<w3d::ModelPlacement>& m) override { models = m; world->setModels(m); }
        void setStatic(const w3d::MeshData& m) override { copy = m; world->setStatic(m); }
        void setDynamic(const w3d::MeshData&) override {}
    } tee;
    root.getRenderSystem()->setMetricsRecordingEnabled(true);
    tee.world = &world;
    bool ok = true;
    for (int layout = 0; layout <= 8; ++layout) {
        const GameOptions options = emptyLevel(layout);
        Game game(audio, "assets", options);
        if (!game.syncStaticMesh(tee)) throw std::runtime_error("No level mesh was sent");
        worldgroups::Stats stats;
        const auto groups = worldgroups::split(tee.copy, stats);
        const auto pieces = world.uploaded();
        size_t indices = 0;
        bool match = pieces.size() == groups.size();
        for (const auto& piece : pieces) {
            indices += piece.indices;
            const auto it = groups.find(piece.datablock);
            if (it == groups.end()) {
                match = false;
                continue;
            }
            const auto& g = it->second;
            bool same = piece.vertices == g.verts.size() && piece.indices == g.idx.size();
            // OGRE keeps the box as centre and half-size, so the corners come back within float rounding.
            for (int c = 0; c < 3; ++c)
                same = same && std::abs(piece.lo[c] - g.lo[c]) <= 1e-3f * std::max(1.f, std::abs(g.lo[c])) &&
                       std::abs(piece.hi[c] - g.hi[c]) <= 1e-3f * std::max(1.f, std::abs(g.hi[c]));
            if (!same)
                std::cout << "  mismatch " << piece.datablock << ": " << piece.vertices << "/" << g.verts.size()
                          << " vertices, " << piece.indices << "/" << g.idx.size() << " indices, lo " << piece.lo[0]
                          << "," << piece.lo[1] << "," << piece.lo[2] << " vs " << g.lo[0] << "," << g.lo[1] << ","
                          << g.lo[2] << '\n';
            match = match && same;
        }
        for (const auto& piece : pieces)
            if (piece.datablock.rfind("unbound:", 0) == 0) std::cout << "  " << piece.datablock << '\n';
        // W03b: OGRE's own buffers, read back from the GPU, against an independent pass over the source triangles
        // (per group: triangle count and a position checksum; overall: only exact-zero-area triangles dropped).
        const worldgroups::Reference ref = worldgroups::reference(tee.copy);
        const auto gpu = world.readBackChecksums();
        bool independent = stats.degenerate == ref.zeroArea && gpu.size() == ref.keys.size();
        double worst = 0;
        for (const auto& [name, expect] : ref.keys) {
            const auto it = gpu.find(name);
            if (it == gpu.end() || it->second.triangles != expect.triangles) {
                std::cout << "  " << name << ": " << (it == gpu.end() ? 0 : it->second.triangles) << " triangles on the GPU, "
                          << expect.triangles << " in the source\n";
                independent = false;
                continue;
            }
            const double error = std::abs(it->second.sum - expect.sum) / std::max(1.0, expect.magnitude);
            worst = std::max(worst, error);
            if (error > 1e-9) {
                std::cout << "  " << name << ": position checksum off by " << error << " (relative)\n";
                independent = false;
            }
        }
        std::cout << "  GPU readback: " << gpu.size() << " groups, worst checksum error " << worst << ", "
                  << stats.degenerate << " dropped vs " << ref.zeroArea << " of exactly zero area "
                  << (independent ? "PASS" : "FAIL") << '\n';
        match = match && independent && indices == 3 * stats.triangles && stats.triangles <= 500000;
        w3d::View view;
        game.worldView(view);
        world.setCamera(view);
        if (!root.renderOneFrame()) throw std::runtime_error("Metal stopped during the world check");
        // W10: every placement is an instance of its model's meshes; how OGRE batched them.
        const auto ms = world.modelStats();
        const auto& metrics = root.getRenderSystem()->getMetrics();
        const bool instancedOk = ms.placements == tee.models.size() && ms.items >= ms.placements;
        std::cout << "  models: " << ms.placements << " placements of " << ms.models << " models (" << ms.meshes
                  << " meshes, " << ms.items << " items, " << ms.instancedTriangles << " instanced triangles); frame: "
                  << metrics.mDrawCount << " draws, " << metrics.mInstanceCount << " instances "
                  << (instancedOk ? "PASS" : "FAIL") << '\n';
        match = match && instancedOk;
        std::cout << "layout " << layout << ": " << pieces.size() << " meshes, " << stats.sourceTriangles
                  << " source triangles, " << indices / 3 << " uploaded, " << stats.degenerate << " degenerate, "
                  << stats.flipped << " reoriented, " << stats.undecided << " undecided, " << stats.mixedMaterial << " mixed-material "
                  << (match ? "PASS" : "FAIL") << '\n';
        ok = ok && match;
    }
    return ok;
}

std::size_t footprintBytes() {
    task_vm_info_data_t info{};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS)
        return 0;
    return info.phys_footprint;
}

// W03: level rebuilds through one OgreWorld release what the previous level used. A warm-up pass over layouts
// 0-8 fills OGRE's texture cache (W04: material and model textures stay loaded once used), then layout 0 is
// measured before and after ten more rebuilds: GPU pool use (not counting the pooled dynamic buffers), the scene's
// Items and Meshes and the loaded textures must come back exactly, and the footprint may grow at most 5 % (A10 M3).
// The last level breaks panes. Each level runs 60 simulated frames (cars drive, so the dynamic mesh changes) and
// its last 30 frames must create no dynamic GPU buffers.
bool checkRebuilds(Audio& audio, Ogre::Root& root, Ogre::SceneManager& scene, platform::OgreWorld& world) {
    struct Sample {
        std::size_t footprint, gpuUsed, meshes, items, dynamicBytes, textures;
    };
    auto sample = [&] {
        Ogre::VaoManager::MemoryStatsEntryVec stats;
        std::size_t capacity = 0, free = 0;
        bool textures = false;
        root.getRenderSystem()->getVaoManager()->getMemoryStats(stats, capacity, free, nullptr, textures);
        std::size_t meshes = 0, items = 0;
        for (auto it = Ogre::MeshManager::getSingleton().getResourceIterator(); it.hasMoreElements(); it.moveNext())
            ++meshes;
        for (auto it = scene.getMovableObjectIterator(Ogre::ItemFactory::FACTORY_TYPE_NAME); it.hasMoreElements();
             it.moveNext())
            ++items;
        return Sample{footprintBytes(), capacity - free, meshes, items, world.dynamicBufferBytes(),
                      root.getRenderSystem()->getTextureGpuManager()->getEntries().size()};
    };
    const int layouts[] = {0, 1, 2, 3, 4, 5, 6, 7, 8,       // warm-up
                           0, 1, 2, 3, 4, 5, 6, 7, 8, 1, 0, // measured: level 10 against level 20, 10 rebuilds
                           0};                              // panes broken
    constexpr int kLevels = sizeof(layouts) / sizeof(layouts[0]), kFirst = 9, kTenth = 19;
    Sample first{}, tenth{};
    bool ok = true;
    for (int step = 0; step < kLevels; ++step) {
        const GameOptions options = emptyLevel(layouts[step]);
        Game game(audio, "assets", options);
        if (step == kLevels - 1) game.shatterEveryOtherPane();
        if (!game.syncStaticMesh(world)) throw std::runtime_error("No level mesh was sent");
        w3d::View view;
        game.worldView(view);
        world.setCamera(view);
        std::size_t allocationsAtHalf = 0, changes = 0;
        std::vector<uint8_t> previous;
        for (int frame = 0; frame < 60; ++frame) {
            game.updateGame(1.0 / 60);
            struct Tee final : w3d::WorldMeshSink {
                platform::OgreWorld* world = nullptr;
                std::vector<uint8_t>* bytes = nullptr;
                bool wantsWorldSprites() const override { return true; }
                void setStatic(const w3d::MeshData& m) override { world->setStatic(m); }
                void setDynamic(const w3d::MeshData& m) override {
                    const auto* v = reinterpret_cast<const uint8_t*>(m.v.data());
                    bytes->assign(v, v + m.v.size() * sizeof(w3d::Vert));
                    world->setDynamic(m);
                }
            } tee;
            std::vector<uint8_t> now;
            tee.world = &world;
            tee.bytes = &now;
            game.syncStaticMesh(tee);
            game.syncDynamicMesh(tee);
            changes += frame > 0 && now != previous;
            previous.swap(now);
            if (frame == 30) allocationsAtHalf = world.dynamicAllocations();
            if (!root.renderOneFrame()) throw std::runtime_error("Metal stopped during the rebuild check");
        }
        const bool steady = world.dynamicAllocations() == allocationsAtHalf;
        const Sample now = sample();
        // Every Mesh belongs to the world, and every Item too (W10: model Items share their model's meshes).
        const auto models = world.modelStats();
        // V07: plus the sky sphere (F02a), one Item and one Mesh the world keeps for its whole life.
        constexpr size_t kSky = 1;
        const size_t wantMeshes = world.uploaded().size() + world.dynamicGroups() + models.meshes + kSky;
        const size_t wantItems = world.uploaded().size() + world.dynamicGroups() + models.items + kSky;
        const bool exact = now.meshes == wantMeshes && now.items == wantItems;
        if (step == kFirst) first = now;
        if (step == kTenth) tenth = now;
        std::cout << "level " << step + 1 << " (layout " << layouts[step] << (step == kLevels - 1 ? ", panes broken" : step < kFirst ? ", warm-up" : "")
                  << "): " << world.uploaded().size() << " static + " << world.dynamicGroups() << " dynamic meshes, "
                  << now.items << " Items, " << now.meshes << " Meshes, dynamic mesh changed in " << changes
                  << "/59 frames, footprint " << now.footprint / (1024 * 1024) << " MB, GPU pools "
                  << now.gpuUsed / 1024 << " KB, " << world.dynamicAllocations() << " dynamic allocations"
                  << (steady ? "" : " (grew in the last 30 frames)") << (exact ? std::string() : " (Item/Mesh count mismatch: expected " + std::to_string(wantItems) + " Items, " + std::to_string(wantMeshes) + " Meshes)")
                  << '\n';
        ok = ok && steady && exact;
    }
    const double growth = double(tenth.footprint) / double(first.footprint) - 1;
    std::cout << "Level 10 vs level 20 (both layout 0, ten rebuilds apart): textures " << first.textures << " -> "
              << tenth.textures << ", footprint " << first.footprint / (1024 * 1024) << " -> "
              << tenth.footprint / (1024 * 1024) << " MB (" << growth * 100 << " %, limit 5 %), GPU pools "
              << first.gpuUsed / 1024 << " -> " << tenth.gpuUsed / 1024 << " KB (pooled dynamic buffers "
              << first.dynamicBytes / 1024 << " -> " << tenth.dynamicBytes / 1024 << " KB), Items " << first.items << " -> "
              << tenth.items << ", Meshes " << first.meshes << " -> " << tenth.meshes << '\n';
    return ok && first.footprint > 0 && growth <= 0.05 && // Dynamic buffers only grow (pooled across levels); everything else must come back exactly.
           tenth.gpuUsed - tenth.dynamicBytes <= first.gpuUsed - first.dynamicBytes &&
           tenth.items == first.items && tenth.meshes == first.meshes && tenth.textures == first.textures;
}

// W03a: walking re-sends the whole level each time the player enters another 400-unit cell, because scanned
// models change level of detail with distance (worldSignature). Walk a layout cell by cell and time each part.
bool checkWalk(Audio& audio, Ogre::Root& root, platform::OgreWorld& world, int layout, int passes) {
    using Clock = std::chrono::steady_clock;
    const GameOptions options = emptyLevel(layout);
    Game game(audio, "assets", options);
    w3d::View view;
    game.worldView(view);
    const int cols = int(view.mapW / 400), rows = int(view.mapH / 400);
    std::vector<double> build, clear, split, upload, frame, uploadedGroups;
    std::size_t firstUsed = 0, firstCapacity = 0, lastUsed = 0, lastCapacity = 0, triangles = 0;
    auto pools = [&](std::size_t& used, std::size_t& capacity) {
        Ogre::VaoManager::MemoryStatsEntryVec stats;
        std::size_t free = 0;
        bool textures = false;
        root.getRenderSystem()->getVaoManager()->getMemoryStats(stats, capacity, free, nullptr, textures);
        used = capacity - free;
    };
    for (int pass = 0; pass < passes; ++pass)
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) {
                const int col = r % 2 ? cols - 1 - c : c;   // back and forth, so each step enters a neighbouring cell
                game.moveTo(col * 400 + 200, r * 400 + 200);
                const auto t0 = Clock::now();
                const bool sent = game.syncStaticMesh(world);
                const double total = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
                game.syncDynamicMesh(world);
                game.worldView(view);
                world.setCamera(view);
                const auto f0 = Clock::now();
                if (!root.renderOneFrame()) throw std::runtime_error("Metal stopped during the walk check");
                if (!sent) continue;
                const auto& s = world.stats();
                frame.push_back(std::chrono::duration<double, std::milli>(Clock::now() - f0).count());
                clear.push_back(s.clearMs);
                split.push_back(s.splitMs);
                upload.push_back(s.uploadMs);
                uploadedGroups.push_back(double(s.groupsUploaded));
                build.push_back(total - s.clearMs - s.splitMs - s.uploadMs);   // the game's own mesh build
                triangles = std::max(triangles, s.triangles);
                if (build.size() == 1) pools(firstUsed, firstCapacity);
                pools(lastUsed, lastCapacity);
            }
    auto report = [](const char* name, std::vector<double> v) {
        std::sort(v.begin(), v.end());
        std::cout << "  " << name << ": median " << v[v.size() / 2] << " ms, p95 " << v[v.size() * 95 / 100]
                  << " ms, max " << v.back() << " ms\n";
    };
    std::cout << "layout " << layout << ": " << build.size() << " static rebuilds over " << passes * rows * cols
              << " cells (up to " << triangles << " triangles)\n";
    if (build.empty()) return false;
    report("game buildWorldMesh (+ floors)", build);
    report("OgreWorld compare + release", clear);
    report("OgreWorld split", split);
    report("OgreWorld upload", upload);
    std::sort(uploadedGroups.begin(), uploadedGroups.end());
    std::cout << "  groups re-uploaded per rebuild: median " << uploadedGroups[uploadedGroups.size() / 2] << ", max "
              << uploadedGroups.back() << '\n';
    report("next frame (render + swap)", frame);
    std::cout << "  VaoManager pools after the first rebuild: " << firstUsed / 1024 << " KB used of "
              << firstCapacity / 1024 << " KB; after the last: " << lastUsed / 1024 << " KB used of "
              << lastCapacity / 1024 << " KB\n";
    return lastCapacity <= firstCapacity * 2;   // fragmentation guard: pools must not keep growing
}

void runCapture(const platform::GameLaunch& launch, platform::GameUi* ui, Ogre::Root& root,
                Ogre::Window& target, MetalCanvasPass& canvas, int shadowSplits, bool exerciseFailedExport,
                Ogre::CompositorWorkspace& workspace, Game* game, platform::OgreWorld* world) {
    using Clock = std::chrono::steady_clock;
    platform::MetalScreenshots capture(root, target);
    platform::StbImages images;
    const int warmup = launch.screenshotFrames > 60 ? 30 : 0;
    std::vector<double> wall;
    std::vector<int> scales;
    double cpuMs = 0;
    FrozenScene frozen;
    int sceneFrames = 0;
    std::size_t firstHalfAllocations = 0;
    const size_t downloadsBefore = platform::MetalScreenshots::downloads();
    auto previous = Clock::now();
    for (int frame = 0; frame < launch.screenshotFrames; ++frame) {
        @autoreleasepool {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT ||
                    (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
                    throw std::runtime_error("Capture window closed");
                if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                    target.windowMovedOrResized();
            }
            if (launch.perf && frame == warmup) perf::reset();
            const auto start = Clock::now();
            const double cpuStart = threadCpuMs();
            const double dt = launch.fixedStep ? 1.0 / 60 : std::min(.05, std::chrono::duration<double>(start - previous).count());
            previous = start;
            if (ui) ui->advanceCapture(launch, frame, dt);
            std::optional<platform::Image> image;
            const bool last = frame == launch.screenshotFrames - 1;
            const bool badPath = exerciseFailedExport && frame == launch.screenshotFrames - 2;
            // The exported frame is always drawn: textures may have finished streaming since the last one.
            sceneFrames += prepareScene(frozen, ui, root, target, workspace, game, world, last);
            {
                PERF_SCOPE("render (Metal+swap)");
                if (last || badPath) {
                    // Textures stream in on worker threads; a capture shows them all (W04).
                    root.getRenderSystem()->getTextureGpuManager()->waitForStreamingCompletion();
                    image = capture.readComposedFrame(); // renders this frame exactly once
                    canvas.rethrowPending();
                    if (!image) throw std::runtime_error("Could not read the Metal frame");
                } else {
                    const bool rendered = root.renderOneFrame();
                    canvas.rethrowPending();
                    if (!rendered) throw std::runtime_error("Metal stopped before the capture frame");
                }
            }
            if (frame + 1 == (launch.screenshotFrames + 1) / 2) firstHalfAllocations = canvas.allocations();
            cpuMs += threadCpuMs() - cpuStart;
            if (launch.perf && frame >= warmup) {
                const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
                wall.push_back(elapsed);
                scales.push_back(std::lround(double(target.getTexture()->getWidth()) / cfg::WIDTH));
                perf::add("frame (wall)", elapsed);
            }
            if (badPath && images.writePng("/dev/null/frame.png", *image))
                throw std::runtime_error("Expected fixture export to fail");
            if (last) {
                const bool ok = images.writePng(launch.screenshotPath, *image);
                platform::reportCapture(ok, launch.screenshotPath, frame + 1, cpuMs, warmup, wall, scales);
                if (launch.perf) {   // F07e: GPU time per frame (whole command buffer), warmed frames
                    const auto r = gputiming::classify(canvas.takeGpuFrames(), size_t(warmup), size_t(frame) + 1);
                    const auto& ms = r.ordinary;
                    if (!ms.empty()) {
                        std::cout << "GPU frame ms: median " << ms[ms.size() / 2] << ", p95 " << ms[ms.size() * 95 / 100]
                                  << " over " << ms.size() << " frames (" << shadowSplits << " shadow splits)\n";
                    }
                    std::cout << "GPU command-buffer spans: " << r.warmup << " warm-up, " << ms.size() << " ordinary, "
                              << r.missing << " incomplete; export ";
                    if (r.exported < 0) std::cout << "incomplete\n";
                    else std::cout << r.exported << " ms\n";
                }
                std::cout << "Scene frames drawn " << sceneFrames << " of " << frame + 1 << '\n';
                if (world)   // F07b: the screen vignette's buffer, made once, rewritten only when it changes
                    std::cout << "Vignette buffers " << world->vignetteBuilds() << ", frame copies written "
                              << world->vignetteUploads() << '\n';
                std::cout << "Canvas allocations: " << canvas.allocations() << " total, "
                          << canvas.allocations() - firstHalfAllocations << " in the second half\n";
                // E07: the game frames themselves read nothing back; only the capture frame (and the failed-export
                // fixture's frame) download the composed picture.
                const size_t downloads = platform::MetalScreenshots::downloads() - downloadsBefore;
                std::cout << "Frame downloads: " << downloads << " in " << frame + 1 << " frames\n";
                if (downloads != 1u + exerciseFailedExport) throw std::runtime_error("A game frame read the scene back");
                if (!ok) throw std::runtime_error("Could not export the Metal frame");
            }
        }
    }
}

// OGRE adds an OgreMetalView to the SDL content view and leaves it there when Root is destroyed.
std::size_t ogreViews(NSView* content) {
    std::size_t count = 0;
    for (NSView* view in content.subviews)
        count += [view isKindOfClass:NSClassFromString(@"OgreMetalView")];
    return count;
}

// Declared before Root so it runs after ~Root: the SDL window can then host another Root.
class DetachOgreViews {
public:
    explicit DetachOgreViews(NSView* content) : content_(content) {}
    ~DetachOgreViews() {
        for (NSView* view in [content_.subviews copy])
            if ([view isKindOfClass:NSClassFromString(@"OgreMetalView")]) [view removeFromSuperview];
    }
    DetachOgreViews(const DetachOgreViews&) = delete;
    DetachOgreViews& operator=(const DetachOgreViews&) = delete;
private:
    NSView* content_;
};

void render(SDL_Window* parent, const platform::GameLaunch& launch, const std::string& diagnostic) {
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(parent, &info) || info.subsystem != SDL_SYSWM_COCOA)
        throw std::runtime_error("Could not obtain the SDL Cocoa window");

    DetachOgreViews detach(info.info.cocoa.window.contentView);
    const auto abi = Ogre::generateAbiCookie();
    Ogre::Root root(&abi, "", "", "");
    root.loadPlugin(ogrepaths::metalPlugin(), false, nullptr);
    auto* metal = root.getRenderSystemByName("Metal Rendering Subsystem");
    if (!metal) throw std::runtime_error("OGRE Metal renderer unavailable");
    root.setRenderSystem(metal);
    root.initialise(false);
    int width, height;
    SDL_GetWindowSize(parent, &width, &height);
    Ogre::NameValuePairList options;
    options["parentWindowHandle"] = std::to_string(reinterpret_cast<uintptr_t>(
        (__bridge void*)info.info.cocoa.window.contentView));
    options["gamma"] = "true";
    const bool lightCheck = diagnostic == "--light-check" || diagnostic == "--light-shadow-check";
    options["vsync"] = lightCheck ? "false" : "true";
    auto* target = root.createRenderWindow("DEADZONE Metal", width, height, false, &options);
    auto* scene = root.createSceneManager(Ogre::ST_GENERIC, 1, "world");
    auto* camera = scene->createCamera("player");
    auto* compositor = root.getCompositorManager2();
    // W09: the sun's shadow maps (ShadowPlan.h): PSSM out to legacy's 1,900 units, or one focused map, or none.
    Ogre::IdString shadowNode;
    // W12d: --light-check is the shadows-off fixture; --light-shadow-check uses the requested splits (default 3).
    // The compositor and the diagnostic's labels both follow this one plan.
    const shadowplan::Plan shadows = shadowplan::plan(diagnostic == "--light-check" ? 0 : launch.shadowSplits);
    if (shadows.splits > 0) {
        Ogre::ShadowNodeHelper::ShadowParam sun{};
        sun.technique = shadows.splits == 1 ? Ogre::SHADOWMAP_FOCUSED : Ogre::SHADOWMAP_PSSM;
        sun.numPssmSplits = uint8_t(std::max(2, shadows.splits));
        for (int i = 0; i < shadows.splits; ++i) {
            sun.atlasStart[i] = {shadows.start[i][0], shadows.start[i][1]};
            sun.resolution[i] = {shadows.size[i], shadows.size[i]};
        }
        sun.addLightType(Ogre::Light::LT_DIRECTIONAL);
        shadowNode = "sun-shadows";
        Ogre::ShadowNodeHelper::createShadowNodeWithSettings(compositor, metal->getCapabilities(), "sun-shadows", {sun},
                                                             false, 1024u, shadowplan::kLambda,
                                                             shadowplan::kSplitPadding, shadowplan::kSplitBlend,
                                                             shadowplan::kSplitFade,
                                                             uint32_t(shadowplan::stableSplits(shadows.splits)));
        // W08's --light-shadow-check was recorded with cascades out to 2,400 units; everything else uses legacy's
        // 1,900 (W09).
        scene->setShadowFarDistance(diagnostic == "--light-shadow-check" ? 2400 : shadowplan::kFarDistance);
        // W09: three times OGRE's per-material constant bias removed the acne rings PSSM left on flat ground (the
        // foliage fixture's high-pass energy 1.24 -> 0.07) without detaching shadows; normal offset made no change.
        compositor->validateAllNodes();
        auto* def = compositor->getShadowNodeDefinitionNonConst("sun-shadows");
        for (size_t i = 0; i < def->getNumShadowTextureDefinitions(); ++i)
            def->getShadowTextureDefinitionNonConst(i)->constantBiasScale = shadowplan::kConstantBiasScale;
    }
    // C05 (FirstPerson.h): the world, then the first-person items through their own camera over a cleared depth.
    // F05: the game (and its screenshots) draw that into an offscreen frame, kLensFrame, which the lens pass
    // (MetalLens.h, run by MetalCanvasPass before the HUD) draws into the window; the window's own target only clears.
    // Fixtures keep drawing straight into the window.
    const bool lensFrame = diagnostic.empty() || diagnostic == "--hud" || diagnostic == "--hud-recovery" ||
                           diagnostic == "--lens-check" || diagnostic == "--lensview";
    scene->createCamera(firstperson::kCamera);
    {
        auto* node = compositor->addNodeDefinition("world/node");
        node->addTextureSourceName("WindowRT", 0, Ogre::TextureDefinitionBase::TEXTURE_INPUT);
        if (lensFrame) {
            auto* frame = node->addTextureDefinition(platform::kLensFrame);
            frame->format = Ogre::PFG_RGBA16_FLOAT;   // linear HDR; the lens pass tone maps it once
            frame->textureFlags = Ogre::TextureFlags::RenderToTexture;
            auto* view = node->addRenderTextureView(platform::kLensFrame);
            view->setForTextureDefinition(platform::kLensFrame, frame);
            auto* depth = node->addTextureDefinition(platform::kLensDepth);
            depth->format = Ogre::PFG_D32_FLOAT;
            depth->textureFlags = Ogre::TextureFlags::RenderToTexture;
            view->depthAttachment.textureName = platform::kLensDepth;
        }
        node->setNumTargetPass(lensFrame ? 2 : 1);
        if (lensFrame) {
            auto* window = node->addTargetPass("WindowRT");
            window->setNumPasses(1);
            auto* clear = static_cast<Ogre::CompositorPassClearDef*>(window->addPass(Ogre::PASS_CLEAR));
            clear->setAllClearColours(Ogre::ColourValue(0, 0, 0));
            clear->mExecutionMask = kPresentPass;
        }
        auto* target = node->addTargetPass(lensFrame ? platform::kLensFrame : "WindowRT");
        target->setNumPasses(2);
        auto* world = static_cast<Ogre::CompositorPassSceneDef*>(target->addPass(Ogre::PASS_SCENE));
        world->mExecutionMask = kScenePass;
        world->mShadowNode = shadowNode;
        world->setAllClearColours(Ogre::ColourValue(.10f, .15f, .19f));
        world->setAllLoadActions(Ogre::LoadAction::Clear);
        world->mStoreActionDepth = lensFrame ? Ogre::StoreAction::Store : Ogre::StoreAction::DontCare;
        world->mStoreActionStencil = Ogre::StoreAction::DontCare;
        world->mLastRQ = firstperson::kQueue;
        auto* held = static_cast<Ogre::CompositorPassSceneDef*>(target->addPass(Ogre::PASS_SCENE));
        held->mExecutionMask = kScenePass;
        held->setAllLoadActions(Ogre::LoadAction::Load);
        held->mLoadActionDepth = Ogre::LoadAction::Clear;
        held->mLoadActionStencil = Ogre::LoadAction::Clear;
        held->mClearDepth = 1.0f;
        held->mStoreActionDepth = Ogre::StoreAction::DontCare;
        held->mStoreActionStencil = Ogre::StoreAction::DontCare;
        held->mFirstRQ = firstperson::kQueue;
        held->mLastRQ = firstperson::kQueue + 1;
        held->mCameraName = firstperson::kCamera;
        auto* workspaceDef = compositor->addWorkspaceDefinition("world");
        workspaceDef->connectExternal(0, node->getName(), 0);
    }
    auto* workspace = compositor->addWorkspace(scene, target->getTexture(), camera, "world", true);

    MetalCanvasPass::Draw draw;
    if (diagnostic == "--canvas-text" || diagnostic == "--canvas-text-1x") draw = diagnostic::text;
    if (diagnostic == "--canvas-shapes") draw = diagnostic::shapes;
    if (diagnostic == "--canvas-churn") draw = [frame = 0](Canvas& c) mutable {
        // Sprite-like bounds that change every frame, as moving enemies and gun sway produce.
        const int w = 90 + frame * 7 % 61, h = 70 + frame * 5 % 47;
        std::vector<uint32_t> pixels(size_t(w) * h, 0xff3080c0u + uint32_t(frame % 64));
        c.drawPixelsRegion(pixels.data(), 40 + frame % 30, 40, w, h, 1200, 800, frame % 2);
        ++frame;
    };
    if (diagnostic == "--canvas-fail") draw = [](Canvas& c) {
        c.setFont(20, false);
        c.drawString("partial", 10, 30);
        throw std::runtime_error("Forced Canvas failure inside the OGRE listener");
    };
    if (diagnostic == "--canvas-state") draw = [](Canvas& c) {
        c.translate(80, 40);
        c.rotate(1.5707963267948966);
        c.scale(2, 1);
        c.setClip(60, 50, 30, 30);
        c.beginTriangles();
        c.vertex(0, 0, {255,0,0,128});
        c.vertex(40, 0, {255,0,0,128});
        c.vertex(0, 40, {255,0,0,128});
        c.endTriangles();
    };
    // OGRE's scene objects belong to the scene manager, which Root destroys after this.
    std::unique_ptr<platform::OgreWorld> world;
    if (diagnostic == "--gunview" || diagnostic == "--soldierview") {   // V08
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        if (diagnostic == "--gunview") platform::gunView(root, *target, *world, gViewerArgs);
        else platform::soldierView(root, *target, *world, gViewerArgs);
        return;
    }
    if (diagnostic == "--heli-check" || diagnostic == "--melee-check" || diagnostic == "--grenade-check" || diagnostic == "--gun-check" || diagnostic == "--soldier-check" || diagnostic == "--ground-mark-check" || diagnostic == "--effects-check" || diagnostic == "--floor-sprite-check" || diagnostic == "--billboard-check" || diagnostic == "--transparency-check" || diagnostic == "--viewmodel-check" || diagnostic == "--soldier-pose-check" || diagnostic == "--ragdoll-check" || diagnostic == "--soldier-prewarm-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        if (diagnostic == "--heli-check") platform::checkHeli(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--melee-check") platform::checkMelee(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--grenade-check") platform::checkGrenade(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--gun-check") platform::checkHeldGun(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--soldier-check") platform::checkSoldier(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--ground-mark-check") platform::checkGroundMarks(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--effects-check") platform::checkEffects(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--floor-sprite-check") platform::checkFloorSprites(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--ragdoll-check") platform::checkRagdoll(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--soldier-prewarm-check") platform::checkSoldierPrewarm(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--soldier-pose-check") platform::checkSoldierPoses(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--viewmodel-check") platform::checkViewmodel(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--transparency-check") platform::checkTransparency(root, *target, *world, launch.screenshotPath);
        else platform::checkBillboardDepth(root, *target, *world, launch.screenshotPath);
        return;
    }
    if (diagnostic == "--paint-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        platform::checkPaint(root, *target, *world, launch.screenshotPath);
        return;
    }
    if (diagnostic == "--other-floor-soldier-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        platform::checkOtherFloorSoldiers(root, *target, *world, launch.screenshotPath);
        return;
    }
    if (diagnostic == "--fog-check" || diagnostic == "--sky-check" || diagnostic == "--rain-check" || diagnostic == "--wet-check" || diagnostic == "--glow-check" || diagnostic == "--glass-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        if (diagnostic == "--fog-check") platform::checkFog(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--sky-check") platform::checkSky(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--rain-check") platform::checkRain(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--wet-check") platform::checkWet(root, *target, *world, launch.screenshotPath);
        else if (diagnostic == "--glow-check") platform::checkGlow(root, *target, *world, launch.screenshotPath);
        else platform::checkGlass(root, *target, *world, launch.screenshotPath);
        return;
    }
    if (diagnostic == "--instance-light-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        platform::checkInstanceLighting(root, *target, *world, launch.screenshotPath);
        return;
    }
    if (lightCheck) {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        platform::checkLighting(root, *target, *scene, *camera, *workspace, *world, launch.screenshotPath,
                                shadows.splits);
        return;
    }
    if (diagnostic == "--material-board") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        w3d::MeshData board;
        const auto entries = materialboard::build(board, "assets");
        world->setStatic(board);
        world->setCamera(materialboard::view());
        draw = [entries](Canvas& c) {
            c.setFont(14, true);
            for (const auto& e : entries) {
                double px, py;
                if (!ogrespace::legacyPixel(materialboard::view(), e.cx + 30, e.cy, e.cz - 30, px, py)) continue;
                c.setColor({255, 255, 255, 255});
                c.drawString(e.label, px - 4.0 * e.label.size(), py + 16);
            }
        };
    }
    if (diagnostic == "--foliage-fixture") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        w3d::MeshData mesh;
        mesh.box(-300, -450, -10, 700, 450, 0, 0xe0e0e0, w3d::kPlastic, 0, false);
        for (int side : {-1, 1}) {
            const float center[] = {260, side * 125.0f, 180};
            const float u[] = {side * 92.0f, 0, 0}, v[] = {0, 92, 0};
            mesh.card(center, u, v, 0x66994d);
        }
        world->setStatic(mesh);
        auto view = materialboard::view();
        view.ex = 850;
        view.ez = 590;
        view.pitch = -0.68;
        world->setCamera(view);
        draw = [](Canvas&) {};
    }
    if (diagnostic == "--lens-check") {   // F05a: the material board under the sky, and a bright lamp-like square
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        w3d::MeshData board;
        materialboard::build(board, "assets");
        const w3d::View v = materialboard::view();
        materialboard::addLensLamp(board, v);
        world->setStatic(board);
        world->setSky(true);
        world->setCamera(v);
        draw = [](Canvas&) {};
    }
    if (diagnostic == "--ramp-check") {   // F04: the colour pipeline's reference ramp (ColourRamp.h)
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        world->setStatic(colourramp::mesh());
        world->setCamera(colourramp::view());
        draw = diagnostic::ramp;
    }
    if (diagnostic == "--axis-fixture") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        world->setStatic(axisfixture::mesh());
        world->setCamera(axisfixture::view());
        draw = [](Canvas&) {};
    }
    Audio audio;
    if (diagnostic == "--walk-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        const bool ok = checkWalk(audio, root, *world, 0, 2) && checkWalk(audio, root, *world, 5, 1);
        if (!ok) throw std::runtime_error("Walk check failed");
        std::cout << "Walk check passed\n";
        return;
    }
    if (diagnostic == "--rebuild-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        if (!checkRebuilds(audio, root, *scene, *world)) throw std::runtime_error("Rebuild check failed");
        std::cout << "Rebuild check passed\n";
        return;
    }
    if (diagnostic == "--world-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        if (!checkWorldUpload(audio, root, *world)) throw std::runtime_error("World upload check failed");
        std::cout << "World upload check passed\n";
        return;
    }
    std::unique_ptr<Game> game;
    std::unique_ptr<platform::GameUi> ui;
    if (!draw) {
        if (!launch.screenshotPath) audio.init("assets");
        game = std::make_unique<Game>(audio, "assets", launch.options);
        if (diagnostic == "--hud" || diagnostic == "--hud-recovery") {
            auto settings = game->settings();
            settings.hud = settings::HUD_CLASSIC;
            game->setSettings(settings);
        }
        ui = std::make_unique<platform::GameUi>(audio, *game, launch);
        draw = [&](Canvas& c) { ui->draw(c); };
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, ogrepaths::media(DEADZONE_OGRE_MEDIA));
        world->setFog(true);   // F01
        world->setSky(true);   // F02a
    }
    if (world) world->setHdr(lensFrame);   // fixtures drawing straight into the window keep the shader's tone map
    MetalCanvasPass canvas(*workspace, *target, std::move(draw));
    canvas.setTiming(launch.perf);
    lens::Params fixtureLens;   // --lens-check sets it case by case
    if (lensFrame) {
        // F05: the world frame through the lens while the game view is on screen (otherwise a plain copy).
        Ogre::CompositorNode* node = workspace->findNode("world/node");
        canvas.setLens([node] { return node->getDefinedTexture(platform::kLensFrame); },
                       [&game, &ui, &fixtureLens, &diagnostic, &launch]() -> lens::Params {
                           if (diagnostic == "--lens-check") return fixtureLens;
                           if (diagnostic == "--lensview" && gLensPreview)   // V08: tools/lensview's options
                               return lenspreview::params(*gLensPreview, float(cfg::WIDTH) / cfg::HEIGHT);
                           if (!game || !ui || !ui->showsGameView()) return {};
                           lens::Params p = game->lensParams();   // optics (F05a), hurt (F05b), night vision (F05c)
                           if (launch.screenshotPath) p.adapt = false;   // captures do not depend on GPU timing
                           return p;
                       });
        canvas.setQuality([node] { return node->getDefinedTexture(platform::kLensDepth); },
            [&game, &ui, &diagnostic, camera, governor = SmoothGovernor{},
             previous = std::chrono::steady_clock::now()]() mutable {
                const auto now = std::chrono::steady_clock::now();
                double dt = std::chrono::duration<double>(now - previous).count();
                previous = now;
                if (dt > .5) dt = 1.0 / 60;   // a gap (#1147: no scene passes while frozen) is not a slow frame
                if (!diagnostic.empty() || !game || !ui || !ui->showsGameView()) return platform::PostQuality{};
                // Wall time includes vsync. Allow recovery on a steady 60 Hz display.
                const bool high = governor.step(dt, game->settings().smoothing, 1.0 / 57) == 2;
                return platform::PostQuality{high, float(camera->getNearClipDistance()), float(camera->getFarClipDistance()),
                    float(camera->getProjectionMatrix()[1][1]), Ogre::Root::getSingleton().getRenderSystem()->isReverseDepth()};
            });
        canvas.setAimFocus([&game, &ui]() -> float {
            return game && ui && ui->showsGameView() ? float(game->aimFocusStrength()) : 0.0f;
        });
    }
    if (diagnostic == "--canvas-text-1x") {
        width = target->getTexture()->getWidth();
        height = target->getTexture()->getHeight();
    }
    canvas.setLogicalSize(ui ? cfg::WIDTH : width, ui ? cfg::HEIGHT : height);
    if (diagnostic == "--lens-check") {
        platform::checkLens(root, *target, [&canvas] { canvas.rethrowPending(); }, fixtureLens, launch.screenshotPath);
        return;
    }
    if (launch.screenshotPath) {
        runCapture(launch, ui.get(), root, *target, canvas, shadows.splits, diagnostic == "--hud-recovery",
                   *workspace, game.get(), world.get());
        if (diagnostic == "--lensview" && gLensPreview) {   // V08: the picture at tools/lensview's size (--scale)
            const auto image = platform::StbImages().decode(launch.screenshotPath);
            if (!image) throw std::runtime_error("Lens view capture missing");
            platform::Image out;
            out.width = std::max(1, int(std::lround(cfg::WIDTH * gLensPreview->scale)));
            out.height = std::max(1, int(std::lround(cfg::HEIGHT * gLensPreview->scale)));
            out.pixels.resize(size_t(out.width) * out.height * 4);
            for (int y = 0; y < out.height; ++y)
                for (int x = 0; x < out.width; ++x) {   // box filter over the frame pixels this output pixel covers
                    const int x0 = x * image->width / out.width, x1 = std::max(x0 + 1, (x + 1) * image->width / out.width);
                    const int y0 = y * image->height / out.height, y1 = std::max(y0 + 1, (y + 1) * image->height / out.height);
                    for (int c = 0; c < 4; ++c) {
                        int sum = 0;
                        for (int yy = y0; yy < y1; ++yy)
                            for (int xx = x0; xx < x1; ++xx) sum += image->pixels[(size_t(yy) * image->width + xx) * 4 + c];
                        out.pixels[(size_t(y) * out.width + x) * 4 + c] = uint8_t(sum / ((x1 - x0) * (y1 - y0)));
                    }
                }
            const bool ok = platform::StbImages().writePng(launch.screenshotPath, out);
            std::printf("%s %s (lens %d, health %.0f, %zu drops)\n", ok ? "wrote" : "FAILED", launch.screenshotPath,
                        gLensPreview->lens, gLensPreview->health, lenspreview::drops(*gLensPreview).drops().size());
            if (!ok) throw std::runtime_error("Lens view export failed");
        }
        if (diagnostic == "--ramp-check") {
            const auto image = platform::StbImages().decode(launch.screenshotPath);
            if (!image) throw std::runtime_error("Ramp capture missing");
            const w3d::View view = colourramp::view();
            const double scale = double(image->width) / view.w;
            int worstWorld = 0, worstCanvas = 0, nearestWrong = 255;
            for (int i = 0; i < colourramp::kSteps; ++i) {
                float y0, y1, z0, z1;
                colourramp::square(i, y0, y1, z0, z1);
                double px, py;
                ogrespace::ogrePixel(view, colourramp::kDistance, (y0 + y1) / 2, (z0 + z1) / 2, px, py);
                auto at = [&](double x, double y) {
                    const size_t k = (size_t(y * scale) * image->width + size_t(x * scale)) * 4;
                    return int(image->pixels[k + 1]);
                };
                int x, y, w, h;
                colourramp::rect(i, x, y, w, h);
                const int v = colourramp::value(i), world = at(px, py), canvasV = at(x + w / 2.0, y + h / 2.0);
                worstWorld = std::max(worstWorld, std::abs(world - v));
                worstCanvas = std::max(worstCanvas, std::abs(canvasV - v));
                // How far a broken pipeline would read back: the check must be able to tell.
                if (v > 8 && v < 247)
                    nearestWrong = std::min({nearestWrong, std::abs(colourramp::missing(v) - v), std::abs(colourramp::doubled(v) - v)});
                std::cout << "F04 ramp " << v << ": world " << world << ", canvas " << canvasV << " (missing decode "
                          << colourramp::missing(v) << ", doubled " << colourramp::doubled(v) << ")\n";
            }
            std::cout << "F04 ramp check: worst world step off by " << worstWorld << ", canvas " << worstCanvas
                      << "; a missing or doubled conversion would be off by at least " << nearestWrong << " mid-ramp\n";
            if (worstWorld > 1 || worstCanvas > 1 || nearestWrong < 3) throw std::runtime_error("F04 ramp check failed");
            std::cout << "F04 ramp check passed\n";
        }
        if (diagnostic == "--axis-fixture") {
            const auto image = platform::StbImages().decode(launch.screenshotPath);
            std::string report;
            const bool ok = image && axisfixture::check(*image, report);
            const auto& stats = world->stats();
            std::cout << "Axis fixture: " << stats.triangles << " triangles, " << stats.flipped << " reoriented, "
                      << stats.degenerate << " degenerate\n" << report;
            if (!ok) throw std::runtime_error("Axis fixture failed");
            std::cout << "Axis fixture passed\n";
        }
        return;
    }

    platform::SdlInput input(parent);
    auto previousSize = input.size();
    int appliedMode = -1, appliedResolution = -1;
    auto applyDisplay = [&]() {
        const auto& prefs = ui->bindings();
        if (appliedMode == prefs.displayMode && appliedResolution == prefs.windowResolution) return;
        appliedMode = prefs.displayMode;
        appliedResolution = prefs.windowResolution;
        if (!input.applyDisplay(prefs)) std::cerr << "Display change failed: " << SDL_GetError() << '\n';
    };
    applyDisplay();
    bool focused = (SDL_GetWindowFlags(parent) & SDL_WINDOW_INPUT_FOCUS) != 0;
    unsigned lastWidth = 0, lastHeight = 0;
    FrozenScene frozen;
    for (;;) {
        @autoreleasepool {
            const auto frame = input.poll(ui->bindings());
            if (frame.closeRequested) return;
            if (frame.focused != focused) {
                focused = frame.focused;
                std::cout << (focused ? "Focus gained\n" : "Focus lost\n");
            }
            const auto size = input.size();
            if (!ui->update(frame, size)) return;
            applyDisplay();
            if (!input.setMouseCapture(ui->playing() && frame.focused))
                std::cerr << "Mouse capture failed: " << SDL_GetError() << '\n';
            if (size.logicalWidth != previousSize.logicalWidth || size.logicalHeight != previousSize.logicalHeight ||
                size.drawableWidth != previousSize.drawableWidth || size.drawableHeight != previousSize.drawableHeight) {
                target->windowMovedOrResized();
                previousSize = size;
            }
            if (SDL_GetWindowFlags(parent) & SDL_WINDOW_MINIMIZED) {
                SDL_Delay(16);
                continue;
            }
            prepareScene(frozen, ui.get(), root, *target, *workspace, game.get(), world.get());
            const bool rendered = root.renderOneFrame();
            canvas.rethrowPending();
            if (!rendered) return;
            auto* texture = target->getTexture();
            if (texture->getWidth() != lastWidth || texture->getHeight() != lastHeight) {
                lastWidth = texture->getWidth();
                lastHeight = texture->getHeight();
                std::cout << "Metal drawable " << lastWidth << "x" << lastHeight << '\n';
            }
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> bundleArgs;   // V12: packaged, run from the bundle's Resources
    if (ogrepaths::enterBundle(argc, argv, bundleArgs)) {
        // The packaged app holds only the Metal renderer (V14b): the legacy sibling is not in the bundle.
        for (int i = 1; i < argc; ++i)
            if (std::string(argv[i]) == "--classic" ||
                (std::string(argv[i]) == "--renderer" && i + 1 < argc && std::string(argv[i + 1]) == "legacy")) {
                std::fputs("The packaged app has only the Metal renderer (--classic and --renderer legacy need the "
                           "developer build)\n", stderr);
                return 2;
            }
    }
    const int selected = platform::selectRenderer(platform::Renderer::Ogre, argc, argv);
    if (selected >= 0) return selected;
    const std::string mode = ogremodes::select(argc, argv);   // V14a: only the known diagnostic flags
    const bool hud = mode == "--hud" || mode == "--hud-recovery";
    const bool churn = mode == "--canvas-churn";
    const bool axis = mode == "--axis-fixture" || mode == "--ramp-check" || mode == "--material-board" || mode == "--foliage-fixture";
    const bool worldCheck = mode == "--world-check" || mode == "--rebuild-check" || mode == "--walk-check";
    const bool canvas = mode == "--lens-check" || mode == "--fog-check" || mode == "--sky-check" || mode == "--rain-check" || mode == "--wet-check" || mode == "--glow-check" || mode == "--glass-check" || mode == "--other-floor-soldier-check" || mode == "--heli-check" || mode == "--melee-check" || mode == "--grenade-check" || mode == "--gun-check" || mode == "--soldier-check" || mode == "--ground-mark-check" || mode == "--effects-check" || mode == "--floor-sprite-check" || mode == "--billboard-check" || mode == "--transparency-check" || mode == "--viewmodel-check" || mode == "--soldier-pose-check" || mode == "--ragdoll-check" || mode == "--soldier-prewarm-check" || mode == "--paint-check" || mode == "--instance-light-check" || mode == "--light-check" || mode == "--light-shadow-check" || axis || churn || mode == "--canvas-state" || mode == "--canvas-shapes" || mode == "--canvas-fail" ||
                        mode == "--canvas-text" || mode == "--canvas-text-1x";
    platform::GameLaunch launch;
    std::string viewer = argc >= 2 ? argv[1] : "";
    std::vector<std::string> lensGameArgs;
    if (viewer == "--gunview" || viewer == "--soldierview") {
        if (ogrepaths::bundled() && argc < 3) {   // V14f: the default output would land inside the signed bundle
            std::fprintf(stderr, "%s needs an output path in the packaged app\n", viewer.c_str());
            return 2;
        }
        for (int i = 2; i < argc; ++i) gViewerArgs.push_back(argv[i]);
    } else if (viewer == "--lensview") {
        // V08: tools/lensview's options. Its game options go to the game (its defaults first: layout 3, seed 7,
        // 30 frames, no enemies or traffic); the lens options to lenspreview. The frame is the game's own.
        if (argc < 3) {
            std::fputs("usage: fpsgame-ogre --lensview OUT.png [options]\n", stderr);
            return 1;
        }
        lenspreview::Options lensOptions;
        lensGameArgs = {"fpsgame-ogre", "--screenshot", argv[2], "--layout", "3", "--seed", "7", "--frames", "30"};
        for (int i = 3; i < argc; ++i) {
            if (lenspreview::parse(argc, argv, i, lensOptions)) {
                // V14b: no unbounded allocation (and no NaN: atof reads "nan")
                if (!std::isfinite(lensOptions.scale)) lensOptions.scale = 1;
                lensOptions.scale = std::clamp(lensOptions.scale, 0.1, 4.0);
                continue;
            }
            if (std::string(argv[i]) == "--in") {
                std::fputs("--in is not available on OGRE: --lensview renders the game frame itself\n", stderr);
                return 1;
            }
            lensGameArgs.push_back(argv[i]);
        }
        gLensPreview = lensOptions;
    } else {
        viewer.clear();
    }
    if (!viewer.empty() && viewer != "--lensview") {
        launch.screenshotPath = "viewer";
        launch.fixedStep = true;
        launch.options.seed = 1;
    } else if (viewer == "--lensview") {
        std::vector<const char*> a;
        for (const std::string& s : lensGameArgs) a.push_back(s.c_str());
        if (!launch.parse(int(a.size()), a.data())) return 2;
        launch.fixedStep = true;
        launch.options.enemies = false;
        launch.options.traffic = false;
        launch.options.reinforcements = false;
    } else if (worldCheck) {
        launch.options.seed = 1;
    } else if (hud || canvas) {
        launch.screenshotPath = argv[2];
        launch.screenshotFrames = hud || churn ? 120 : axis ? 3 : 1;
        launch.fixedStep = true;
        launch.options.seed = 1;
        launch.options.layout = 0;
    } else if (!launch.parse(argc, argv)) {
        return 2;
    }
    if (launch.options.classicRenderer) {
        std::fputs("--classic selects the legacy CPU raycaster\n", stderr);
        return platform::launchSibling(platform::Renderer::Legacy, argc, argv);
    }
    perf::enabled() = launch.perf;
    @autoreleasepool {
        try {
            Video video;
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
            std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> parent(
                SDL_CreateWindow("DEADZONE Metal", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                 1200, 800, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI),
                SDL_DestroyWindow);
            if (!parent) throw std::runtime_error(SDL_GetError());
            [NSApp activateIgnoringOtherApps:YES];
            SDL_RaiseWindow(parent.get());
            render(parent.get(), launch, viewer.empty() ? mode : viewer);
            SDL_SysWMinfo info{};
            SDL_VERSION(&info.version);
            if (SDL_GetWindowWMInfo(parent.get(), &info) && info.subsystem == SDL_SYSWM_COCOA)
                std::cout << "OGRE views left in the SDL window: " << ogreViews(info.info.cocoa.window.contentView) << '\n';
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 1;
        } catch (...) {
            std::cerr << "Unknown error in the Metal renderer\n";
            return 1;
        }
    }
    std::cout << "Metal and SDL shut down\n";
    return 0;
}
