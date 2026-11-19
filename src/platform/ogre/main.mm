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

#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
class Video {
public:
    Video() {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO) != 0) throw std::runtime_error(SDL_GetError());
    }
    ~Video() { SDL_Quit(); }
};

void render(SDL_Window* parent) {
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
    compositor->addWorkspace(scene, target->getTexture(), camera, "world", true);

    const Uint32 id = SDL_GetWindowID(parent);
    unsigned lastWidth = 0, lastHeight = 0;
    for (;;) {
        @autoreleasepool {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) return;
                if (event.type != SDL_WINDOWEVENT || event.window.windowID != id) continue;
                switch (event.window.event) {
                case SDL_WINDOWEVENT_CLOSE: return;
                case SDL_WINDOWEVENT_RESIZED:
                case SDL_WINDOWEVENT_SIZE_CHANGED:
                case SDL_WINDOWEVENT_DISPLAY_CHANGED:
                    target->windowMovedOrResized();
                    break;
                case SDL_WINDOWEVENT_FOCUS_GAINED: std::cout << "Focus gained\n"; break;
                case SDL_WINDOWEVENT_FOCUS_LOST: std::cout << "Focus lost\n"; break;
                }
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

int main() {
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
            render(parent.get());
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    std::cout << "Metal and SDL shut down\n";
    return 0;
}
