#pragma once

#include "platform/Platform.h"
#include "OgreFrameListener.h"

namespace platform {
// Renders one frame with a downloadable drawable. OGRE calls the listener
// after all workspaces finish drawing and before the window swaps.
class MetalScreenshots final : public Screenshots, private Ogre::FrameListener {
public:
    MetalScreenshots(Ogre::Root& root, Ogre::Window& window) : root_(root), window_(window) {}
    std::optional<Image> readComposedFrame() override;
private:
    bool frameRenderingQueued(const Ogre::FrameEvent&) override;
    Ogre::Root& root_;
    Ogre::Window& window_;
    std::optional<Image> captured_;
};
} // namespace platform
