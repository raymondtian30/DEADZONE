#pragma once

#include <cstdint>
#include <vector>

#include "gfx/Model3D.h"

// A depth-buffered software rasteriser for whole 3D figures (soldiers). Unlike m3::render, which paints flat
// polygons back to front, every pixel keeps its nearest surface, so crossing limbs, a rifle in front of a chest and
// pouches on a vest always overlap correctly from any side. Curved parts are shaded smoothly, clothing can carry a
// camouflage pattern, and edges are supersampled. Pure CPU, no window needed.

namespace m3 {

struct RasterOut {
    int x0 = 0, y0 = 0, w = 0, h = 0;   // the screen rectangle the figure covers
    std::vector<uint32_t> rgba;          // w*h RGBA8 (0xAABBGGRR), alpha 0 where nothing was drawn
};

// The part of the screen worth drawing (a scope lens, or the whole screen).
struct RasterClip {
    int x0 = 0, y0 = 0, x1 = 1 << 30, y1 = 1 << 30;
    bool alwaysSupersample = false;   // smooth edges even when the figure covers much of the screen (the held gun)
};

// Draws the model into out. sceneDepth (screenW * screenH camera depths, may be null) hides every pixel that lies
// behind scenery nearer than the figure there; depthScale turns the camera's z into those depth units. Returns
// false when nothing is on screen. A figure covering a large part of the screen is drawn without supersampling.
bool rasterize(const Model& m, const Xform& xf, const Camera& cam, const Light& light, int screenW, int screenH,
               const float* sceneDepth, double depthScale, RasterOut& out, RasterClip clip = {});

// The camouflage field: which of the three colours a point of cloth shows (0 base, 1 colour2, 2 colour3).
int camoBand(V3 uv);

// Mixes every drawn pixel (alpha > 0) of a RasterOut image toward the fog colour by `amount` (0..1), keeping alpha,
// so a figure fades into the haze the way the world around it does.
void fogPixels(std::vector<uint32_t>& rgba, double amount, uint8_t fogR, uint8_t fogG, uint8_t fogB);

} // namespace m3
