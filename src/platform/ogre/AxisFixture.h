#pragma once

// W01 axis/size reference fixture: three coloured boxes of known size at known game-space positions, seen
// from a tilted, off-centre view. A capture passes when each box's silhouette in the image matches the
// legacy pinhole's projection of its corners to within kAxisTolerance logical pixels. A mirrored axis puts
// red and green on the wrong sides; a swapped up axis moves blue; a wrong focal or axis offset changes sizes.

#include "OgreSpace.h"
#include "platform/Platform.h"

#include <array>
#include <cstdio>
#include <string>

namespace axisfixture {

constexpr double kAxisTolerance = 2.0;   // logical pixels (the window is 1200 x 800 logical)

struct Box {
    const char* name;
    uint32_t rgb;
    double cx, cy, cz, half;   // game-space centre and half-size
};

// Red is displaced mostly along game +x, green along +y, blue raised along +z.
inline std::array<Box, 3> boxes() {
    return {{{"red", 0xff0000, 400, 100, 60, 20},
             {"green", 0x00ff00, 200, 350, 60, 20},
             {"blue", 0x0000ff, 330, 230, 190, 20}}};
}

inline w3d::View view() {
    w3d::View v;
    v.w = 1200;
    v.h = 800;
    v.ex = 0;
    v.ey = 0;
    v.ez = 60;
    v.yaw = 0.6;
    v.pitch = 0.1;
    v.focal = 781.935;
    v.cx = 640;   // off-centre on both axes
    v.cy = 380;
    return v;
}

inline w3d::MeshData mesh() {
    w3d::MeshData m;
    for (const Box& b : boxes())
        m.box(float(b.cx - b.half), float(b.cy - b.half), float(b.cz - b.half), float(b.cx + b.half),
              float(b.cy + b.half), float(b.cz + b.half), b.rgb, w3d::kPlastic, 1, false);   // glowing: flat colour under any light
    return m;
}

struct Rect {
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    size_t count = 0;
};

// The silhouette's bounding box predicted by the legacy pinhole (logical pixels).
inline bool expected(const w3d::View& v, const Box& b, Rect& r) {
    for (int i = 0; i < 8; ++i) {
        double px, py;
        if (!ogrespace::legacyPixel(v, b.cx + (i & 1 ? b.half : -b.half), b.cy + (i & 2 ? b.half : -b.half),
                                    b.cz + (i & 4 ? b.half : -b.half), px, py))
            return false;
        r.x0 = std::min(r.x0, px);
        r.x1 = std::max(r.x1, px);
        r.y0 = std::min(r.y0, py);
        r.y1 = std::max(r.y1, py);
    }
    return r.x0 >= 0 && r.y0 >= 0 && r.x1 <= v.w && r.y1 <= v.h;
}

// The measured bounding box of the box's colour (RGBA pixels, any scale of the logical size).
inline Rect measured(const platform::Image& image, const w3d::View& v, const Box& b) {
    Rect r;
    const double scale = double(image.width) / v.w;
    // The box's own channel (its colour is a pure primary) must dominate: lit faces and the sun's specular
    // highlight (W04) change brightness, not which channel leads.
    const int lead = b.rgb >> 16 & 255 ? 0 : b.rgb >> 8 & 255 ? 1 : 2;
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x) {
            const uint8_t* p = &image.pixels[(size_t(y) * image.width + x) * 4];
            bool match = p[lead] >= 150;
            for (int c = 0; c < 3; ++c) match = match && (c == lead || int(p[c]) <= int(p[lead]) - 90);
            if (!match) continue;
            ++r.count;
            r.x0 = std::min(r.x0, x / scale);
            r.x1 = std::max(r.x1, (x + 1) / scale);
            r.y0 = std::min(r.y0, y / scale);
            r.y1 = std::max(r.y1, (y + 1) / scale);
        }
    return r;
}

// True when every box's silhouette is where the legacy renderer would put it. report gets one line per box.
inline bool check(const platform::Image& image, std::string& report) {
    const w3d::View v = view();
    bool ok = image.width * v.h == image.height * v.w && !image.pixels.empty();
    if (!ok) report += "image is not 3:2\n";
    for (const Box& b : boxes()) {
        Rect e, m = measured(image, v, b);
        const bool inView = expected(v, b, e);
        const double err = std::max({std::abs(e.x0 - m.x0), std::abs(e.x1 - m.x1), std::abs(e.y0 - m.y0),
                                     std::abs(e.y1 - m.y1)});
        const bool pass = inView && m.count > 0 && err <= kAxisTolerance;
        char line[256];
        std::snprintf(line, sizeof line,
                      "%-5s expected (%.1f,%.1f)-(%.1f,%.1f) measured (%.1f,%.1f)-(%.1f,%.1f) max error %.2f px %s\n",
                      b.name, e.x0, e.y0, e.x1, e.y1, m.x0, m.y0, m.x1, m.y1, err, pass ? "PASS" : "FAIL");
        report += line;
        ok = ok && pass;
    }
    return ok;
}

} // namespace axisfixture
