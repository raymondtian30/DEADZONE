#pragma once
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
private:
    void workspacePosUpdate(Ogre::CompositorWorkspace*) override;
    void drawFrame();
    Ogre::CompositorWorkspace& workspace_;
    Ogre::Window& window_;
    Draw draw_;
    Canvas canvas_;
    int width_{}, height_{};
    std::exception_ptr pending_;
};
