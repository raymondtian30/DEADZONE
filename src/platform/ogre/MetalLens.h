#pragma once

// F05: legacy's lens pass (gfx/LensPass.cpp) on Metal. The game's world and held item are drawn into an offscreen
// linear half-float frame (kLensFrame, main.mm). This tone maps it once into sRGB, after eye adaptation, and copies it into a mipmapped texture, keeps its bright parts (half size,
// mipmapped) when there is glare or dirt, and draws it into the window through legacy's lens shader, ported to MSL:
// barrel distortion, colour fringing, vignette, glare and ghosts, lens dirt, sensor grain, the hurt look (desaturation,
// blur, dimming, tunnel vision, drops on the lens) and the night vision tube with phosphor persistence. The shader
// reads the frame as display values (a non-sRGB view), as legacy's GL textures hold them, and decodes its result for
// the sRGB window. With nothing to do the parameters make it an exact copy.

#include "core/Lens.h"

#include <memory>

namespace platform {

constexpr const char* kLensFrame = "dz_frame";

constexpr const char* kLensDepth = "dz_world_depth";
struct PostQuality {
    bool enabled = false;
    float nearZ = 0, farZ = 0, projectionY = 0;
    bool reverse = false;
};

class MetalLens {
public:
    MetalLens();
    ~MetalLens();
    MetalLens(const MetalLens&) = delete;
    MetalLens& operator=(const MetalLens&) = delete;
    // Draws `frame` (an id<MTLTexture>, the offscreen world) into `window` (the drawable) on `commandBuffer`, through
    // the lens `p`. logicalW/H: the view's size in logical pixels (the blur and grain scale with it).
    void draw(void* device, void* commandBuffer, void* frame, void* window, const lens::Params& p, int logicalW,
              int logicalH, bool smooth);
    void contacts(void* device, void* commandBuffer, void* frame, void* depth, PostQuality quality);
    // F05e: legacy's aim focus (Game::applyAimFocus) on the world frame before the held item is drawn over it: a
    // quarter-size copy (4 x 4 logical pixel averages, two 3-tap box passes each way) blended over the sharp picture
    // by distance from the middle, `strength` (ads x 0.6) at the edge. In display values, as legacy's worldRgba.
    void focus(void* device, void* commandBuffer, void* frame, float strength, int logicalW, int logicalH);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace platform
