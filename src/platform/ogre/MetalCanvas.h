#pragma once

#include <memory>
#include <mutex>
#include <vector>
#include "gfx/Canvas.h"
#include "MetalLens.h"
#include "platform/GpuTiming.h"
#include "Compositor/OgreCompositorWorkspaceListener.h"

namespace Ogre { class TextureGpu; }
#include <cstddef>
#include <exception>
#include <functional>

// Draw into OGRE's current drawable after its world passes and before capture/present.
class MetalCanvasPass final : private Ogre::CompositorWorkspaceListener {
public:
    using Draw = std::function<void(Canvas&)>;
    MetalCanvasPass(Ogre::CompositorWorkspace& workspace, Ogre::Window& window, Draw draw);
    ~MetalCanvasPass();
    void setLogicalSize(int width, int height);
    // Exceptions must not unwind through OGRE's frame update, which would leave the drawable and the
    // in-flight frame semaphore held. The listener stores the first one; call this after renderOneFrame.
    void rethrowPending();
    // Metal textures and vertex buffers created so far. Steady-state frames reuse pooled ones.
    std::size_t allocations() const;
    // GPU time of each finished frame's command buffer (GPUEndTime - GPUStartTime, ms), in completion order, taken
    // out of the pass. OGRE commits one command buffer per frame (P00), so this is the whole frame's GPU time (W09).
    // Off unless timing is asked for (#1149): normal play installs no completion handler for it.
    void setTiming(bool enabled) { timing_ = enabled; }
    std::vector<gputiming::Sample> takeGpuFrames();
    // F05: before the Canvas, draw the offscreen world frame (main.mm kLensFrame) into the window through the lens
    // (MetalLens.h). `frame` gives the frame's texture each frame (it is remade on a resize); `params` the lens.
    using LensFrame = std::function<Ogre::TextureGpu*()>;
    using LensParams = std::function<lens::Params()>;
    void setLens(LensFrame frame, LensParams params);
    void setQuality(LensFrame depth, std::function<platform::PostQuality()> quality) {
        depth_ = std::move(depth);
        quality_ = std::move(quality);
    }
    // F05e: aim focus follows world contact shadows and precedes the held item.
    void setAimFocus(std::function<float()> strength) { focus_ = std::move(strength); }
private:
    void workspacePosUpdate(Ogre::CompositorWorkspace*) override;
    void passPreExecute(Ogre::CompositorPass* pass) override;
    std::function<float()> focus_;
    void drawFrame();
    Ogre::CompositorWorkspace& workspace_;
    Ogre::Window& window_;
    Draw draw_;
    Canvas canvas_;
    int width_{}, height_{};
    std::exception_ptr pending_;
    LensFrame lensFrame_, depth_;
    std::function<platform::PostQuality()> quality_;
    bool smooth_ = false, timing_ = false;
    std::size_t submitted_ = 0;
    LensParams lensParams_;
    std::shared_ptr<void> lens_;   // platform::MetalLens (kept opaque: this header is included by C++ files)
    bool sceneDrawn_ = false;      // a scene pass ran this frame (a frozen frame holds eye adaptation)
    void drawLens();
    struct GpuTimes {
        std::mutex lock;
        std::vector<gputiming::Sample> samples;
    };
    std::shared_ptr<GpuTimes> gpuTimes_ = std::make_shared<GpuTimes>();
};
