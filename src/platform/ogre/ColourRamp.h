#pragma once

// F04: the reference ramp for the colour pipeline (docs/ogre/F04-colour.md). 32 grey steps from 0 to 255 drawn twice:
// as world effect geometry (display colours the piece decodes to linear light for the sRGB target) and with the
// Canvas (the HUD path). Read back from the composed frame, every step must come out as it went in: a missing
// decode reads back brighter (128 -> 188), a doubled one darker (128 -> 55). Plain C++ for the headless suite.

#include "OgreSpace.h"
#include "core/ToneMap.h"
#include "WorldFog.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace colourramp {

// The lighting check uses an unfogged, uniform sky to isolate pre-storage exposure and the
// shoulder. Keep this independent of the display-authored effect and Canvas checks below.
constexpr float kRadiance[] = {0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
inline int sceneCode(float radiance, float exposure) {
    return int(std::lround(255 * worldfog::encode(tonemap::apply(radiance, exposure))));
}

constexpr int kSteps = 32;
inline int value(int i) { return i * 255 / (kSteps - 1); }

inline w3d::View view() {
    w3d::View v;
    v.ex = 0, v.ey = 0, v.ez = 90, v.yaw = 0, v.pitch = 0;
    return v;
}

// Step i of the world ramp: a square facing the eye, 600 units ahead, across the top half of the view.
inline void square(int i, float& y0, float& y1, float& z0, float& z1) {
    y0 = -330.0f + i * 20.6f, y1 = y0 + 16.0f, z0 = 120.0f, z1 = 160.0f;
}
constexpr float kDistance = 600;

inline w3d::MeshData mesh() {
    w3d::MeshData m;
    const float n[3] = {-1, 0, 0};
    for (int i = 0; i < kSteps; ++i) {
        float y0, y1, z0, z1;
        square(i, y0, y1, z0, z1);
        const float a[3] = {kDistance, y0, z0}, b[3] = {kDistance, y1, z0}, c[3] = {kDistance, y1, z1},
                    d[3] = {kDistance, y0, z1};
        const uint32_t g = uint32_t(value(i));
        m.quad(a, b, c, d, n, (g << 16) | (g << 8) | g, w3d::kEffect);
    }
    return m;
}

// Step i of the Canvas ramp, in logical pixels of a 1200 x 800 view: across the lower part.
inline void rect(int i, int& x, int& y, int& w, int& h) { x = 22 + i * 36, y = 600, w = 30, h = 60; }

// What a step reads back as if the decode were missing (the display value treated as linear) or done twice.
inline int missing(int v) { return int(std::lround(255 * worldfog::encode(v / 255.0f))); }
inline int doubled(int v) { return int(std::lround(255 * worldfog::decode(v / 255.0f))); }

// Reads every step back from a composed frame (top row first, `scale` frame pixels per logical pixel): the worst
// difference of the world steps and of the Canvas steps from their values (green channel).
struct Readback {
    int worstWorld = 0, worstCanvas = 0;
};
template <class Image> Readback read(const Image& image, double scale) {
    Readback r;
    const w3d::View v = view();
    for (int i = 0; i < kSteps; ++i) {
        float y0, y1, z0, z1;
        square(i, y0, y1, z0, z1);
        double px, py;
        ogrespace::ogrePixel(v, kDistance, (y0 + y1) / 2, (z0 + z1) / 2, px, py);
        auto at = [&](double x, double y) {
            return int(image.pixels[(size_t(y * scale) * image.width + size_t(x * scale)) * 4 + 1]);
        };
        int x, y, w, h;
        rect(i, x, y, w, h);
        r.worstWorld = std::max(r.worstWorld, std::abs(at(px, py) - value(i)));
        r.worstCanvas = std::max(r.worstCanvas, std::abs(at(x + w / 2.0, y + h / 2.0) - value(i)));
    }
    return r;
}

} // namespace colourramp
