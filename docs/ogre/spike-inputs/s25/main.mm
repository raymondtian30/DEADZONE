#include <chrono>
#include <time.h>
#include <libproc.h>
#include <sys/resource.h>
#include <cstring>
#include <algorithm>
#include <string>
#import <Metal/Metal.h>
#include "OgreMetalRenderSystem.h"
#include "OgreMetalDevice.h"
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
#include "OgreResourceGroupManager.h"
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
    // S25: s17 plus GPU command-buffer timestamps, thread CPU time, optional unpaced
    // presentation, peak memory, startup latency and an optional combined fixture.
    const auto processStart = std::chrono::steady_clock::now();
    bool unpaced=false, combined=false, serial=false; size_t frameCount=240; std::string saltDir;
    for(int i=1;i<argc;++i){ if(!std::strcmp(argv[i],"unpaced")) unpaced=true; if(!std::strcmp(argv[i],"combined")) combined=true; if(!std::strcmp(argv[i],"hold")) frameCount=1800; if(!std::strcmp(argv[i],"serial")) serial=true; if(!std::strncmp(argv[i],"salt=",5)) saltDir=argv[i]+5; }
    const bool shadows=combined;
    std::cout << "MODE " << (combined?"combined":"opaque") << " " << (unpaced?"unpaced":"paced") << (serial?" serial":"") << std::endl;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp finishLaunching];
        const Ogre::AbiCookie abi = Ogre::generateAbiCookie();
        Ogre::Root root(&abi, "", "", "S25-ogre.log");
        root.loadPlugin("RenderSystem_Metal", false, nullptr);
        auto* metal = root.getRenderSystemByName("Metal Rendering Subsystem");
        if (!metal) return 1;
        root.setRenderSystem(metal);
        metal->setConfigOption("Full Screen", "No");
        metal->setConfigOption("Video Mode", "640 x 480");
        root.initialise(false);
        Ogre::NameValuePairList options; options["gamma"]="true"; options["vsync"]=unpaced?"false":"true"; options["FSAA"]="1";
        auto* window=root.createRenderWindow("S25 Metal window",1200,800,false,&options);
        auto* scene = root.createSceneManager(Ogre::ST_GENERIC, 1, "scene");
        auto* camera = scene->createCamera("camera");
        using namespace Ogre;
        String folder;
        StringVector paths;
        HlmsPbs::getDefaultPaths(folder,paths);
        auto& archives=ArchiveManager::getSingleton();
        ArchiveVec libraries;
        for(auto& p:paths) libraries.push_back(archives.load("engine/Samples/Media/"+p,"FileSystem",true));
        if(combined)libraries.push_back(archives.load("s15/pieces","FileSystem",true));
        // Cold-compile runs load a per-run piece that adds a unique comment to every PBS shader,
        // so the shared per-user Metal shader cache cannot satisfy them.
        if(!saltDir.empty()){ libraries.push_back(archives.load(saltDir,"FileSystem",true)); std::cout<<"SALT "<<saltDir<<std::endl; }
        auto* pbs=OGRE_NEW HlmsPbs(archives.load("engine/Samples/Media/"+folder,"FileSystem",true),&libraries);
        pbs->setDebugOutputPath(false,false,"");
        root.getHlmsManager()->registerHlms(pbs);
        auto* sun=scene->createLight();
        sun->setType(Light::LT_DIRECTIONAL);
        scene->getRootSceneNode()->createChildSceneNode()->attachObject(sun);
        sun->setDirection(Vector3(0.38756150007247925,-0.81341552734375,0.43376410007476807).normalisedCopy());
        sun->setPowerScale(2.6f);
        scene->setAmbientLight(ColourValue(0.16f,0.16f,0.16f),ColourValue(0.16f,0.16f,0.16f),Vector3::UNIT_Y);
        auto& resources=ResourceGroupManager::getSingleton();
        resources.addResourceLocation("s25/textures","FileSystem","S25");
        resources.initialiseResourceGroup("S25",false);
        uploadMap(scene,pbs,combined);
        if(combined){
            // The game's point-light limit is 32 (kMaxLights in src/gfx/World3D.cpp).
            scene->setForwardClustered(true,16,8,24,96,0,0,5,2000);
            const Vector3 fwd(std::cos(0.6),0,-std::sin(0.6)), side(std::sin(0.6),0,std::cos(0.6));
            ColourValue colors[]={ColourValue(1,.75,.45),ColourValue(.9,.9,1),ColourValue(1,.55,.25)};
            for(int row=0;row<4;++row) for(int col=0;col<8;++col){
                auto* lamp=scene->createLight();
                lamp->setType(Light::LT_POINT); lamp->setCastShadows(false);
                lamp->setDiffuseColour(colors[(row+col)%3]); lamp->setSpecularColour(colors[(row+col)%3]);
                lamp->setPowerScale(0.15f); lamp->setAttenuationBasedOnRadius(220,.05);
                auto* node=scene->getRootSceneNode()->createChildSceneNode();
                node->setPosition(Vector3(4020,40,-4380)+fwd*(200+row*300)+side*((col-3.5f)*160));
                node->attachObject(lamp);
            }
            std::cout << "LIGHTS 32 point + 1 directional, clustered 16x8x24/96, PSSM 3 splits, fog piece, cutouts, glass" << std::endl;
        }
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
        if(unpaced) layer.displaySyncEnabled = NO;
        std::cout << "LAYER displaySyncEnabled=" << layer.displaySyncEnabled
                  << " maximumDrawableCount=" << layer.maximumDrawableCount << std::endl;
        auto* device = static_cast<MetalRenderSystem*>(metal)->getActiveDevice();
        std::vector<double> times, cpu;
        std::vector<double>* gpu = new std::vector<double>(frameCount, -1.0);  // written by completion handlers
        times.reserve(frameCount); cpu.reserve(frameCount);
        unsigned multiCommit = 0;
        double startupMs = 0;
        auto threadCpu=[]{ timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; };
        while (!listener.closed && times.size() < frameCount) {
            const size_t index = times.size();
            id<MTLCommandBuffer> frameBuffer = device->mCurrentCommandBuffer;
            [frameBuffer addCompletedHandler:^(id<MTLCommandBuffer> b){ (*gpu)[index] = (b.GPUEndTime - b.GPUStartTime) * 1e3; }];
            auto start = std::chrono::steady_clock::now();
            const double c0 = threadCpu();
            @autoreleasepool {
                Ogre::WindowEventUtilities::messagePump();
                if (listener.closed || !root.renderOneFrame()) break;
            }
            const double c1 = threadCpu();
            // serial: wait for this frame's GPU work so its span does not overlap other frames.
            if (serial) [device->mCommitedCommandBuffer waitUntilCompleted];
            auto end = std::chrono::steady_clock::now();
            if (device->mCommitedCommandBuffer != frameBuffer) ++multiCommit;
            times.push_back(std::chrono::duration<double,std::milli>(end-start).count());
            cpu.push_back(c1-c0);
            if (index == 0) startupMs = std::chrono::duration<double,std::milli>(end-processStart).count();
        }
        [device->mCommitedCommandBuffer waitUntilCompleted];
        for (int spin = 0; spin < 200 && std::count(gpu->begin(), gpu->begin()+times.size(), -1.0) > 0; ++spin)
            [NSThread sleepForTimeInterval:0.005];  // completion handlers run on a Metal thread
        rusage_info_v4 usage{};
        proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t*)&usage);
        std::cout << "STARTUP_TO_FIRST_FRAME_MS " << std::setprecision(12) << startupMs << std::endl;
        std::cout << "FRAMES_WITH_EXTRA_COMMIT " << multiCommit << std::endl;
        std::cout << "PEAK_FOOTPRINT_MB " << usage.ri_lifetime_max_phys_footprint/1048576.0
                  << " METAL_ALLOCATED_MB " << device->mDevice.currentAllocatedSize/1048576.0 << std::endl;
        std::cout << "TARGET " << window->getTexture()->getWidth() << "x" << window->getTexture()->getHeight()
                  << " samples=" << unsigned(window->getTexture()->getSampleDescription().getColourSamples())
                  << " vsync=" << window->getVSync() << " interval=" << window->getVSyncInterval() << std::endl;
        for(size_t i=0;i<times.size();++i)
            std::cout << "frame " << i+1 << " " << std::setprecision(12) << times[i] << " cpu " << cpu[i] << " gpu " << (*gpu)[i] << std::endl;
        Ogre::WindowEventUtilities::removeWindowEventListener(window,&listener);
        return times.size()==frameCount ? 0 : 2;
    }
}
