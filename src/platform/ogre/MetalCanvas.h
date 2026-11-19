#pragma once
#include "gfx/Canvas.h"
#include "Compositor/OgreCompositorWorkspaceListener.h"
#include <functional>

// Draw into OGRE's current drawable after its world passes and before capture/present.
class MetalCanvasPass final : private Ogre::CompositorWorkspaceListener {
public:
    using Draw = std::function<void(Canvas&)>;
    MetalCanvasPass(Ogre::CompositorWorkspace& workspace, Ogre::Window& window, Draw draw);
    ~MetalCanvasPass();
    void setLogicalSize(int width, int height);
private:
    void workspacePosUpdate(Ogre::CompositorWorkspace*) override;
    Ogre::CompositorWorkspace& workspace_;
    Ogre::Window& window_;
    Draw draw_;
    Canvas canvas_;
    int width_{}, height_{};
};
