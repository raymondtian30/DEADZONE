#pragma once

#include <cmath>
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
    float time = 0;         // seconds (grain and tube noise patterns)
    float dt = 1.0f / 60;   // the last frame's length (night vision persistence fades per second, not per frame)

    bool adapt = false;     // eye adaptation (core/EyeAdapt.h): the game view only
    bool holdAdapt = false;   // the scene was not redrawn (paused): keep the gain where it is

    // Being hurt (core/Injury.h). These work with the optics OFF too: the pass runs when either is needed.
    float desat = 0, blur = 0, tunnel = 0, dim = 0;
    static constexpr int kMaxDrops = 64;
    int drops = 0;
    // Per drop, in shader space (x scaled by aspect, y up, half-height units): {x, y, radius, alpha} and
    // {trail length upward, kind (0 blood, 1 sweat, 2 grime), 0, 0}.
    float dropA[kMaxDrops * 4] = {};
    float dropB[kMaxDrops * 4] = {};
    bool injured() const { return desat > 0.005f || blur > 0.005f || tunnel > 0.005f || dim > 0.005f || drops > 0; }

    // Night vision (realistic UI system 3): the image intensifier tube, drawn by the shader. Works with the
    // optics OFF too. gain is the goggles' (cosmetics::NvgDef), tint the phosphor colour 0..1.
    bool nvg = false;
    float nvgGain = 0;
    float nvgTint[3] = {0, 0, 0};
    // A white flash (lightning) laid over the picture before the lens, 0..1 cover. Legacy paints it into the picture
    // itself under night vision (drawWeather); the Metal lens (F05c) takes it here so it goes through the tube.
    float flash = 0;
    // The same flash laid over the finished picture (lightning without night vision: legacy draws it on the canvas
    // after the lens, in display values). The Metal lens mixes it last (F07c); legacy's LensPass does not read it.
    float flashOver = 0;

    // A plain sRGB transfer is safe only when every visible modifier is neutral.
    bool identity() const {
        return !nvg && distortion == 0 && aberration == 0 && vigMax == 0 && glare == 0 && dirt == 0 &&
               grain == 0 && desat == 0 && blur == 0 && tunnel == 0 && dim == 0 && drops == 0 &&
               flash == 0 && flashOver == 0;
    }

    bool needed() const { return on || injured() || nvg; }
};

// Where a drop at (x, y) on the screen (-1..1 each) shows inside the night vision tube: the screen's edge maps to
// a circle of radius 0.82 (in half-height units, x scaled by aspect), so the side of a hit is never lost in the
// black around the tube. Results in aspect-scaled units, y as given.
inline void intoTube(float x, float y, float aspect, float& ox, float& oy) {
    const float m = x * x > y * y ? (x < 0 ? -x : x) : (y < 0 ? -y : y);   // 0 middle .. 1 the screen's edge
    const float qx = x * aspect, qy = y;
    const float len = qx * qx + qy * qy > 1e-12f ? std::sqrt(qx * qx + qy * qy) : 1.0f;
    ox = qx / len * m * 0.82f;
    oy = qy / len * m * 0.82f;
}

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
