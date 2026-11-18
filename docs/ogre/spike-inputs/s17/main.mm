#include <chrono>
#import <QuartzCore/CAMetalLayer.h>
#import <AppKit/AppKit.h>
#include "OgreAbiUtils.h"
#include "OgreCamera.h"
#include "OgreRoot.h"
#include "OgreWindow.h"
#include "OgreWindowEventUtilities.h"
#include "Compositor/OgreCompositorManager2.h"
#include <iostream>
#include <iomanip>
#include "upload.h"
#include <fstream>
#include "OgreManualObject2.h"
#include "OgreHlmsManager.h"
#include "OgreHlmsUnlit.h"
#include "OgreArchiveManager.h"
#include "OgreHlmsPbs.h"
#include "OgreHlmsPbsDatablock.h"
#include "OgreTextureGpu.h"
#include "OgrePixelFormatGpuUtils.h"
#include "OgreLight.h"
#include "Compositor/OgreCompositorShadowNode.h"
#include "Compositor/OgreCompositorWorkspace.h"
#include "OgreHlmsSamplerblock.h"

class CloseListener final : public Ogre::WindowEventListener {
public:
    bool closed = false;
    void windowClosed(Ogre::Window*) override { closed = true; }
};

int main(int argc, char** argv) {
    const bool shadows=false;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp finishLaunching];
        const Ogre::AbiCookie abi = Ogre::generateAbiCookie();
        Ogre::Root root(&abi, "", "", "S17-ogre.log");
        root.loadPlugin("RenderSystem_Metal", false, nullptr);
        auto* metal = root.getRenderSystemByName("Metal Rendering Subsystem");
        if (!metal) return 1;
        root.setRenderSystem(metal);
        metal->setConfigOption("Full Screen", "No");
        metal->setConfigOption("Video Mode", "640 x 480");
        root.initialise(false);
        Ogre::NameValuePairList options; options["gamma"]="true"; options["vsync"]="true"; options["FSAA"]="1";
        auto* window=root.createRenderWindow("S17 Metal window",1200,800,false,&options);
        auto* scene = root.createSceneManager(Ogre::ST_GENERIC, 1, "scene");
        auto* camera = scene->createCamera("camera");
        using namespace Ogre;
        String folder;
        StringVector paths;
        HlmsPbs::getDefaultPaths(folder,paths);
        auto& archives=ArchiveManager::getSingleton();
        ArchiveVec libraries;
        for(auto& p:paths) libraries.push_back(archives.load("engine/Samples/Media/"+p,"FileSystem",true));
        if(argc==1)libraries.push_back(archives.load("s15/pieces","FileSystem",true));
        auto* pbs=OGRE_NEW HlmsPbs(archives.load("engine/Samples/Media/"+folder,"FileSystem",true),&libraries);
        pbs->setDebugOutputPath(false,false,"");
        root.getHlmsManager()->registerHlms(pbs);
        auto* sun=scene->createLight();
        sun->setType(Light::LT_DIRECTIONAL);
        scene->getRootSceneNode()->createChildSceneNode()->attachObject(sun);
        sun->setDirection(Vector3(0.38756150007247925,-0.81341552734375,0.43376410007476807).normalisedCopy());
        sun->setPowerScale(2.6f);
        scene->setAmbientLight(ColourValue(0.16f,0.16f,0.16f),ColourValue(0.16f,0.16f,0.16f),Vector3::UNIT_Y);
        uploadMap(scene,pbs);
        const Vector3 eye(4020.0,85.0,-4380.0);
        camera->setPosition(eye);
        camera->lookAt(eye+Vector3(std::cos(0.6),0,-std::sin(0.6))*1000);
        camera->setNearClipDistance(2.0);
        camera->setFarClipDistance(9000.0);
        camera->setFOVy(Radian(2*std::atan(800/(2*781.9352237047234))));
        camera->setAutoAspectRatio(false);
        camera->setAspectRatio(1.5f);
        auto* compositor = root.getCompositorManager2();
        if (shadows) {
            ShadowNodeHelper::ShadowParam sunParam{};
            sunParam.technique=SHADOWMAP_PSSM;
            sunParam.numPssmSplits=3;
            for (unsigned i=0;i<3;++i) {
                sunParam.resolution[i].x=sunParam.resolution[i].y=i==0?2048:1024;
            }
            sunParam.atlasStart[1].y=2048;
            sunParam.atlasStart[2].x=1024;
            sunParam.atlasStart[2].y=2048;
            sunParam.addLightType(Light::LT_DIRECTIONAL);
            ShadowNodeHelper::ShadowParamVec params{sunParam};
            ShadowNodeHelper::createShadowNodeWithSettings(compositor,metal->getCapabilities(),"sun-PSSM",params,false);
        }
        compositor->createBasicWorkspaceDef("clear", Ogre::ColourValue(0.36f,0.41f,0.47f), shadows ? IdString("sun-PSSM") : IdString());
        auto* workspace=compositor->addWorkspace(scene, window->getTexture(), camera, "clear", true);
        CloseListener listener;
        Ogre::WindowEventUtilities::addWindowEventListener(window, &listener);
        const void *retained = nullptr;
        window->getCustomAttribute("UIView",&retained);
        NSView *nativeView = CFBridgingRelease(retained);
        CAMetalLayer *layer = (CAMetalLayer *)nativeView.layer;
        std::cout << "LAYER displaySyncEnabled=" << layer.displaySyncEnabled
                  << " maximumDrawableCount=" << layer.maximumDrawableCount << std::endl;
        std::vector<double> times;
        times.reserve(240);
        while (!listener.closed && times.size() < 240) {
            auto start = std::chrono::steady_clock::now();
            @autoreleasepool {
                Ogre::WindowEventUtilities::messagePump();
                if (listener.closed || !root.renderOneFrame()) break;
            }
            times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        }
        std::cout << "TARGET " << window->getTexture()->getWidth() << "x" << window->getTexture()->getHeight()
                  << " samples=" << unsigned(window->getTexture()->getSampleDescription().getColourSamples())
                  << " vsync=" << window->getVSync() << " interval=" << window->getVSyncInterval() << std::endl;
        for(size_t i=0;i<times.size();++i)
            std::cout << "frame " << i+1 << " " << std::setprecision(12) << times[i] << std::endl;
        Ogre::WindowEventUtilities::removeWindowEventListener(window,&listener);
        return times.size()==240 ? 0 : 2;
    }
}
