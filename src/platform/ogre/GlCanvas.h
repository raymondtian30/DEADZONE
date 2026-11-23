#pragma once

// F06b: the OGRE path's Canvas and lens on OpenGL (GL3Plus, the Linux backend), drawn after OGRE's passes with raw GL
// 3.3 calls: what MetalCanvasPass and MetalLens do on Metal. The Canvas logic itself is shared (CanvasCommon.inl);
// the lens and aim-focus programs are MetalLens.mm's ported to GLSL 3.30 by hand (keep the two in step).

#include "core/Lens.h"
#include "gfx/Canvas.h"
#include "Compositor/OgreCompositorWorkspaceListener.h"

#include <exception>
#include <functional>
#include <memory>

namespace Ogre {
class TextureGpu;
class Window;
}

namespace platform {
class GlCanvasPass final : private Ogre::CompositorWorkspaceListener {
public:
    using Draw = std::function<void(Canvas&)>;
    using LensFrame = std::function<Ogre::TextureGpu*()>;
    using LensParams = std::function<lens::Params()>;
    GlCanvasPass(Ogre::CompositorWorkspace& workspace, Ogre::Window& window, Draw draw);
    ~GlCanvasPass();
    void setLogicalSize(int width, int height) { width_ = width, height_ = height; }
    // The lens over the world: in `frame`'s texture (as Metal's kLensFrame), or with no frame given, in the window's
    // own framebuffer, which GL can read back (Apple's GL does not keep OGRE's render-texture writes, F06b).
    void setLens(LensFrame frame, LensParams params) { lensFrame_ = std::move(frame), lensParams_ = std::move(params); }
    void setAimFocus(std::function<float()> strength) { focus_ = std::move(strength); }
    // Whether a lensFrame texture is kept top row first (as Metal) rather than bottom row first (GL's way, and the
    // window's): the lens reads it that way round.
    void setFrameTopFirst(bool topFirst) { frameTopFirst_ = topFirst; }
    void rethrowPending();
private:
    void workspacePosUpdate(Ogre::CompositorWorkspace*) override;
    void passPreExecute(Ogre::CompositorPass* pass) override;
    struct Gl;
    Ogre::CompositorWorkspace& workspace_;
    Ogre::Window& window_;
    Draw draw_;
    Canvas canvas_;
    int width_ = 0, height_ = 0;
    bool frameTopFirst_ = false;
    LensFrame lensFrame_;
    LensParams lensParams_;
    std::function<float()> focus_;
    std::unique_ptr<Gl> gl_;
    std::exception_ptr pending_;
};
} // namespace platform
