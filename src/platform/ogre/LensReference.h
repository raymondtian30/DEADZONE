#pragma once

// F05a: the lens pass's geometry in C++ (MetalLens.mm lensPixel without glare, dirt, grain, blur, drops or night
// vision): barrel distortion, colour fringing, the hurt look's desaturation, dimming and tunnel (F05b), the vignette
// and the housing's dark sliver. `--lens-check` holds the
// Metal pass to it pixel by pixel; the headless suite checks its own properties. Images are display-value RGBA8, top
// row first, as MetalScreenshots returns them.

#include "ShaderMath.h"
#include "core/Lens.h"
#include "platform/Platform.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace lensref {

using shadermath::smoothstep;

// Metal's pre-lens contrast and contact decisions. Inputs are linear RGB
// and opposing view-space depth differences in world units, respectively.
inline float edgeLuma(float r, float g, float b) {
    return std::sqrt(std::max(0.f, .2126f*r + .7152f*g + .0722f*b));
}

inline float contactPair(float a, float b, float lateral) {
    auto slope = [lateral](float z) { return z / std::hypot(z, lateral); };
    const float weight = 1 - smoothstep(5.f, 22.f, std::max(std::abs(a), std::abs(b)));
    return std::clamp(slope(a) + slope(b) - .08f, 0.f, 1.f) * weight;
}

// Metal's bilinear filter with clamp-to-edge at Metal texture coordinates (s, t), t = 0 the top row: channel c.
inline float sample(const platform::Image& in, float s, float t, int c) {
    const float x = std::clamp(s, 0.0f, 1.0f) * in.width - 0.5f, y = std::clamp(t, 0.0f, 1.0f) * in.height - 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    auto at = [&](int xi, int yi) {
        xi = std::clamp(xi, 0, in.width - 1), yi = std::clamp(yi, 0, in.height - 1);
        return in.pixels[(size_t(yi) * in.width + xi) * 4 + c] / 255.0f;
    };
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
}

// The lens's output at output pixel (ix, iy), display values 0..1.
inline void pixel(const platform::Image& in, const lens::Params& p, float aspect, int ix, int iy, float out[3]) {
    const float u = (ix + 0.5f) / in.width, v = 1.0f - (iy + 0.5f) / in.height;   // legacy uv, y up
    float px = u * 2 - 1, py = v * 2 - 1;
    const float qx = px * aspect, qy = py;
    const float scale = (1 + p.distortion * (qx * qx + qy * qy)) / (1 + p.distortion * aspect * aspect);
    const float gx = px * scale * 0.5f + 0.5f, gy = py * scale * 0.5f + 0.5f;   // uvG
    const float fr = p.aberration * (qx * qx + qy * qy);
    const float rx = 0.5f + (gx - 0.5f) * (1 + fr), ry = 0.5f + (gy - 0.5f) * (1 + fr);
    const float bx = 0.5f + (gx - 0.5f) * (1 - fr), by = 0.5f + (gy - 0.5f) * (1 - fr);
    float taps[3][3], levels[3];
    const float xs[] = {rx, gx, bx}, ys[] = {ry, gy, by};
    for (int i = 0; i < 3; ++i) {
        for (int c = 0; c < 3; ++c) taps[i][c] = sample(in, xs[i], 1 - ys[i], c);
        levels[i] = .2126f*taps[i][0] + .7152f*taps[i][1] + .0722f*taps[i][2];
    }
    std::sort(levels, levels + 3);
    const float point = (1 - smoothstep(.12f, .30f, levels[1])) * smoothstep(.025f, .14f, levels[2] - levels[1]);
    for (int c = 0; c < 3; ++c) out[c] = taps[c][c] + (taps[1][c] - taps[c][c]) * point;
    const float r = std::sqrt((u * 2 - 1) * (u * 2 - 1) + (v * 2 - 1) * (v * 2 - 1));
    // F05b: the hurt look's per-pixel terms (no blur or drops here): desaturation, dimming, tunnel vision.
    const float lum = 0.2126f * out[0] + 0.7152f * out[1] + 0.0722f * out[2];
    const float grey[3] = {lum, lum * 0.98f, lum * 0.96f};
    for (int c = 0; c < 3; ++c) {
        out[c] += (grey[c] - out[c]) * p.desat;
        out[c] *= (1 - p.dim) * (1 - p.tunnel * smoothstep(0.25f, 1.15f, r));
    }
    float k = 1 - smoothstep(p.vigR0, p.vigR1, r) * p.vigMax;
    const float e = std::min(std::min(gx, 1 - gx), std::min(gy, 1 - gy));
    k *= std::clamp(e * 30 + 1, 0.0f, 1.0f);
    for (int c = 0; c < 3; ++c) out[c] *= k;
}

