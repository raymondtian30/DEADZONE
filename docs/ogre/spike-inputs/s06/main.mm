#import <AppKit/AppKit.h>
#include "OgreAbiUtils.h"
#include "OgreCamera.h"
#include "OgreRoot.h"
#include "OgreWindow.h"
#include "OgreWindowEventUtilities.h"
#include "Compositor/OgreCompositorManager2.h"
#include <iostream>

class CloseListener final : public Ogre::WindowEventListener {
public:
    bool closed = false;
    void windowClosed(Ogre::Window*) override { closed = true; }
};

int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp finishLaunching];
        const Ogre::AbiCookie abi = Ogre::generateAbiCookie();
        Ogre::Root root(&abi, "", "", "S06-ogre.log");
        root.loadPlugin("RenderSystem_Metal", false, nullptr);
        auto* metal = root.getRenderSystemByName("Metal Rendering Subsystem");
        if (!metal) return 1;
        root.setRenderSystem(metal);
        metal->setConfigOption("Full Screen", "No");
        metal->setConfigOption("Video Mode", "640 x 480");
        auto* window = root.initialise(true, "S06 Metal window");
        auto* scene = root.createSceneManager(Ogre::ST_GENERIC, 1, "scene");
        auto* camera = scene->createCamera("camera");
        auto* compositor = root.getCompositorManager2();
        compositor->createBasicWorkspaceDef("clear", Ogre::ColourValue(0.1f, 0.5f, 0.2f), Ogre::IdString());
        compositor->addWorkspace(scene, window->getTexture(), camera, "clear", true);
        CloseListener listener;
        Ogre::WindowEventUtilities::addWindowEventListener(window, &listener);
        size_t frames = 0;
        while (!listener.closed) {
            @autoreleasepool {
                Ogre::WindowEventUtilities::messagePump();
                if (!listener.closed) {
                    if (!root.renderOneFrame()) break;
                    ++frames;
                }
            }
        }
        Ogre::WindowEventUtilities::removeWindowEventListener(window, &listener);
        std::cout << "frames=" << frames << " windowClosed=" << listener.closed << std::endl;
        return listener.closed && frames > 0 ? 0 : 2;
    }
}
