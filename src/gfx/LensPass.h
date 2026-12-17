#pragma once

#include <memory>

#include "core/Lens.h"

// The lens the player looks through (core/Lens.h): everything drawn between begin() and end() goes into an
// offscreen picture at the output target's resolution, and end() composites it through one shader
// (barrel distortion, colour fringing, glare round bright things, dust and scratches lit by that glare, vignette).
// What is drawn after end() (the HUD, menus) is not seen through the lens.
struct RenderTexture;

class LensPass {
public:
    LensPass();
    ~LensPass();
    LensPass(const LensPass&) = delete;
    LensPass& operator=(const LensPass&) = delete;

    // Inside BeginDrawing(). Drawing in logicalW x logicalH units goes to the offscreen picture until end().
    // false: the lens is unavailable (shader failed to build); nothing changed, draw to the screen as usual.
    bool begin(int logicalW, int logicalH, const RenderTexture* target = nullptr);
    void end(const lens::Params& p);
    bool active() const { return active_; }
    // A scissor rectangle in logical units while active (raylib's own assumes the target is logical size).
    void scissor(int x, int y, int w, int h) const;
    // Builds the shaders and the dust map now (at start) rather than on the first lensed frame.
    void preload();
    void shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool active_ = false;
    const RenderTexture* target_ = nullptr;
    void restoreTarget();
};
