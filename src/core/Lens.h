#pragma once

#include <cstdint>
#include <vector>

// The player's view as seen through a physical lens (a helmet visor / body camera): barrel distortion, colour
// fringing toward the edges, optical vignetting, and dust and scratches that only show where bright light falls
// on them. The numbers live here (platform independent, tested); gfx/LensPass.cpp draws them with a shader.
namespace lens {

enum Mode { LENS_OFF = 0, LENS_SUBTLE, LENS_FULL, LENS_COUNT };
const char* modeName(int m);

struct Params {
    bool on = false;
    float distortion = 0;   // barrel k: source = p * (1 + k r^2), normalised so the left/right edges stay put
    float aberration = 0;   // red is scaled out (blue in) by 1 + aberration * r^2 about the middle: fringes grow outward
    float vigR0 = 0.62f;    // vignette starts at this radius (1 = the edge midpoints of an ellipse fitted to the screen)
    float vigR1 = 1.38f;    // and is at full strength here
    float vigMax = 0.47f;   // 0..1 darkening at full strength
    float glare = 0;        // bloom round bright things in view (lamps, muzzle flash, sky, fire)
    float dirt = 0;         // how much the dust and scratches light up near compact bright lights
    float grain = 0;        // sensor noise in the dark (a body camera's low-light grain)
    float time = 0;         // seconds (unused by the optics today; kept for animated effects to come)

    // Being hurt (core/Injury.h). These work with the optics OFF too: the pass runs when either is needed.
    float desat = 0, blur = 0, tunnel = 0, dim = 0;
    static constexpr int kMaxDrops = 40;
    int drops = 0;
    // Per drop, in shader space (x scaled by aspect, y up, half-height units): {x, y, radius, alpha} and
    // {trail length upward, kind (0 blood, 1 sweat, 2 grime), 0, 0}.
    float dropA[kMaxDrops * 4] = {};
    float dropB[kMaxDrops * 4] = {};
    bool injured() const { return desat > 0.005f || blur > 0.005f || tunnel > 0.005f || dim > 0.005f || drops > 0; }
    bool needed() const { return on || injured(); }
};

// What the lens does this frame. ads01: 0 hip .. 1 aimed (the vignette closes in down the sights, as the old
// screen vignette did); thirdPerson: no aiming vignette.
Params params(int mode, double ads01, bool thirdPerson, double time);

// The inverse of warp: where the lens shows a point that the camera would put at (sx, sy) (same units). For HUD
// marks that must sit on things in the lensed picture.
void unwarp(double sx, double sy, double aspect, double k, double& px, double& py);
// The same in screen pixels (0..w, 0..h).
void toScreen(const Params& p, double w, double h, double& x, double& y);

// Where a pixel of the output samples the picture, in -1..1 screen units with x scaled by aspect (so a circle is a
// circle). The same formula as the shader; the tests check that the middle and the edge midpoints stay put.
void warp(double px, double py, double aspect, double k, double& sx, double& sy);

// The dust and scratch map laid over the lens: w*h RGBA8 bytes, R = dust specks (sharp small ones and soft
// out-of-focus blobs), G = fine scratches, B = a faint smear, A = 255. The same seed gives the same map.
std::vector<uint8_t> dirtMap(int w, int h, uint32_t seed);

} // namespace lens
