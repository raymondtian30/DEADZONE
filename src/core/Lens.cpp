#include "core/Lens.h"

#include <algorithm>
#include <cmath>

namespace lens {

const char* modeName(int m) {
    static const char* const names[LENS_COUNT] = {"OFF", "SUBTLE", "FULL"};
    return m >= 0 && m < LENS_COUNT ? names[m] : "?";
}

Params params(int mode, double ads01, bool thirdPerson, double time) {
    Params p;
    p.time = static_cast<float>(time);
    // The vignette is the one the screen had before the lens (GameOverlays applyVignette), so OFF looks as it did.
    const double aim = thirdPerson ? 0.0 : std::max(0.0, std::min(1.0, ads01));
    p.vigR0 = static_cast<float>(0.62 - 0.24 * aim);
    p.vigR1 = static_cast<float>(1.38 - 0.25 * aim);
    p.vigMax = static_cast<float>((120 + 70 * aim) / 255.0);
    switch (mode) {
        case LENS_SUBTLE:
            p.on = true;
            p.distortion = 0.012f;
            p.aberration = 0.0012f;
            p.glare = 0.55f;
            p.dirt = 0.5f;
            p.grain = 0.5f;
            break;
        case LENS_FULL:
            p.on = true;
            p.distortion = 0.025f;   // the middle is magnified about 6 %
            p.aberration = 0.0018f;  // about 2 px of fringe at the side edges, 3.5 at the corners
            p.glare = 1.0f;
            p.dirt = 1.0f;
            p.grain = 1.0f;
            break;
        default:
            break;
    }
    if (p.on) {
        // Optical falloff over everything behind the lens, the gun in hand included: lighter than the old overlay
        // down the sights (0.75 there darkened the hands to a third).
        p.vigMax = static_cast<float>(0.42 + 0.16 * aim);
    }
    return p;
}

void unwarp(double sx, double sy, double aspect, double k, double& px, double& py) {
    px = sx;
    py = sy;
    for (int i = 0; i < 6; i++) {   // fixed point: k is small, so this settles in a few steps
        const double x = px * aspect;
        const double s = (1 + k * (x * x + py * py)) / (1 + k * aspect * aspect);
        px = sx / s;
        py = sy / s;
    }
}

void toScreen(const Params& p, double w, double h, double& x, double& y) {
    if (!p.on || p.distortion == 0 || w <= 0 || h <= 0) {
        return;
    }
    double px, py;
    unwarp(x / w * 2 - 1, y / h * 2 - 1, w / h, p.distortion, px, py);
    x = (px + 1) * 0.5 * w;
    y = (py + 1) * 0.5 * h;
}

void warp(double px, double py, double aspect, double k, double& sx, double& sy) {
    const double x = px * aspect;
    const double r2 = x * x + py * py;
    const double s = (1 + k * r2) / (1 + k * aspect * aspect);
    sx = px * s;
    sy = py * s;
}

namespace {

struct Rng {
    uint32_t s;
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    double unit() { return (next() >> 8) * (1.0 / 16777216.0); }
    double range(double a, double b) { return a + (b - a) * unit(); }
};

// Adds a soft round spot (value v at the middle, falling off to 0 at radius r) into channel ch, keeping the max.
void spot(std::vector<float>& m, int w, int h, double cx, double cy, double r, double v, double hardness) {
    const int x0 = std::max(0, static_cast<int>(cx - r - 1)), x1 = std::min(w - 1, static_cast<int>(cx + r + 1));
    const int y0 = std::max(0, static_cast<int>(cy - r - 1)), y1 = std::min(h - 1, static_cast<int>(cy + r + 1));
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy) / r;
            if (d >= 1) {
                continue;
            }
            // hardness 1: a disc with a soft rim (an out-of-focus speck has a flat middle); 0: a gaussian-ish blob.
            const double soft = 1 - d * d;
            const double rim = std::min(1.0, (1 - d) * 6);
            const double a = v * (soft * soft * (1 - hardness) + rim * hardness);
            float& o = m[static_cast<size_t>(y) * w + x];
            o = std::max(o, static_cast<float>(a));
        }
    }
}

} // namespace