// The glare's bright copy: legacy kBrightFs at half the logical size, then a box-filtered mip chain (as the GPU's
// mipmap generation). Display values 0..1, three floats a texel, top row first.
struct Mip {
    int w = 0, h = 0;
    std::vector<float> rgb;
};
inline std::vector<Mip> brightChain(const platform::Image& in, int logicalW, int logicalH, float threshold = 0.8f) {
    std::vector<Mip> chain(1);
    Mip& m = chain[0];
    m.w = std::max(1, logicalW / 2), m.h = std::max(1, logicalH / 2);
    m.rgb.resize(size_t(m.w) * m.h * 3);
    const float fw = float(in.width) / m.w, fh = float(in.height) / m.h;
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            auto add = [&](float r, float g, float b, float weight) {
                const float l = .2126f*r + .7152f*g + .0722f*b;
                const float t = weight * smoothstep(threshold, 1.f, std::max(l, .92f * std::max({r,g,b})));
                float* out = &m.rgb[(size_t(y) * m.w + x) * 3];
                out[0] += r*t;
                out[1] += g*t;
                out[2] += b*t;
            };
            if (fw <= 2 && fh <= 2) {
                const float u = (x+.5f)/m.w, v = (y+.5f)/m.h;
                add(sample(in,u,v,0), sample(in,u,v,1), sample(in,u,v,2), 1);
                continue;
            }
            const float x0 = x*fw, y0 = y*fh, x1 = x0+fw, y1 = y0+fh;
            for (int j = int(y0); j < y1 && j < in.height; ++j)
                for (int i = int(x0); i < x1 && i < in.width; ++i) {
                    const float dx = std::min(i+1.f,x1) - std::max(float(i),x0);
                    const float dy = std::min(j+1.f,y1) - std::max(float(j),y0);
                    const auto* c = &in.pixels[(size_t(j)*in.width+i)*4];
                    add(c[0]/255.f, c[1]/255.f, c[2]/255.f, dx*dy/(fw*fh));
                }
        }
    while (chain.back().w > 1 || chain.back().h > 1) {
        const Mip& a = chain.back();
        Mip b;
        b.w = std::max(1, a.w / 2), b.h = std::max(1, a.h / 2);
        b.rgb.resize(size_t(b.w) * b.h * 3);
        for (int y = 0; y < b.h; ++y)
            for (int x = 0; x < b.w; ++x)
                for (int k = 0; k < 3; ++k) {
                    float sum = 0;
                    int n = 0;
                    for (int dy = 0; dy < 2; ++dy)
                        for (int dx = 0; dx < 2; ++dx) {
                            const int sx = std::min(a.w - 1, 2 * x + dx), sy = std::min(a.h - 1, 2 * y + dy);
                            sum += a.rgb[(size_t(sy) * a.w + sx) * 3 + k];
                            ++n;
                        }
                    b.rgb[(size_t(y) * b.w + x) * 3 + k] = sum / n;
                }
        chain.push_back(std::move(b));
    }
    return chain;
}
inline float sampleMip(const Mip& m, float s, float t, int k) {
    const float x = std::clamp(s, 0.0f, 1.0f) * m.w - 0.5f, y = std::clamp(t, 0.0f, 1.0f) * m.h - 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    auto at = [&](int xi, int yi) {
        xi = std::clamp(xi, 0, m.w - 1), yi = std::clamp(yi, 0, m.h - 1);
        return m.rgb[(size_t(yi) * m.w + xi) * 3 + k];
    };
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
}
inline float sampleChain(const std::vector<Mip>& chain, float s, float t, float level, int k) {
    level = std::clamp(level, 0.0f, float(chain.size() - 1));
    const int l0 = int(std::floor(level)), l1 = std::min(int(chain.size()) - 1, l0 + 1);
    const float f = level - l0;
    return sampleMip(chain[size_t(l0)], s, t, k) * (1 - f) + sampleMip(chain[size_t(l1)], s, t, k) * f;
}
// The glare legacy adds at output pixel (ix, iy) of a frame `w` x `h` (no dirt): halos, the ghost and the veiling lift.
inline void glare(const std::vector<Mip>& chain, const lens::Params& p, float aspect, int w, int h, int ix, int iy,
                  float out[3]) {
    const float u = (ix + 0.5f) / w, v = 1.0f - (iy + 0.5f) / h;
    float px = u * 2 - 1, py = v * 2 - 1;
    const float qx = px * aspect, qy = py;
    const float scale = (1 + p.distortion * (qx * qx + qy * qy)) / (1 + p.distortion * aspect * aspect);
    const float gx = px * scale * 0.5f + 0.5f, gy = py * scale * 0.5f + 0.5f;
    const float tint[3] = {0.45f, 0.65f, 1.0f};
    for (int k = 0; k < 3; ++k) {
        const float g = sampleChain(chain, gx, 1 - gy, 1.0f, k) * 0.18f + sampleChain(chain, gx, 1 - gy, 3.0f, k) * 0.30f +
                        sampleChain(chain, gx, 1 - gy, 5.0f, k) * 0.32f + sampleChain(chain, gx, 1 - gy, 6.5f, k) * 0.18f;
        const float ghost = sampleChain(chain, 1 - gx, gy, 4.5f, k) * tint[k] * 0.10f;
        const float avg = sampleChain(chain, 0.5f, 0.5f, 12.0f, k) * 0.05f;
        out[k] = (g * 0.5f + ghost + avg) * p.glare;
    }
}

} // namespace lensref
