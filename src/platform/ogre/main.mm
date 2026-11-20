#import <Cocoa/Cocoa.h>

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>

#include "Compositor/OgreCompositorManager2.h"
#include "OgreAbiUtils.h"
#include "OgreCamera.h"
#include "OgreRoot.h"
#include "OgreTextureGpu.h"
#include "OgreWindow.h"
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
#include "WorldGroups.h"

#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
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
void syncWorld(Game* game, platform::OgreWorld* world) {
    if (!game || !world) return;
    game->syncStaticMesh(*world);
    w3d::View view;
    game->worldView(view);
    world->setCamera(view);
}

// W02: every layout's level, uploaded and read back from OGRE's own objects, against the game's mesh.
bool checkWorldUpload(Audio& audio, Ogre::Root& root, platform::OgreWorld& world) {
    struct Tee final : w3d::WorldMeshSink {
        platform::OgreWorld* world = nullptr;
        w3d::MeshData copy;
        void setStatic(const w3d::MeshData& m) override { copy = m; world->setStatic(m); }
        void setDynamic(const w3d::MeshData&) override {}
    } tee;
    tee.world = &world;
    bool ok = true;
    for (int layout = 0; layout <= 8; ++layout) {
        GameOptions options;
        options.layout = layout;
        options.seed = 1;
        options.enemies = false;
        options.reinforcements = false;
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
        match = match && indices == 3 * stats.triangles && stats.triangles + stats.degenerate == stats.sourceTriangles &&
                stats.triangles <= 500000;
        w3d::View view;
        game.worldView(view);
        world.setCamera(view);
        if (!root.renderOneFrame()) throw std::runtime_error("Metal stopped during the world check");
        std::cout << "layout " << layout << ": " << pieces.size() << " meshes, " << stats.sourceTriangles
                  << " source triangles, " << indices / 3 << " uploaded, " << stats.degenerate << " degenerate, "
                  << stats.flipped << " reoriented, " << stats.mixedMaterial << " mixed-material "
                  << (match ? "PASS" : "FAIL") << '\n';
        ok = ok && match;
    }
    return ok;
}

void runCapture(const platform::GameLaunch& launch, platform::GameUi* ui, Ogre::Root& root,
                Ogre::Window& target, MetalCanvasPass& canvas, bool exerciseFailedExport,
                Game* game = nullptr, platform::OgreWorld* world = nullptr) {
    using Clock = std::chrono::steady_clock;
    platform::MetalScreenshots capture(root, target);
    platform::StbImages images;
    const int warmup = launch.screenshotFrames > 60 ? 30 : 0;
    std::vector<double> wall;
    std::vector<int> scales;
    double cpuMs = 0;
    std::size_t firstHalfAllocations = 0;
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
            syncWorld(game, world);
            std::optional<platform::Image> image;
            const bool last = frame == launch.screenshotFrames - 1;
            const bool badPath = exerciseFailedExport && frame == launch.screenshotFrames - 2;
            {
                PERF_SCOPE("render (Metal+swap)");
                if (last || badPath) {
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
                std::cout << "Canvas allocations: " << canvas.allocations() << " total, "
                          << canvas.allocations() - firstHalfAllocations << " in the second half\n";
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
    root.loadPlugin("RenderSystem_Metal", false, nullptr);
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
    options["vsync"] = "true";
    auto* target = root.createRenderWindow("DEADZONE Metal", width, height, false, &options);
    auto* scene = root.createSceneManager(Ogre::ST_GENERIC, 1, "world");
    auto* camera = scene->createCamera("player");
    auto* compositor = root.getCompositorManager2();
    compositor->createBasicWorkspaceDef("world", Ogre::ColourValue(.10f,.15f,.19f), Ogre::IdString());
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
    if (diagnostic == "--axis-fixture") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, DEADZONE_OGRE_MEDIA);
        world->setStatic(axisfixture::mesh());
        world->setCamera(axisfixture::view());
        draw = [](Canvas&) {};
    }
    Audio audio;
    if (diagnostic == "--world-check") {
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, DEADZONE_OGRE_MEDIA);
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
        world = std::make_unique<platform::OgreWorld>(root, *scene, *camera, DEADZONE_OGRE_MEDIA);
    }
    MetalCanvasPass canvas(*workspace, *target, std::move(draw));
    if (diagnostic == "--canvas-text-1x") {
        width = target->getTexture()->getWidth();
        height = target->getTexture()->getHeight();
    }
    canvas.setLogicalSize(ui ? cfg::WIDTH : width, ui ? cfg::HEIGHT : height);
    if (launch.screenshotPath) {
        runCapture(launch, ui.get(), root, *target, canvas, diagnostic == "--hud-recovery", game.get(), world.get());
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
    bool focused = (SDL_GetWindowFlags(parent) & SDL_WINDOW_INPUT_FOCUS) != 0;
    unsigned lastWidth = 0, lastHeight = 0;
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
            syncWorld(game.get(), world.get());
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
    const int selected = platform::selectRenderer(platform::Renderer::Ogre, argc, argv);
    if (selected >= 0) return selected;
    const std::string mode = argc == 3 || (argc == 2 && std::string(argv[1]) == "--world-check") ? argv[1] : "";
    const bool hud = mode == "--hud" || mode == "--hud-recovery";
    const bool churn = mode == "--canvas-churn";
    const bool axis = mode == "--axis-fixture";
    const bool worldCheck = mode == "--world-check";
    const bool canvas = axis || churn || mode == "--canvas-state" || mode == "--canvas-shapes" || mode == "--canvas-fail" ||
                        mode == "--canvas-text" || mode == "--canvas-text-1x";
    platform::GameLaunch launch;
    if (worldCheck) {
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
            render(parent.get(), launch, mode);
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