std::vector<uint8_t> dirtMap(int w, int h, uint32_t seed) {
    w = std::max(1, w);
    h = std::max(1, h);
    Rng rng{seed ? seed : 0x9E3779B9u};
    const size_t n = static_cast<size_t>(w) * h;
    std::vector<float> dust(n, 0.f), scratch(n, 0.f), smear(n, 0.f);
    const double scale = w / 640.0;   // sizes are in pixels of a 640 wide map

    // Fewer specks in the middle: the eye rests there, and a real visor gets wiped there first.
    auto place = [&](double& x, double& y) {
        for (int tries = 0; tries < 4; tries++) {
            x = rng.unit() * w;
            y = rng.unit() * h;
            const double nx = (x / w) * 2 - 1, ny = (y / h) * 2 - 1;
            const double r = std::sqrt(nx * nx + ny * ny);
            if (rng.unit() < 0.35 + 0.65 * std::min(1.0, r / 0.8)) {
                return;
            }
        }
    };
    // Sharp small specks.
    for (int i = 0; i < 240; i++) {
        double x, y;
        place(x, y);
        spot(dust, w, h, x, y, rng.range(0.8, 2.6) * scale, rng.range(0.35, 1.0), 0.3);
    }
    // Soft out-of-focus blobs: dust on the outer face of the lens, too close to be sharp.
    for (int i = 0; i < 46; i++) {
        double x, y;
        place(x, y);
        spot(dust, w, h, x, y, rng.range(7, 26) * scale, rng.range(0.12, 0.32), 0.85);
    }
    // Fine scratches: gently curved strokes, mostly from wiping (so they lean the same way, roughly).
    const double wipe = rng.range(-0.5, 0.5);
    for (int i = 0; i < 14; i++) {
        double x, y;
        place(x, y);
        const double len = rng.range(30, 150) * scale;
        double ang = wipe + rng.range(-0.6, 0.6) + (rng.unit() < 0.3 ? 1.5708 : 0.0);
        const double bend = rng.range(-0.006, 0.006) / scale;
        const double v = rng.range(0.4, 1.0);
        const double width = rng.range(0.5, 1.1) * scale;
        const int steps = static_cast<int>(len * 2) + 1;
        for (int s = 0; s < steps; s++) {
            const double t = static_cast<double>(s) / steps;
            const double fade = std::sin(t * 3.14159265);   // thin at both ends
            x += std::cos(ang) * 0.5;
            y += std::sin(ang) * 0.5;
            ang += bend;
            const int ix0 = static_cast<int>(x - width - 1), ix1 = static_cast<int>(x + width + 1);
            const int iy0 = static_cast<int>(y - width - 1), iy1 = static_cast<int>(y + width + 1);
            for (int yy = std::max(0, iy0); yy <= std::min(h - 1, iy1); yy++) {
                for (int xx = std::max(0, ix0); xx <= std::min(w - 1, ix1); xx++) {
                    const double d = std::hypot(xx + 0.5 - x, yy + 0.5 - y);
                    if (d < width + 0.7) {
                        const double a = v * fade * std::min(1.0, (width + 0.7 - d) / 0.9);
                        float& o = scratch[static_cast<size_t>(yy) * w + xx];
                        o = std::max(o, static_cast<float>(a));
                    }
                }
            }
        }
    }
    // A faint wide smear (a thumb, a wipe with a sleeve), off to one side.
    for (int i = 0; i < 3; i++) {
        const double cx = (rng.unit() < 0.5 ? rng.range(0.05, 0.3) : rng.range(0.7, 0.95)) * w;
        const double cy = rng.range(0.15, 0.85) * h;
        spot(smear, w, h, cx, cy, rng.range(60, 130) * scale, rng.range(0.15, 0.3), 0.0);
    }

    std::vector<uint8_t> out(n * 4);
    auto b = [](float v) { return static_cast<uint8_t>(std::lround(std::max(0.f, std::min(1.f, v)) * 255)); };
    for (size_t i = 0; i < n; i++) {
        out[i * 4 + 0] = b(dust[i]);
        out[i * 4 + 1] = b(scratch[i]);
        out[i * 4 + 2] = b(smear[i]);
        out[i * 4 + 3] = 255;
    }
    return out;
}

} // namespace lens
