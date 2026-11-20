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
#include "platform/RendererSelection.h"
#include "MetalCanvas.h"
#include "CanvasDiagnostics.h"
#include "MetalScreenshots.h"
#include "StbImages.h"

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

void render(SDL_Window* parent, const char* screenshot, const std::string& diagnostic) {
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(parent, &info) || info.subsystem != SDL_SYSWM_COCOA)
        throw std::runtime_error("Could not obtain the SDL Cocoa window");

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
    Audio audio;
    std::unique_ptr<Game> game;
    std::unique_ptr<platform::GameUi> ui;
    if (!draw) {
        if (!screenshot) audio.init("assets");
        GameOptions options;
        if (screenshot) {
            options.seed = 1;
            options.layout = 0;
        } else {
            options.profilePath = defaultProfilePath();
            options.settingsPath = settings::defaultSettingsPath();
        }
        game = std::make_unique<Game>(audio, "assets", options);
        ui = std::make_unique<platform::GameUi>(audio, *game, diagnostic == "--hud");
        draw = [&](Canvas& c) { ui->draw(c); };
    }
    MetalCanvasPass canvas(*workspace, *target, std::move(draw));
    if (diagnostic == "--canvas-text-1x") {
        width = target->getTexture()->getWidth();
        height = target->getTexture()->getHeight();
    }
    canvas.setLogicalSize(ui ? cfg::WIDTH : width, ui ? cfg::HEIGHT : height);
    if (screenshot) {
        platform::MetalScreenshots capture(root, *target);
        auto image = capture.readComposedFrame();
        if (!image || !platform::StbImages().writePng(screenshot, *image))
            throw std::runtime_error("Could not export the Metal frame");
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
            if (!root.renderOneFrame()) return;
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
    std::string mode = argc == 3 ? argv[1] : "";
    bool diagnostic = mode == "--hud" || mode == "--canvas-state" || mode == "--canvas-shapes" || mode == "--canvas-text" || mode == "--canvas-text-1x";
    if (!diagnostic && argc != 1 && (argc != 3 || std::string(argv[1]) != "--screenshot")) {
        std::cerr << "Usage: fpsgame-ogre [--hud|--screenshot|--canvas-state|--canvas-shapes|--canvas-text|--canvas-text-1x output.png]\n";
        return 2;
    }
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
            render(parent.get(), argc == 3 ? argv[2] : nullptr, mode);
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    std::cout << "Metal and SDL shut down\n";
    return 0;
}
