#pragma once

#include <memory>
#include <mutex>
#include <vector>
#include "gfx/Canvas.h"
#include "Compositor/OgreCompositorWorkspaceListener.h"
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
    // GPU time of each finished frame's command buffer (GPUEndTime - GPUStartTime, ms), oldest first, taken out of
    // the pass. OGRE commits one command buffer per frame (P00), so this is the whole frame's GPU time (W09).
    std::vector<double> takeGpuFrameMs();
private:
    void workspacePosUpdate(Ogre::CompositorWorkspace*) override;
    void drawFrame();
    Ogre::CompositorWorkspace& workspace_;
    Ogre::Window& window_;
    Draw draw_;
    Canvas canvas_;
    int width_{}, height_{};
    std::exception_ptr pending_;
    struct GpuTimes {
        std::mutex lock;
        std::vector<double> ms;
    };
    std::shared_ptr<GpuTimes> gpuTimes_ = std::make_shared<GpuTimes>();
};
